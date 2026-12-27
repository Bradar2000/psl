#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace psl {
    class Interpreter;

    struct Environment;
    struct FunctionValue;
    struct ArrayValue;
    struct ObjectValue;

    struct Value {
        using Native = std::function<Value(Interpreter&, const std::vector<Value>&)>;
        using Storage = std::variant<std::monostate, bool, double, std::string,
            std::shared_ptr<ArrayValue>, std::shared_ptr<ObjectValue>,
            std::shared_ptr<FunctionValue>, Native>;

        Storage data;
        Value() = default;
        Value(std::nullptr_t) : data(std::monostate{}) {}
        Value(bool value) : data(value) {}
        Value(double value) : data(value) {}
        Value(int value) : data(static_cast<double>(value)) {}
        Value(std::string value) : data(std::move(value)) {}
        Value(const char* value) : data(std::string(value)) {}
        explicit Value(std::shared_ptr<ArrayValue> value) : data(std::move(value)) {}
        explicit Value(std::shared_ptr<ObjectValue> value) : data(std::move(value)) {}
        explicit Value(std::shared_ptr<FunctionValue> value) : data(std::move(value)) {}
        explicit Value(Native value) : data(std::move(value)) {}

        [[nodiscard]] bool is_null() const;
        [[nodiscard]] bool truthy() const;
        [[nodiscard]] std::string type_name() const;
        [[nodiscard]] std::string to_string() const;
    };

    struct ArrayValue { std::vector<Value> values; };
    struct ObjectValue { std::unordered_map<std::string, Value> values; };
    struct FunctionValue {
        std::vector<std::string> parameters;
        std::vector<std::shared_ptr<struct Stmt>> body;
        std::shared_ptr<Environment> closure;
        std::string name;
    };

    std::string json_encode(const Value& value);
    Value json_decode(const std::string& source);
} // namespace psl
