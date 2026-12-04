// SPDX-License-Identifier: GPL-3.0-or-later
// A tile's chunks and render chunks as the alpha and shadow textures' builders read them, and the client's texture calls stood in for.

#pragma once

#include "SplitHarness.hpp"

#include "wxl/offsets/CDetailDoodad.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/CWorld.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/H.hpp"
#include "wxl/offsets/free/T.hpp"

#include <cstdint>
#include <cstring>
#include <vector>

namespace alpha
{
    using namespace harness;

    /// Every chunk of a loaded area made by the given ProcessIffChunks, linked to the area as the client links them.
    struct Tile
    {
        CMapArea* area = nullptr;
        CMapChunk chunks[256];
        CMapBaseObjLink parents[256];
    };

    inline void MakeChunks(Tile& tile, ChunkChunks process)
    {
        for (uint32_t i = 0; i < 256; ++i)
        {
            CMapChunk& chunk = tile.chunks[i];
            std::memset(&chunk, 0, sizeof chunk);
            std::memset(&tile.parents[i], 0, sizeof tile.parents[i]);
            tile.parents[i].m_ref = tile.area;
            chunk.m_parentLinkList.m_terminator.m_next = &tile.parents[i];
            chunk.m_aIndex = {static_cast<int32_t>(i % 16), static_cast<int32_t>(i / 16)};
            chunk.m_chunkInfoBeginPtr = static_cast<uint8_t*>(tile.area->m_fileBuffer) + tile.area->m_chunkInfo[i].m_offset;
            process(&chunk, nullptr, true);
            tile.area->m_mapChunks[i] = &chunk;
        }
    }

    /// A render chunk over one map chunk (or a big-alpha pair), its layers the first chunk's first four, as
    /// CreateLayers makes them.
    inline CMapRenderChunk RenderOf(CMapChunk* first, CMapChunk* second = nullptr, uint8_t unkFlags = 0)
    {
        CMapRenderChunk render;
        std::memset(&render, 0, sizeof render);
        render.m_mapChunks[0] = first;
        render.m_mapChunks[1] = second;
        render.m_unkFlags = unkFlags;
        const uint32_t count = bind::LayerCount(first);
        for (uint32_t k = 0; k < count && k < 4; ++k)
        {
            render.m_layers[k].m_textureId = static_cast<int32_t>(first->m_layers[k].m_textureId);
            render.m_layers[k].m_layerIndex = static_cast<int16_t>(k);
            render.m_layers[k].m_flags = static_cast<int16_t>(first->m_layers[k].m_flags);
            render.m_layers[k].m_owner = &render;
        }
        render.m_layersCount = static_cast<uint8_t>(count < 4 ? count : 4);
        return render;
    }

    // --- the texture every builder writes into (s_defaultTex), read back whole ---

    inline uint32_t* Texels() { return reinterpret_cast<uint32_t*>(off::CMapRenderChunk::s_defaultTex); }

    template <class F>
    std::vector<uint32_t> Built(F&& build)
    {
        std::memset(Texels(), 0xCD, 8192 * 4);
        build();
        return {Texels(), Texels() + 8192};
    }

    using RenderFn = void(__fastcall*)(CMapRenderChunk*, void*);
    using LayerFn = void(__fastcall*)(CMapRenderChunk*, void*, CMapRenderChunkLayer*);
    inline RenderFn Stock(uintptr_t address) { return reinterpret_cast<RenderFn>(address); }
    inline LayerFn StockLayer(uintptr_t address) { return reinterpret_cast<LayerFn>(address); }

    // --- the alpha texture's layers, as the builder hands them to the unpacker (stub) ---

    struct Cursor
    {
        uint32_t flags;
        uint8_t* alpha;
        bool operator==(const Cursor&) const = default;
    };
    /// The four cursors of each call, and the eight bytes after them in the caller's frame.
    inline std::vector<Cursor> g_cursors;
    inline std::vector<Cursor> g_past;

    inline void __fastcall CaptureUnpack(CMapRenderChunk*, void*, void*, int32_t, int32_t, uint32_t, CMapRenderChunk_SLayerAlpha* cursors,
                                         int32_t, uint8_t*, int32_t, int32_t)
    {
        for (int k = 0; k < 4; ++k)
            g_cursors.push_back({cursors[k].m_flags, cursors[k].m_alphaData});
        g_past.push_back({cursors[4].m_flags, cursors[4].m_alphaData});
    }

    // --- texture allocation: the sizes and formats asked for ---

    struct Asked
    {
        uint32_t width, height;
        int32_t format;
        bool operator==(const Asked&) const = default;
    };
    inline std::vector<Asked> g_asked;
    inline CTexture* __cdecl AllocTexture(uint32_t w, uint32_t h, void*, void*, int32_t format, int32_t)
    {
        g_asked.push_back({w, h, format});
        return reinterpret_cast<CTexture*>(0x10);
    }
    inline CGxTex* __cdecl GetGxTex(CTexture*, int32_t, void*) { return reinterpret_cast<CGxTex*>(0x20); }
    inline void __cdecl TexUpdate(CGxTex*, int32_t, int32_t, int32_t w, int32_t h, int32_t)
    {
        g_asked.push_back({static_cast<uint32_t>(w), static_cast<uint32_t>(h), -1});
    }
    inline void __cdecl CloseHandle(void*) {}

    inline void StubTextures()
    {
        using wxl::stock::Stub;
        Stub(off::CMapRenderChunk::AllocTexture, reinterpret_cast<const void*>(&AllocTexture));
        Stub(off::TextureGetGxTex, reinterpret_cast<const void*>(&GetGxTex));
        Stub(off::GxTexUpdate_681F20, reinterpret_cast<const void*>(&TexUpdate));
        Stub(off::HandleClose, reinterpret_cast<const void*>(&CloseHandle));
    }

    // --- ground clutter: the effect records and the models they load ---

    inline GroundEffectTextureRec g_effects[32];
    inline GroundEffectTextureRec* g_effectsById[32];
    inline std::vector<uint32_t> g_models;
    inline int32_t __cdecl LoadModel(uint32_t id) { return g_models.push_back(id), id % 3 != 0; }
    inline CDetailDoodadData g_doodadData{};
    inline CDetailDoodadData* g_doodadList[320];

    inline void StubGroundEffects()
    {
        auto& db = *reinterpret_cast<WowClientDB_GroundEffectTextureRec*>(off::g_groundEffectTextureDB);
        for (int32_t id = 0; id < 32; ++id)
        {
            g_effects[id] = {id, {id * 10 + 1, id % 2 ? 0 : id * 10 + 2, 0, id * 10 + 4}, {}, 0, 0};
            g_effectsById[id] = id >= 7 && id <= 14 ? &g_effects[id] : nullptr;
        }
        db.m_minID = 0, db.m_maxID = 31, db.m_recordsById = g_effectsById;
        // The client's doodad list (CDetailDoodad::Initialize): every doodad its table holds.
        for (CDetailDoodadData*& data : g_doodadList)
            data = &g_doodadData;
        auto& list = *reinterpret_cast<TSGrowableArray_CDetailDoodadData_ptr*>(off::CDetailDoodad::s_doodadList);
        list.m_count = list.m_alloc = 320, list.m_data = g_doodadList;
        wxl::stock::Stub(off::CDetailDoodad::LoadModel, reinterpret_cast<const void*>(&LoadModel));
    }

    // --- the shadow query: the area the client finds loaded ---

    inline CMapArea* g_loaded = nullptr;
    inline CMapArea* __cdecl LoadedArea(int32_t, int32_t) { return g_loaded; }
}
