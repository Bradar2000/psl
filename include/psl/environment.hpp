#pragma once

#include "psl/value.hpp"

#include <memory>
#include <string>
#include <unordered_map>
#include <utility>

namespace psl {
    struct Binding { Value value; bool constant{false}; };
    struct Environment : std::enable_shared_from_this<Environment> {
        explicit Environment(std::shared_ptr<Environment> parent_env = {}) : parent(std::move(parent_env)) {}
        void define(const std::string& name, Value value, bool constant = false);
        Value get(const std::string& name) const;
        void assign(const std::string& name, Value value);
        std::unordered_map<std::string, Binding> values;
        std::shared_ptr<Environment> parent;
    };
} // namespace psl
