#pragma once

#include "psl/diagnostics.hpp"

#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace psl {
    struct Expr;
    struct Stmt;
    using ExprPtr = std::shared_ptr<Expr>;
    using StmtPtr = std::shared_ptr<Stmt>;

    struct Expr {
        enum class Kind { Literal, Variable, Array, Object, Unary, Binary, Conditional, Assign, Call, Member, Index };
        Kind kind{Kind::Literal};
        SourcePosition position{};
        std::variant<std::monostate, bool, double, std::string> literal;
        std::string text;
        ExprPtr left;
        ExprPtr right;
        ExprPtr third;
        std::vector<ExprPtr> items;
        std::vector<std::pair<std::string, ExprPtr>> properties;
    };

    struct Stmt {
        enum class Kind { Expression, Variable, Block, If, While, ForIn, Function, Return, Break, Continue, Require, TryCatch };
        Kind kind{Kind::Expression};
        SourcePosition position{};
        std::string name;
        std::string alias;
        bool constant{false};
        ExprPtr expression;
        ExprPtr iterable;
        std::vector<std::string> parameters;
        std::vector<StmtPtr> statements;
        StmtPtr body;
        StmtPtr alternate;
    };
} // namespace psl
