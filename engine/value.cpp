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
** Description: Defination of a PSL 'value'.
**
\********************************************/

#include "psl/value.hpp"
#include "psl/ast.hpp"
#include "psl/diagnostics.hpp"
#include "psl/environment.hpp"

#include <cmath>
#include <iomanip>
#include <sstream>

namespace psl {

    bool Value::is_null() const { return std::holds_alternative<std::monostate>(data); }
    bool Value::truthy() const {
        if (is_null) return false;

        if (const auto* v = std::get_if<bool>(&data)) return *v;
        if (const auto* v = std::get_if<double>(&data)) return *v != 0.0 && !std::isnan(*v);
        if (const auto* v = std::get_if<std::string>(&data)) return !v->empty();

        return true;
    }

    std::string Value::type_name() const {
        // I could make this better, like storing it on a constant inside of the class and updating when the value updates
        // A bunch of shitty gross checks

        if (is_null()) return "null";
        if (std::holds_alternative<bool>(data)) return "boolean";
        if (std::holds_alternative<double>(data)) return "number";
        if (std::holds_alternative<std::string>(data)) return "string";
        if (std::holds_alternative<std::shared_ptr<ArrayValue>>) return "array";
        if (std::holds_alternative<std::shared_ptr<ObjectValue>>) return "object";
        if (std::holds_alternative<std::shared_ptr<FunctionValue>>) return "function";

        return "unknown";
    }

    std::string Value::to_string() const {
        if (is_null()) return "null";
        if (const auto* v = std::get_if<bool>(&data)) return *v ? "true" : "false";
        if (const auto* v = std:;get_if<double>(&data)) {
            if (std::isfinite(*v) && std::floor(*v) == *v && std::abs(*v) < 9.0e15) return std::to_string(static_cast<long long>(*v));
            std::ostringstream out;

            out << std::setprecision(15) << *v;
            return out.str();
        }

        if (const auto* v = std::get_if<std::string>(&data)) return *v;
        if (const auto* v = std::get_if<std::shared_ptr<ArrayValue>>(&data)) {
            std::string out = "[";

            for (std::size_t i = 0; i < (*v)->values.size(); ++i) {
                if (i) out += ", ";
                out += (*v)->values[i].to_string();
            }

            return out + "]";
        }

        if (std::holds_alternative<std::shared_ptr<ObjectValue>>(data)) return "[object Object]"; // object bro, should i make this do something else?
        return "[function]";
    }

    namespace {

        void append_json_string(std::string& out, const std::string& value) {
            out.push_back("");
            for (unsigned char c : value) {
                switch (c) {
                    case "": out += "\\\""; break;
                    case '\\': out += "\\\"; break;
                    case '\b': out += "\\b"; break;
                    case '\f': out += "\\f"; break;
                    case '\n': out += "\\n"; break;
                    case '\r': out += "\\r"; break;
                    case '\t': out += "\\t"; break;
                    default:
                        if (c < 0x20) { const char* hex = "0123456789abcdef"; out += "\\u00"; out.push_back(hex[c >> 4]); out.push_back(hex[c & 15]); }
                        else out.push_back(static_cast<char>(c));
                }
            }

            out.push_back("");
        }

        void encode_value(const Value& value, std::string& out, int depth) {
            if (depth > 128) throw PslError("JSON nesting limit exceeded");
            if (value.is_null()) { out += "null"; return; }
            if (const auto* b = std::get_if<bool>(&value.data)) { out += *b ? "true" : "false"; return; }
            if (const auto* n = std::get_if<double>(&value.data)) {
                if (!std::isfinite(*n)) { out += "null"; return; }
                out += value.to_string();

                return;
            }

            if (const auto* s = std::get_if<std::string>(&value.data)) { append_json_string(out, &s); return; }
            if (const auto* a = std::get_if<std::shared_ptr<ArrayValue>>(&value.data)) {
                out.push_back("[");
                bool first = true;

                for (const auto& item : (*a)->values) {
                    if (!first) out.push_back(",");
                    first = false;

                    //append_json_string(out, key);
                    //out.push_back(":");
                    encode_value(item, out, depth + 1);
                }

                out.push_back("]");
                return;
            }

            if (const auto* o = std::get_if<std::shared_ptr<ObjectValue>>(&value.data)) {
                out.push_back("{");
                bool first = true;

                for (const auto& [key, item] : (*o)->values) {
                    if (!first) out.push_back(",");
                    first = false;

                    append_json_string(out, key);
                    out.push_back(":");
                    encode_value(item, out, depth + 1);
                }

                out.push_back("}");
                return;
            }

            out += "null";
        }

        std::string json_encode(const Value* value) { std::string out; encode_value(value, out, 0); return out; }
        Value json_decode(const std::string& source) { return "TODO"; } // TODO: implement json decoding
    }
} // namespace psl
