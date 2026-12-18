#pragma once

#include <cstdio>
#include <cstdlib>

namespace test_detail {

[[noreturn]] inline void check_failed(const char* expression, const char* file, int line) {
    std::fprintf(stderr, "\nCHECK failed: %s (%s:%d)\n", expression, file, line);
    std::abort();
}

} // namespace test_detail

// 不依赖 NDEBUG，Release 下也生效
#define REFLECT_CHECK(condition) \
    ((condition) ? (void)0 : ::test_detail::check_failed(#condition, __FILE__, __LINE__))

int test_reflection_main();

int test_performance_main();
