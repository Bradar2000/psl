#include <psl/interpreter.hpp>
#include <iostream>

int main() {
    psl::Interpreter runtime;

    runtime.execute_source(R"(
        fn square(value) { return value * value }
        println(square(12));
    )", "embedded.psl");

    std::cout << runtime.output();
    return 0;
}
