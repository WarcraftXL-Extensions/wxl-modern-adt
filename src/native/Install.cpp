// SPDX-License-Identifier: GPL-3.0-or-later
// The client's terrain functions replaced whole by the native ones, group by group (low_level).

#include "native/Install.hpp"
#include "bind/MinimapNames.hpp"

#include "bind/LayerSide.hpp"
#include "draw/StreamScratch.hpp"
#include "draw/TerrainStats.hpp"
#include "draw/BlendMeshes.hpp"
#include "draw/PassClock.hpp"
#include "draw/Heights.hpp"
#include "draw/LayerPass.hpp"
#include "draw/Programs.hpp"
#include "native/FarCreate.hpp"
#include "native/FarHorizon.hpp"
#include "native/MapObjDefs.hpp"
#include "native/Natives.hpp"
#include "native/SplitReads.hpp"
#include "ao/NativeAo.hpp"
#include "water/RetailWater.hpp"
#include "fog/RetailFog.hpp"
#include "fog/ViewDistance.hpp"
#include "fog/VolumeFog.hpp"
#include "fog/FogWall.hpp"
#include "fog/SunShafts.hpp"
#include "sound/play/SoundEmitters.hpp"
#include "effects/WaterEffects.hpp"

#include "wxl/Hook.hpp"
#include "wxl/Log.hpp"
#include "wxl/offsets/CDetailDoodadData.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapArea.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/CMapLowDetail.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/CTextureBlob.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/Liquid.hpp"
#include "wxl/offsets/free/L.hpp"

namespace wxl_modern_adt
{
    namespace
    {
        void __cdecl FreeRenderChunk(void* renderChunk);
        void __cdecl FreeArea(void* area);
        void __cdecl Unload();
        void __fastcall PurgeArea(gen::CMapArea* area, void* edx);
        void __cdecl PreUpdateAreas(uint32_t addToScene);
        void __fastcall PurgeChunk(gen::CMapChunk* chunk, void* edx);
        void __fastcall CullHorizonAreas(gen::CMapLowDetail* self, void* edx, const gen::C3Vector* position);

        // The extra layers' slots and the split tiles' state follow the client's render chunks, areas and maps
        // (observed, then passed on).
        wxl::Hook<decltype(&FreeRenderChunk)> g_freeRenderChunk;
        wxl::Hook<decltype(&FreeArea)> g_freeArea;
        wxl::Hook<decltype(&Unload)> g_unload;
        wxl::Hook<decltype(&PurgeArea)> g_purgeArea;
        wxl::Hook<decltype(&PreUpdateAreas)> g_preUpdateAreas;
        wxl::Hook<decltype(&PurgeChunk)> g_purgeChunk;
        wxl::Hook<decltype(&CullHorizonAreas)> g_cullHorizonAreas;
        bool g_releaseLayers = false;

        // The client's minimap names (its translate table), then a second table beside it.
        wxl::Hook<void(__cdecl*)()> g_loadMinimapNames;
        void __cdecl LoadMinimapNames()
        {
            bind::LoadMinimapNames(+[] { g_loadMinimapNames(); },
                                   reinterpret_cast<const char**>(static_cast<uintptr_t>(bind::kMinimapFolder)));
        }

        void __cdecl FreeRenderChunk(void* renderChunk)
        {
            bind::ReleaseRenderChunk(renderChunk);
            g_freeRenderChunk(renderChunk);
        }

        void __cdecl FreeArea(void* area)
        {
            if (g_releaseLayers)
                bind::ReleaseArea(area);
            g_freeArea(area);
            native::ReleaseTileParts(area);
        }

        /// A split tile's reads in flight end before the client's Purge (which then finds none to cancel).
        void __fastcall PurgeArea(gen::CMapArea* area, void* edx)
        {
            native::CancelTileParts(area);
            g_purgeArea(area, edx);
        }

        void __cdecl Unload()
        {
            native::SplitSummary();
            if (native::g_far.create)
                native::FarMapEnd();
            native::HorizonMapEnd();
            if (g_releaseLayers)
                bind::ReleaseAll();
            g_unload();
        }

