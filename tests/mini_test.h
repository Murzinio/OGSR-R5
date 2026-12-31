#pragma once

// Minimal test framework: no dependencies, ~60 lines. A failed CHECK records the failure and
// the test keeps running; the process exit code is the number of failed tests (capped at 255).
//
//   TEST(Suite, Name) { CHECK(x == 1); CHECK_EQ(a, b); CHECK_NEAR(f, 1.0, 1e-4); }

#include <cmath>
#include <cstdio>
#include <exception>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

namespace mini
{
struct Case // Registered test name and callable, retained for the process run.
{
    const char* suite;
    const char* name;
    std::function<void()> fn;
};

inline std::vector<Case>& Registry() // Return the registration list shared by the test translation units.
{
    static std::vector<Case> r;
    return r;
}

inline int& CurrentFailures() // Return the assertion count for the currently running test.
{
    static int n = 0;
    return n;
}

struct Registrar // Register a test during static initialization.
{
    Registrar(const char* suite, const char* name, std::function<void()> fn) { Registry().push_back({suite, name, std::move(fn)}); } // Append the named callable before the runner starts.
};

inline void Fail(const char* file, int line, const std::string& msg) // Count and print one assertion failure with its source location.
{
    ++CurrentFailures();
    std::printf("    FAIL %s:%d: %s\n", file, line, msg.c_str());
}

inline void FailTest(const std::string& test, const std::string& msg) // Count and print a failure identified by full test name.
{
    ++CurrentFailures();
    std::printf("    FAIL %s: %s\n", test.c_str(), msg.c_str());
}

template <class A, class B>
std::string Describe(const char* ea, const char* eb, const A& a, const B& b) // Format the compared expressions and their sampled values.
{
    std::ostringstream s;
    s << ea << " == " << eb << "  (" << a << " vs " << b << ")";
    return s.str();
}

// Runs every registered test whose "Suite.Name" contains `filter` (empty = all). Returns failed test count.
inline int RunAll(const std::string& filter)
{
    int failedTests = 0, ran = 0;
    for (const Case& c : Registry())
    {
        const std::string full = std::string(c.suite) + "." + c.name;
        if (!filter.empty() && full.find(filter) == std::string::npos)
            continue;
        ++ran;
        CurrentFailures() = 0;
        try
        {
            c.fn();
        }
        catch (const std::exception& e)
        {
            FailTest(full, std::string("threw exception: ") + e.what());
        }
        catch (...)
        {
            FailTest(full, "threw unknown (non-std::exception) exception");
        }
        const bool ok = CurrentFailures() == 0;
        std::printf("[%s] %s\n", ok ? " ok " : "FAIL", full.c_str());
        failedTests += ok ? 0 : 1;
    }
    if (ran == 0 && !filter.empty())
    {
        std::printf("No tests match filter '%s'\n", filter.c_str());
        return 1;
    }
    std::printf("\n%d test(s), %d failed\n", ran, failedTests);
    return failedTests;
}
} // namespace mini

#define MINI_CAT2(a, b) a##b
#define MINI_CAT(a, b) MINI_CAT2(a, b)

#define TEST(suite, name)                                                                         \
    static void MINI_CAT(test_##suite##_##name##_, __LINE__)();                                    \
    static mini::Registrar MINI_CAT(reg_##suite##_##name##_, __LINE__)(#suite, #name, MINI_CAT(test_##suite##_##name##_, __LINE__)); \
    static void MINI_CAT(test_##suite##_##name##_, __LINE__)()

#define CHECK(expr)                                              \
    do                                                           \
    {                                                            \
        if (!(expr))                                             \
            mini::Fail(__FILE__, __LINE__, "CHECK(" #expr ")");  \
    } while (0)

#define CHECK_EQ(a, b)                                                                  \
    do                                                                                  \
    {                                                                                   \
        const auto va_ = (a);                                                           \
        const auto vb_ = (b);                                                           \
        if (!(va_ == vb_))                                                              \
            mini::Fail(__FILE__, __LINE__, mini::Describe(#a, #b, va_, vb_));           \
    } while (0)

#define CHECK_NEAR(a, b, eps)                                                                   \
    do                                                                                          \
    {                                                                                           \
        const double va_ = static_cast<double>(a);                                              \
        const double vb_ = static_cast<double>(b);                                              \
        if (!(std::fabs(va_ - vb_) <= (eps)))                                                   \
            mini::Fail(__FILE__, __LINE__, mini::Describe(#a, #b, va_, vb_) + " eps=" #eps);    \
    } while (0)
