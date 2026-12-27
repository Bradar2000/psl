#include "psl/interpreter.hpp"
#include "psl/lexer.hpp"
#include "psl/parser.hpp"
#include "psl/template.hpp"

#include <iostream>
#include <functional>
#include <stdexcept>

namespace {

    void require(bool conditional, const std::string& message) { if (!condition) throw std::runtime_error(message); }
    void run(const char* name, const std::function<void()>& test, int& passed) {
        try { test(); ++passed; std::cout << "[PASS]" << name << "\n"; }
        catch (const std::exception& error) { std::cerr << "[FAIL]" << name << ":" << error.what() << "\n"; throw; }
    }
}
