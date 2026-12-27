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
** Description: PSL runtime values and JSON conversion.
**
\********************************************/

#include "psl/value.hpp"
#include "psl/diagnostics.hpp"

#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <sstream>
#include <string_view>

namespace psl {

bool Value::is_null() const {
    return std::holds_alternative<std::monostate>(data);
}

bool Value::truthy() const {
    if (is_null()) return false;
    if (const auto* value = std::get_if<bool>(&data)) return *value;
    if (const auto* value = std::get_if<double>(&data)) return *value != 0.0 && !std::isnan(*value);
    if (const auto* value = std::get_if<std::string>(&data)) return !value->empty();
    return true;
}

std::string Value::type_name() const {
    if (is_null()) return "null";
    if (std::holds_alternative<bool>(data)) return "boolean";
    if (std::holds_alternative<double>(data)) return "number";
    if (std::holds_alternative<std::string>(data)) return "string";
    if (std::holds_alternative<std::shared_ptr<ArrayValue>>(data)) return "array";
    if (std::holds_alternative<std::shared_ptr<ObjectValue>>(data)) return "object";
    if (std::holds_alternative<std::shared_ptr<FunctionValue>>(data) ||
        std::holds_alternative<Native>(data)) return "function";
    return "unknown";
}

std::string Value::to_string() const {
    if (is_null()) return "null";
    if (const auto* value = std::get_if<bool>(&data)) return *value ? "true" : "false";
    if (const auto* value = std::get_if<double>(&data)) {
        if (std::isfinite(*value) && std::floor(*value) == *value && std::abs(*value) < 9.0e15)
            return std::to_string(static_cast<long long>(*value));
        std::ostringstream output;
        output << std::setprecision(15) << *value;
        return output.str();
    }
    if (const auto* value = std::get_if<std::string>(&data)) return *value;
    if (const auto* value = std::get_if<std::shared_ptr<ArrayValue>>(&data)) {
        std::string output = "[";
        for (std::size_t i = 0; i < (*value)->values.size(); ++i) {
            if (i != 0) output += ", ";
            output += (*value)->values[i].to_string();
        }
        return output + "]";
    }
    if (std::holds_alternative<std::shared_ptr<ObjectValue>>(data)) return "[object Object]";
    return "[function]";
}

namespace {
void append_utf8(std::string& out, unsigned int codepoint) {
    if (codepoint <= 0x7f) out.push_back(static_cast<char>(codepoint));
    else if (codepoint <= 0x7ff) {
        out.push_back(static_cast<char>(0xc0 | (codepoint >> 6)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
    } else if (codepoint <= 0xffff) {
        out.push_back(static_cast<char>(0xe0 | (codepoint >> 12)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
    } else {
        out.push_back(static_cast<char>(0xf0 | (codepoint >> 18)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
    }
}

void append_json_string(std::string& out, std::string_view value) {
    out.push_back('"');
    constexpr char hex[] = "0123456789abcdef";
    for (char raw : value) {
        const auto c = static_cast<unsigned char>(raw);
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    out += "\\u00";
                    out.push_back(hex[c >> 4]);
                    out.push_back(hex[c & 0x0f]);
                } else out.push_back(static_cast<char>(c));
        }
    }
    out.push_back('"');
}

void encode_value(const Value& value, std::string& out, unsigned int depth) {
    if (depth > 128) throw PslError("JSON nesting limit exceeded");
    if (value.is_null()) { out += "null"; return; }
    if (const auto* item = std::get_if<bool>(&value.data)) { out += *item ? "true" : "false"; return; }
    if (const auto* item = std::get_if<double>(&value.data)) {
        if (!std::isfinite(*item)) out += "null";
        else out += value.to_string();
        return;
    }
    if (const auto* item = std::get_if<std::string>(&value.data)) { append_json_string(out, *item); return; }
    if (const auto* item = std::get_if<std::shared_ptr<ArrayValue>>(&value.data)) {
        out.push_back('[');
        bool first = true;
        for (const auto& element : (*item)->values) {
            if (!first) out.push_back(',');
            first = false;
            encode_value(element, out, depth + 1);
        }
        out.push_back(']');
        return;
    }
    if (const auto* item = std::get_if<std::shared_ptr<ObjectValue>>(&value.data)) {
        out.push_back('{');
        bool first = true;
        for (const auto& [key, element] : (*item)->values) {
            if (!first) out.push_back(',');
            first = false;
            append_json_string(out, key);
            out.push_back(':');
            encode_value(element, out, depth + 1);
        }
        out.push_back('}');
        return;
    }
    out += "null";
}

class JsonParser {
public:
    explicit JsonParser(std::string_view source) : source_(source) {}
    Value parse() {
        skip_space();
        Value value = parse_value(0);
        skip_space();
        if (position_ != source_.size()) fail("Unexpected trailing data");
        return value;
    }
private:
    std::string_view source_;
    std::size_t position_{0};

    [[noreturn]] void fail(const char* message) const { throw PslError(std::string("Invalid JSON: ") + message); }
    void skip_space() {
        while (position_ < source_.size() && (source_[position_] == ' ' || source_[position_] == '\n' ||
               source_[position_] == '\r' || source_[position_] == '\t')) ++position_;
    }
    bool consume(char expected) {
        if (position_ < source_.size() && source_[position_] == expected) { ++position_; return true; }
        return false;
    }
    void expect(char expected) { if (!consume(expected)) fail("Unexpected token"); }
    unsigned int hex4() {
        if (position_ + 4 > source_.size()) fail("Incomplete Unicode escape");
        unsigned int value = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = source_[position_++];
            value <<= 4;
            if (c >= '0' && c <= '9') value |= static_cast<unsigned int>(c - '0');
            else if (c >= 'a' && c <= 'f') value |= static_cast<unsigned int>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') value |= static_cast<unsigned int>(c - 'A' + 10);
            else fail("Invalid Unicode escape");
        }
        return value;
    }
    std::string parse_string() {
        expect('"');
        std::string out;
        while (position_ < source_.size()) {
            unsigned char c = static_cast<unsigned char>(source_[position_++]);
            if (c == '"') return out;
            if (c < 0x20) fail("Control character in string");
            if (c != '\\') { out.push_back(static_cast<char>(c)); continue; }
            if (position_ >= source_.size()) fail("Incomplete escape");
            const char escaped = source_[position_++];
            switch (escaped) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    unsigned int cp = hex4();
                    if (cp >= 0xd800 && cp <= 0xdbff) {
                        if (position_ + 2 > source_.size() || source_[position_] != '\\' || source_[position_ + 1] != 'u') fail("Invalid surrogate pair");
                        position_ += 2;
                        const unsigned int low = hex4();
                        if (low < 0xdc00 || low > 0xdfff) fail("Invalid surrogate pair");
                        cp = 0x10000 + ((cp - 0xd800) << 10) + (low - 0xdc00);
                    } else if (cp >= 0xdc00 && cp <= 0xdfff) fail("Unexpected low surrogate");
                    append_utf8(out, cp);
                    break;
                }
                default: fail("Unknown escape sequence");
            }
        }
        fail("Unterminated string");
    }
    Value parse_number() {
        const std::size_t start = position_;
        consume('-');
        if (consume('0')) {
            // A leading zero is only valid as the whole integer part.
        } else {
            if (position_ >= source_.size() || source_[position_] < '1' || source_[position_] > '9') fail("Invalid number");
            while (position_ < source_.size() && source_[position_] >= '0' && source_[position_] <= '9') ++position_;
        }
        if (consume('.')) {
            const std::size_t fraction = position_;
            while (position_ < source_.size() && source_[position_] >= '0' && source_[position_] <= '9') ++position_;
            if (fraction == position_) fail("Invalid fraction");
        }
        if (position_ < source_.size() && (source_[position_] == 'e' || source_[position_] == 'E')) {
            ++position_;
            if (position_ < source_.size() && (source_[position_] == '+' || source_[position_] == '-')) ++position_;
            const std::size_t exponent = position_;
            while (position_ < source_.size() && source_[position_] >= '0' && source_[position_] <= '9') ++position_;
            if (exponent == position_) fail("Invalid exponent");
        }
        const std::string text(source_.substr(start, position_ - start));
        char* end = nullptr;
        const double value = std::strtod(text.c_str(), &end);
        if (!end || *end != '\0' || !std::isfinite(value)) fail("Number out of range");
        return Value(value);
    }
    Value parse_value(unsigned int depth) {
        if (depth > 128) fail("Nesting limit exceeded");
        skip_space();
        if (position_ >= source_.size()) fail("Unexpected end of input");
        const char c = source_[position_];
        if (c == '"') return Value(parse_string());
        if (c == '-' || (c >= '0' && c <= '9')) return parse_number();
        if (source_.substr(position_, 4) == "true") { position_ += 4; return Value(true); }
        if (source_.substr(position_, 5) == "false") { position_ += 5; return Value(false); }
        if (source_.substr(position_, 4) == "null") { position_ += 4; return Value(); }
        if (consume('[')) {
            auto array = std::make_shared<ArrayValue>();
            skip_space();
            if (consume(']')) return Value(array);
            do { array->values.push_back(parse_value(depth + 1)); skip_space(); } while (consume(','));
            expect(']');
            return Value(array);
        }
        if (consume('{')) {
            auto object = std::make_shared<ObjectValue>();
            skip_space();
            if (consume('}')) return Value(object);
            do {
                skip_space();
                if (position_ >= source_.size() || source_[position_] != '"') fail("Object key must be a string");
                std::string key = parse_string();
                skip_space();
                expect(':');
                object->values[std::move(key)] = parse_value(depth + 1);
                skip_space();
            } while (consume(','));
            expect('}');
            return Value(object);
        }
        fail("Unexpected token");
    }
};
} // namespace

std::string json_encode(const Value& value) {
    std::string output;
    encode_value(value, output, 0);
    return output;
}

Value json_decode(const std::string& source) {
    return JsonParser(source).parse();
}

} // namespace psl
