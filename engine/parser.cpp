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
** Description: Executes PSL actions
**
\********************************************/

#include "psl/parser.hpp"
#include "psl/diagnostics.hpp"

#include <initializer_list>

namespace psl {

    Parser::Parser(std::vector<Token> tokens, std::string file) : tokens_(std::move(tokens)), file_(std::move(file)) {}

    std::vector<StmtPtr> Parser::parse() {
        std::vector<StmtPtr> statements;
        while (!at_end()) statements.push_back(declaration());

        return statements;
    }

    bool Parser::at_end() const { return peek().type == TokenType::End; }
    const Token& Parser::peek() const { return tokens_[current_]; }
    const Token& Parser::previous() const { return tokens_[current_ - 1]; }
    const Token& Parser::advance() { if (!at_end()) ++current_; return previous(); }
    bool Parser::check(TokenType type) const { return !at_end() && peek().type == type; }
    bool Parser::match(std::initializer_list<TokenType> types) {
        for (auto type : types) if (check(type)) { advance(); return true; }
        return false;
    }

    const Token& Parser::consume(TokenType type, const std::string& message) {
        if (check(type)) return advance();
        fail(peek(), message);
    }

    bool Parser::optional_semicolon() { return match({TokenType::Semicolon}); }

    /** INSTRUCTION STUFF */
    StmtPtr Parser::declaration() {
        if (match({TokenType::Let, TokenType::Var})) return variable_declaration(false); // Mutable Variables (let, var)
        if (match({TokenType::Const})) return variable_declaration(true);                // Immutable Variables (const)
        if (match({TokenType::Fn})) return function_declaration();                       // Functions
        if (match({TokenType::Require})) return require_statement();                     // Require

        return statement();
    }

    StmtPtr Parser::variable_declaration(bool constant) {
        const Token& name = consume(TokenType::Identifier, "Expected a variable name");
        ExprPtr initializer;

        if (match({TokenType::Equal})) initializer = expression();
        else if (constant) fail(name, "A constant must have an initializer");

        optional_semicolon();

        auto stmt = std::make_shared<Stmt>();
        stmt->kind = Stmt::Kind::Variable;
        stmt->position = name.position;
        stmt->name = name.lexeme;
        stmt->constant = constant;
        stmt->expression = std::move(initializer);

        return stmt;
    }

    StmtPtr Parser::function_declaration() {
        const Token& name = consume(TokenType::Identifier, "Expected a function name");
        consume(TokenType::LeftParen, "Expected  '(' after function name");

        std::vector<std::string> params;
        if (!check(TokenType::RightParen)) {
            // next token isn't ')', maybe we have parameters defined
            do {
                params.push_back(consume(TokenType::Identifier, "Expected a parameter name").lexeme);
                if (params.size() > 255) fail(previous(), "A function cannot have more than 255 parameters"); // who makes a function with 255 parameters????
            } while (match({TokenType::Comma}));
        }

        consume(TokenType::RightParen, "Expected ')' after parameters");

        const int previous_loop_depth = loop_depth_;
        StmtPtr block;

        loop_depth_ = 0;
        ++function_depth_;

        try { block = block_statement(); }
        catch (...) { --function_depth_; loop_depth_ = previous_loop_depth; throw; }

        --function_depth_;
        loop_depth_ = previous_loop_depth;

        auto stmt = std::make_shared<Stmt>();
        stmt->kind = Stmt::Kind::Function;
        stmt->position = name.position;
        stmt->name = name.lexeme;
        stmt->parameters = std::move(params);
        stmt->body = std::move(block);

        return stmt;
    }

