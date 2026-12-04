// SPDX-License-Identifier: GPL-3.0-or-later
// The hand-placed lights of a retail map given to the draws of the world's model scene as the client's own point lights.
//
// The client's scene (Wow.exe 12340): CM2Scene::SelectLights (0x0081E400) adds to a draw's CM2Lighting every light of
// m_lightList (+0x20), then every point light of the 64 x 64 grid m_lightGrid (+0x24) in the cells the draw's sphere
// covers (each side widened by half a cell, & 63); CM2Lighting::AddLight (0x00834F60) keeps the 4 nearest the sphere's
// centre (m_lights +0x84, m_lightDist +0x94, m_lightCount +0xA4), visible (+0x60) point lights (type +0x08 == 1) only.
// Who asks the world's scene (World::s_m2Scene, 0x00CD754C): CM2Model::SetupLighting (0x00831AF0: every model, map and map
// object doodads included, before their own callback, CMapDoodadDef::SelectLights 0x007C1150, adds the sun),
// CWorldScene::RenderMapObjDefGroups (0x007964A0: each map object group, its sphere +0x3C, then
// CMapObjDefGroup::SelectLights 0x007B3F30 adds the sun; the lights reach the programs through CWorldScene::SetupLighting
// 0x007A9160, c17-c27, the group's program picked by their count, 0x007A84D0), CMapRenderChunk::SetVertexShader
// (0x007D0050: the terrain, its 3 nearest at c28-c36), the detail doodads (0x007984A0) and the liquids (0x007D4F40).
//
// Nothing of the client's is linked or changed: after SelectLights has made its choice for a draw of the world's scene
// (another scene, a model frame's, is passed through untouched), this extension's lights in the same cells (its own grid,
// not wrapped) are offered to the same CM2Lighting::AddLight (MapLightSelect off), or the draw's 4 places are filled again
// by this extension's own choice (MapLightSelect on, maplight/MapLights.hpp: every light whose reach touches the draw, the
// most it gives the draw first). The client's own point lights whose colour is black (they add nothing to a vertex) are
// given up first, so they do not hold the 4 places. A map's lights are never freed: a model's CM2Lighting keeps pointers
// to the lights it was given until it is lit again.
//
// The client's model lights (a CM2Model's M2 lights, CM2Light with a scene) are offered by SelectLights only when their
// model was animated this frame (0x0081E53F: light +0x04 against the scene's m_frameStamp +0x14, else SetVisible(0)
// unlinks it); only CM2Model::AnimateST (0x00828A00) stamps them, for the models of the scene's animate list, and
// CWorldScene::CullDoodads (0x007987A0) puts a doodad there only when it is in the view's frustum and not occluded (or
// within 10 yards of the camera, or with static flag 0x400). So a doodad turned out of view takes its light from every
// draw near it, and gives its place to another light: what a draw is lit by follows the camera's direction.
// MapLightDropModelLights leaves them out of the world's draws on a map with map lights (not confirmed: that retail lights its
// maps by <map>_lgt.wdt and not by its doodads' M2 lights).

#include "maplight/play/MapLightScene.hpp"
#include "maplight/play/MapLightSceneShared.hpp"

#include "wxl/Log.hpp"
#include "wxl/offsets/CM2Model.hpp"
#include "wxl/offsets/CM2Scene.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"

#include <intrin.h>

namespace wxl_modern_adt::maplight
{
    using namespace detail;

    namespace detail
    {
        Options g_options;
        bool g_rebuild = false;
        uint32_t g_generation = 0; ///< wxl.maplight: raised at each Build
        uint32_t g_frame = 0; ///< world frames (Update): when a kept answer was last used
    }

    namespace
    {
        bool g_configured = false;
        bool g_hooked = false;
    }

