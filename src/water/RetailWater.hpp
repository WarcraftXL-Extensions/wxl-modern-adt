// SPDX-License-Identifier: GPL-3.0-or-later
// The retail water (procwaterabove) drawn by the client's own water materials with the extension's programs.
//
// The client's water (Liquid::CMaterialWater and CMaterialWaterNoSpec) keeps every state, texture, constant and its
// draw call; for the length of its Draw its vertex and pixel programs (the globals its Draw binds) are ours
// (programs/RetailWater.hlsl), the scene under the water (a copy of the colour taken at the first liquid pass of the
// liquid pass, and wxl-modern-scene's depth) is bound beside its textures, and our pixel rows hold the type's and the light's
// numbers. When the scene is not there (no wxl-modern-scene, multisampling, no INTZ), when a program is refused or the
// light has no state, the client's water draws as before; each reason is told once.

#pragma once

#include <string>

#include <cstdint>

namespace wxl_modern_adt::water
{
    /// On or off (the extension's Enabled setting); followed live. The retail water, its surface liquids (LiquidMaterial 13
    /// procfel, 14 procswamp), the screen reflection (a march of 10 steps) and the BC5 normal maps are always on.
    void Configure(bool on);

    /// Under a renderer that draws the client's GX stream itself (wxl.gxnative v3), enables the native water passes
    /// (RetailWaterNative). Direct3D 9 is not touched. Followed live.
    void ConfigureNative(bool on);

    /// True while a native-water liquid mesh draw is active and must write surface depth only (DepthWrite=1, ColorWrite=0).
    bool NativeDepthOnly();

    /// Called immediately after Liquid::CRenderer::Flush returns for `pass` (1: transparent liquids) to shade native water.
    void FlushAfter(int pass);

    /// Attaches the two water Draws (once; passes straight on while off).
    void Install();

    /// The world pass starts: the device the copy is made on.
    void WorldRender(void* device);

    /// A liquid pass (0 the client's opaque liquids, before the models; 1 its transparent ones, after the opaque models) is
    /// about to draw: the colour the scene holds then is copied, once a pass.
    void LiquidPass(int pass);

    /// The copy lives in the default pool: released before the client resets its device.
    void DeviceLost();
    /// The names of its default-pool objects alive now (the copy), appended to `out`.
    void AliveDefault(std::string& out);
}