    StmtPtr Parser::statement() {
        if (match({TokenType::If})) return if_statement();
        if (match({TokenType::While})) return while_statement();
        if (match({TokenType::For})) return for_statement();
        if (match({TokenType::Try})) return try_catch_statement();
        if (match({TokenType::Return})) return return_statement();
        if (match({TokenType::Break})) {
            if (loop_depth_ == 0) fail(previous(), "'break' can only be used in loops");
            optional_semicolon();

            auto s = std::make_shared<Stmt>();
            s->kind = Stmt::Kind::Break;
            s->position = previous().position;

            return s;
        }

        if (match({TokenType::Continue})) {
            if (loop_depth_ == 0) fail(previous(), "'continue' can only be used in loops");
            optional_semicolon();

            auto s = std::make_shared<Stmt>();
            s->kind = Stmt::Kind::Continue;
            s->position = previous().position;

            return s;
        }

        if (check(TokenType::LeftBrace)) return block_statement();
        return expression_statement();
    }

    StmtPtr Parser::block_statement() {
        const Token& opening = consume(TokenType::LeftBrace, "Expected '{'");
        auto stmt = std::make_shared<Stmt>();

        stmt->kind = Stmt::Kind::Block;
        stmt->position = opening.position;

        while (!check(TokenType::RightBrace) && !at_end()) stmt->statements.push_back(declaration());
        consume(TokenType::RightBrace, "Expected '}' after block");

        return stmt;
    }

    StmtPtr Parser::if_statement() {
        const Token& start = previous();
        const bool paren = match({TokenType::LeftParen});

        ExprPtr condition = expression();
        if (paren) consume(TokenType::RightParen, "Expected ')' after condition");

        StmtPtr then_branch = statement();
        StmtPtr else_branch;
        if (match({TokenType::ElseIf})) else_branch = if_statement();
        else if (match({TokenType::Else})) {
            if (match({TokenType::If})) else_branch = if_statement();
            else else_branch = statement();
        }

        auto stmt = std::make_shared<Stmt>();
        stmt->kind = Stmt::Kind::If;
        stmt->position = start.position;
        stmt->expression = std::move(condition);
        stmt->body = std::move(then_branch);
        stmt->alternate = std::move(else_branch);

        return stmt;
    }

    StmtPtr Parser::while_statement() {
        const Token& start = previous();
        const bool paren = match({TokenType::LeftParen});
        ExprPtr condition = expression();

        if (paren) consume(TokenType::RightParen, "Expected ')' after condition");
        ++loop_depth_;

        StmtPtr body;
        try { body = statement(); }
        catch (...) { --loop_depth_; throw; }

        --loop_depth_;
        auto stmt = std::make_shared<Stmt>();
        stmt->kind = Stmt::Kind::While;
        stmt->position = start.position;
        stmt->expression = std::move(condition);
        stmt->body = std::move(body);

        return stmt;
    }

    StmtPtr Parser::for_statement() {
        const Token& start = previous();
        const bool paren = match({TokenType::LeftParen});
        const Token& name = consume(TokenType::Identifier, "Expected iterator variable after 'for'");
        consume(TokenType::In, "Expected 'in' after iterator variable");

        ExprPtr iterable = expression();
        if (paren) consume(TokenType::RightParen, "Expected ')' after iterable");
        ++loop_depth_;

        StmtPtr body;
        try { body = statement(); }
        catch (...) { --loop_depth_; throw; }

        --loop_depth_;
        auto stmt = std::make_shared<Stmt>();
        stmt->kind = Stmt::Kind::ForIn;
        stmt->position = start.position;
        stmt->name = name.lexeme;
        stmt->iterable = std::move(iterable);
        stmt->body = std::move(body);

        return stmt;
    }

    StmtPtr Parser::require_statement() {
        const Token& start = previous();
        const Token& path = consume(TokenType::String, "Expected a quoted module path after 'import'");
        std::string alias;

        if (match({TokenType::As})) alias = consume(TokenType::Identifier, "Expected an alias after 'as'").lexeme;
        optional_semicolon();

        auto stmt = std::make_shared<Stmt>();
        stmt->kind = Stmt::Kind::Require;
        stmt->position = start.position;
        stmt->name = path.lexeme;
        stmt->alias = std::move(alias);

        return stmt;
    }

