#pragma once

#include <cstddef>
#include <filesystem>
#include <string>

namespace psl {
    struct ServerOptions {
        std::string bind_host{"127.0.0.1"};
        unsigned short port{8080};
        std::filesystem::path target;
        std::size_t threads{1};
        std::size_t max_request_bytes{10 * 1024 * 1024};
    };

    int run_server(const ServerOptions& options);
} // namespace psl
