// SPDX-License-Identifier: GPL-3.0-or-later
// The newer client's fog on retail maps: the height fog and the fog volumes (see RetailFogModel.hpp for the formulas).
//
// How it is drawn. The 3.3.5 client fogs every batch in its vertex program (a ramp of the view depth, one colour), so the
// retail fog, whose colour turns with the height, the distance and the sun, cannot go into its programs (the models' and
// map objects' are other extensions'). It is one full-screen pass over wxl.scene's depth at the moment the opaque world is
// drawn and nothing transparent yet: the client's second liquid pass (CGWorldFrame::OnWorldRender 0x004F8EA0: models'
// Draw(0) and the detail doodads, then 0x00790A80). Until then the client's fog is taken off what it draws, so nothing is
// fogged twice: the fog row of the terrain's vertex program (CMapRenderChunk::s_vertexShaderConsts c12, filled by
// InitializeVertexShaderConstants 0x007CFBE0) and of the models' and map objects' (CShaderEffect::s_fogParams, c30, filled
// by SetFogParams 0x00873210 and sent by SetFogEnabled) made (0, 1, 1, 0), fog = 1; the opaque liquids (liquid pass 0) drawn
// with the sky's fog pushed past the far clip. After the pass the client's fog is back: everything transparent (water,
// particles, transparent models) is fogged by the client at its own depth, with the client's ramp fitted to the retail
// curve (FogCalibration); nothing transparent is fogged by the depth behind it. The fog volumes are drawn right after, at
// the same moment, before the water's copy of the scene (RetailWater), so the water refracts both.
//
// Only where the client's own fog is the sky's (no scripted override, not under a liquid, not in a map object's fog), the
// light is a retail set read from the retail tables, and wxl.scene's depth is there; otherwise the client's fog, told once.

#pragma once

#include "fog/RetailFogModel.hpp"

#include <string>

#include <cstdint>

namespace wxl_modern_adt::fog
{
    /// This frame's evaluated height fog record (including fog styles), when valid; false otherwise.
    bool LastFogRecord(FogRecord& out);
    /// The height fog and the fog volumes (both on with the extension's Enabled setting), and the late draws (RetailFogLateDraws,
    /// RetailFogLateDrawsMask); followed live. The unfogged draws always take the retail fog.
    void Configure(bool on, bool lateDraws, int lateMask);

    /// The last light state at the camera held where wxl.light has none (RetailFogHoldLight). Followed live.
    void ConfigureHold(bool hold);

    /// FogHeightCoefficients all 0 read as the line, not literally (RetailFogLinearHeightCurve). Followed live.
    void ConfigureHeightCurve(bool linear);

    /// Under a renderer that draws the GX stream itself (wxl.gxnative), the height fog as its native pass
    /// "wxl-modern-adt/fog" (RetailFogNative); off: the client's fog there. Followed live.
    void ConfigureNative(bool on);

    /// The interceptors (once).
    void Install();

    /// The world pass starts: whether this frame's opaque world is drawn without the client's fog.
    void WorldRender(void* device);

    /// A liquid pass is about to draw (OnLiquidRender, before the retail water's copy): at the second, the passes.
    void LiquidPass(int pass);

    /// The world's scene is drawn, its camera still on the device (OnWorldSceneEnd): the view rows the fog wall marches with.
    void WorldSceneEnd();

    /// The world is drawn: a frame that had no second liquid pass is fogged now (without the volumes).
    void WorldRenderEnd(void* device);

    /// The device is lost or about to be released: the state block goes.
    void DeviceLost();
    /// The names of the fog's default-pool objects alive now (the height fog's and the volumetric fog's), appended to `out`.
    void AliveDefault(std::string& out);
}