    StmtPtr Parser::try_catch_statement() {
        const Token& start = previous();
        StmtPtr try_body = block_statement();

        consume(TokenType::Catch, "Expected 'catch' after try block");
        consume(TokenType::LeftParen, "Expected '(' after catch");
        const Token& name = consume(TokenType::Identifier, "Expected an error variable name");
        consume(TokenType::RightParen, "Expected ')' after catch variable");

        StmtPtr catch_body = block_statement();
        auto stmt = std::make_shared<Stmt>();

        stmt->kind = Stmt::Kind::TryCatch;
        stmt->position = start.position;
        stmt->name = name.lexeme;
        stmt->body = std::move(try_body);
        stmt->alternate = std::move(catch_body);

        return stmt;
    }

    StmtPtr Parser::return_statement() {
        const Token& start = previous();
        if (function_depth_ == 0) fail(start, "'return' can only be used in functions");

        ExprPtr value;
        if (!check(TokenType::Semicolon) && !check(TokenType::RightBrace) && !at_end()) value = expression();
        optional_semicolon();

        auto stmt = std::make_shared<Stmt>();
        stmt->kind = Stmt::Kind::Return;
        stmt->position = start.position;
        stmt->expression = std::move(value);

        return stmt;
    }

    StmtPtr Parser::expression_statement() {
        ExprPtr expr = expression();
        optional_semicolon();

        auto stmt = std::make_shared<Stmt>();
        stmt->kind = Stmt::Kind::Expression;
        stmt->position = expr->position;
        stmt->expression = std::move(expr);

        return stmt;
    }

    /** MORE BULLSHIT */
    ExprPtr Parser::expression() { return assignment(); }
    ExprPtr Parser::assignment() {
        ExprPtr expr = logical_or();

        if (match({TokenType::Question})) {
            const Token op = previous();
            ExprPtr yes = expression();

            consume(TokenType::Colon, "Expected ':' in conditional expression");
            ExprPtr no = assignment();

            auto node = std::make_shared<Expr>();
            node->kind = Expr::Kind::Conditional;
            node->position = op.position;
            node->left = std::move(expr);
            node->right = std::move(yes);
            node->third = std::move(no);

            expr = std::move(node);
        }

        if (match({TokenType::Equal, TokenType::PlusEqual, TokenType::MinusEqual, TokenType::StarEqual, TokenType::SlashEqual})) {
            const Token op = previous();
            if (!is_assignable(expr)) fail(op, "Invalid assignment target");

            ExprPtr value = assignment();

            auto node = std::make_shared<Expr>();
            node->kind = Expr::Kind::Assign;
            node->position = op.position;
            node->text = op.lexeme;
            node->left = std::move(expr);
            node->right = std::move(value);

            return node;
        }

        return expr;
    }

#define PSL_BINARY_PARSER(method, next, ...)\
ExprPtr Parser::method() { \
    ExprPtr expr = next(); \
    while (match({__VA_ARGS__})) { Token op = previous(); ExprPtr rhs = next(); \
        auto node = std::make_shared<Expr>(); node->kind = Expr::Kind::Binary; node->position = op.position; \
        node->text = op.lexeme; node->left = std::move(expr); node->right = std::move(rhs); expr = std::move(node); } \
    return expr; \
}
PSL_BINARY_PARSER(logical_or, logical_and, TokenType::OrOr)
PSL_BINARY_PARSER(logical_and, equality, TokenType::AndAnd)
PSL_BINARY_PARSER(equality, comparison, TokenType::EqualEqual, TokenType::BangEqual)
PSL_BINARY_PARSER(comparison, term, TokenType::Greater, TokenType::GreaterEqual, TokenType::Less, TokenType::LessEqual)
PSL_BINARY_PARSER(term, factor, TokenType::Minus, TokenType::Plus)
PSL_BINARY_PARSER(factor, unary, TokenType::Slash, TokenType::Star, TokenType::Percent)
#undef PSL_BINARY_PARSER

    ExprPtr Parser::unary() {
        if (match({TokenType::Bang, TokenType::Minus, TokenType::Plus})) {
            Token op = previous();
            ExprPtr rhs = unary();

            auto node = std::make_shared<Expr>();
            node->kind = Expr::Kind::Unary;
            node->position = op.position;
            node->text = op.lexeme;
            node->right = std::move(rhs);
            return node;
        }

        return call();
    }

