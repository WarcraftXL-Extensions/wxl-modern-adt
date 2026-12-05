// SPDX-License-Identifier: GPL-3.0-or-later
// A tile taken through the client's structures: its area fields, textures, flags, every chunk and its placements.

#pragma once

#include "FakeClient.hpp"
#include "HolePatchFixture.hpp"
#include "bind/ChunkLayers.hpp"
#include "client/Types.hpp"
#include "native/Natives.hpp"

#include "wxl/offsets/CGxDevice.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/TSList.hpp"

#include <cstddef>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace harness
{
    using namespace wxl_modern_adt;
    using namespace wxl_modern_adt::client;
    namespace off = wxl::offsets;

    // --- textures: the names LoadTextures is given, the file LoadTerrainTexture opens for each ---

    inline std::map<const void*, std::vector<std::string>> g_textures;

    inline void __fastcall LoadTextures(CMapArea* area, void*, char* names, uint32_t size)
    {
        std::vector<std::string>& list = g_textures[area];
        list.clear();
        for (uint32_t at = 0; at < size; at += static_cast<uint32_t>(std::strlen(names + at)) + 1)
            list.emplace_back(names + at);
    }

    inline std::string g_opened;
    inline CTexture* __cdecl LoadTexture(const char* name) { return g_opened = name, reinterpret_cast<CTexture*>(1); }
    inline CGxCaps g_caps;
    inline CGxCaps* __fastcall Caps(void*, void*) { return &g_caps; }

    using TerrainTexture = void(__fastcall*)(CMapArea*, void*, CMapAreaTexture*, int32_t);

    /// The file each texture of an area opens (the specular "_s" one unless its flags say otherwise).
    inline std::vector<std::string> TextureFiles(CMapArea* area, TerrainTexture load)
    {
        std::vector<std::string> files;
        for (size_t i = 0; i < g_textures[area].size(); ++i)
        {
            CMapAreaTexture texture{const_cast<char*>(g_textures[area][i].c_str()), nullptr};
            g_opened.clear();
            load(area, nullptr, &texture, static_cast<int32_t>(i));
            files.push_back(g_opened);
        }
        return files;
    }

    // --- placements: what CreateRefs asks the map to create, in order ---

    struct Made
    {
        std::string name;
        std::vector<uint8_t> record;
        bool operator==(const Made&) const = default;
    };
    inline std::vector<Made> g_made;
    inline CMapDoodadDef g_doodadDef;
    inline CMapObjDef g_mapObjDef;
    inline CMapBaseObjLink g_links[64];
    inline size_t g_link = 0;
    /// FileDataID flags (MDDF 0x40, MODF 0x8) and the name ids they change, left out of the records compared.
    inline bool g_maskIds = false;

    inline CMapDoodadDef* __cdecl CreateDoodadDef(const char* name, SMDoodadDef* def, C3Vector*)
    {
        SMDoodadDef copy = *def;
        if (g_maskIds)
            copy.m_nameId = 0, copy.m_flags &= ~0x40;
        g_made.push_back({name, {reinterpret_cast<uint8_t*>(&copy), reinterpret_cast<uint8_t*>(&copy) + sizeof copy}});
        std::memset(&g_doodadDef, 0, sizeof g_doodadDef);
        return &g_doodadDef;
    }
    inline CMapObjDef* __cdecl CreateMapObjDef(char* name, SMMapObjDef* def, C3Vector*, bool)
    {
        SMMapObjDef copy = *def;
        if (g_maskIds)
            copy.m_nameId = 0, copy.m_flags &= ~0x8;
        g_made.push_back({name, {reinterpret_cast<uint8_t*>(&copy), reinterpret_cast<uint8_t*>(&copy) + sizeof copy}});
        return &g_mapObjDef;
    }
    inline CMapBaseObjLink* __cdecl AllocLink(void*)
    {
        CMapBaseObjLink* link = &g_links[g_link++ % 64];
        std::memset(link, 0, sizeof *link);
        return link;
    }
    inline void __fastcall LinkToTail(void*, void*, void*) {}

    /// The client functions the tile's reading calls past what it is tested for, stood in for.
    inline void Install()
    {
        using wxl::stock::Stub;
        Stub(off::CMapArea::LoadTextures, reinterpret_cast<const void*>(&LoadTextures));
        Stub(off::CMap::LoadTexture, reinterpret_cast<const void*>(&LoadTexture));
        Stub(off::BSN::BSNEncodedObject_Battlenet_Presence_FieldVal_Protocol::GetEncoder, reinterpret_cast<const void*>(&Caps));
        g_caps.m_texTarget[1] = 1, g_caps.m_shaderTargets[0] = 1, g_caps.m_shaderTargets[4] = 1;
        *reinterpret_cast<bool*>(off::CMap::enableSpecularTerrain) = true;
        Stub(off::CMap::CreateDoodadDef_7BECD0, reinterpret_cast<const void*>(&CreateDoodadDef));
        Stub(off::CMap::CreateMapObjDef_7BF460, reinterpret_cast<const void*>(&CreateMapObjDef));
        Stub(off::CMap::AllocBaseObjLink, reinterpret_cast<const void*>(&AllocLink));
        Stub(off::TSList_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH_TSGetExplicitLink_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH::LinkToTail,
             reinterpret_cast<const void*>(&LinkToTail));
    }

    // --- areas and chunks ---

    inline CMapArea* NewArea(int32_t x, int32_t y)
    {
        auto* area = static_cast<CMapArea*>(std::calloc(1, sizeof(CMapArea)));
        area->m_index = {x, y};
        return area;
    }

    /// What the client keeps of one chunk, read back from its fields (as values, so layouts compare).
    struct ChunkView
    {
        std::vector<uint8_t> heights, normals, layers, alpha, shadow, indices;
        uint32_t layerCount = 0;
        std::vector<Made> made;
        bool operator==(const ChunkView&) const = default;
    };

    template <class T>
    std::vector<uint8_t> Bytes(const T* data, size_t size)
    {
        return data ? std::vector<uint8_t>(reinterpret_cast<const uint8_t*>(data), reinterpret_cast<const uint8_t*>(data) + size)
                    : std::vector<uint8_t>();
    }

    using ChunkChunks = void(__fastcall*)(CMapChunk*, void*, bool);
    using ChunkRefs = void(__fastcall*)(CMapChunk*, void*, CMapArea*, uint32_t*, uint32_t, uint32_t);

    /// Chunk i of an area as PrepareChunk and Create make it: its fields, then its refs.
    inline ChunkView ReadChunk(CMapArea* area, uint32_t i, ChunkChunks chunks, ChunkRefs refs)
    {
        static CMapChunk chunk;
        static CMapBaseObjLink parent;
        std::memset(&chunk, 0, sizeof chunk);
        std::memset(&parent, 0, sizeof parent);
        parent.m_ref = area;
        chunk.m_parentLinkList.m_terminator.m_next = &parent;
        chunk.m_aIndex = {static_cast<int32_t>(i % 16), static_cast<int32_t>(i / 16)};
        for (auto* list : {&chunk.m_doodadDefLinkList, &chunk.m_mapObjDefLinkList})
        {
            list->m_linkoffset = offsetof(CMapBaseObjLink, m_refLink);
            list->m_terminator.m_prevLink = &list->m_terminator;
            list->m_terminator.m_next = reinterpret_cast<CMapBaseObjLink*>(reinterpret_cast<uintptr_t>(&list->m_terminator) | 1);
        }
        chunk.m_chunkInfoBeginPtr = static_cast<uint8_t*>(area->m_fileBuffer) + area->m_chunkInfo[i].m_offset;
        chunks(&chunk, nullptr, true);

        ChunkView v;
        v.layerCount = bind::LayerCount(&chunk);
        v.heights = Bytes(chunk.m_height, 145 * 4);
        v.normals = Bytes(chunk.m_normals, 448);
        v.layers = Bytes(chunk.m_layers, v.layerCount * sizeof(SMLayer));
        v.alpha = Bytes(chunk.m_additionalShadowmap, v.layerCount > 1 ? (v.layerCount - 1) * 2048 : 0);
        v.shadow = Bytes(chunk.m_shadowMap, 512);
        // The client's CreateIndices with its hole test patched (8x8 holes).
        using CreateIndices = int16_t(__fastcall*)(CMapChunk*, void*, char*, int32_t);
        uint16_t indices[768] = {};
        const int16_t n = test::Patched([&] {
            return reinterpret_cast<CreateIndices>(off::CMapChunk::CreateIndices)(&chunk, nullptr, reinterpret_cast<char*>(indices), 0);
        });
        v.indices = Bytes(indices, static_cast<size_t>(n) * 2);
        g_made.clear();
        refs(&chunk, nullptr, area, reinterpret_cast<uint32_t*>(chunk.m_mcrfPtr), chunk.m_header->m_nDoodadRefs, chunk.m_header->m_nMapObjRefs);
        v.made = g_made;
        return v;
    }

    inline ChunkChunks StockChunks() { return reinterpret_cast<ChunkChunks>(off::CMapChunk::ProcessIffChunks); }
    inline ChunkRefs StockRefs() { return reinterpret_cast<ChunkRefs>(off::CMapChunk::CreateRefs); }
    inline TerrainTexture StockTerrainTexture() { return reinterpret_cast<TerrainTexture>(off::CMapArea::LoadTerrainTexture); }
}
