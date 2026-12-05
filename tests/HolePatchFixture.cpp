// SPDX-License-Identifier: GPL-3.0-or-later
// The client's per-cell hole tests patched in the mapped Wow.exe: the extension's windows and detours, written here
// through the page protection instead of the core.

#include <windows.h>

#include "HolePatchFixture.hpp"
#include "native/HolePatches.hpp"

#include <cstring>

namespace test
{
    bool PatchHoles(bool on)
    {
        namespace holes = wxl_modern_adt::native::holes;
        static const auto sites = holes::Sites();
        for (const holes::Site& site : sites)
        {
            const void* at = reinterpret_cast<const void*>(site.address);
            if (std::memcmp(at, site.expected.data(), holes::kWindow) != 0 && std::memcmp(at, site.detour.data(), holes::kWindow) != 0)
                return false;
        }
        for (const holes::Site& site : sites)
        {
            void* at = reinterpret_cast<void*>(site.address);
            DWORD old = 0;
            VirtualProtect(at, holes::kWindow, PAGE_EXECUTE_READWRITE, &old);
            std::memcpy(at, (on ? site.detour : site.expected).data(), holes::kWindow);
            VirtualProtect(at, holes::kWindow, old, &old);
        }
        FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
        return true;
    }
}
