// SPDX-License-Identifier: GPL-3.0-or-later
// One map light of wxl.maplight in the 48-byte layout the renderer's shared lights take (wxl.gxnative version 4,
// WXL_GxNativeLight; shaders/native/native_frame.hlsli reads it). No client code, no service: the tests link it.

#pragma once

#include "wxl/abi/GxNative.h"
#include "wxl/abi/MapLight.h"

#include <cstdint>

namespace wxl_modern_adt::fog
{
    /// WXL_GxNativeLight::flags (NATIVE_LIGHT_FLAG_*): a spot light, explicit constant and quadratic terms, a spot's
    /// direction pointing down (z under 0).
    inline constexpr uint32_t kNativeLightFlagSpot   = 0x1u;
    inline constexpr uint32_t kNativeLightFlagAtten  = 0x2u;
    inline constexpr uint32_t kNativeLightFlagDirNeg = 0x4u;

    /// One light of wxl.maplight (world positions) in the shared layout: position, radius (the light's reach: 4 / endWindow),
    /// colour, intensity 1, the flags and in `pad` the quadratic term (a float), the spot's direction x and y and its two
    /// cosines (halves); the constant term (a half) in the flags' upper 16 bits. A light is a spot when its direction is not zero.
    WXL_GxNativeLight PackNativeLight(const WXL_MapLightRows& light);
}
