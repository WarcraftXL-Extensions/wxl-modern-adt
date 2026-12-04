// SPDX-License-Identifier: GPL-3.0-or-later
// The hand-placed lights of a retail map (<map>_lgt.wdt) given to the draws of the client's world model scene
// (World::s_m2Scene) as its own point lights (CM2Light), after CM2Scene::SelectLights has chosen the client's: models and
// map object doodads (CM2Model::SetupLighting), map object groups (CWorldScene::RenderMapObjDefGroups), terrain
// (CMapRenderChunk::SetVertexShader), liquids and ground clutter. The client keeps the 4 nearest a draw (3 for terrain).
// Nothing of the client's grid is linked or changed; any other scene is passed through.

#pragma once

#include <cstdint>

class GxNative;

namespace wxl_modern_adt::maplight
{
    /// One active map light packed in world space for native GPU passes (4 float4 rows):
    ///   r0: world position (x, y, z), 4 / attenuationEnd
    ///   r1: live colour (r, g, b) including day curve & flicker, cosInner (0 for point lights)
    ///   r2: constant, linear, quadratic, 0
    ///   r3: spot direction (x, y, z), cosOuter (all 0 for point lights)
    struct WorldLampRows
    {
        float rows[4][4] = {};
    };
    struct Options
    {
        bool on = true;          ///< the extension's Enabled setting
        bool flicker = false;    ///< MapLightFlicker
        bool probe = true;       ///< MapLightProbe: what a draw kept told against the frame before
        /// MapLightTerrainSkipChoice: a chunk's 4 lights not chosen among the map lights (nor probed) inside
        /// the client's SetVertexShader: TerrainLightsVertex lights it by every map light reaching it, never by those 4.
        bool terrainSkipChoice = true;
        /// MapLightCost: the map lights' processor time told part by part once a minute (the draws' lights by kind, the
        /// terrain's program, the service, the colours), each draw's parts read off the time stamp counter.
        bool cost = true;
        /// MapLightChoiceKeep: a draw's map lights chosen once for its sphere and given again while the lights made and their
        /// scale stay (maplight/Kept.hpp), when no client light is left in the draw.
        bool choiceKeep = false;
        /// MapLightTerrainKeep: a chunk's ground box and the map lights reaching it kept for its square, not worked out at
        /// each draw.
        bool terrainKeep = true;
    };

    /// The hook after CM2Scene::SelectLights (the lights given, and counted); once, at start.
    void Install();

    /// Followed live: off gives no light from the next draw, the others apply on the next frame.
    void Configure(const Options& options);

    /// Each world frame (OnWorldRender: only the client raises it, so nothing of the client's is read elsewhere): a new
    /// map's file read and its lights made (kept for the process), colours (intensity, day, flicker) written, the minute's
    /// count told.
    void Update();

    /// Leaving the world: the map's tally told.
    void Leave();

    /// What the map lights' colours are multiplied by now: their intensity (1) times the day (1), 0 with the extension off;
    /// the flicker left out. The volumetric fog lights its volumes by the same lights, curve and scale
    /// (fog/VolumeLightGrid.hpp).
    float ColourScale();

    /// Whether the spot lights are made too (always: the owner validated them).
    bool Spots();

    /// Nearest active map lights (points & spots) within `maxDist` yards of `camera`, sorted closest/brightest first,
    /// packed in world space for native volumetric fog, mist, and water passes.
    uint32_t NearestWorldLamps(const float camera[3], float maxDist, WorldLampRows* out, uint32_t maxCount);

    /// wxl.gxnative v4: uploads active nearby _lgt.wdt lights once per world frame via SetSceneLights
    /// so water_shade, vfog_integrate, and other native passes read NativeFrame::lights BDA without duplicating params.
    void UploadSharedLights();

    /// True when wxl.gxnative v4 SetSceneLights succeeded for the current host frame (attempts once if not yet uploaded).
    bool SharedLightsActive(const GxNative& gx);

    /// The extension stops: no light given any more.
    void Stop();
}
