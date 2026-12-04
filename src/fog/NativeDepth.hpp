// SPDX-License-Identifier: GPL-3.0-or-later
// The world's depth range and viewport from the frame block of a renderer that draws the client's GX stream itself
// (wxl.gxnative version 3 GetScene: its terminal reads them where CGWorldFrame::OnWorldRender sets them). The world is drawn
// under its own viewport, whose far depth is not the device's after it; the maths of both ranges is the SDK's
// (wxl/d3d9/WorldDepth.hpp). Kept apart from the client so the tests read it.

#pragma once

namespace wxl_modern_adt::fog::native_depth
{
    /// The world's depth range and viewport from a frame block: `viewport` the GX viewport x_l, x_h, y_l, y_h (0..1, y from
    /// the bottom), z_l, z_h. The window `uv` as the fog's programs take it (v down): u0, v0, u1, v1. False (left as they are)
    /// when they make no range.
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
}
