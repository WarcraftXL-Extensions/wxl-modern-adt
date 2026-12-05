// SPDX-License-Identifier: GPL-3.0-or-later
// The setting of the retail water's native passes. Followed live.

#pragma once

#include <wxl/Annotate.hpp>

struct WXL_SETTINGS("ModernAdt") ModernAdtWaterSettings
{
    /// Under a renderer that draws the client's GX stream itself (wxl.gxnative v3), the retail water drawn by native passes
    /// (shaders/water_*.spv beside the DLL): pre-water seabed depth capture, depth-only liquid mesh draws, then full-screen
    /// retail water shading (dual-layer waves, depth-checked refraction, SSR + live sky dome, foam, height fog). Off: the
    /// client's own water there. Direct3D 9 is not touched. Followed live; lines "retail water (native)".
    /// Off by default; the native programs (.spv files) are built whenever the build finds DXC (-DWXL_NATIVE_PROGRAMS=OFF: not built).
    WXL_SETTING() bool RetailWaterNative = false;
};
