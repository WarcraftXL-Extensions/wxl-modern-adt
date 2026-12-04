// SPDX-License-Identifier: GPL-3.0-or-later
// The x87 tests' inputs and verdicts: a fixed-seed generator, floats a few steps from a value, bit-for-bit tallies.

#pragma once

#include "Check.hpp"

#include <float.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace test::x87
{
    /// splitmix64: the same inputs on every run.
    struct Rng
    {
        uint64_t state;

        uint64_t Next()
        {
            uint64_t z = (state += 0x9E3779B97F4A7C15ull);
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
            return z ^ (z >> 31);
        }
        float Uniform(float lo, float hi) { return lo + (hi - lo) * static_cast<float>(Next() >> 40) / 16777216.0f; }
        int Int(int lo, int hi) { return lo + static_cast<int>(Next() % static_cast<uint64_t>(hi - lo + 1)); }
    };

    inline uint32_t Bits(float f)
    {
        uint32_t u;
        std::memcpy(&u, &f, 4);
        return u;
    }

    /// `v` moved by `steps` representable floats (towards +inf when positive).
    inline float Steps(float v, int steps)
    {
        for (; steps > 0; --steps)
            v = std::nextafter(v, INFINITY);
        for (; steps < 0; ++steps)
            v = std::nextafter(v, -INFINITY);
        return v;
    }

    /// A float as the reports print it: its value and its bits.
    inline std::string Show(float f)
    {
        char s[48];
        std::snprintf(s, sizeof s, "%.9g (%08X)", f, Bits(f));
        return s;
    }

    /// The cases one function ran, how many gave other bits than Wow.exe's, and the first of them.
    struct Tally
    {
        std::string name;
        int cases = 0;
        int differ = 0;
        std::string first;

        void Add(bool same, const std::string& what)
        {
            ++cases;
            if (!same && differ++ == 0)
                first = what;
        }

        void Report()
        {
            std::printf("     %s: %d cases, %d differ%s%s\n", name.c_str(), cases, differ, differ ? "; first: " : "",
                        first.c_str());
            Check(cases > 0 && differ == 0, (name + ": the same bits as Wow.exe's on every generated case").c_str());
        }
    };

    /// The FPU as Wow.exe's start-up leaves it (53-bit precision, which its device keeps): its x87 code runs so here.
    inline bool WowExeFpu()
    {
        unsigned int cw = 0;
        _controlfp_s(&cw, _PC_53, _MCW_PC);
        _controlfp_s(&cw, 0, 0);
        return (cw & _MCW_PC) == _PC_53;
    }
}
