#include "test.h"

#include <exception>

int main() {
    std::printf("running %zu test cases\n\n", test::registry().size());

    for (const auto& c : test::registry()) {
        const int before = test::failures();
        try {
            c.fn();
        } catch (const std::exception& e) {
            ++test::failures();
            std::printf("    FAIL uncaught exception: %s\n", e.what());
        } catch (...) {
            ++test::failures();
            std::printf("    FAIL uncaught unknown exception\n");
        }
        std::printf("%s  %s\n", test::failures() == before ? "ok  " : "FAIL", c.name);
    }

    std::printf("\n%d checks, %d failures\n", test::checks(), test::failures());
    return test::failures() == 0 ? 0 : 1;
}