        /// The far pass's processor time (FarPass and HorizonPrepare), in the world and at the loading screen apart, and the
        /// doodads it made and freed, told once a minute ("far pass:"; it ran each frame untimed before).
        struct FarMinute
        {
            draw::PassClock world, loading;
            uint64_t promoted = 0, freed = 0;   ///< the far counters at the minute's start
        } g_farMinute;
        draw::MinuteGate g_farGate;

        void TellFarMinute()
        {
            const distance::Counters& c = native::FarCounters();
            // The counters start again at each map's end: a smaller value is this map's whole.
            const uint64_t promoted = c.promoted >= g_farMinute.promoted ? c.promoted - g_farMinute.promoted : c.promoted;
            const uint64_t freed = c.freed >= g_farMinute.freed ? c.freed - g_farMinute.freed : c.freed;
            const FarMinute m = g_farMinute;
            g_farMinute = {};
            g_farMinute.promoted = c.promoted, g_farMinute.freed = c.freed;
            if (!m.world.calls && !m.loading.calls)
                return;
            wxl::Log::Info("far pass: last minute: {} passes in the world, {:.4f} ms each (worst {:.3f}, {:.1f} ms in the minute); {} at "
                           "the loading screen, {:.4f} ms each (worst {:.3f}); {} waiting doodads made, {} freed again; {} waiting now "
                           "(FarCreate {}, FarHorizon {})",
                           m.world.calls, m.world.MeanMs(), m.world.WorstMs(), m.world.Ms(), m.loading.calls, m.loading.MeanMs(),
                           m.loading.WorstMs(), promoted, freed, c.waiting, native::g_far.create ? "on" : "off",
                           native::g_horizon.on ? "on" : "off");
        }

        /// The client's areas and chunks updated (each frame, and each pass of the loading screen): the far doodads now
        /// in reach made before the client prepares its doodads.
        void __cdecl PreUpdateAreas(uint32_t addToScene)
        {
            g_preUpdateAreas(addToScene);
            const bool loading = *reinterpret_cast<const int32_t*>(static_cast<uintptr_t>(wxl::offsets::CMap::bPreload)) != 0;
            const uint64_t start = draw::ClockNow();
            native::FarPass();
            native::HorizonPrepare();
            (loading ? g_farMinute.loading : g_farMinute.world).Add(draw::ClockNow() - start);
            if (g_farGate.Due())
                TellFarMinute();
        }

        /// The client's horizon list made (its low-detail areas and map objects): the far map objects of the tiles added.
        void __fastcall CullHorizonAreas(gen::CMapLowDetail* self, void* edx, const gen::C3Vector* position)
        {
            g_cullHorizonAreas(self, edx, position);
            native::HorizonCull(position);
        }

        /// A chunk's list of waiting doodads goes before the client frees its links.
        void __fastcall PurgeChunk(gen::CMapChunk* chunk, void* edx)
        {
            native::FarChunkPurged(chunk);
            g_purgeChunk(chunk, edx);
        }

