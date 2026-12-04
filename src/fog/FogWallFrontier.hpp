// SPDX-License-Identifier: GPL-3.0-or-later
// The maps' frontiers as the server's boundary file gives them (map_boundary.json, version 1, written by the server's own
// tool from light.db2 and its input: one source for the server, which sends the player back past a shape's radius plus its
// margin, and for the fog wall; read as it is, never worked out again here):
//
//   {"version":1,"maps":[{"map":2863,"shapes":[{"id":0,"shape":"circle","center":[x,y],"fade_radius":r0,"radius":r,
//     "teleport_margin":m,"source_light":15200,"teleport":286301,"points":[]}]}]}
//
// World coordinates as the server's (x north, y west), the client's world axes; 2D, z ignored. A shape is a "circle" (centre,
// radius) or a "polygon" (points [[x, y], ...], closed implicitly); a map's shapes are joined. A map without shapes has no
// wall. Apart from the client so the tests read it.

#pragma once

#include "fog/FogWallShape.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace wxl_modern_adt::fog::wall
{
    struct MapFrontier
    {
        int32_t mapId = -1;
        Shape shape;
        /// Per shape, for the log: its id, its fade radius (where its light starts to fade: indicative) and its margin.
        struct Note
        {
            int32_t id = 0;
            float fadeRadius = 0.0f, teleportMargin = 0.0f;
            uint32_t sourceLight = 0;
        };
        std::vector<Note> notes;
    };

    /// The file's maps; false, with `error`, when it is not a version 1 boundary file (nothing kept then).
    bool ParseBoundary(std::string_view text, std::vector<MapFrontier>& out, std::string& error);
}
