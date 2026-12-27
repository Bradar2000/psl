#pragma once

#include "psl/ast.hpp"
#include "psl/environment.hpp"

#include <cstddef>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace psl {
    struct ExecutionOptions {
        std::filesystem::path working_directory;
        std::vector<std::string> arguments;
        std::string filename;
        std::size_t instruction_limit{5'000'000};
        std::size_t call_depth_limit{512};
        bool allow_file_io{true};
    };

    class Interpreter {
        public:
            explicit Interpreter(ExecutionOptions options = {});
            void execute(const std::vector<StmtPtr>& statements);
            void execute_source(const std::string& source, const std::string& filename = {});
            void render_template(const std::string& source, const std::string& filename = {});
            void set_global(const std::string& name, Value value, bool constant = false);
            [[nodiscard]] Value get_global(const std::string& name) const;
            [[nodiscard]] const ExecutionOptions& options() const noexcept { return options_; }
            [[nodiscard]] std::string output() const;
            void clear_output();
            void write(const std::string& text);
        private:
            ExecutionOptions options_;
            std::shared_ptr<Environment> globals_;
            std::shared_ptr<Environment> environment_;
            std::size_t instructions_{0};
            std::size_t call_depth_{0};
            std::string output_;

            Value evaluate(const ExprPtr& expression);
            void execute_statement(const StmtPtr& statement);
            Value call_value(const Value& callee, const std::vector<Value>& arguments);
            Value get_property(const Value& object, const std::string& property, SourcePosition where);
            void set_property(const Value& object, const std::string& property, Value value, SourcePosition where);
            Value get_index(const Value& object, const Value& index, SourcePosition where);
            void set_index(const Value& object, const Value& index, Value value, SourcePosition where);
            Value assign_target(const ExprPtr& target, Value value);
            void define_builtins();
            void load_file(const std::filesystem::path& path, bool required);
            void tick(SourcePosition where);
            friend struct FunctionValue;
    };
} // namespace psl
