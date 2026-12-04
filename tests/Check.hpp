// SPDX-License-Identifier: GPL-3.0-or-later
// The tests' check counter: one line per check, a failure count for the exit code.

#pragma once

#include <cstdio>

namespace test
{
    inline int g_checks = 0;
    inline int g_failures = 0;

    inline void Check(bool ok, const char* what)
    {
        ++g_checks;
        g_failures += ok ? 0 : 1;
        std::printf("%-4s %s\n", ok ? "ok" : "FAIL", what);
    }

    inline int Result()
    {
        std::printf("%d checks, %d failures\n", g_checks, g_failures);
        return g_failures ? 1 : 0;
    }
}
