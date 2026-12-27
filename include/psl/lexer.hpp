#pragma once

#include "psl/token.hpp"

#include <string_view>
#include <vector>

namespace psl {
    class Lexer {
        public:
            Lexer(std::string_view source, std::string file = {});
            std::vector<Token> scan();
        private:
            std::string_view source_;
            std::string file_;
            std::vector<Token> tokens_;
            std::size_t start_{0}, current_{0};
            SourcePosition position_{};
            SourcePosition token_position_{};
            bool at_end() const noexcept;
            char advance();
            char peek() const noexcept;
            char peek_next() const noexcept;
            bool match(char expected);
            void add(TokenType type);
            void scan_token();
            void scan_identifier();
            void scan_number();
            void scan_string(char quote);
            void skip_line_comment();
            void skip_block_comment();
            [[noreturn]] void fail(const std::string& message) const;
    };
} // namespace psl
