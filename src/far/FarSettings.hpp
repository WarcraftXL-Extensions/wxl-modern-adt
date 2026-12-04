// SPDX-License-Identifier: GPL-3.0-or-later
// The settings of the far path: a split tile's doodads made when the client could draw them and freed again behind the
// camera, and the far map objects on the horizon. Read at start: a change takes effect on the next launch.

#pragma once

#include <wxl/Annotate.hpp>

struct WXL_SETTINGS("ModernAdt") ModernAdtFarSettings
{
    /// A split tile's doodads made only once the client could draw them: within their size's draw distance (as the
    /// client sorts them, environmentDetail followed) plus FarCreateMargin, told by the tile's far file (_obj1) before
    /// any model loads; the same doodads drawn, fewer placements and models held. Off: all made with their chunk.
    WXL_SETTING() bool FarCreate = true;
    /// Yards added to a doodad's draw distance before it is made: its model has that long to load.
    WXL_SETTING(range(50, 1000)) int FarCreateMargin = 150;
    /// Doodads made at most each frame as they come in reach (the loading screen makes all those in reach at once).
    WXL_SETTING(range(16, 100000)) int FarCreatePerFrame = 256;
    /// With FarCreate: a doodad freed again (the client's own way) once its chunk has been far behind it, past its draw
    /// distance plus FarFreeMargin, for FarFreeAfter seconds; never within 300 yd of the camera or the player.
    WXL_SETTING() bool FarFree = true;
    /// Seconds a doodad stays past its distance before it is freed.
    WXL_SETTING(range(1, 120)) int FarFreeAfter = 5;
    /// Yards past its making distance before a doodad may be freed (it is made again on the way back).
    WXL_SETTING(range(25, 1000)) int FarFreeMargin = 100;
    /// Far map objects of a split tile's _obj1 on the horizon past the far clip, as the client draws the low-detail
    /// file's (silhouettes), each placement once; only map objects with LOD levels, drawn at their coarsest by the map
    /// object extension. Off until that extension draws the horizon.
    WXL_SETTING() bool FarHorizon = false;
    /// A far map object joins the horizon when its radius is at least this many thousandths of its distance.
    WXL_SETTING(range(5, 200)) int FarHorizonRatio = 30;
    /// Far map objects on the horizon at most.
    WXL_SETTING(range(16, 4096)) int FarHorizonMaxPlacements = 512;
    /// Far map objects behind the map's occlusion heights (<map>_occ.wdt, when the map has one) left off the horizon.
    WXL_SETTING() bool FarHorizonOcclusion = true;
};
