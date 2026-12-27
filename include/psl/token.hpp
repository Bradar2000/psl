#pragma once

#include "psl/diagnostics.hpp"
#include <string>

namespace psl {
    enum class TokenType {
        End, Identifier, Number, String,
        Let, Const, Var, Fn, Return, If, Else, ElseIf, While, For, In, Break, Continue, Try, Catch,
        True, False, Null, Require, As, LeftParen, RightParen, LeftBrace, RightBrace, LeftBracket,
        RightBracket, Comma, Dot, Colon, Semicolon, Question, Plus, Minus, Star, Slash, Percent,
        Bang, Equal, Less, Greater, PlusEqual, MinusEqual, StarEqual, SlashEqual, EqualEqual,
        BangEqual, LessEqual, GreaterEqual, AndAnd, OrOr
    };

    struct Token {
        TokenType type{TokenType::End};
        std::string lexeme;
        SourcePosition position{};
        double number{0.0};
    };

    const char* token_type_name(TokenType type) noexcept;
} // namespace psl
