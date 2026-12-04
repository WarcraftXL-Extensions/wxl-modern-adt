// SPDX-License-Identifier: GPL-3.0-or-later
// The view's end on retail maps: the client's far clip brought down to the scene's RetailViewDistance, and the fog's end ramp
// up to it.
//
// The cut (Wow.exe 3.3.5a 12340): World::s_farClip (0x00CD7748) is the one distance the world is drawn to. World::SetFarClip
// (0x00780800, the farclip CVar's callback through CWorldParam::FarClip 0x0078D780) bounds it (World::ValidateFarClip
// 0x00780770: 183.33 to 1583.33 yards on the newer maps) and marks the terrain's and map objects' pools dirty;
// CGCamera::UpdateCallback (0x00607B00, +0x22 / +0x2A) copies it into the camera's far plane each tick, which
// CSimpleCamera::SetGxProjectionAndView (0x00607CB0) hands to the projection; CWorldScene::Update (0x00795400) makes the cull
// frustum from that projection, which CullChunks (0x00799D40), the map objects' and CullDoodads (0x007987A0) test against;
// World::PrepareAreaOfInterest (0x00780860) loads the chunks within it; CWorldScene::CullHorizonCells (0x007CC0B0) and
// World::CreateHorizonProjection (0x00791170) size the horizon by it. Lowering it needs no loading screen; raising it by more
// than 10 yards at once shows one (World::PrepareUpdate 0x007831A0 +0x152), as when the CVar is raised. World::LoadMap
// (0x00781430) sets it again from the CVar on each map, so it is followed each frame. The CVar and WTF are not written.

#pragma once

namespace wxl_modern_adt::fog::view
{
    /// The view's end fog and the cut on or off (the extension's Enabled setting), followed live. The ramp's start (0.7 of the
    /// view's end), the sky cover and the closed maps (2706) are fixed.
    void Configure(bool enabled);

    /// Each world frame: on a retail map (`retail`), the client's far clip brought to the scene's RetailViewDistance, read from
    /// its fog state (wxl.scene.fog; its default while the state is not there; never above the client's own); elsewhere, or
    /// with it 0, the client's given back.
    void Update(bool retail);

    /// Whether the sky is covered by the view's end colour now (while the client's far clip is cut short:
    /// what the cut opens shows the client's sky dome, its stars at night, through the far walls of an enclosed map).
    bool CoverSky();

    /// Whether the map is one whose sky is never meant to be seen (a cavern), its sky then covered at
    /// every angle while the view's end fog is on, the far clip cut or not.
    bool ClosedMap();

    /// The far clip now and the client's own (for the log).
    void FarClips(float& now, float& client);

    /// The fog's end ramp: the scene fades into the fog's colour from `start` to `end` yards (the far clip now); end 0: none.
    void Ramp(float& start, float& end);
}