    void Install()
    {
        g_hooked = g_select.Attach("CM2Scene::SelectLights (map lights)", off::CM2Scene::SelectLights, &SelectLights);
        if (!g_hooked)
            wxl::Log::Warn("map lights: CM2Scene::SelectLights not hooked: no map lights");
        if (!g_setVertexShader.Attach("CMapRenderChunk::SetVertexShader (map lights)", off::CMapRenderChunk::SetVertexShader,
                                      &SetVertexShader))
            wxl::Log::Warn("map lights: CMapRenderChunk::SetVertexShader not hooked: the terrain keeps the client's program "
                           "and the probe cannot tell its chunks");
        wxl::Log::Info("map lights: service wxl.maplight v{} {}", WXL_MAPLIGHT_API_VERSION,
                       wxl::Publish<MapLight>(&g_api) ? "published" : "not published");
        if (!g_setupLighting.Attach("CM2Model::SetupLighting (map lights kind)", off::CM2Model::SetupLighting, &SetupLighting))
            wxl::Log::Warn("map lights: CM2Model::SetupLighting not hooked: models told by the stack only");
        if (!g_renderGroups.Attach("CWorldScene::RenderMapObjDefGroups (map lights kind)", off::CWorldScene::RenderMapObjDefGroups,
                                   &RenderGroups))
            wxl::Log::Warn("map lights: CWorldScene::RenderMapObjDefGroups not hooked: groups told by the stack only");
    }

    void Configure(const Options& options)
    {
        const bool told = g_configured && options.probe == g_options.probe;
        if (g_configured && options.terrainSkipChoice != g_options.terrainSkipChoice)
            wxl::Log::Info("map lights terrain: MapLightTerrainSkipChoice {} -> {} (a chunk's 4 lights {})", g_options.terrainSkipChoice ? "on" : "off",
                           options.terrainSkipChoice ? "on" : "off",
                           options.terrainSkipChoice ? "not chosen among the map lights: TerrainLightsVertex reads every one reaching it"
                                                     : "chosen among the map lights, as for the other draws");
        if (!g_configured || options.cost != g_options.cost || options.choiceKeep != g_options.choiceKeep ||
            options.terrainKeep != g_options.terrainKeep)
            wxl::Log::Info("map lights cost: MapLightCost {} (the map lights' processor time by part, a line a minute{}); "
                           "MapLightChoiceKeep {} (a draw's map lights {}); MapLightTerrainKeep {} (a chunk's ground box and the "
                           "lights reaching it {})",
                           options.cost ? "on" : "off",
                           options.cost && !options.choiceKeep ? ", and what keeping the draws' choices would do" : "",
                           options.choiceKeep ? "on" : "off",
                           options.choiceKeep ? "chosen once for its sphere and given again while the lights made and their scale "
                                                "stay, when no client light is left in the draw; one kept choice in 256 chosen "
                                                "again and compared"
                                              : "chosen again at each draw",
                           options.terrainKeep ? "on" : "off",
                           options.terrainKeep ? "kept for its square, one in 256 worked out again and compared; the rows still "
                                                 "written each draw, with the frame's camera and colours"
                                               : "worked out at each draw");
        g_scaleKnown = false;
        g_configured = true;
        g_options = options;
        if (!told)
            wxl::Log::Info("map lights: a draw's lights chosen by what each gives the draw, every map light reaching it offered; the "
                           "client's model lights left out of the world's draws on a map with map lights; probe {} (MapLightProbe); "
                           "terrain lit by every map light reaching a chunk, up to 32 (TerrainLightsVertex)",
                           options.probe ? "on" : "off");
        if (!options.probe)
            ForgetDraws();
    }

    void Update()
    {
        if (!g_hooked)
            return;
        if (!stock::MapActive())
        {
            if (g_map.loaded)
            {
                TellMap();
                g_active = nullptr;
                g_map = Map{};
            }
            return;
        }
        const char* name = stock::MapName();
        if (!g_map.loaded || g_map.name != name)
            LoadMap(name);
        else if (g_rebuild)
            Build();
        ++g_frame;
        ++g_cost.frames;
        if (g_options.on && g_active) {
            const uint64_t start = g_options.cost ? __rdtsc() : 0;
            if (Colours(*g_active))
                ++g_cost.colourFrames;
            if (g_options.cost)
                g_cost.colours += __rdtsc() - start;
        }
        TellMinute();
        TellTerrainMinute();
    }

    void Leave()
    {
        TellMap();
        g_map.told = false; // the same map entered again is told again when left
        g_mapCount = {};
        g_sharedHostFrame = ~0u;
        g_sharedWorldFrame = ~0u;
        g_sharedOk = false;
    }

    void Stop()
    {
        g_active = nullptr;
        g_sharedHostFrame = ~0u;
        g_sharedWorldFrame = ~0u;
        g_sharedOk = false;
    }
}
