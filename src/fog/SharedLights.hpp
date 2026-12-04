// SPDX-License-Identifier: GPL-3.0-or-later
// The map lights the frame's native passes share (wxl.gxnative version 4): the scene's wxl.maplight SharedLights packed
// (fog/NativeLight.hpp) and uploaded once a frame with SetSceneLights, so the water and the volumetric fog read them from the
// frame block instead of carrying copies in their parameter blocks. Without the service the set uploaded is empty.

#pragma once

namespace wxl { class GxNative; }

namespace wxl_modern_adt::fog
{
    /// Each world frame: the frame's shared lights uploaded when the renderer takes them (version 4) and the host frame is in
    /// progress.
    void UploadSharedLights();

    /// True when the frame's shared lights are uploaded (the upload is attempted now when it has not been this frame).
    bool SharedLightsActive(const wxl::GxNative& gx);

    /// The world is left: the next frame uploads again.
    void ForgetSharedLights();
}
