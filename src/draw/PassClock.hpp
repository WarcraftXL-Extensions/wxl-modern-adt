// SPDX-License-Identifier: GPL-3.0-or-later
// A pass's processor time over a minute, for the lines that tell it once a minute (the far doodads' pass, the water's): each
// call timed by QueryPerformanceCounter (two reads a call), summed with its worst; the minute's end found by GetTickCount64.
// Nothing drawn changes.

#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdint>

namespace wxl_modern_adt::draw
{
    /// The counter now (QueryPerformanceCounter).
    inline uint64_t ClockNow()
    {
        LARGE_INTEGER t;
        QueryPerformanceCounter(&t);
        return static_cast<uint64_t>(t.QuadPart);
    }

    /// Milliseconds of `ticks` of the counter.
    inline double ClockMs(uint64_t ticks)
    {
        static const double perMs = [] {
            LARGE_INTEGER hz;
            QueryPerformanceFrequency(&hz);
            return static_cast<double>(hz.QuadPart) / 1000.0;
        }();
        return static_cast<double>(ticks) / perMs;
    }

    /// One kind of call's minute: how many, their time and the worst.
    struct PassClock
    {
        uint64_t calls = 0, ticks = 0, worst = 0;

        void Add(uint64_t elapsed)
        {
            ++calls;
            ticks += elapsed;
            if (elapsed > worst)
                worst = elapsed;
        }
        double Ms() const { return ClockMs(ticks); }
        double WorstMs() const { return ClockMs(worst); }
        /// The mean in milliseconds a call (0 without calls).
        double MeanMs() const { return calls ? ClockMs(ticks) / static_cast<double>(calls) : 0.0; }
    };

    /// True once a minute: at the first call it starts the minute and says false.
    struct MinuteGate
    {
        uint64_t since = 0;

        bool Due()
        {
            const uint64_t now = GetTickCount64();
            if (!since)
            {
                since = now;
                return false;
            }
            if (now - since < 60000)
                return false;
            since = now;
            return true;
        }
    };
}
