#pragma once
#include <cstdio>
#include <string>

inline int g_failed = 0, g_checked = 0;
#define CHECK(x) (++g_checked, (x) ? (void)0 : (void)(++g_failed, printf("FAILED %s:%d  %s\n", __FILE__, __LINE__, #x)))
inline void checkEqual(const std::string& got, const std::string& want, const char* file, int line) {
    ++g_checked;
    if (got == want) return;
    ++g_failed;
    printf("FAILED %s:%d  got '%s', not '%s'\n", file, line, got.c_str(), want.c_str());
}
#define CHECK_EQ(got, want) checkEqual(got, want, __FILE__, __LINE__)
inline int finish(const char* what) {
    printf("%s: %d checks, %d failed\n", what, g_checked, g_failed);
    return g_failed ? 1 : 0;
}
