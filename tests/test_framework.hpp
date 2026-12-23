#pragma once
// Minimal self-contained unit test framework (no external dependency).
//
//   TEST_CASE("name") { CHECK(a == b); CHECK_NEAR(x, 1.0, 1e-3); }
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace testing {

struct TestCase {
    const char* name;
    std::function<void()> body;
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

inline int& failures() {
    static int count = 0;
    return count;
}

struct Registrar {
    Registrar(const char* name, std::function<void()> body) { registry().push_back({name, std::move(body)}); }
};

inline void reportFailure(const char* file, int line, const std::string& what) {
    std::printf("  FAILED %s:%d: %s\n", file, line, what.c_str());
    ++failures();
}

/// Directory with extracted game data for integration tests (may be empty).
std::string gameDataDir();

} // namespace testing

#define TEST_CONCAT2(a, b) a##b
#define TEST_CONCAT(a, b) TEST_CONCAT2(a, b)
#define TEST_CASE(name)                                                                          \
    static void TEST_CONCAT(test_fn_, __LINE__)();                                               \
    static testing::Registrar TEST_CONCAT(test_reg_, __LINE__)(name, &TEST_CONCAT(test_fn_, __LINE__)); \
    static void TEST_CONCAT(test_fn_, __LINE__)()

#define CHECK(expr)                                                                 \
    do {                                                                            \
        if (!(expr)) testing::reportFailure(__FILE__, __LINE__, #expr);             \
    } while (0)

#define CHECK_NEAR(a, b, eps)                                                                        \
    do {                                                                                             \
        double va_ = static_cast<double>(a), vb_ = static_cast<double>(b);                           \
        if (!(std::fabs(va_ - vb_) <= (eps)))                                                        \
            testing::reportFailure(__FILE__, __LINE__,                                               \
                                   std::string(#a " ~= " #b " (") + std::to_string(va_) + " vs " +   \
                                       std::to_string(vb_) + ")");                                   \
    } while (0)