        // Each replacement is the whole function: the hooks' next links are never called.
        wxl::Hook<decltype(&native::CMap_LoadWdt)> g_loadWdt;
        wxl::Hook<decltype(&native::CMapLowDetail_Load)> g_loadWdl;
        wxl::Hook<decltype(&native::CTextureBlob_Load)> g_blobLoad;
        wxl::Hook<decltype(&native::CMapArea_Load)> g_areaLoad;
        wxl::Hook<decltype(&native::CMapArea_AsyncCallback)> g_areaCallback;
        wxl::Hook<decltype(&native::CMapArea_ProcessIffChunks)> g_areaChunks;
        wxl::Hook<decltype(&native::CMapArea_LoadTerrainTexture)> g_terrainTexture;
        wxl::Hook<decltype(&native::CMapChunk_ProcessIffChunks)> g_chunkChunks;
        wxl::Hook<decltype(&native::CMapChunk_CreateRefs)> g_createRefs;
        wxl::Hook<decltype(&native::CMap_CreateMapObjDef)> g_createMapObjDef;
        wxl::Hook<decltype(&native::CMapRenderChunk_CreateLayers)> g_createLayers;
        wxl::Hook<decltype(&native::CMapRenderChunk_CreateShaderTexture)> g_createShaderTexture;
        wxl::Hook<decltype(&native::CMapChunk_CanMergeChunkLayers_entry)> g_canMergeLayers;
        wxl::Hook<decltype(&native::CMapChunk_LoadDetailDoodadModels)> g_detailModels;
        wxl::Hook<decltype(&native::CMap_QueryShadow)> g_queryShadow;
        wxl::Hook<decltype(&native::CMapRenderChunk_CreateChunkLayerTex)> g_chunkLayerTex;
        wxl::Hook<decltype(&native::CMapRenderChunk_CreateShadowTex)> g_shadowTex;
        wxl::Hook<decltype(&native::CMapRenderChunk_AllocLayerTexture)> g_allocLayerTexture;
        wxl::Hook<decltype(&native::CMapRenderChunk_AllocShadowTexture)> g_allocShadowTexture;
        wxl::Hook<decltype(&native::CMapRenderChunk_AllocShaderTexture)> g_allocShaderTexture;
        wxl::Hook<decltype(&native::CMapChunk_CreateIndices)> g_createIndices;
        wxl::Hook<decltype(&native::CMapChunk_Intersect_007D8730)> g_intersectRay;
        wxl::Hook<decltype(&native::CMapChunk_Intersect_007D8840)> g_intersectBox;
        wxl::Hook<decltype(&native::CMapChunk_Intersect_007D8E00)> g_intersectFrustum;
        wxl::Hook<decltype(&native::CMap_GetTriSubchunk)> g_getTriSubchunk;
        wxl::Hook<decltype(&native::CMap_GetHeightTerrain)> g_getHeightTerrain;
        wxl::Hook<decltype(&native::CMapChunk_ClipBufferUpdate)> g_clipBufferUpdate;
        wxl::Hook<decltype(&native::CWorldScene_UpdateOcclusion)> g_updateOcclusion;
        wxl::Hook<decltype(&native::CWorldScene_CullChunks)> g_cullChunks;
        wxl::Hook<decltype(&native::CMap_QueryGroundTypeTerrain)> g_queryGroundType;
        wxl::Hook<decltype(&native::CMapChunk_CreateLiquids)> g_createLiquids;
        wxl::Hook<decltype(&native::Liquid_CMaterialBank_GetMaterial)> g_getMaterial;
        wxl::Hook<decltype(&native::Liquid_CSettingsBank_UpdateRecord)> g_updateRecord;
        wxl::Hook<decltype(&native::CWorldScene_UpdateViewerLiquid)> g_viewerLiquid;
        wxl::Hook<decltype(&native::CMapRenderChunk_RenderSinglePassVertexPixelShader)> g_singleVertex;
        wxl::Hook<decltype(&native::CMapRenderChunk_RenderSinglePassPixelShader)> g_singlePixel;
        wxl::Hook<decltype(&native::CMapRenderChunk_RenderMultiPassPixelShader)> g_multiPixel;
        wxl::Hook<decltype(&native::CMapRenderChunk_RenderMultiPassPixelShaderBigAlpha)> g_multiPixelBig;
        wxl::Hook<decltype(&native::CMapRenderChunk_RenderMultiPassVertexPixelShader)> g_multiVertex;
        wxl::Hook<decltype(&native::CMapRenderChunk_RenderMultiPassVertexPixelShaderBigAlpha)> g_multiVertexBig;
        wxl::Hook<decltype(&native::CMapRenderChunk_RenderMultiPassAlpha)> g_multiAlpha;
        wxl::Hook<decltype(&native::CMapRenderChunk_RenderMultiPassAdditive)> g_multiAdditive;
        wxl::Hook<decltype(&native::CWorldScene_RenderChunks)> g_renderChunks;
        wxl::Hook<decltype(&native::CMapChunk_CreateDetailDoodads)> g_detailDoodads;
        wxl::Hook<decltype(&native::CDetailDoodadData_Load)> g_detailModelLoad;

        /// Attaches a detour (a replacement, or an observer that calls the next link).
        template <class H, class F>
        bool Replace(H& hook, const char* name, uintptr_t address, F* with)
        {
            if (hook.Attach(name, address, with))
                return true;
            wxl::Log::Warn("{}: not replaced", name);
            return false;
        }
    }

