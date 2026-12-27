#pragma once

#include "psl/ast.hpp"
#include "psl/token.hpp"

#include <initializer_list>
#include <string>
#include <vector>

namespace psl {
    class Parser {
        public:
            explicit Parser(std::vector<Token> tokens, std::string file = {});
            std::vector<StmtPtr> parse();
        private:
            std::vector<Token> tokens_;
            std::string file_;
            std::size_t current_{0};
            int loop_depth_{0};
            int function_depth_{0};
            bool at_end() const;
            const Token& peek() const;
            const Token& previous() const;
            const Token& advance();
            bool check(TokenType type) const;
            bool match(std::initializer_list<TokenType> types);
            const Token& consume(TokenType type, const std::string& message);
            bool optional_semicolon();
            StmtPtr declaration();
            StmtPtr statement();
            StmtPtr variable_declaration(bool constant);
            StmtPtr function_declaration();
            StmtPtr block_statement();
            StmtPtr if_statement();
            StmtPtr while_statement();
            StmtPtr for_statement();
            StmtPtr require_statement();
            StmtPtr try_catch_statement();
            StmtPtr return_statement();
            StmtPtr expression_statement();
            ExprPtr expression();
            ExprPtr assignment();
            ExprPtr logical_or();
            ExprPtr logical_and();
            ExprPtr equality();
            ExprPtr comparison();
            ExprPtr term();
            ExprPtr factor();
            ExprPtr unary();
            ExprPtr call();
            ExprPtr primary();
            bool is_assignable(const ExprPtr& expression);
            [[noreturn]] void fail(const Token& token, const std::string& message) const;
    };
} // namespace psl
