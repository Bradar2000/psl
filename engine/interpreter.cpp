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
** Description: The main PSL interpreter
**
\********************************************/

#include "psl/interpreter.hpp"
#include "psl/diagnostics.hpp"
#include "psl/lexer.hpp"
#include "psl/parser.hpp"
#include "psl/template.hpp"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <limits>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <thread>

namespace psl {

    namespace {

        struct ReturnSignal { Value value; };
        struct BreakSignal {};
        struct ContinueSignal {};

        [[noreturn]] void runtime_fail(const std::string& message, SourcePosition where) {
            throw PslError(message, where);
        }

        double numeric(const Value& value, SourcePosition where) {
            if (const auto* n = std::get_if<double>(&value.data)) return *n;
            if (const auto* b = std::get_if<bool>(&value.data)) return *b ? 1.0 : 0.0;
            if (const auto* s = std::get_if<std::string>(&value.data)) {
                // If the string is a number but just on a string, convert the whole string into a number.
                try {
                    std::size_t used = 0;
                    const double n = std::stod(*s, &used);

                    if (used == s->size()) return n;
                } catch (...) {
                    // nuh uh
                }
            }

            runtime_fail("Expected a number, got " + value.type_name(), where);
        }

        bool values_equal(const Value& a, const Value& b) {
            if (a.data.index() != b.data.index()) return false;
            if (a.is_null()) return true;

            // I hope there is a better and cleaner way to do this...
            if (auto p = std::get_if<bool>(&a.data)) return *p == std::get<bool>(b.data);
            if (auto p = std::get_if<double>(&a.data)) return *p == std::get<double>(b.data);
            if (auto p = std::get_if<std::string>(&a.data)) return *p == std::get<std::string>(b.data);
            if (auto p = std::get_if<std::shared_ptr<ArrayValue>>(&a.data)) return *p == std::get<std::shared_ptr<ArrayValue>>(b.data);
            if (auto p = std::get_if<std::shared_ptr<ObjectValue>>(&a.data)) return *p == std::get<std::shared_ptr<ObjectValue>>(b.data);
            if (auto p = std::get_if<std::shared_ptr<FunctionValue>>(&a.data)) return *p == std::get<std::shared_ptr<FunctionValue>>(b.data);

            return false; // for any other types
        }

