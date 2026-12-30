#pragma once
// Minimal test harness: no external dependency so the project builds with a
// bare MSVC + CMake install.

#include <cstdio>
#include <exception>
#include <vector>

namespace test {

struct Case {
    const char* name;
    void (*fn)();
};

inline std::vector<Case>& registry() {
    static std::vector<Case> cases;
    return cases;
}

inline int& failures() {
    static int count = 0;
    return count;
}

inline int& checks() {
    static int count = 0;
    return count;
}

struct Registrar {
    Registrar(const char* name, void (*fn)()) { registry().push_back({name, fn}); }
};

} // namespace test

#define TEST_CASE(name)                                        \
    static void name();                                        \
    static ::test::Registrar name##_registrar(#name, name);    \
    static void name()

#define CHECK(cond)                                                         \
    do {                                                                    \
        ++::test::checks();                                                 \
        if (!(cond)) {                                                      \
            ++::test::failures();                                           \
            std::printf("    FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
        }                                                                   \
    } while (0)

#define CHECK_THROWS(expr)                                                  \
    do {                                                                    \
        ++::test::checks();                                                 \
        bool threw = false;                                                 \
        try {                                                               \
            (void)(expr);                                                   \
        } catch (...) {                                                     \
            threw = true;                                                   \
        }                                                                   \
        if (!threw) {                                                       \
            ++::test::failures();                                           \
            std::printf("    FAIL %s:%d  expected throw: %s\n", __FILE__,   \
                        __LINE__, #expr);                                   \
        }                                                                   \
    } while (0)
