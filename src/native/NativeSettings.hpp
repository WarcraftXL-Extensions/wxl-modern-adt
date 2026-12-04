// SPDX-License-Identifier: GPL-3.0-or-later
// The settings of the native path as a whole: its master switch and the readers it installs (texture blobs, minimap names,
// blend meshes). Each setting says in its documentation whether a change is followed at once or takes effect on the next launch.

#pragma once

#include <wxl/Annotate.hpp>

struct WXL_SETTINGS("ModernAdt") ModernAdtNativeSettings
{
    /// Read terrain files of newer clients natively. Off: every group below is off.
    WXL_SETTING() bool Enabled = true;
    /// A map's texture blob (<map>.tex) of newer clients, whose textures are named by FileDataID: laid with names the
    /// client's hash can key (read as the client reads it, it crashes the unload of the map).
    WXL_SETTING() bool TextureBlobs = true;
    /// Blend meshes of newer tiles (MBMH, drawn by their chunks' MCBB): the base of a placed map object faded into the
    /// terrain under it, lit and fogged as that terrain. A reconstruction, not a newer client's own draw; followed live.
    WXL_SETTING() bool BlendMeshes = false;
    /// A second minimap translate table read beside the client's (Textures\Minimap\Extra\md5translate.trs): the minimap
    /// tiles a newer map's export brings, found by the client's own lookup.
    WXL_SETTING() bool Minimap = true;
};
