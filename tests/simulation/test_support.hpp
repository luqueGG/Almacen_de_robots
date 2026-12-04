// Mini arnes de pruebas sin dependencias externas. Cada ejecutable registra
// casos con TEST_CASE y main() los ejecuta todos (o los que contengan el filtro
// pasado como primer argumento). Codigo de salida != 0 si algun caso falla.
#pragma once

#include <cstdlib>
#include <exception>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "warehouse/contracts.hpp"

namespace testing {

struct Case { std::string name; std::function<void()> fn; };

inline std::vector<Case>& registry() { static std::vector<Case> r; return r; }

struct Failure : std::exception {
    std::string msg;
    explicit Failure(std::string m) : msg(std::move(m)) {}
    const char* what() const noexcept override { return msg.c_str(); }
};

struct Registrar {
    Registrar(const char* name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};

inline int runAll(int argc, char** argv) {
    const std::string_view filter = argc > 1 ? argv[1] : "";
    int failed = 0, run = 0;
    for (const auto& c : registry()) {
        if (!filter.empty() && c.name.find(filter) == std::string::npos) continue;
        ++run;
        try {
            c.fn();
            std::cout << "[ OK ] " << c.name << '\n';
        } catch (const std::exception& e) {
            ++failed;
            std::cout << "[FAIL] " << c.name << ": " << e.what() << '\n';
        }
    }
    std::cout << run - failed << '/' << run << " casos aprobados\n";
    return (failed == 0 && run > 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}

} // namespace testing

inline std::ostream& operator<<(std::ostream& os, const warehouse::Cell& c) {
    return os << '(' << c.x << ',' << c.y << ')';
}

#define TEST_CONCAT2(a, b) a##b
#define TEST_CONCAT(a, b) TEST_CONCAT2(a, b)
#define TEST_CASE(name)                                                              \
    static void TEST_CONCAT(test_fn_, __LINE__)();                                   \
    static const ::testing::Registrar TEST_CONCAT(test_reg_, __LINE__){name, &TEST_CONCAT(test_fn_, __LINE__)}; \
    static void TEST_CONCAT(test_fn_, __LINE__)()

#define CHECK(cond)                                                                  \
    do {                                                                             \
        if (!(cond)) {                                                               \
            std::ostringstream os_;                                                  \
            os_ << __FILE__ << ':' << __LINE__ << ": CHECK(" #cond ") fallo";        \
            throw ::testing::Failure(os_.str());                                     \
        }                                                                            \
    } while (0)

#define CHECK_EQ(a, b)                                                               \
    do {                                                                             \
        const auto va_ = (a);                                                        \
        const auto vb_ = (b);                                                        \
        if (!(va_ == vb_)) {                                                         \
            std::ostringstream os_;                                                  \
            os_ << __FILE__ << ':' << __LINE__ << ": CHECK_EQ(" #a ", " #b ") -> "   \
                << va_ << " != " << vb_;                                             \
            throw ::testing::Failure(os_.str());                                     \
        }                                                                            \
    } while (0)

#define TEST_MAIN() \
    int main(int argc, char** argv) { return ::testing::runAll(argc, argv); }
