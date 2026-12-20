// tests/test_harness.hpp
// C++23 / host unit test runner / Android Termux & Linux CI / AetherBot

#pragma once

#include <cmath>
#include <exception>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace aether::test {

struct TestCase {
    std::string name;
    std::function<void()> fn;
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> cases;
    return cases;
}

struct Registrar {
    Registrar(std::string name, std::function<void()> fn) {
        registry().push_back(TestCase{std::move(name), std::move(fn)});
    }
};

struct Failure : std::exception {
    std::string msg;
    explicit Failure(std::string m) : msg(std::move(m)) {}
    const char* what() const noexcept override { return msg.c_str(); }
};

inline void fail(const char* file, int line, const std::string& detail) {
    std::ostringstream oss;
    oss << file << ":" << line << ": " << detail;
    throw Failure(oss.str());
}

inline int runAll() {
    int passed = 0;
    int failed = 0;
    for (const auto& tc : registry()) {
        try {
            tc.fn();
            ++passed;
            std::cout << "[PASS] " << tc.name << "\n";
        } catch (const std::exception& ex) {
            ++failed;
            std::cerr << "[FAIL] " << tc.name << " -> " << ex.what() << "\n";
        }
    }
    std::cout << "SUMMARY: " << passed << "/" << (passed + failed) << " passed\n";
    return failed == 0 ? 0 : 1;
}

} // namespace aether::test

#define AETHER_TEST(name)                                                                 \
    static void aether_test_fn_##name();                                                  \
    static ::aether::test::Registrar aether_test_reg_##name(#name, aether_test_fn_##name); \
    static void aether_test_fn_##name()

#define AETHER_EXPECT_TRUE(cond)                                                          \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            ::aether::test::fail(__FILE__, __LINE__, "expected true: " #cond);            \
        }                                                                                 \
    } while (false)

#define AETHER_EXPECT_EQ(actual, expected)                                                \
    do {                                                                                  \
        auto _a = (actual);                                                               \
        auto _e = (expected);                                                             \
        if (!(_a == _e)) {                                                                \
            std::ostringstream _oss;                                                      \
            _oss << "expected " #actual " == " #expected " (actual=" << _a                \
                 << ", expected=" << _e << ")";                                           \
            ::aether::test::fail(__FILE__, __LINE__, _oss.str());                         \
        }                                                                                 \
    } while (false)

#define AETHER_EXPECT_NEAR(actual, expected, eps)                                         \
    do {                                                                                  \
        double _a = static_cast<double>(actual);                                          \
        double _e = static_cast<double>(expected);                                        \
        double _eps = static_cast<double>(eps);                                           \
        if (!std::isfinite(_a) || std::fabs(_a - _e) > _eps) {                            \
            std::ostringstream _oss;                                                      \
            _oss << "expected " #actual " ~= " #expected " (actual=" << _a                \
                 << ", expected=" << _e << ", eps=" << _eps << ")";                       \
            ::aether::test::fail(__FILE__, __LINE__, _oss.str());                         \
        }                                                                                 \
    } while (false)

#define AETHER_TEST_MAIN()                                                                \
    int main() { return ::aether::test::runAll(); }
