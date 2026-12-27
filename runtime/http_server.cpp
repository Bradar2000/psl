/********************************************\
**     ____  _____ __
**    / __ \/ ___// /
**   / /_/ /\__ \/ /
**  / ____/___/ / /___
** /_/    /____/_____/
**
** Open-Source Programming Language
** License: MIT
** Maintained by Baseplate2000
**
** Description: Small development HTTP/1.1 server.
**
\********************************************/

#include "psl/http_server.hpp"
#include "psl/diagnostics.hpp"
#include "psl/interpreter.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#ifdef _WIN32
#  define NOMINMAX
#  include <winsock2.h>
#  include <ws2tcpip.h>
#else
#  include <arpa/inet.h>
#  include <netdb.h>
#  include <netinet/in.h>
#  include <sys/socket.h>
#  include <unistd.h>
#endif

namespace psl {
namespace {
#ifdef _WIN32
using Socket = SOCKET;
constexpr Socket invalid_socket = INVALID_SOCKET;
void close_socket(Socket socket) { if (socket != invalid_socket) closesocket(socket); }
#else
using Socket = int;
constexpr Socket invalid_socket = -1;
void close_socket(Socket socket) { if (socket >= 0) ::close(socket); }
#endif

struct HttpRequest {
    std::string method;
    std::string target;
    std::string path;
    std::string body;
    std::string client_ip;
    std::map<std::string, std::string> headers;
};

struct HttpResponse {
    int status{200};
    std::map<std::string, std::string> headers{{"Content-Type", "text/html; charset=utf-8"}};
    std::string body;
};

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

std::string trim(std::string value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::string url_decode(std::string_view input) {
    std::string output;
    output.reserve(input.size());
    for (std::size_t i = 0; i < input.size(); ++i) {
        if (input[i] == '+' ) output.push_back(' ');
        else if (input[i] == '%' && i + 2 < input.size()) {
            const int high = hex_value(input[i + 1]);
            const int low = hex_value(input[i + 2]);
            if (high >= 0 && low >= 0) { output.push_back(static_cast<char>((high << 4) | low)); i += 2; }
            else output.push_back(input[i]);
        } else output.push_back(input[i]);
    }
    return output;
}

std::shared_ptr<ObjectValue> parse_pairs(std::string_view encoded) {
    auto object = std::make_shared<ObjectValue>();
    std::size_t cursor = 0;
    while (cursor <= encoded.size() && !encoded.empty()) {
        const auto amp = encoded.find('&', cursor);
        const auto pair = encoded.substr(cursor, amp == std::string_view::npos ? encoded.size() - cursor : amp - cursor);
        const auto equal = pair.find('=');
        const std::string key = url_decode(pair.substr(0, equal));
        const std::string value = equal == std::string_view::npos ? std::string{} : url_decode(pair.substr(equal + 1));
        if (!key.empty()) object->values[key] = Value(value);
        if (amp == std::string_view::npos) break;
        cursor = amp + 1;
    }
    return object;
}

std::string reason_phrase(int status) {
    switch (status) {
        case 200: return "OK";
        case 201: return "Created";
        case 204: return "No Content";
        case 301: return "Moved Permanently";
        case 302: return "Found";
        case 400: return "Bad Request";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 413: return "Payload Too Large";
        case 500: return "Internal Server Error";
        case 503: return "Service Unavailable";
        default: return "OK";
    }
}

std::string mime_type(const std::filesystem::path& path) {
    const std::string ext = lower(path.extension().string());
    if (ext == ".html" || ext == ".htm") return "text/html; charset=utf-8";
    if (ext == ".css") return "text/css; charset=utf-8";
    if (ext == ".js" || ext == ".mjs") return "text/javascript; charset=utf-8";
    if (ext == ".json") return "application/json; charset=utf-8";
    if (ext == ".txt" || ext == ".psl") return "text/plain; charset=utf-8";
    if (ext == ".svg") return "image/svg+xml";
    if (ext == ".png") return "image/png";
    if (ext == ".jpg" || ext == ".jpeg") return "image/jpeg";
    if (ext == ".gif") return "image/gif";
    if (ext == ".webp") return "image/webp";
    if (ext == ".ico") return "image/x-icon";
    if (ext == ".wasm") return "application/wasm";
    return "application/octet-stream";
}

bool send_all(Socket socket, std::string_view data) {
    std::size_t sent = 0;
    while (sent < data.size()) {
#ifdef _WIN32
        const int count = ::send(socket, data.data() + sent, static_cast<int>(std::min<std::size_t>(data.size() - sent, 1U << 20)), 0);
#else
        const auto count = ::send(socket, data.data() + sent, data.size() - sent, 0);
#endif
        if (count <= 0) return false;
        sent += static_cast<std::size_t>(count);
    }
    return true;
}

void send_response(Socket socket, const HttpResponse& response) {
    std::ostringstream header;
    header << "HTTP/1.1 " << response.status << ' ' << reason_phrase(response.status) << "\r\n";
    for (const auto& [name, value] : response.headers) header << name << ": " << value << "\r\n";
    header << "Content-Length: " << response.body.size() << "\r\nConnection: close\r\n\r\n";
    send_all(socket, header.str());
    if (!response.body.empty()) send_all(socket, response.body);
}

bool receive_request(Socket socket, HttpRequest& request, std::size_t max_bytes) {
    std::string raw;
    raw.reserve(4096);
    char buffer[4096];
    std::size_t header_end = std::string::npos;
    std::size_t content_length = 0;
    while (raw.size() < max_bytes) {
#ifdef _WIN32
        const int count = ::recv(socket, buffer, static_cast<int>(sizeof(buffer)), 0);
#else
        const auto count = ::recv(socket, buffer, sizeof(buffer), 0);
#endif
        if (count <= 0) return false;
        raw.append(buffer, static_cast<std::size_t>(count));
        if (header_end == std::string::npos) {
            header_end = raw.find("\r\n\r\n");
            if (header_end == std::string::npos) continue;
            std::istringstream lines(raw.substr(0, header_end));
            std::string line;
            if (!std::getline(lines, line)) return false;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            std::istringstream first(line);
            std::string version;
            if (!(first >> request.method >> request.target >> version)) return false;
            if (version.rfind("HTTP/", 0) != 0) return false;
            while (std::getline(lines, line)) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                const auto colon = line.find(':');
                if (colon == std::string::npos) continue;
                const std::string key = lower(trim(line.substr(0, colon)));
                const std::string value = trim(line.substr(colon + 1));
                request.headers[key] = value;
                if (key == "content-length") {
                    try { content_length = static_cast<std::size_t>(std::stoull(value)); }
                    catch (...) { return false; }
                }
            }
            if (content_length > max_bytes || header_end + 4 + content_length > max_bytes) return false;
        }
        if (header_end != std::string::npos && raw.size() >= header_end + 4 + content_length) break;
    }
    if (header_end == std::string::npos || raw.size() < header_end + 4 + content_length) return false;
    request.body = raw.substr(header_end + 4, content_length);
    const auto query_start = request.target.find('?');
    const std::string encoded_path = request.target.substr(0, query_start);
    request.path = url_decode(encoded_path.empty() ? "/" : encoded_path);
    return true;
}

std::shared_ptr<ObjectValue> make_string_object(const std::map<std::string, std::string>& values) {
    auto object = std::make_shared<ObjectValue>();
    for (const auto& [key, value] : values) object->values[key] = Value(value);
    return object;
}

HttpResponse execute_script(const std::filesystem::path& file, const HttpRequest& request) {
    HttpResponse response;
    try {
        std::ifstream input(file, std::ios::binary);
        if (!input) { response.status = 404; response.body = "Not Found"; return response; }
        std::ostringstream contents;
        contents << input.rdbuf();

        ExecutionOptions execution;
        execution.filename = file.string();
        execution.working_directory = file.parent_path();
        Interpreter vm(execution);

        auto request_object = std::make_shared<ObjectValue>();
        request_object->values["method"] = Value(request.method);
        request_object->values["path"] = Value(request.path);
        request_object->values["target"] = Value(request.target);
        request_object->values["body"] = Value(request.body);
        request_object->values["client_ip"] = Value(request.client_ip);
        request_object->values["headers"] = Value(make_string_object(request.headers));
        const auto query_mark = request.target.find('?');
        const auto query = query_mark == std::string::npos ? std::string{} : request.target.substr(query_mark + 1);
        auto params = parse_pairs(query);
        request_object->values["query"] = Value(params);
        request_object->values["params"] = Value(params);
        auto form = std::make_shared<ObjectValue>();
        if (const auto it = request.headers.find("content-type"); it != request.headers.end() && it->second.find("application/x-www-form-urlencoded") != std::string::npos)
            form = parse_pairs(request.body);
        request_object->values["form"] = Value(form);
        vm.set_global("request", Value(request_object), true);

        auto response_headers = std::make_shared<ObjectValue>();
        response_headers->values["Content-Type"] = Value("text/html; charset=utf-8");
        auto response_object = std::make_shared<ObjectValue>();
        response_object->values["status"] = Value(200);
        response_object->values["headers"] = Value(response_headers);
        response_object->values["body"] = Value();
        vm.set_global("response", Value(response_object), true);

        vm.set_global("json", Value(Value::Native([response_object, response_headers](Interpreter&, const std::vector<Value>& args) {
            if (args.size() != 1) throw PslError("json expects 1 argument");
            response_headers->values["Content-Type"] = Value("application/json; charset=utf-8");
            Value encoded(json_encode(args[0]));
            response_object->values["body"] = encoded;
            return encoded;
        })), true);
        vm.set_global("set_status", Value(Value::Native([response_object](Interpreter&, const std::vector<Value>& args) {
            if (args.size() != 1) throw PslError("set_status expects 1 argument");
            const double code = std::get_if<double>(&args[0].data) ? std::get<double>(args[0].data) : std::stod(args[0].to_string());
            if (code < 100 || code > 599) throw PslError("Invalid HTTP status code");
            response_object->values["status"] = Value(code);
            return Value();
        })), true);
        vm.set_global("set_header", Value(Value::Native([response_headers](Interpreter&, const std::vector<Value>& args) {
            if (args.size() != 2) throw PslError("set_header expects 2 arguments");
            response_headers->values[args[0].to_string()] = args[1];
            return Value();
        })), true);
        vm.set_global("redirect", Value(Value::Native([response_object, response_headers](Interpreter&, const std::vector<Value>& args) {
            if (args.empty() || args.size() > 2) throw PslError("redirect expects 1 or 2 arguments");
            response_object->values["status"] = args.size() == 2 ? args[1] : Value(302);
            response_headers->values["Location"] = args[0];
            return Value();
        })), true);

        vm.render_template(contents.str(), file.string());
        const auto status_it = response_object->values.find("status");
        if (status_it != response_object->values.end()) {
            try { response.status = std::stoi(status_it->second.to_string()); } catch (...) { response.status = 200; }
        }
        const auto headers_it = response_object->values.find("headers");
        if (headers_it != response_object->values.end()) {
            if (const auto* headers = std::get_if<std::shared_ptr<ObjectValue>>(&headers_it->second.data)) {
                for (const auto& [name, value] : (*headers)->values) response.headers[name] = value.to_string();
            }
        }
        const auto body_it = response_object->values.find("body");
        if (body_it != response_object->values.end() && !body_it->second.is_null()) response.body = body_it->second.to_string();
        else response.body = vm.output();
    } catch (const std::exception& error) {
        response.status = 500;
        response.headers["Content-Type"] = "text/plain; charset=utf-8";
        response.body = std::string("PSL server error: ") + error.what();
    }
    return response;
}

HttpResponse handle_request(const ServerOptions& options, const HttpRequest& request) {
    HttpResponse response;
    if (request.method != "GET" && request.method != "HEAD" && request.method != "POST") {
        response.status = 405;
        response.headers["Allow"] = "GET, HEAD, POST";
        response.body = "Method Not Allowed";
        return response;
    }

    std::error_code error;
    const auto target = std::filesystem::weakly_canonical(options.target, error);
    if (error) { response.status = 404; response.body = "Not Found"; return response; }
    const bool target_is_file = std::filesystem::is_regular_file(target, error);
    const auto root = target_is_file ? target.parent_path() : target;
    std::string relative = request.path;
    const auto query = relative.find('?');
    if (query != std::string::npos) relative.resize(query);
    while (!relative.empty() && relative.front() == '/') relative.erase(relative.begin());
    std::filesystem::path file = target_is_file ? target : (root / std::filesystem::path(relative));
    if (target_is_file && !relative.empty() && relative != target.filename().string()) {
        response.status = 404; response.body = "Not Found"; return response;
    }
    if (!target_is_file && (relative.empty() || relative.back() == '/')) {
        if (relative.empty()) file = root / "index.psl";
        else file /= "index.psl";
        if (!std::filesystem::exists(file)) {
            file.replace_extension(".html");
            if (!std::filesystem::exists(file)) { file.replace_extension(".htm"); }
        }
    }
    const auto normalized = std::filesystem::weakly_canonical(file, error);
    const auto relative_to_root = error ? std::filesystem::path{} : normalized.lexically_relative(root);
    if (error || relative_to_root.empty() || relative_to_root.is_absolute() ||
        (!relative_to_root.empty() && *relative_to_root.begin() == "..")) {
        response.status = 403; response.body = "Forbidden"; return response;
    }
    if (!std::filesystem::is_regular_file(normalized, error) || error) {
        response.status = 404; response.body = "Not Found"; return response;
    }
    if (normalized.extension() == ".psl") {
        response = execute_script(normalized, request);
    } else {
        std::ifstream input(normalized, std::ios::binary);
        if (!input) { response.status = 404; response.body = "Not Found"; return response; }
        std::ostringstream contents;
        contents << input.rdbuf();
        response.body = contents.str();
        response.headers["Content-Type"] = mime_type(normalized);
    }
    if (request.method == "HEAD") response.body.clear();
    return response;
}


} // namespace

int run_server(const ServerOptions& options) {
#ifdef _WIN32
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
        std::cerr << "PSL: failed to initialize Winsock\n";
        return 1;
    }
#endif
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;
    addrinfo* addresses = nullptr;
    const std::string port = std::to_string(options.port);
    if (getaddrinfo(options.bind_host.empty() ? nullptr : options.bind_host.c_str(), port.c_str(), &hints, &addresses) != 0) {
        std::cerr << "PSL: cannot resolve bind address\n";
#ifdef _WIN32
        WSACleanup();
#endif
        return 1;
    }