    void FollowSettings(const ModernAdtNativeSettings& nativeSettings, const ModernAdtFogSettings& fogSettings,
                        const ModernAdtWaterSettings& waterSettings, const ModernAdtPostSettings& postSettings,
                        const ModernAdtDiagnosticsSettings& diagnosticsSettings)
    {
        const bool enabled = nativeSettings.Enabled;
        draw::g_blend = {nativeSettings.BlendMeshes, true};
        water::Configure(enabled);
        water::ConfigureNative(enabled && waterSettings.RetailWaterNative);
        ao::Configure(enabled && postSettings.RetailAmbientOcclusion, postSettings.RetailAoStrength, postSettings.RetailAoRadius);
        fog::sun::Configure(enabled && postSettings.RetailSunShafts, postSettings.RetailSunShaftsStrength);
        fog::Configure(enabled, fogSettings.RetailFogLateDraws, fogSettings.RetailFogLateDrawsMask);
        fog::view::Configure(enabled);
        fog::volume::Configure(enabled, fogSettings.RetailVolumeFogDebug, fogSettings.RetailVolumeFogGridShift);
        fog::wall::Configure(enabled && fogSettings.RetailFogWall, fogSettings.RetailFogWallInside, fogSettings.RetailFogWallDebug,
                             fogSettings.RetailFogWallVeil);
        fog::ConfigureNative(fogSettings.RetailFogNative);
        fog::wall::ConfigureNative(enabled ? fogSettings.RetailFogWallNative : 0);
        fog::volume::ConfigureNative(enabled ? fogSettings.RetailFogVolumesNative : 0);
        draw::streamscratch::Configure(diagnosticsSettings.TerrainStreamScratch);
    }

