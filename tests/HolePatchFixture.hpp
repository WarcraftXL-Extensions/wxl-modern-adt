// SPDX-License-Identifier: GPL-3.0-or-later
// The client's per-cell hole tests patched in the mapped Wow.exe as the extension patches them, or given back.

#pragma once

namespace test
{
    /// Writes every window's detour (on) or its own bytes (off) into the mapped client (native/HolePatches.hpp). False,
    /// nothing written, when a window holds neither (another build).
    bool PatchHoles(bool on);

    /// `run()` on the patched client, the client then given its own bytes back.
    template <class F>
    auto Patched(F&& run)
    {
        PatchHoles(true);
        auto result = run();
        PatchHoles(false);
        return result;
    }
}