        std::string lower_copy(std::string text) { std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); }); return text; }
        std::string upper_copy(std::string text) { std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); }); return text; }

        std::filesystem::path resolve_path(const ExecutionOptions& options, const std::string& input) {
            std::filesystem::path path(input);
            if (path.is_relative()) {
                // prob not any sym links here
                std::filesystem::path base = options.working_directory;
                if (!options.filename.empty()) {
                    std::filesystem::path source = options.filename;
                    if (source.has_parent_path()) base = source.parent_path();
                }

                if (base.empty()) base = std::filesystem::current_path();
                path = base / path;
            }

            return path.lexically_normal();
        }
    }

    Interpreter::Interpreter(ExecutionOptions options) : options_(std::move(options)) {
        if (options_.working_directory.empty()) options_.working_directory = std::filesystem::current_path(); // use the path the program was started in then
        globals_ = std::make_shared<Environment>();
        environment_ = globals_;

        define_builtins();
    }

    void Interpreter::set_global(const std::string& name, Value value, bool constant) { globals_->define(name, std::move(value), constant); }
    Value Interpreter::get_global(const std::string& name) const { return globals_->get(name); }
    std::string Interpreter::output() const { return output_; }
    void Interpreter::clear_output() { output_.clear(); }
    void Interpreter::write(const std::string& text) { output_ += text; }


    void Interpreter::execute_source(const std::string& source, const std::string& filename) {
        const std::string previous_file = options_.filename;
        const std::string active_file = filename.empty() ? previous_file : filename;
        options_.filename = active_file; // gross hack

        try {
            // Too lazy to make this look better
            Lexer lexer(source, active_file);
            Parser parser(lexer.scan(), active_file);

            execute(parser.parse());
        } catch (...) {
            options_.filename = previous_file; // go back to the previous file
            throw;
        }

        options_.filename = previous_file; // incase it didn't do any shit
    }

    void Interpreter::render_template(const std::string& source, const std::string& filename) {
        if (!is_template_source(source)) { execute_source(source, filename); return; }

        for (const auto& segment : split_template(source)) {
            if (segment.code) execute_source(segment.content, filename);
            else write(segment.content);
        }
    }

    void Interpreter::execute(const std::vector<StmtPtr>& statements) { for (const auto& statement : statements) execute_statement(statement); }
    void Interpreter::tick(SourcePosition where) {
        ++instructions_; // go to next instruction (if it isn't clear)
        if (options_.instruction_limit && instructions_ > options_.instruction_limit) runtime_fail("Execution instruction limit exceeded.", where);
    }

    void Interpreter::execute_statement(const StmtPtr& statement) {
        tick(statement->position);

        switch (statement->kind) {
            case Stmt::Kind::Expression: (void)evaluate(statement->expression); return;
            case Stmt::Kind::Variable: {
                Value value = statement->expression ? evaluate(statement->expression) : Value();
                environment_->define(statement->name, std::move(value), statement->constant);

                return;
            }
            case Stmt::Kind::Block: {
                auto previous = environment_;
                environment_ = std::make_shared<Environment>(previous);

                try {
                    for (const auto& child : statement->statements) execute_statement(child);
                } catch (...) {
                    environment_ = previous; // revert last environment
                    throw;
                }

                environment_ = previous;
                return;
            }
            case Stmt::Kind::If:
                if (evaluate(statement->expression).truthy()) execute_statement(statement->body);
                else if (statement->alternate) execute_statement(statement->alternate);
                return;
            case Stmt::Kind::While:
                while (evaluate(statement->expression).truthy()) {
                    try { execute_statement(statement->body); }
                    catch (const ContinueSignal&) { continue; } // literally continue, LOL! (get it?)
                    catch (const BreakSignal&) { break; }
                }
                return;
            case Stmt::Kind::ForIn: {
                std::vector<Value> items;
                Value iterable = evaluate(statement->iterable);

                if (auto array = std::get_if<std::shared_ptr<ArrayValue>>(&iterable.data)) items = (*array)->values;
                else if (auto text = std::get_if<std::string>(&iterable.data)) {
                    for (char c : *text) items.emplace_back(std::string(1, c));
                } else if (auto object = std::get_if<std::shared_ptr<ObjectValue>>(&iterable.data)) {
                    for (const auto& [key, value] : (*object)->values) {
                        (void)value;
                        items.emplace_back(key);
                    }
                } else runtime_fail("Value is not iterable", statement->position);

                for (const Value& item : items) {
                    auto previous = environment_;
                    environment_ = std::make_shared<Environment>(previous); // make a new env for each iteration
                    environment_->define(statement->name, item);

                    try { execute_statement(statement->body); }
                    catch (const ContinueSignal&) { environment_ = previous; continue; }
                    catch (const BreakSignal&) { environment_ = previous; break; }
                    catch (...) { environment_ = previous; throw; }

                    environment_ = previous;
                }

                return;
            }
            case Stmt::Kind::Function: {
                auto function = std::make_shared<FunctionValue>();

                /* Copy some stuff */
                function->parameters = statement->parameters;
                function->body = statement->body ? statement->body->statements : std::vector<StmtPtr>{};
                function->closure = environment_;
                function->name = statement->name;

                environment_->define(statement->name, Value(function), true); // Functions are immutable
                return;
            }
            case Stmt::Kind::Return: throw ReturnSignal{statement->expression ? evaluate(statement->expression) : Value()};
            case Stmt::Kind::Break: throw BreakSignal{};
            case Stmt::Kind::Continue: throw ContinueSignal{};
            case Stmt::Kind::Require: {
                if (statement->name.rfind("std/", 0) == 0) {
                    auto module = std::make_shared<ObjectValue>();

                    if (statement->name == "std/json") {
                        module->values["encode"] = Value(Value::Native([](Interpreter&, const std::vector<Value>& a) {
                            if (a.size() != 1) throw PslError("json.encode expects 1 argument");
                            return Value(json_encode(a[0]));
                        }));

                        module->values["decode"] = Value(Value::Native([](Interpreter&, const std::vector<Value>& a) {
                            if (a.size() != 1) throw PslError("json.decode expects 1 argument");
                            return json_decode(a[0].to_string());
                        }));
                    } else if (statement->name == "std/math") {
                        // We should DEFINETLY expand this library
                        module->values["pi"] = Value(3.14159265358979323846);
                        module->values["abs"] = Value(Value::Native([](Interpreter&, const std::vector<Value>& a) {
                            if (a.size() != 1) throw PslError("math.abs expects 1 argument");
                            return Value(std::abs(numeric(a[0], {})));
                        }));
                        module->values["sqrt"] = Value(Value::Native([](Interpreter&, const std::vector<Value>& a) {
                            if (a.size() != 1) throw PslError("math.sqrt exprects 1 argument");
                            return Value(std::sqrt(numeric(a[0], {})));
                        }));
                        module->values["pow"] = Value(Value::Native([](Interpreter&, const std::vector<Value>& a) {
                            if (a.size() != 2) throw PslError("math.pow expects 2 arguments");
                            return Value(std::pow(numeric(a[0], {}), numeric(a[1], {})));
                        }));
                        module->values["atan"] = Value(Value::Native([](Interpreter&, const std::vector<Value>& a) {
                            if (a.size() != 1) throw PslError("math.atan expects 1 argument");
                            return Value(std::atan(numeric(a[0], {})));
                        }));
                        module->values["tan"] = Value(Value::Native([](Interpreter&, const std::vector<Value>& a) {
                            if (a.size() != 1) throw PslError("math.tan expects 1 argument");
                            return Value(std::tan(numeric(a[0], {})));
                        }));
                        module->values["max"] = Value(Value::Native([](Interpreter&, const std::vector<Value>& a) {
                            if (a.empty()) throw PslError("math.max expects at least 1 argument");
                            double result = numeric(a.front(), {});
                            for (std::size_t i = 1; i < a.size(); ++i) result = std::max(result, numeric(a[i], {}));
                            return Value(result);
                        }));
                        module->values["min"] = Value(Value::Native([](Interpreter&, const std::vector<Value>& a) {
                            if (a.empty()) throw PslError("math.min expects at least 1 argument");
                            double result = numeric(a.front(), {});
                            for (std::size_t i = 1; i < a.size(); ++i) result = std::min(result, numeric(a[i], {}));
                            return Value(result);
                        }));
                        module->values["clamp"] = Value(Value::Native([](Interpreter&, const std::vector<Value>& a) {
                            if (a.size() != 3) throw PslError("math.clamp expects 3 arguments");
                            const double value = numeric(a[0], {});
                            const double low = numeric(a[1], {});
                            const double high = numeric(a[2], {});
                            if (low > high) throw PslError("math.clamp minimum must not exceed maximum");
                            return Value(std::clamp(value, low, high));
                        }));
                    } else runtime_fail("Unknown standard module '" + statement->name + "'.", statement->position);

                    std::string alias = statement->alias.empty() ? (statement->name.substr(statement->name.find_last_of("/") + 1)) : statement->alias;
                    environment_->define(alias, Value(module), true); // imported modules are immutable
                    return;
                }

                if (!options_.allow_file_io) runtime_fail("File imports are disabled", statement->position);
                const auto path = resolve_path(options_, statement->name);
                if (statement->alias.empty()) { load_file(path, true); return; }

                std::ifstream input(path, std::ios::binary);
                if (!input) runtime_fail("Cannot import module '" + statement->name + "'.", statement->position);

                std::ostringstream contents;
                contents << input.rdbuf();
                ExecutionOptions module_options = options_;
                module_options.filename = path.string();
                module_options.working_directory = path.parent_path();
                Interpreter module(module_options);

                module.render_template(contents.str(), path.string());
                auto exports = std::make_shared<ObjectValue>();

                for (const auto& [key, binding] : module.globals_->values) {
                    if (key == "args" || key == "argv" || key == "script") continue;
                    exports->values[key] = binding.value;
                }

                environment_->define(statement->alias, Value(exports), true);
                return;
            }
            case Stmt::Kind::TryCatch: {
                try { execute_statement(statement->body); }
                catch (const PslError& error) {
                    auto details = std::make_shared<ObjectValue>();
                    auto previous = environment_;

                    environment_ = std::make_shared<Environment>(previous);

                    details->values["message"] = Value(error.what());
                    details->values["file"] = Value(error.file());
                    details->values["line"] = Value(static_cast<double>(error.position().line));
                    details->values["column"] = Value(static_cast<double>(error.position().column));

                    environment_->define(statement->name, Value(details), true);

                    try { execute_statement(statement->alternate); }
                    catch (...) { environment_ = previous; throw; }

                    environment_ = previous;
                }

                return;
            }
        }
    }

    Value Interpreter::evaluate(const ExprPtr& expression) {
        if (!expression) return Value();
        tick(expression->position);

        switch (expression->kind) {
            case Expr::Kind::Literal:
                if (std::holds_alternative<bool>(expression->literal)) return Value(std::get<bool>(expression->literal));
                if (std::holds_alternative<double>(expression->literal)) return Value(std::get<double>(expression->literal));
                if (std::holds_alternative<std::string>(expression->literal)) return Value(std::get<std::string>(expression->literal));
                return Value();
            case Expr::Kind::Variable: return environment_->get(expression->text);
            case Expr::Kind::Array: {
                auto array = std::make_shared<ArrayValue>();

                for (const auto& item : expression->items) array->values.push_back(evaluate(item));
                return Value(array);
            }
            case Expr::Kind::Object: {
                auto object = std::make_shared<ObjectValue>();

                for (const auto& [key, item] : expression->properties) object->values[key] = evaluate(item);
                return Value(object);
            }
            case Expr::Kind::Unary: {
                Value rhs = evaluate(expression->right);
                if (expression->text == "!") return Value(!rhs.truthy());
                if (expression->text == "-") return Value(-numeric(rhs, expression->position));
                if (expression->text == "+") return Value(numeric(rhs, expression->position));

                runtime_fail("Unknown unary operator", expression->position);
            }
            case Expr::Kind::Binary: {
                Value left = evaluate(expression->left);
                const auto& op = expression->text;

                if (op == "&&") return left.truthy() ? Value(evaluate(expression->right).truthy()) : Value(false);
                if (op == "||") return left.truthy() ? Value(true) : Value(evaluate(expression->right).truthy());

                Value right = evaluate(expression->right);

                if (op == "+") {
                    if (std::holds_alternative<std::string>(left.data) || std::holds_alternative<std::string>(right.data)) return Value(left.to_string() + right.to_string());
                    return Value(numeric(left, expression->position) + numeric(right, expression->position));
                }

                if (op == "-") return Value(numeric(left, expression->position) - numeric(right, expression->position));
                if (op == "*") return Value(numeric(left, expression->position) * numeric(right, expression->position));
                if (op == "==") return Value(values_equal(left, right));
                if (op == "!=") return Value(!values_equal(left, right));

                if (op == "/") {
                    const double d = numeric(right, expression->position);
                    if (d == 0.0) runtime_fail("Division by zero", expression->position);

                    return Value(numeric(left, expression->position) / d);
                }

                if (op == "%") {
                    const double d = numeric(right, expression->position);
                    if (d == 0.0) runtime_fail("Modulus by zero", expression->position);

                    return Value(std::fmod(numeric(left, expression->position), d));
                }

                if (op == ">" || op == ">=" || op == "<" || op == "<=") {
                    int cmp = 0;

                    if (auto ls = std::get_if<std::string>(&left.data)) {
                        auto rs = std::get_if<std::string>(&right.data);

                        if (!rs) runtime_fail("Cannot compare string with " + right.type_name(), expression->position);
                        cmp = *ls < *rs ? -1 : (*ls > *rs ? 1 : 0);
                    } else {
                        const double a = numeric(left, expression->position);
                        const double b = numeric(right, expression->position);

                        cmp = a < b ? -1 : (a > b ? 1 : 0);
                    }

                    if (op == ">") return Value(cmp > 0);
                    if (op == ">=") return Value(cmp >= 0);
                    if (op == "<") return Value(cmp < 0);

                    return Value(cmp <= 0);
                }

                runtime_fail("Unknown binary operator '" + op + "'.", expression->position);
            }
            case Expr::Kind::Conditional: {
                return evaluate(expression->left).truthy() ? evaluate(expression->right) : evaluate(expression->third);
            }
            case Expr::Kind::Assign: {
                Value rhs = evaluate(expression->right);

                if (expression->text != "=") {
                    Value current;

                    if (expression->left->kind == Expr::Kind::Variable) current = environment_->get(expression->left->text);
                    else if (expression->left->kind == Expr::Kind::Member) current = get_property(evaluate(expression->left->left), expression->left->text, expression->position);
                    else current = get_index(evaluate(expression->left->left), evaluate(expression->left->right), expression->position);

                    const std::string op = expression->text.substr(0, 1);
                    if (op == "+") rhs = (std::holds_alternative<std::string>(current.data) || std::holds_alternative<std::string>(rhs.data)) ? Value(current.to_string() + rhs.to_string()) : Value(numeric(current, expression->position) + numeric(rhs, expression->position));
                    else if (op == "-") rhs = Value(numeric(current, expression->position) - numeric(rhs, expression->position));
                    else if (op == "*") rhs = Value(numeric(current, expression->position) * numeric(rhs, expression->position));
                    else {
                        const double divisor = numeric(rhs, expression->position);
                        if (divisor == 0.0) runtime_fail("Division by zero", expression->position);

                        rhs = Value(numeric(current, expression->position) / divisor);
                    }
                }

                return assign_target(expression->left, rhs);
            }
            case Expr::Kind::Call: {
                std::vector<Value> args;
                Value callee = evaluate(expression->left);

                args.reserve(expression->items.size());
                for (const auto& arg : expression->items) args.push_back(evaluate(arg));

                return call_value(callee, args);
            }
            case Expr::Kind::Member: return get_property(evaluate(expression->left), expression->text, expression->position);
            case Expr::Kind::Index: return get_index(evaluate(expression->left), evaluate(expression->right), expression->position);
        }

        return Value();
    }

    Value Interpreter::call_value(const Value& callee, const std::vector<Value>& arguments) {
        if (const auto* native = std::get_if<Value::Native>(&callee.data)) return (*native)(*this, arguments);

        const auto* function = std::get_if<std::shared_ptr<FunctionValue>>(&callee.data);
        if (!function) throw PslError("Value of type " + callee.type_name() + " is not callable");
        if (arguments.size() > (*function)->parameters.size()) throw PslError("Too many arguments for function '" + (*function)->name + "'.");
        if (++call_depth_ > options_.call_depth_limit) { --call_depth_; throw PslError("Maximum call depth exceeded"); }

        auto previous = environment_;
        environment_ = std::make_shared<Environment>((*function)->closure);

        for (std::size_t i = 0; i < (*function)->parameters.size(); i++)
            environment_->define((*function)->parameters[i], i < arguments.size() ? arguments[i] : Value());

        Value result;
        try { for (const auto& statement : (*function)->body) execute_statement(statement); }
        catch (const ReturnSignal& signal) { result = signal.value; }
        catch (...) { environment_ = previous; --call_depth_; throw; }

        environment_ = previous;
        --call_depth_;

        return result;
    }

    Value Interpreter::get_property(const Value& object, const std::string& property, SourcePosition where) {
        if (auto o = std::get_if<std::shared_ptr<ObjectValue>>(&object.data)) {
            auto it = (*o)->values.find(property);

            if (it == (*o)->values.end()) return Value();
            return it->second;
        }

        if (auto a = std::get_if<std::shared_ptr<ArrayValue>>(&object.data)) {
            if (property == "length") return Value(static_cast<double>((*a)->values.size()));
            if (property == "first") return (*a)->values.empty() ? Value() : (*a)->values.front();
            if (property == "last") return (*a)->values.empty() ? Value() : (*a)->values.back();
        }

        if (auto s = std::get_if<std::string>(&object.data)) {
            if (property == "length") return Value(static_cast<double>(s->size()));
        }

        runtime_fail("Cannot read property '" + property + "' from " + object.type_name(), where);
    }

    void Interpreter::set_property(const Value& object, const std::string& property, Value value, SourcePosition where) {
        if (auto o = std::get_if<std::shared_ptr<ObjectValue>>(&object.data)) {
            (*o)->values[property] = std::move(value);
            return;
        }

        runtime_fail("Cannot set property on " + object.type_name(), where);
    }

    Value Interpreter::get_index(const Value& object, const Value& index, SourcePosition where) {
        if (auto a = std::get_if<std::shared_ptr<ArrayValue>>(&object.data)) {
            const double n = numeric(index, where);
            if (n < 0 || std::floor(n) != n || n >= static_cast<double>((*a)->values.size())) return Value();

            return (*a)->values[static_cast<std::size_t>(n)];
        }

        if (auto o = std::get_if<std::shared_ptr<ObjectValue>>(&object.data)) {
            const std::string key = index.to_string();
            auto it = (*o)->values.find(key);

            return it == (*o)->values.end() ? Value() : it->second;
        }

        if (auto s = std::get_if<std::string>(&object.data)) {
            const double n = numeric(index, where);
            if (n < 0 || std::floor(n) != n || n >= static_cast<double>(s->size())) return Value();

            return Value(std::string(1, (*s)[static_cast<std::size_t>(n)]));
        }

        runtime_fail("Value of type " + object.type_name() + " cannot be indexed", where);
    }

    void Interpreter::set_index(const Value& object, const Value& index, Value value, SourcePosition where) {
        if (auto a = std::get_if<std::shared_ptr<ArrayValue>>(&object.data)) {
            const double n = numeric(index, where);
            if (n < 0 || std::floor(n) != n || n > 1'000'000) runtime_fail("Invalid array index", where);

            auto& values = (*a)->values;
            const auto idx = static_cast<std::size_t>(n);

            if (idx >= values.size()) values.resize(idx + 1);
            values[idx] = std::move(value);

            return;
        }

        if (auto o = std::get_if<std::shared_ptr<ObjectValue>>(&object.data)) { (*o)->values[index.to_string()] = std::move(value); return; }
        runtime_fail("Value of type " + object.type_name() + " cannot be assigned by index", where);
    }

    Value Interpreter::assign_target(const ExprPtr& target, Value value) {
        if (target->kind == Expr::Kind::Variable) environment_->assign(target->text, value);
        else if (target->kind == Expr::Kind::Member) set_property(evaluate(target->left), target->text, value, target->position);
        else if (target->kind == Expr::Kind::Index) set_index(evaluate(target->left), evaluate(target->right), value, target->position);

        return value;
    }

    void Interpreter::load_file(const std::filesystem::path& path, bool required) {
        std::ifstream input(path, std::ios::binary);

        if (!input) {
            if (required) throw PslError("Cannot open file '" + path.string() + "'.");
            return;
        }

        std::ostringstream contents;
        contents << input.rdbuf();

        execute_source(contents.str(), path.string());
    }

    void Interpreter::define_builtins() {
        const auto native = [this](const std::string& name, Value::Native fn) {
            globals_->define(name, Value(std::move(fn)), true);
        };
        const auto trim = [](std::string value) {
            const auto first = value.find_first_not_of(" \t\r\n");
            if (first == std::string::npos) return std::string{};
            const auto last = value.find_last_not_of(" \t\r\n");
            return value.substr(first, last - first + 1);
        };

        native("print", [](Interpreter& vm, const std::vector<Value>& args) {
            for (const auto& arg : args) vm.write(arg.to_string());
            return Value();
        });
        native("write", [](Interpreter& vm, const std::vector<Value>& args) {
            for (const auto& arg : args) vm.write(arg.to_string());
            return Value();
        });
        native("println", [](Interpreter& vm, const std::vector<Value>& args) {
            for (std::size_t i = 0; i < args.size(); ++i) {
                if (i != 0) vm.write(" ");
                vm.write(args[i].to_string());
            }
            vm.write("\n");
            return Value();
        });
        native("len", [](Interpreter&, const std::vector<Value>& args) {
            if (args.size() != 1) throw PslError("len expects 1 argument");
            if (const auto* text = std::get_if<std::string>(&args[0].data)) return Value(static_cast<double>(text->size()));
            if (const auto* array = std::get_if<std::shared_ptr<ArrayValue>>(&args[0].data)) return Value(static_cast<double>((*array)->values.size()));
            if (const auto* object = std::get_if<std::shared_ptr<ObjectValue>>(&args[0].data)) return Value(static_cast<double>((*object)->values.size()));
            throw PslError("len expects a string, array or object");
        });
        native("type", [](Interpreter&, const std::vector<Value>& args) {
            if (args.size() != 1) throw PslError("type expects 1 argument");
            return Value(args[0].type_name());
        });
        native("upper", [](Interpreter&, const std::vector<Value>& args) {
            if (args.size() != 1) throw PslError("upper expects 1 argument");
            return Value(upper_copy(args[0].to_string()));
        });
        native("lower", [](Interpreter&, const std::vector<Value>& args) {
            if (args.size() != 1) throw PslError("lower expects 1 argument");
            return Value(lower_copy(args[0].to_string()));
        });
        native("trim", [trim](Interpreter&, const std::vector<Value>& args) {
            if (args.size() != 1) throw PslError("trim expects 1 argument");
            return Value(trim(args[0].to_string()));
        });
        native("html_escape", [](Interpreter&, const std::vector<Value>& args) {
            if (args.size() != 1) throw PslError("html_escape expects 1 argument");
            std::string out;
            for (char c : args[0].to_string()) {
                switch (c) {
                    case '&': out += "&amp;"; break;
                    case '<': out += "&lt;"; break;
                    case '>': out += "&gt;"; break;
                    case '"': out += "&quot;"; break;
                    case '\'': out += "&#39;"; break;
                    default: out.push_back(c); break;
                }
            }
            return Value(out);
        });
        native("contains", [](Interpreter&, const std::vector<Value>& args) {
            if (args.size() != 2) throw PslError("contains expects 2 arguments");
            if (const auto* text = std::get_if<std::string>(&args[0].data))
                return Value(text->find(args[1].to_string()) != std::string::npos);
            if (const auto* array = std::get_if<std::shared_ptr<ArrayValue>>(&args[0].data)) {
                return Value(std::any_of((*array)->values.begin(), (*array)->values.end(), [&](const Value& item) {
                    return values_equal(item, args[1]);
                }));
            }
            if (const auto* object = std::get_if<std::shared_ptr<ObjectValue>>(&args[0].data))
                return Value((*object)->values.contains(args[1].to_string()));
            throw PslError("contains expects a string, array or object as its first argument");
        });
        native("join", [](Interpreter&, const std::vector<Value>& args) {
            if (args.size() != 2) throw PslError("join expects 2 arguments");
            const auto* array = std::get_if<std::shared_ptr<ArrayValue>>(&args[0].data);
            if (!array) throw PslError("join expects an array as its first argument");
            const std::string separator = args[1].to_string();
            std::string out;
            for (std::size_t i = 0; i < (*array)->values.size(); ++i) {
                if (i != 0) out += separator;
                out += (*array)->values[i].to_string();
            }
            return Value(out);
        });
        native("split", [](Interpreter&, const std::vector<Value>& args) {
            if (args.size() != 2) throw PslError("split expects 2 arguments");
            const std::string input = args[0].to_string();
            const std::string separator = args[1].to_string();
            if (separator.empty()) throw PslError("split separator cannot be empty");
            auto result = std::make_shared<ArrayValue>();
            std::size_t cursor = 0;
            for (;;) {
                const auto next = input.find(separator, cursor);
                if (next == std::string::npos) { result->values.emplace_back(input.substr(cursor)); break; }
                result->values.emplace_back(input.substr(cursor, next - cursor));
                cursor = next + separator.size();
            }
            return Value(result);
        });
        native("range", [](Interpreter&, const std::vector<Value>& args) {
            if (args.empty() || args.size() > 3) throw PslError("range expects 1 to 3 arguments");
            const double start = args.size() > 1 ? numeric(args[0], {}) : 0.0;
            const double end = args.size() > 1 ? numeric(args[1], {}) : numeric(args[0], {});
            const double step = args.size() > 2 ? numeric(args[2], {}) : 1.0;
            if (step == 0.0) throw PslError("range step cannot be zero");
            auto result = std::make_shared<ArrayValue>();
            for (double value = start; step > 0 ? value < end : value > end; value += step) {
                if (result->values.size() >= 1'000'000) throw PslError("range result is too large");
                result->values.emplace_back(value);
            }
            return Value(result);
        });
        native("json_encode", [](Interpreter&, const std::vector<Value>& args) {
            if (args.size() != 1) throw PslError("json_encode expects 1 argument");
            return Value(json_encode(args[0]));
        });
        native("json_decode", [](Interpreter&, const std::vector<Value>& args) {
            if (args.size() != 1) throw PslError("json_decode expects 1 argument");
            return json_decode(args[0].to_string());
        });
        native("env", [](Interpreter&, const std::vector<Value>& args) {
            if (args.size() != 1) throw PslError("env expects 1 argument");
            const char* value = std::getenv(args[0].to_string().c_str());
            return value ? Value(value) : Value();
        });
        native("clock_ms", [](Interpreter&, const std::vector<Value>& args) {
            if (!args.empty()) throw PslError("clock_ms expects no arguments");
            const auto now = std::chrono::steady_clock::now().time_since_epoch();
            return Value(static_cast<double>(std::chrono::duration_cast<std::chrono::milliseconds>(now).count()));
        });
        native("sleep_ms", [](Interpreter&, const std::vector<Value>& args) {
            if (args.size() != 1) throw PslError("sleep_ms expects 1 argument");
            const double duration = numeric(args[0], {});
            if (duration < 0 || duration > 86'400'000) throw PslError("sleep_ms duration is out of range");
            std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<long long>(duration)));
            return Value();
        });
        native("file_read_contents", [this](Interpreter&, const std::vector<Value>& args) {
            if (args.size() != 1) throw PslError("file_read_contents expects 1 argument");
            if (!options_.allow_file_io) throw PslError("File I/O is disabled");
            const auto path = resolve_path(options_, args[0].to_string());
            std::ifstream input(path, std::ios::binary);
            if (!input) throw PslError("Cannot read file '" + path.string() + "'");
            std::ostringstream contents;
            contents << input.rdbuf();
            if (input.bad()) throw PslError("Failed while reading file '" + path.string() + "'");
            return Value(contents.str());
        });
        native("file_write_contents", [this](Interpreter&, const std::vector<Value>& args) {
            if (args.size() != 2) throw PslError("file_write_contents expects 2 arguments");
            if (!options_.allow_file_io) throw PslError("File I/O is disabled");
            const auto path = resolve_path(options_, args[0].to_string());
            std::ofstream output(path, std::ios::binary | std::ios::trunc);
            if (!output) throw PslError("Cannot write file '" + path.string() + "'");
            const std::string content = args[1].to_string();
            output.write(content.data(), static_cast<std::streamsize>(content.size()));
            if (!output) throw PslError("Failed while writing file '" + path.string() + "'");
            return Value(true);
        });
        const auto path_test = [this](const std::vector<Value>& args, int kind) {
            if (args.size() != 1) throw PslError("Filesystem check expects 1 argument");
            if (!options_.allow_file_io) throw PslError("File I/O is disabled");
            const auto path = resolve_path(options_, args[0].to_string());
            std::error_code error;
            const bool is_file = std::filesystem::is_regular_file(path, error);
            if (kind == 0) return std::filesystem::exists(path, error) && !error;
            if (kind == 1) return std::filesystem::is_directory(path, error) && !error;
            return is_file && !error;
        };
        native("file_exists", [path_test](Interpreter&, const std::vector<Value>& args) { return Value(path_test(args, 0)); });
        native("folder_exists", [path_test](Interpreter&, const std::vector<Value>& args) { return Value(path_test(args, 1)); });
        native("is_file", [path_test](Interpreter&, const std::vector<Value>& args) { return Value(path_test(args, 2)); });
        native("is_folder", [path_test](Interpreter&, const std::vector<Value>& args) { return Value(path_test(args, 1)); });
        native("require", [this](Interpreter&, const std::vector<Value>& args) {
            if (args.size() != 1) throw PslError("require expects 1 argument");
            if (!options_.allow_file_io) throw PslError("File I/O is disabled");
            load_file(resolve_path(options_, args[0].to_string()), true);
            return Value();
        });
        native("throw", [](Interpreter&, const std::vector<Value>& args) -> Value {
            if (args.size() != 1) throw PslError("throw expects 1 argument");
            throw PslError(args[0].to_string());
        });
        native("assert", [](Interpreter&, const std::vector<Value>& args) {
            if (args.empty() || args.size() > 2) throw PslError("assert expects 1 or 2 arguments");
            if (!args[0].truthy()) throw PslError(args.size() == 2 ? args[1].to_string() : "Assertion failed");
            return Value(true);
        });
    }

} // namespace psl
