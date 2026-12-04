// SPDX-License-Identifier: GPL-3.0-or-later
// The native copies of the client's terrain functions, with Wow.exe's own conventions and parameters.

#pragma once

#include "client/Types.hpp"

#include <cstdint>

#include "bind/FileNames.hpp"

namespace wxl_modern_adt::bind
{
    struct FarMapObjectDef;
    struct FarMapObjectBounds;
    struct SplitArea;
}

namespace wxl_modern_adt::native
{
    /// A split tile's placement `ref` (a map object or a doodad) and its name: by FileDataID when its flag says so,
    /// else from _obj0's name table. False, the placement left out (told once), when the tile has no such placement or
    /// name, or the archives lack the file (CMapChunk_CreateRefs.cpp).
    bool SplitPlacement(const client::CMapArea* area, const bind::SplitArea* split, uint32_t ref, bool mapObj, char (&name)[bind::kNameSize]);

    // The map file and the layers.
    void __cdecl CMap_LoadWdt(void);

    /// CTextureBlob::Load: a map's texture blob, newer files too (textures named by FileDataID).
    int32_t __cdecl CTextureBlob_Load(const char* name);
    void __fastcall CMapRenderChunk_CreateLayers(client::CMapRenderChunk* self, void* edx);

    // The low-detail map file: its areas and its map objects, the far ones of a newer file named by FileDataID.
    void __fastcall CMapLowDetail_Load(client::CMapLowDetail* self, void* edx, const char* mapPath, const char* mapName);
    client::CMapObjDef* __cdecl CMap_CreateFarMapObjDef(char* fileName, const bind::FarMapObjectDef* def,
                                                     const bind::FarMapObjectBounds* bounds, client::C3Vector* center, bool cached);

    // The readers of a chunk's layer count and of its tile's alpha scale.
    void __fastcall CMapRenderChunk_CreateShaderTexture(client::CMapRenderChunk* self, void* edx);
    bool __cdecl CMapChunk_CanMergeChunkLayers(client::CMapChunk* chunkA, client::CMapChunk* chunkB);
    void CMapChunk_CanMergeChunkLayers_entry();   // takes chunkA in EAX and chunkB in ECX, as Wow.exe's callers pass them
    int32_t __fastcall CMapChunk_LoadDetailDoodadModels(client::CMapChunk* self, void* edx);
    bool __cdecl CMap_QueryShadow(client::C3Vector* pos);
    void __fastcall CMapRenderChunk_CreateChunkLayerTex(client::CMapRenderChunk* self, void* edx, client::CMapRenderChunkLayer* layer);
    void __fastcall CMapRenderChunk_CreateShadowTex(client::CMapRenderChunk* self, void* edx);
    void __fastcall CMapRenderChunk_AllocLayerTexture(client::CMapRenderChunk* self, void* edx, client::CMapRenderChunkLayer* layer);
    void __fastcall CMapRenderChunk_AllocShadowTexture(client::CMapRenderChunk* self, void* edx);
    void __fastcall CMapRenderChunk_AllocShaderTexture(client::CMapRenderChunk* self, void* edx);

    // Split tiles: the three reads, the area's and the chunk's tables, texture flags, placements.
    void __fastcall CMapArea_Load(client::CMapArea* self, void* edx, const char* fileName);
    void __cdecl CMapArea_AsyncCallback(void* param);
    void __fastcall CMapArea_ProcessIffChunks(client::CMapArea* self, void* edx);
    void __fastcall CMapArea_LoadTerrainTexture(client::CMapArea* self, void* edx, client::CMapAreaTexture* areaTexture, int32_t textureId);
    void __fastcall CMapChunk_ProcessIffChunks(client::CMapChunk* self, void* edx, bool a3);
    void __fastcall CMapChunk_CreateRefs(client::CMapChunk* self, void* edx, client::CMapArea* area, uint32_t* mcrfPtr,
                                         uint32_t doodadRefs, uint32_t mapObjRefs);

    // A tile's map object placement (MODF), its scale kept for the map object extension.
    client::CMapObjDef* __cdecl CMap_CreateMapObjDef(char* fileName, client::SMMapObjDef* def, client::C3Vector* center, bool cached);

