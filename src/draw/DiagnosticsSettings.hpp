// SPDX-License-Identifier: GPL-3.0-or-later
// The diagnostics of the terrain draw: both are off by default.

#pragma once

#include <wxl/Annotate.hpp>

struct WXL_SETTINGS("ModernAdt") ModernAdtDiagnosticsSettings
{
    /// A terrain chunk without buffers of its own (drawn through the device's stream buffers, its vertices and indices made
    /// again at each draw) has them made in ordinary memory, then copied whole into the device's buffers (the same bytes),
    /// instead of written field by field into the driver's memory. On at start: followed live after, the line "terrain buffers"
    /// counts each minute the chunks streamed and their time. Off at start: nothing hooked, nothing measured.
    WXL_SETTING() bool TerrainStreamScratch = false;
    /// The log, once a minute ("terrain stats"), from one frame in eight: the processor time of the terrain's single pass,
    /// a chunk's part by part (its setup: layers, lighting, the lights chosen with the map lights' links, the device's
    /// lights and fog; its draw: the vertex program with TerrainLightsVertex, the device's draw, its constants and states).
    /// Nothing drawn changes; its links cost a little on every frame (estimated under 0.1 ms). Read at start. A diagnostic: off
    /// by default.
    WXL_SETTING() bool TerrainStats = false;
};