    void InstallNative(const ModernAdtNativeSettings& nativeSettings, const ModernAdtFarSettings& farSettings,
                       const ModernAdtFogSettings& fogSettings, const ModernAdtWaterSettings& waterSettings,
                       const ModernAdtSoundSettings& soundSettings, const ModernAdtPostSettings& postSettings,
                       const ModernAdtDiagnosticsSettings& diagnosticsSettings)
    {
        namespace off = wxl::offsets;
        if (!nativeSettings.Enabled)
            return;
        // Every placement maker keeps the scale: the tile's (one-file and split tiles reach it through CreateRefs),
        // the map file's global one and the far ones.
        // The client's water Draws, followed live by Enabled (they pass straight on while it is off).
        water::Install();
        // The retail height fog and fog volumes: their interceptors, followed live (FollowSettings).
        fog::Configure(true, fogSettings.RetailFogLateDraws, fogSettings.RetailFogLateDrawsMask);
        fog::Install();
        // Retail sound emitters made with the chunks that hold them, beside the files' own (CMapChunk::CreateSoundEmitters).
        sound::Install(soundSettings.SoundEmitters, soundSettings.SoundEmitterLines);
        // A character's water effects (footstep sprays, ripples) from the retail rows.
        effects::Install();
        native::g_mapObjScale = true;
        Replace(g_createMapObjDef, "CMap::CreateMapObjDef", off::CMap::CreateMapObjDef_7BF460, &native::CMap_CreateMapObjDef);
        if (nativeSettings.Minimap)
            Replace(g_loadMinimapNames, "LoadMD5Names", off::LoadMD5Names, &LoadMinimapNames);
        Replace(g_loadWdt, "CMap::LoadWdt", off::CMap::LoadWdt, &native::CMap_LoadWdt);
        if (nativeSettings.TextureBlobs)
            Replace(g_blobLoad, "CTextureBlob::Load", off::CTextureBlob::Load, &native::CTextureBlob_Load);
        Replace(g_loadWdl, "CMapLowDetail::Load", off::CMapLowDetail::Load, &native::CMapLowDetail_Load);
        const bool freeArea = Replace(g_freeArea, "CMap::FreeArea", off::CMap::FreeArea, &FreeArea);
        const bool farCreate = farSettings.FarCreate && freeArea;
        const bool farHorizon = farSettings.FarHorizon && freeArea;
        const bool unload = freeArea && Replace(g_unload, "CMap::Unload", off::CMap::Unload, &Unload);
        if (freeArea && unload && Replace(g_freeRenderChunk, "CMap::FreeRenderChunk", off::CMap::FreeRenderChunk, &FreeRenderChunk))
        {
            g_releaseLayers = true;
            Replace(g_createLayers, "CMapRenderChunk::CreateLayers", off::CMapRenderChunk::CreateLayers,
                    &native::CMapRenderChunk_CreateLayers);
        }
        // The other readers of a chunk's layers: the alpha texture takes the client's four, the merge test counts
        // the layers each chunk holds.
        {
            Replace(g_createShaderTexture, "CMapRenderChunk::CreateShaderTexture", off::CMapRenderChunk::CreateShaderTexture,
                    &native::CMapRenderChunk_CreateShaderTexture);
            Replace(g_canMergeLayers, "CMapChunk::CanMergeChunkLayers", off::CMapChunk::CanMergeChunkLayers,
                    &native::CMapChunk_CanMergeChunkLayers_entry);
        }
        // Split tiles: the area's load and callback, both tables' readers and the texture flags go together, with
        // the purge and free that end a split tile's reads and state.
        if (freeArea && Replace(g_purgeArea, "CMapArea::Purge", off::CMapArea::Purge, &PurgeArea))
        {
            Replace(g_areaLoad, "CMapArea::Load", off::CMapArea::Load, &native::CMapArea_Load);
            Replace(g_areaCallback, "CMapArea::AsyncCallback", off::CMapArea::AsyncCallback, &native::CMapArea_AsyncCallback);
            Replace(g_areaChunks, "CMapArea::ProcessIffChunks", off::CMapArea::ProcessIffChunks,
                    &native::CMapArea_ProcessIffChunks);
            Replace(g_terrainTexture, "CMapArea::LoadTerrainTexture", off::CMapArea::LoadTerrainTexture,
                    &native::CMapArea_LoadTerrainTexture);
            Replace(g_chunkChunks, "CMapChunk::ProcessIffChunks", off::CMapChunk::ProcessIffChunks,
                    &native::CMapChunk_ProcessIffChunks);
            const bool refs = Replace(g_createRefs, "CMapChunk::CreateRefs", off::CMapChunk::CreateRefs, &native::CMapChunk_CreateRefs);
            // A split tile's doodads made once the client could draw them: its _obj1 read beside it, the waiting refs
            // made by a pass after the client's area update, forgotten with their chunk and map.
            const bool preUpdate = (farCreate || farHorizon) && unload &&
                                   Replace(g_preUpdateAreas, "CMap::PreUpdateAreas", off::CMap::PreUpdateAreas, &PreUpdateAreas);
            if (farCreate && refs && preUpdate && Replace(g_purgeChunk, "CMapChunk::Purge", off::CMapChunk::Purge, &PurgeChunk))
                native::g_far = {true,
                                 static_cast<float>(farSettings.FarCreateMargin),
                                 static_cast<uint32_t>(farSettings.FarCreatePerFrame),
                                 farSettings.FarFree,
                                 static_cast<float>(farSettings.FarFreeAfter),
                                 static_cast<float>(farSettings.FarFreeMargin)};
            // Far map objects on the horizon: the map's index in its loading screen, added after the client's horizon list.
            if (farHorizon && preUpdate &&
                Replace(g_cullHorizonAreas, "CMapLowDetail::CullHorizonAreas", off::CMapLowDetail::CullHorizonAreas, &CullHorizonAreas))
            {
                native::g_horizon = {true, static_cast<float>(farSettings.FarHorizonRatio) / 1000.0f,
                                     static_cast<uint32_t>(farSettings.FarHorizonMaxPlacements), farSettings.FarHorizonOcclusion};
            }
            // A split tile's layer count (in _tex0) for its ground clutter, and its _tex0 alpha scale for every
            // reader of the alpha and shadow textures' size.
            Replace(g_detailModels, "CMapChunk::LoadDetailDoodadModels", off::CMapChunk::LoadDetailDoodadModels,
                    &native::CMapChunk_LoadDetailDoodadModels);
            Replace(g_queryShadow, "CMap::QueryShadow", off::CMap::QueryShadow, &native::CMap_QueryShadow);
            Replace(g_chunkLayerTex, "CMapRenderChunk::CreateChunkLayerTex", off::CMapRenderChunk::CreateChunkLayerTex,
                    &native::CMapRenderChunk_CreateChunkLayerTex);
            Replace(g_shadowTex, "CMapRenderChunk::CreateShadowTex", off::CMapRenderChunk::CreateShadowTex,
                    &native::CMapRenderChunk_CreateShadowTex);
            Replace(g_allocLayerTexture, "CMapRenderChunk::AllocLayerTexture", off::CMapRenderChunk::AllocLayerTexture,
                    &native::CMapRenderChunk_AllocLayerTexture);
            Replace(g_allocShadowTexture, "CMapRenderChunk::AllocShadowTexture", off::CMapRenderChunk::AllocShadowTexture,
                    &native::CMapRenderChunk_AllocShadowTexture);
        }
        // The alpha texture's maker also makes the layer pass's textures: replaced for split tiles or for the pass.
        if (freeArea || g_releaseLayers)
            Replace(g_allocShaderTexture, "CMapRenderChunk::AllocShaderTexture", off::CMapRenderChunk::AllocShaderTexture,
                    &native::CMapRenderChunk_AllocShaderTexture);
        {
            // Every reader of a chunk's holes: drawing, collision, height, occlusion and culling.
            Replace(g_createIndices, "CMapChunk::CreateIndices", off::CMapChunk::CreateIndices,
                    &native::CMapChunk_CreateIndices);
            Replace(g_intersectRay, "CMapChunk::Intersect (ray)", off::CMapChunk::Intersect,
                    &native::CMapChunk_Intersect_007D8730);
            Replace(g_intersectBox, "CMapChunk::Intersect (box)", off::CMapChunk::Intersect_7D8840,
                    &native::CMapChunk_Intersect_007D8840);
            Replace(g_intersectFrustum, "CMapChunk::Intersect (frustum)", off::CMapChunk::Intersect_7D8E00,
                    &native::CMapChunk_Intersect_007D8E00);
            Replace(g_getTriSubchunk, "CMap::GetTriSubchunk", off::CMap::GetTriSubchunk, &native::CMap_GetTriSubchunk);
            Replace(g_getHeightTerrain, "CMap::GetHeightTerrain", off::CMap::GetHeightTerrain,
                    &native::CMap_GetHeightTerrain);
            Replace(g_clipBufferUpdate, "CMapChunk::ClipBufferUpdate", off::CMapChunk::ClipBufferUpdate,
                    &native::CMapChunk_ClipBufferUpdate);
            Replace(g_updateOcclusion, "CWorldScene::UpdateOcclusion", off::CWorldScene::UpdateOcclusion,
                    &native::CWorldScene_UpdateOcclusion);
            Replace(g_cullChunks, "CWorldScene::CullChunks", off::CWorldScene::CullChunks, &native::CWorldScene_CullChunks);
        }
        // The ground query reads holes and layers.
        native::g_groundQuery = {true, true};
        Replace(g_queryGroundType, "CMap::QueryGroundTypeTerrain", off::CMap::QueryGroundTypeTerrain,
                    &native::CMap_QueryGroundTypeTerrain);
        // The only maker of a chunk's detail doodads, and the loader of their models: a split tile's clutter
        // from its _tex0 layers and root maps, a newer table's doodads by their own names.
        native::g_groundEffects = {true};
        {
            Replace(g_detailDoodads, "CMapChunk::CreateDetailDoodads", off::CMapChunk::CreateDetailDoodads,
                    &native::CMapChunk_CreateDetailDoodads);
            Replace(g_detailModelLoad, "CDetailDoodadData::Load", off::CDetailDoodadData::Load, &native::CDetailDoodadData_Load);
        }
        // The only maker of a chunk's liquids from its tile's instances: every reader of a liquid's type and
        // vertices downstream gets a type the client's tables hold and vertices in a format it reads.
        Replace(g_createLiquids, "CMapChunk::CreateLiquids", off::CMapChunk::CreateLiquids,
                    &native::CMapChunk_CreateLiquids);
        // The terrain's draw. Layers 4 to 7 need the layers kept (Layers) and their slots followed (the free hooks); the
        // layer draws also carry the texture scale; the chunk lists' draw carries the upside-down ground.
        draw::g_draw = {g_releaseLayers, true, true};
        if (draw::g_draw.layerPass)
            bind::SetReleaseHook(&draw::ReleasePassTextures);
        // The height blend reads a split tile's MTXP and MHID (loaded with its textures) and draws in the layer draws.
        draw::g_height = {freeArea};
        if (!draw::programs::kBuilt)
            wxl::Log::Info("own Direct3D 9 programs: not built in this version: the terrain draws the client's families, and the retail "
                           "water, the fog passes and the colour grading stay off");
        // Blend meshes live in a split tile's root: the layer draws carry them, the setting followed live.
        const bool blendMeshes = freeArea;
        // Terrain chunks drawn through the stream buffers, their vertices made in ordinary memory (draw/StreamScratch.hpp): hooked
        // only when TerrainStreamScratch is on at start, before the settings are first followed.
        if (!draw::streamscratch::Install(diagnosticsSettings.TerrainStreamScratch))
            wxl::Log::Warn("terrain buffers: the stream buffers' locks not followed: chunks without buffers made in them, as the client does");
        FollowSettings(nativeSettings, fogSettings, waterSettings, postSettings, diagnosticsSettings);
        draw::terrainstats::Install(diagnosticsSettings.TerrainStats);
        if (draw::g_draw.layerPass || draw::g_draw.textureScale || draw::g_height.on || blendMeshes)
        {
            Replace(g_singleVertex, "CMapRenderChunk::RenderSinglePassVertexPixelShader",
                    off::CMapRenderChunk::RenderSinglePassVertexPixelShader, &native::CMapRenderChunk_RenderSinglePassVertexPixelShader);
            Replace(g_singlePixel, "CMapRenderChunk::RenderSinglePassPixelShader", off::CMapRenderChunk::RenderSinglePassPixelShader,
                    &native::CMapRenderChunk_RenderSinglePassPixelShader);
            Replace(g_multiPixel, "CMapRenderChunk::RenderMultiPassPixelShader", off::CMapRenderChunk::RenderMultiPassPixelShader,
                    &native::CMapRenderChunk_RenderMultiPassPixelShader);
            Replace(g_multiPixelBig, "CMapRenderChunk::RenderMultiPassPixelShaderBigAlpha",
                    off::CMapRenderChunk::RenderMultiPassPixelShaderBigAlpha, &native::CMapRenderChunk_RenderMultiPassPixelShaderBigAlpha);
            Replace(g_multiVertex, "CMapRenderChunk::RenderMultiPassVertexPixelShader",
                    off::CMapRenderChunk::RenderMultiPassVertexPixelShader, &native::CMapRenderChunk_RenderMultiPassVertexPixelShader);
            Replace(g_multiVertexBig, "CMapRenderChunk::RenderMultiPassVertexPixelShaderBigAlpha",
                    off::CMapRenderChunk::RenderMultiPassVertexPixelShaderBigAlpha,
                    &native::CMapRenderChunk_RenderMultiPassVertexPixelShaderBigAlpha);
        }
        if (draw::g_draw.textureScale)
        {
            Replace(g_multiAlpha, "CMapRenderChunk::RenderMultiPassAlpha", off::CMapRenderChunk::RenderMultiPassAlpha,
                    &native::CMapRenderChunk_RenderMultiPassAlpha);
            Replace(g_multiAdditive, "CMapRenderChunk::RenderMultiPassAdditive", off::CMapRenderChunk::RenderMultiPassAdditive,
                    &native::CMapRenderChunk_RenderMultiPassAdditive);
        }
        if (draw::g_draw.upsideDown)
            Replace(g_renderChunks, "CWorldScene::RenderChunks", off::CWorldScene::RenderChunks, &native::CWorldScene_RenderChunks);
        // The readers of a liquid type's material and settings (terrain and map object liquids alike), and of
        // its particle slots: each type drawn by a material the client has, nothing written past its buffers.
        {
            Replace(g_getMaterial, "Liquid::CMaterialBank::GetMaterial", off::Liquid::CMaterialBank::GetMaterial,
                    &native::Liquid_CMaterialBank_GetMaterial);
            Replace(g_updateRecord, "Liquid::CSettingsBank::UpdateRecord", off::Liquid::CSettingsBank::UpdateRecord,
                    &native::Liquid_CSettingsBank_UpdateRecord);
            Replace(g_viewerLiquid, "CWorldScene::UpdateViewerLiquid", off::CWorldScene::UpdateViewerLiquid,
                    &native::CWorldScene_UpdateViewerLiquid);
        }
    }
}