    // The readers of a chunk's holes.
    int16_t __fastcall CMapChunk_CreateIndices(client::CMapChunk* self, void* edx, char* buf, int32_t baseVertex);
    int32_t __fastcall CMapChunk_Intersect_007D8730(client::CMapChunk* self, void* edx, int32_t subX, int32_t subY,
                                                    const client::C3Ray& ray, float* t);
    void __fastcall CMapChunk_Intersect_007D8840(client::CMapChunk* self, void* edx, client::CiRect* rect, client::CAaBox* box,
                                                 client::TSGrowableArray_CFacet* facets);
    void __fastcall CMapChunk_Intersect_007D8E00(client::CMapChunk* self, void* edx, client::CiRect* rect,
                                                 const client::CFrustum* frustum, client::TSGrowableArray_CFacet* facets);
    bool __cdecl CMap_GetTriSubchunk(client::CMapChunk* chunk, const client::CiRect* rect, const client::CAaBox* box);
    bool __cdecl CMap_GetHeightTerrain(client::CMapChunk* chunk, client::C3Vector& pos, int32_t cellX, int32_t cellY,
                                       float* outHeight);
    void __fastcall CMapChunk_ClipBufferUpdate(client::CMapChunk* self, void* edx);
    void __cdecl CWorldScene_UpdateOcclusion(client::CSortEntry* entry);
    void __cdecl CWorldScene_CullChunks(client::CSortEntry* entry, uint32_t index);
    bool __cdecl CMap_QueryGroundTypeTerrain(client::C3Vector* pos, uint32_t* groundType);

    // A chunk's liquids from its tile's instances (MH2O).
    void __fastcall CMapChunk_CreateLiquids(client::CMapChunk* self, void* edx, bool a3);

    // The liquid material and settings banks, and the viewer's liquid (its particles).
    client::Liquid::IMaterial* __cdecl Liquid_CMaterialBank_GetMaterial(uint32_t liquidType);
    bool __cdecl Liquid_CSettingsBank_UpdateRecord(client::Liquid::CMaterialSettings* settings, uint32_t liquidType);
    void __cdecl CWorldScene_UpdateViewerLiquid(void);

    // The terrain's draw: each layer pass (shader and fixed paths) and the chunk lists' draw.
    void __fastcall CMapRenderChunk_RenderSinglePassVertexPixelShader(client::CMapRenderChunk* self, void* edx);
    void __fastcall CMapRenderChunk_RenderSinglePassPixelShader(client::CMapRenderChunk* self, void* edx);
    void __cdecl CMapRenderChunk_RenderMultiPassPixelShader(client::CMapRenderChunk* renderChunk);
    void __cdecl CMapRenderChunk_RenderMultiPassPixelShaderBigAlpha(client::CMapRenderChunk* renderChunk);
    void __cdecl CMapRenderChunk_RenderMultiPassVertexPixelShader(client::CMapRenderChunk* renderChunk);
    void __cdecl CMapRenderChunk_RenderMultiPassVertexPixelShaderBigAlpha(client::CMapRenderChunk* renderChunk);
    void __cdecl CMapRenderChunk_RenderMultiPassAlpha(client::CMapRenderChunk* renderChunk);
    void __cdecl CMapRenderChunk_RenderMultiPassAdditive(client::CMapRenderChunk* renderChunk);
    void __cdecl CWorldScene_RenderChunks(void);

    /// What the native ground query does beyond the client's: the 8x8 holes (setting Holes), only the layers
    /// a chunk holds (setting GroundQuery). Set once at install.
    struct GroundQueryMode
    {
        bool holes = true;
        bool bounded = true;
    };
    inline GroundQueryMode g_groundQuery;

    // A chunk's ground clutter (setting GroundEffects): its layers, effect maps and doodad models where the files
    // keep them; the 8x8 holes too under the setting Holes.
    void __fastcall CMapChunk_CreateDetailDoodads(client::CMapChunk* self, void* edx);
    int32_t __fastcall CDetailDoodadData_Load(client::CDetailDoodadData* self, void* edx);
    struct GroundEffectsMode
    {
        bool holes = true;
    };
    inline GroundEffectsMode g_groundEffects;
}