    ExprPtr Parser::call() {
        ExprPtr expr = primary();

        for (;;) {
            if (match({TokenType::LeftParen})) {
                auto node = std::make_shared<Expr>();
                node->kind = Expr::Kind::Call;
                node->position = previous().position;
                node->left = std::move(expr);

                if (!check(TokenType::RightParen)) do { node->items.push_back(expression()); } while (match({TokenType::Comma}));
                consume(TokenType::RightParen, "Expected ')' after arguments");

                expr = std::move(node);
            } else if (match({TokenType::Dot})) {
                Token name = consume(TokenType::Identifier, "Expected a property name after '.'");
                auto node = std::make_shared<Expr>();

                node->kind = Expr::Kind::Member;
                node->position = name.position;
                node->left = std::move(expr);
                node->text = name.lexeme;

                expr = std::move(node);
            } else if (match({TokenType::LeftBracket})) {
                ExprPtr index = expression();
                consume(TokenType::RightBracket, "Expected ']' after index");

                auto node = std::make_shared<Expr>();
                node->kind = Expr::Kind::Index;
                node->position = previous().position;
                node->left = std::move(expr);
                node->right = std::move(index);

                expr = std::move(node);
            } else break;
        }

        return expr;
    }

    ExprPtr Parser::primary() {
        if (match({TokenType::False, TokenType::True})) {
            auto e = std::make_shared<Expr>();
            e->kind = Expr::Kind::Literal;
            e->position = previous().position;
            e->literal = previous().type == TokenType::True; return e;
        }

        if (match({TokenType::Null})) { auto e = std::make_shared<Expr>(); e->kind = Expr::Kind::Literal; e->position = previous().position; return e; }
        if (match({TokenType::Number})) { auto e = std::make_shared<Expr>(); e->kind = Expr::Kind::Literal; e->position = previous().position; e->literal = previous().number; return e; }
        if (match({TokenType::String})) { auto e = std::make_shared<Expr>(); e->kind = Expr::Kind::Literal; e->position = previous().position; e->literal = previous().lexeme; return e; }
        if (match({TokenType::Identifier})) { auto e = std::make_shared<Expr>(); e->kind = Expr::Kind::Variable; e->position = previous().position; e->text = previous().lexeme; return e; }
        if (match({TokenType::LeftParen})) { ExprPtr e = expression(); consume(TokenType::RightParen, "Expected ')' after expression"); return e; }
        if (match({TokenType::LeftBracket})) {
            Token start = previous();

            auto e = std::make_shared<Expr>();
            e->kind = Expr::Kind::Array;
            e->position = start.position;

            if (!check(TokenType::RightBracket)) do { e->items.push_back(expression()); } while (match({TokenType::Comma}) && !check(TokenType::RightBracket));
            consume(TokenType::RightBracket, "Expected ']' after array literal");

            return e;
        }

        if (match({TokenType::LeftBrace})) {
            Token start = previous();

            auto e = std::make_shared<Expr>();
            e->kind = Expr::Kind::Object;
            e->position = start.position;

            if (!check(TokenType::RightBrace)) {
                do {
                    std::string key;

                    if (match({TokenType::Identifier, TokenType::String})) key = previous().lexeme;
                    else fail(peek(), "Expected an object key");

                    consume(TokenType::Colon, "Expected ':' after object key");
                    e->properties.emplace_back(std::move(key), expression());
                } while (match({TokenType::Comma}) && !check(TokenType::RightBrace));
            }

            consume(TokenType::RightBrace, "Expected '}' after object literal");
            return e;
        }

        fail(peek(), "Expected an expression");
    }

    bool Parser::is_assignable(const ExprPtr& expression) {
        return expression->kind == Expr::Kind::Variable || expression->kind == Expr::Kind::Member || expression->kind == Expr::Kind::Index;
    }

    [[noreturn]] void Parser::fail(const Token& token, const std::string& message) const {
        throw PslError(message + " (got " + token_type_name(token.type) + ")", token.position, file_);
    }
} // namespace psl
