// SPDX-License-Identifier: GPL-3.0-or-later
// The extension's default-pool objects released (see DeviceRelease.hpp).

#include "DeviceRelease.hpp"

#include "fog/RetailFog.hpp"
#include "grade/GradePass.hpp"
#include "water/RetailWater.hpp"

#include "wxl/Log.hpp"

#include <cstdint>
#include <string>

namespace wxl_modern_adt
{
    namespace
    {
        std::string Alive()
        {
            std::string out;
            fog::AliveDefault(out);
            water::AliveDefault(out);
            grade::AliveDefault(out);
            return out.empty() ? "nothing" : out;
        }
    }

    void ReleaseDefault(const char* when)
    {
        static uint32_t s_calls = 0;
        ++s_calls;
        const std::string before = Alive();
        grade::DeviceLost();
        water::DeviceLost();
        fog::DeviceLost();
        const std::string after = Alive();
        // Every call that leaves something alive (the Reset after would fail); else the first 16, then every power of two.
        if (after != "nothing")
            wxl::Log::Warn("device objects: {} (call {}): were alive: {}; still alive: {} (the Reset after fails while they are)", when,
                           s_calls, before, after);
        else if (s_calls <= 16 || (s_calls & (s_calls - 1)) == 0)
            wxl::Log::Info("device objects: {} (call {}): were alive: {}; still alive: nothing", when, s_calls, before);
    }
}
