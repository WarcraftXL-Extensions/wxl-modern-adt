// SPDX-License-Identifier: GPL-3.0-or-later
// The depth range the world is drawn with, against the one on the device after it. CGWorldFrame::OnWorldRender
// (0x004F8EA0) draws the world under its own viewport: GxXformSetViewport (0x00681F60) with the outer viewport's zMin and,
// for zMax, the float at 0x00ADEEE4 (0.94 in the stock client, loaded at 0x004F9019). It puts the outer viewport back
// (GxXformSetViewport at 0x004F9279, from GxXformViewport's copy at 0x004F8FD2) just before FFX::DoPass (0x004F9281), and
// OnWorldSceneEnd comes after OnWorldRender returns: a pass written there that reads the device's viewport finds the outer
// one (0..1), not the world's (0..0.94). The window's depth holds what the world wrote under 0..0.94: linearised with 0..1,
// every point of the world reads at most -projA / (0.94 - projB) yards away (3.3 yards with the client's 0.2 near plane), and
// only the sky (the cleared 1.0) reads far. Kept apart from the client so the tests read it.

#pragma once

#include <cstdint>

namespace wxl_modern_adt::fog::world_depth
{
    /// The client's far depth of the world's viewport (CGWorldFrame::OnWorldRender 0x004F9019: fld dword ptr [0x00ADEEE4]).
    inline constexpr uintptr_t kWorldZMaxAddress = 0x00ADEEE4;
    /// Its value in the stock client (bytes D7 A3 70 3F).
    inline constexpr float kStockWorldZMax = 0.94f;

    /// The world's depth range from the device's zMin (the outer viewport's, which the world keeps) and the client's far depth
    /// of the world (kWorldZMaxAddress). False (left as they are) when they make no range.
    inline bool WorldRange(float deviceZMin, float worldZMax, float& zMin, float& zMax)
    {
        if (!(worldZMax > deviceZMin) || !(worldZMax <= 1.0f) || !(deviceZMin >= 0.0f))
            return false;
        zMin = deviceZMin;
        zMax = worldZMax;
        return true;
    }

    /// The world's depth range and viewport from a frame block (wxl.gxnative version 3 GetScene: the renderer's
    /// terminal reads them where CGWorldFrame::OnWorldRender sets them): `viewport` the GX viewport x_l, x_h, y_l, y_h (0..1,
    /// y from the bottom), z_l, z_h. The window `uv` as the fog's programs take it (v down): u0, v0, u1, v1. False (left as
    /// they are) when they make no range.
    inline bool RangeOfBlock(const float (&viewport)[6], float& zMin, float& zMax, float (&uv)[4])
    {
        if (!(viewport[5] > viewport[4]) || !(viewport[5] <= 1.0f) || !(viewport[4] >= 0.0f))
            return false;
        if (!(viewport[1] > viewport[0]) || !(viewport[3] > viewport[2]))
            return false;
        zMin = viewport[4];
        zMax = viewport[5];
        uv[0] = viewport[0];
        uv[1] = 1.0f - viewport[3];
        uv[2] = viewport[1];
        uv[3] = 1.0f - viewport[2];
        return true;
    }

    /// What the window's depth holds for a point `z` yards along the view axis drawn under the viewport's zMin..zMax, with the
    /// projection's terms (SceneApi.h: projA = m[14], projB = m[10]; Direct3D's z/w = projB + projA / z).
    inline float RawOf(float z, float zMin, float zMax, float projA, float projB)
    {
        return zMin + (projB + projA / z) * (zMax - zMin);
    }

    /// The view depth (yards) the native programs read at a raw depth (vfog_apply.hlsl ViewDepth); `sky` when
    /// d reaches 1 (0.99999 as the programs).
    inline float ViewDepth(float raw, float zMin, float zMax, float projA, float projB, float sky)
    {
        const float d = (raw - zMin) / (zMax - zMin);
        return d < 0.99999f ? projA / (d - projB) : sky;
    }
}
