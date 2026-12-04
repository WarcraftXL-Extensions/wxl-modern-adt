// SPDX-License-Identifier: GPL-3.0-or-later
// The settings of the retail map lights (_lgt.wdt). Followed live.

#pragma once

#include <wxl/Annotate.hpp>

struct WXL_SETTINGS("ModernAdt") ModernAdtMapLightSettings
{
    /// The map lights with an animation (MLTA: sine, noise, noise step) flicker; how strong and how fast are chosen values.
    /// Followed live.
    WXL_SETTING() bool MapLightFlicker = true;
    /// The log tells, each minute, the draws whose lights changed from one frame to the next with the same sphere, and at
    /// most one a second near the camera with its lights before and after (map lights probe). Followed live. A diagnostic:
    /// off by default.
    WXL_SETTING() bool MapLightProbe = false;
    /// A terrain chunk's 4 lights are not chosen among the map lights (nor probed) inside the client's
    /// SetVertexShader: TerrainLightsVertex lights the chunk by every map light reaching it from its own rows and never reads
    /// those 4 (the choice cost some 5 us a chunk, 0.4 to 0.9 ms a frame in the city). The same picture. Off: chosen as for
    /// the other draws. Followed live.
    WXL_SETTING() bool MapLightTerrainSkipChoice = true;
    /// The map lights' processor time told part by part once a minute ("map lights cost:"): the lights chosen for the draws
    /// after the client's CM2Scene::SelectLights by kind of draw (the client's function, our choice, our counts), the
    /// terrain's program, the wxl.maplight service and the lights' colours, in ms a frame; with MapLightChoiceKeep off, what
    /// keeping the draws' choices would do (the draws whose sphere was kept, and whether the kept choice was the same).
    /// Each draw's parts are read off the processor's time stamp counter. Nothing drawn changes. Followed live.
    WXL_SETTING() bool MapLightCost = true;
    /// A draw's map lights chosen once for its sphere and given again at the next draws of the very same
    /// sphere, while the map's lights and their scale (the day) stay and no light of the client's is
    /// left in the draw: the choice depends on nothing else. One kept choice in 256 is chosen again and compared, the log
    /// counts those differing ("map lights cost: MapLightChoiceKeep"). The same picture. Off: chosen again at each draw.
    /// Followed live.
    WXL_SETTING() bool MapLightChoiceKeep = false;
    /// A chunk's ground box (the least and greatest of its 145 heights) and the map lights reaching
    /// it kept for the chunk's square instead of worked out at each draw (3.5 of a chunk's 4.4 us in the city); the rows
    /// are still written each draw with the frame's camera and colours. A chunk reached by more lights than the program
    /// reads is never kept, and one kept chunk in 256 is worked out again and compared ("map lights terrain: the processor
    /// time"). The same picture. Off: worked out at each draw. Followed live.
    WXL_SETTING() bool MapLightTerrainKeep = true;
};
