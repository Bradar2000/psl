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
** Description: CLI tool for running PSL.
**
\********************************************/

#include "psl/http_server.hpp"
#include "psl/interpreter.hpp"
#include "psl/diagnostics.hpp"
#include "psl/version.hpp"
#include "psl/lexer.hpp"
#include "psl/parser.hpp"
#include "psl/template.hpp"
#include "psl/value.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

namespace {
    void print_help() {
        std::cout << R"(PSL - Pratical Scripting Language

Usage:
  psl <file.psl> [arguments...]
  psl --check <file.psl>
  psl --server [--bind host:port] [--threads count] <document-root|psl-file>
  psl --version
  psl --help

Examples:
  psl hello.psl
  psl --server --bind 127.0.0.1:8080 ./public

Template delimeters:
  <%psl ... %>
)";
    }

    std::string read_all(const std::filesystem::path& path) {
        std::ifstream input(path, std::ios::binary);
        if (!input) throw psl::PslError("Cannot open script '" + path.string() + "'.");

        std::ostringstream out; out << input.rdbuf();
        if (input.bad()) throw psl::PslError("Failed while reading script '" + path.string() + "'.");

        return out.str();
    }

    bool parse_bind(const std::string& value, std::string& host, unsigned short& port) {
        std::string port_text;

        if (!value.empty() && value.front() == '[') {
            const auto close = value.find(']');
            if (close == std::string::npos || close + 1 >= value.size() || value[close + 1] != ':') return false;

            host = value.substr(1, close - 1);
            port_text = value.substr(close + 2);
        } else {
            const auto colon = value.rfind(':');
            if (colon == std::string::npos) return false;

            host = value.substr(0, colon);
            port_text = value.substr(colon + 1);
        }

        if (host.empty()) host = "0.0.0.0";
        try {
            const unsigned long number = std::stoul(port_text);
            if (number == 0 || number > 65535) return false;

            port = static_cast<unsigned short>(number);
        } catch (...) { return false; }

        return true;
    }

    int run_file(const std::filesystem::path& path, const std::vector<std::string>& args, bool check_only) {
        const std::string source = read_all(path);

        psl::ExecutionOptions options;

        options.filename = std::filesystem::absolute(path).string();
        options.working_directory = std::filesystem::absolute(path).parent_path();
        options.arguments = args;

        psl::Interpreter vm(options);

        auto arg_array = std::make_shared<psl::ArrayValue>();
        for (const auto& arg : args) arg_array->values.emplace_back(arg);

        vm.set_global("args", psl::Value(arg_array), true);
        vm.set_global("argv", psl::Value(arg_array), true);
        vm.set_global("argc", psl::Value(static_cast<double>(args.size())), true);
        vm.set_global("script", psl::Value(std::filesystem::absolute(path).string()), true);

        if (check_only) {
            if (psl::is_template_source(source)) {
                for (const auto& segment : psl::split_template(source)) {
                    if (!segment.code) continue;

                    psl::Lexer lexer(segment.content, path.string());
                    psl::Parser parser(lexer.scan(), path.string());
                    (void)parser.parse();
                }
            } else {
                psl::Lexer lexer(source, path.string());
                psl::Parser parser(lexer.scan(), path.string());
                (void)parser.parse();
            }

            std::cout << "PSL: syntax OK: " << path.string() << "\n";
            return 0;
        }

        vm.render_template(source, options.filename);
        std::cout << vm.output();
        return 0;
    }
}

int main(int argc, char** argv) {
    try {
        if (argc < 2) { print_help(); return 0; }

        const std::string first = argv[1];
        if (first == "--help" || first == "-h") { print_help(); return 0; }
        if (first == "--version" || first == "-v") { std::cout << "PSL " << PSL_VERSION << "\n"; return 0; }
        if (first == "--server" || first == "-s") {
            psl::ServerOptions options;
            std::filesystem::path target;

            for (int i = 2; i < argc; i++) {
                const std::string arg = argv[i];

                if (arg == "--bind" || arg == "-b") {
                    if (++i >= argc || !parse_bind(argv[i], options.bind_host, options.port)) {
                        std::cerr << "PSL: --bind expects host:port, for example 127.0.0.1:8080\n";
                        return 2;
                    }
                } else if (arg == "--threads" || arg == "-t") {
                    if (++i >= argc) { std::cerr << "PSL: --threads expects a positive integer\n"; return 2; }

                    try { options.threads = std::stoul(argv[i]); }
                    catch (...) { std::cerr << "PSL: invalid thread count\n"; return 2; }

                    if (options.threads == 0 || options.threads > 64) { std::cerr << "PSL: --threads must be between 1 and 64\n"; return 2; }
                } else if (!arg.empty() && arg[0] == '-') {
                    std::cerr << "PSL: unknown server option: " << arg << "\n"; return 2;
                } else if (target.empty()) target = arg;
                else { std::cerr << "PSL: unexpected argument: " << arg << "\n"; return 2; }
            }

            if (target.empty()) { std::cerr << "PSL: server requires a document root or PSL file.\n"; return 2; }
            options.target = target;
            return psl::run_server(options);
        }
        if (first == "--check") {
            if (argc < 3) { std::cerr << "PSL: --check requires a file\n"; return 2; }
            return run_file(argv[2], {}, true);
        }

        std::vector<std::string> script_args;
        for (int i = 2; i < argc; ++i) script_args.emplace_back(argv[i]);

        return run_file(first, script_args, false);

    } catch (const psl::PslError& error) {
        std::cerr << psl::format_error(error) << "\n";
        return 1;
    } catch (const std::exception& error) {
        std::cerr << "PSL fatal error: " << error.what() << "\n";
        return 1;
    }
}
