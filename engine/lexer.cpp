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
** Description: PSL lexer for reading source files
**
\********************************************/

#include "psl/lexer.hpp"
#include "psl/diagnostics.hpp"

#include <cctype>
#include <unordered_map>

namespace psl {

    namespace {
        const std::unordered_map<std::string, TokenType> keywords{
            {"let", TokenType::Let}, {"const", TokenType::Const}, {"var", TokenType::Var},
            {"fn", TokenType::Fn}, {"return", TokenType::Return}, {"if", TokenType::If},
            {"else", TokenType::Else}, {"elseif", TokenType::ElseIf}, {"while", TokenType::While}, {"for", TokenType::For},
            {"in", TokenType::In}, {"break", TokenType::Break}, {"continue", TokenType::Continue},
            {"try", TokenType::Try}, {"catch", TokenType::Catch}, {"true", TokenType::True},
            {"false", TokenType::False}, {"null", TokenType::Null}, {"require", TokenType::Require},
            {"as", TokenType::As}
        };
    }

    const char* token_type_name(TokenType type) noexcept {
        switch (type) {
#define PSL_TOKEN_CASE(x) case TokenType::x: return #x
            PSL_TOKEN_CASE(End); PSL_TOKEN_CASE(Identifier); PSL_TOKEN_CASE(Number); PSL_TOKEN_CASE(String);
            PSL_TOKEN_CASE(Let); PSL_TOKEN_CASE(Const); PSL_TOKEN_CASE(Var); PSL_TOKEN_CASE(Fn);
            PSL_TOKEN_CASE(Return); PSL_TOKEN_CASE(If); PSL_TOKEN_CASE(Else); PSL_TOKEN_CASE(ElseIf); PSL_TOKEN_CASE(While);
            PSL_TOKEN_CASE(For); PSL_TOKEN_CASE(In); PSL_TOKEN_CASE(Break); PSL_TOKEN_CASE(Continue);
            PSL_TOKEN_CASE(Try); PSL_TOKEN_CASE(Catch); PSL_TOKEN_CASE(True); PSL_TOKEN_CASE(False);
            PSL_TOKEN_CASE(Null); PSL_TOKEN_CASE(Require); PSL_TOKEN_CASE(As); PSL_TOKEN_CASE(LeftParen);
            PSL_TOKEN_CASE(RightParen); PSL_TOKEN_CASE(LeftBrace); PSL_TOKEN_CASE(RightBrace); PSL_TOKEN_CASE(LeftBracket);
            PSL_TOKEN_CASE(RightBracket); PSL_TOKEN_CASE(Comma); PSL_TOKEN_CASE(Dot); PSL_TOKEN_CASE(Colon);
            PSL_TOKEN_CASE(Semicolon); PSL_TOKEN_CASE(Question); PSL_TOKEN_CASE(Plus); PSL_TOKEN_CASE(Minus);
            PSL_TOKEN_CASE(Star); PSL_TOKEN_CASE(Slash); PSL_TOKEN_CASE(Percent); PSL_TOKEN_CASE(Bang);
            PSL_TOKEN_CASE(Equal); PSL_TOKEN_CASE(Less); PSL_TOKEN_CASE(Greater); PSL_TOKEN_CASE(PlusEqual);
            PSL_TOKEN_CASE(MinusEqual); PSL_TOKEN_CASE(StarEqual); PSL_TOKEN_CASE(SlashEqual); PSL_TOKEN_CASE(EqualEqual);
            PSL_TOKEN_CASE(BangEqual); PSL_TOKEN_CASE(LessEqual); PSL_TOKEN_CASE(GreaterEqual); PSL_TOKEN_CASE(AndAnd);
            PSL_TOKEN_CASE(OrOr);
#undef PSL_TOKEN_CASE
        }

        return "Unknown";
    }

    Lexer::Lexer(std::string_view source, std::string file) : source_(source), file_(std::move(file)) {}
        std::vector<Token> Lexer::scan() {
            while (!at_end()) {
                start_ = current_;
                token_position_ = position_;
                scan_token();
            }

            tokens_.push_back({TokenType::End, "", position_, 0.0});
            return tokens_;
        }

        bool Lexer::at_end() const noexcept { return current_ >= source_.size(); }
        char Lexer::advance() {
            const char c = source_[current_++];
            ++position_.offset;
            if (c == '\n') { ++position_.line; position_.column = 1; }
            else { ++position_.column; }

            return c;
        }

        char Lexer::peek() const noexcept { return at_end() ? '\0' : source_[current_]; }
        char Lexer::peek_next() const noexcept { return current_ + 1 >= source_.size() ? '\0' : source_[current_ + 1]; }
        bool Lexer::match(char expected) {
            if (at_end() || source_[current_] != expected) return false;
            advance();
            return true;
        }

