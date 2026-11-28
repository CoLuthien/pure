#pragma once

// Minimal placeholder until a real test framework is chosen.

#include <cstdio>

namespace pure::test
{
inline int failures = 0;
}

#define PURE_CHECK(expr)                                                                           \
    do                                                                                             \
    {                                                                                              \
        if (!(expr))                                                                               \
        {                                                                                          \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #expr);          \
            ++pure::test::failures;                                                                \
        }                                                                                          \
    } while (0)
