#include "psl/interpreter.hpp"
#include "psl/lexer.hpp"
#include "psl/parser.hpp"
#include "psl/template.hpp"
#include "psl/value.hpp"

#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

void run(const char* name, const std::function<void()>& test, int& passed) {
    try {
        test();
        ++passed;
        std::cout << "[PASS] " << name << '\n';
    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << name << ": " << error.what() << '\n';
        throw;
    }
}
}

int main() {
    int passed = 0;
    run("lexer handles strings, operators and comments", [] {
        psl::Lexer lexer("let text = 'hello'; // comment\ntext += '!';");
        const auto tokens = lexer.scan();
        require(tokens.size() >= 8, "lexer returned too few tokens");
        require(tokens.front().type == psl::TokenType::Let, "first token should be let");
        require(tokens.back().type == psl::TokenType::End, "last token should be End");
    }, passed);

    run("parser builds statements", [] {
        psl::Lexer lexer("let count = 1; while count < 3 { count += 1; }");
        psl::Parser parser(lexer.scan());
        require(parser.parse().size() == 2, "expected variable and while statements");
    }, passed);

    run("interpreter runs functions and loops", [] {
        psl::Interpreter vm;
        vm.execute_source("fn sum(values) { let result = 0; for value in values { result += value; } return result; } println(sum([1, 2, 3]));");
        require(vm.output() == "6\n", "unexpected interpreter output: " + vm.output());
    }, passed);

    run("JSON round trip", [] {
        const auto value = psl::json_decode(R"({"answer":42,"ok":true,"items":[1,2]})");
        const std::string encoded = psl::json_encode(value);
        require(encoded.find(R"("answer":42)") != std::string::npos, "JSON number missing after round trip");
        require(encoded.find(R"("ok":true)") != std::string::npos, "JSON boolean missing after round trip");
    }, passed);

    run("template splitting preserves text", [] {
        const auto parts = psl::split_template("hello <%psl print('world') %>!");
        require(parts.size() == 3, "expected three template segments");
        require(!parts[0].code && parts[0].content == "hello ", "leading text mismatch");
        require(parts[1].code, "middle segment should be code");
        require(!parts[2].code && parts[2].content == "!", "trailing text mismatch");
    }, passed);

    std::cout << passed << " tests passed\n";
    return 0;
}