        void Lexer::add(TokenType type) {
            tokens_.push_back({type, std::string(source_.substr(start_, current_ - start_)), token_position_, 0.0});
        }

        void Lexer::scan_token() {
            const char c = advance();
            switch (c) {
                case ' ': case '\r': case '\n': return;
                case '(': add(TokenType::LeftParen); return;
                case ')': add(TokenType::RightParen); return;
                case '{': add(TokenType::LeftBrace); return;
                case '}': add(TokenType::RightBrace); return;
                case '[': add(TokenType::LeftBracket); return;
                case ']': add(TokenType::RightBracket); return;
                case ',': add(TokenType::Comma); return;
                case '.': add(TokenType::Dot); return;
                case ':': add(TokenType::Colon); return;
                case '?': add(TokenType::Question); return;
                case ';': add(TokenType::Semicolon); return;
                case '+': add(match('=') ? TokenType::PlusEqual : TokenType::Plus); return;
                case '-': add(match('=') ? TokenType::MinusEqual : TokenType::Minus); return;
                case '*': add(match('=') ? TokenType::StarEqual : TokenType::Star); return;
                case '%': add(TokenType::Percent); return;
                case '!': add(match('=') ? TokenType::BangEqual : TokenType::Bang); return;
                case '=': add(match('=') ? TokenType::EqualEqual : TokenType::Equal); return;
                case '<': add(match('=') ? TokenType::LessEqual : TokenType::Less); return;
                case '>': add(match('=') ? TokenType::GreaterEqual : TokenType::Greater); return;
                case '&': if (match('&')) { add(TokenType::AndAnd); return; } fail("Expected '&' after '&'");
                case '|': if (match('|')) { add(TokenType::OrOr); return; } fail("Expected '|' after '|'");
                case '/':
                    if (match('/')) { skip_line_comment(); return; }
                    if (match('*')) { skip_block_comment(); return; }
                    if (match('=')) add(TokenType::SlashEqual); else add(TokenType::Slash);
                    return;
                case '\'': case '"': scan_string(c); return;
                default: break;
            }

            if (std::isdigit(static_cast<unsigned char>(c))) { scan_number(); return; }
            if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') { scan_identifier(); return; }
            fail(std::string("Unexpected character '") + c + "'.");
        }

        void Lexer::scan_identifier() {
            while (std::isalnum(static_cast<unsigned char>(peek())) || peek() == '_') advance();

            const std::string text(source_.substr(start_, current_ - start_));
            const auto it = keywords.find(text);
            add(it == keywords.end() ? TokenType::Identifier : it->second);
        }

        void Lexer::scan_number() {
            while (std::isdigit(static_cast<unsigned char>(peek()))) advance();
            if (peek() == '.' && std::isdigit(static_cast<unsigned char>(peek_next()))) {
                advance();
                while (std::isdigit(static_cast<unsigned char>(peek()))) advance();
            }

            const std::string text(source_.substr(start_, current_ - start_));
            Token token{TokenType::Number, text, token_position_, 0.0};
            try { token.number = std::stod(text); }
            catch (...) { fail("Invalid numeric literal"); }

            tokens_.push_back(std::move(token));
        }

        void Lexer::scan_string(char quote) {
            std::string decoded;
            while (!at_end() && peek() != quote) {
                char c = advance();
                if (c == '\\') {
                    if (at_end()) fail("Unterminated escape sequence");
                    const char e = advance();
                    switch (e) {
                        case 'n': decoded.push_back('\n'); break;
                        case 'r': decoded.push_back('\r'); break;
                        case 't': decoded.push_back('\t'); break;
                        case '0': decoded.push_back('\0'); break;
                        case '\\': decoded.push_back('\\'); break;
                        case '\'': decoded.push_back('\''); break;
                        case '"': decoded.push_back('"'); break;
                        default: decoded.push_back(e); break;
                    }
                } else decoded.push_back(c);
            }

            if (at_end()) fail("Unterminated string literal");
            advance();
            tokens_.push_back({TokenType::String, std::move(decoded), token_position_, 0.0});
        }

        void Lexer::skip_line_comment() { while (!at_end() && peek() != '\n') advance(); }
        void Lexer::skip_block_comment() {
            while (!at_end()) {
                if (peek() == '*' && peek_next() == '/') { advance(); advance(); return; }
                advance();
            }

            fail("Unterminated block comment");
        }

        [[noreturn]] void Lexer::fail(const std::string& message) const {
            throw PslError(message, token_position_, file_);
        }
} // namespace psl
