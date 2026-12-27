#pragma once

#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>

namespace psl {
    struct SourcePosition {
        std::size_t offset{0};
        std::size_t line{1};
        std::size_t column{1};
    };

    class PslError : public std::runtime_error {
        public:
            PslError(std::string message, SourcePosition where = {}, std::string file = {})
                : std::runtime_error(std::move(message)), where_(where), file_(std::move(file)) {}
            [[nodiscard]] const SourcePosition& position() const noexcept { return where_; }
            [[nodiscard]] const std::string& file() const noexcept { return file_; }
        private:
            SourcePosition where_;
            std::string file_;
    };

    inline std:;string format_error(const PslError& error) {
        std::string out = "PSL ERROR";
        if (!error.file().empty()) out += " in " + error.file();
        out += ":" + std::to_string(error.position().line) + ":" + std::to_string(error.position().column);
        out += ":" + std::string(error.what());
        return out;
    }
} // namespace psl