    Socket listener = invalid_socket;
    for (addrinfo* address = addresses; address; address = address->ai_next) {
        listener = ::socket(address->ai_family, address->ai_socktype, address->ai_protocol);
        if (listener == invalid_socket) continue;
        int reuse = 1;
        setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
#ifdef _WIN32
        const int address_length = static_cast<int>(address->ai_addrlen);
#else
        const socklen_t address_length = static_cast<socklen_t>(address->ai_addrlen);
#endif
        if (::bind(listener, address->ai_addr, address_length) == 0 && ::listen(listener, 64) == 0) break;
        close_socket(listener);
        listener = invalid_socket;
    }
    freeaddrinfo(addresses);
    if (listener == invalid_socket) {
        std::cerr << "PSL: failed to bind " << options.bind_host << ':' << options.port << '\n';
#ifdef _WIN32
        WSACleanup();
#endif
        return 1;
    }

    std::cout << "PSL development server listening on http://" << options.bind_host << ':' << options.port << '\n';
    std::cout << "Document root: " << options.target.string() << '\n';
    auto active = std::make_shared<std::atomic<std::size_t>>(0);
    const std::size_t limit = std::max<std::size_t>(1, options.threads);
    for (;;) {
        sockaddr_storage peer{};
#ifdef _WIN32
        int peer_length = sizeof(peer);
#else
        socklen_t peer_length = sizeof(peer);
#endif
        Socket client = ::accept(listener, reinterpret_cast<sockaddr*>(&peer), &peer_length);
        if (client == invalid_socket) continue;
        std::size_t current = active->load();
        while (current < limit && !active->compare_exchange_weak(current, current + 1)) {}
        if (current >= limit) {
            HttpResponse response;
            response.status = 503;
            response.body = "Server busy";
            send_response(client, response);
            close_socket(client);
            continue;
        }
        std::string client_ip;
        char host[NI_MAXHOST]{};
        if (getnameinfo(reinterpret_cast<sockaddr*>(&peer), peer_length, host, sizeof(host), nullptr, 0, NI_NUMERICHOST) == 0)
            client_ip = host;
        std::thread([client, options, active, client_ip] {
            HttpRequest request;
            if (receive_request(client, request, options.max_request_bytes)) {
                request.client_ip = client_ip;
                send_response(client, handle_request(options, request));
            } else {
                HttpResponse response;
                response.status = 400;
                response.body = "Bad Request";
                send_response(client, response);
            }
            close_socket(client);
            active->fetch_sub(1);
        }).detach();
    }
#ifdef _WIN32
    close_socket(listener);
    WSACleanup();
#endif
    return 0;
}
} // namespace psl
