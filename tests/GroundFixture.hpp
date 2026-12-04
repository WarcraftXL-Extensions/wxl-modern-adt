// SPDX-License-Identifier: GPL-3.0-or-later
// A map chunk's ground clutter made up for the tests: the client's tables of effects and doodads, a chunk of its
// own layout or split, and the detail doodads it makes, captured where the client hands them to its batches.

#pragma once

#include "bind/SplitArea.hpp"
#include "client/Types.hpp"
#include "native/Natives.hpp"

#include "StockImage.hpp"
#include "wxl/offsets/CDetailDoodad.hpp"
#include "wxl/offsets/CDetailDoodadInst.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/CWorld.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/free/G.hpp"

#include <cstdint>
#include <cstring>
#include <random>
#include <vector>

namespace ground
{
    namespace off = wxl::offsets;
    using namespace wxl_modern_adt::client;

    /// One detail doodad as the client hands it to its batches (AddDoodad's arguments).
    struct Add
    {
        uint32_t id;
        C3Vector position;
        float rotation, scale;
        C3Vector normal;
        uint32_t tri;
        CImVector color;
        bool operator==(const Add& o) const { return std::memcmp(this, &o, sizeof *this) == 0; }
    };
    inline std::vector<Add> g_adds;
    inline CDetailDoodadInst g_inst;
    inline uint32_t g_loads = 0;

    inline void __fastcall AddDoodad(CDetailDoodadInst*, void*, uint32_t id, const C3Vector& position, float rotation, float scale,
                                     const C3Vector& normal, uint16_t tri, const CImVector& color)
    {
        Add a{};
        a.id = id, a.position = position, a.rotation = rotation, a.scale = scale, a.normal = normal, a.tri = tri, a.color = color;
        g_adds.push_back(a);
    }
    inline CDetailDoodadInst* __cdecl AllocInst() { return std::memset(&g_inst, 0, sizeof g_inst), &g_inst; }
    inline uint32_t __cdecl LoadModel(uint32_t) { return ++g_loads, 1; }

    /// The client's tables: effects 100 + k, doodads 1-8 (doodad 3 ignores the vertex colours, flag 2).
    struct Tables
    {
        GroundEffectTextureRec effects[8]{};
        GroundEffectTextureRec* byId[8]{};
        GroundEffectDoodadRec doodads[9]{};
        CDetailDoodadData data[9]{};
        CDetailDoodadData* list[9]{};

        void Install()
        {
            for (int k = 0; k < 8; ++k)
            {
                GroundEffectTextureRec& e = effects[k];
                e.m_id = 100 + k;
                for (int j = 0; j < 4; ++j)
                    e.m_doodadID[j] = 1 + (k + j) % 8, e.m_doodadWeight[j] = (k + j) % 3;
                e.m_density = k == 2 ? 0 : 4 + 5 * k;
                e.m_sound = k;
                byId[k] = &e;
            }
            effects[5].m_doodadID[2] = 0;   // an empty slot
            for (int d = 1; d <= 8; ++d)
                doodads[d].m_id = d, doodads[d].m_flags = d == 3 ? 2 : 0, data[d].m_record = &doodads[d], list[d] = &data[d];
            auto& db = *reinterpret_cast<WowClientDB_GroundEffectTextureRec*>(off::g_groundEffectTextureDB);
            db.m_minID = 100, db.m_maxID = 107, db.m_recordsById = byId, db.m_numRecords = 8;
            auto& doodadList = *reinterpret_cast<TSGrowableArray_CDetailDoodadData_ptr*>(off::CDetailDoodad::s_doodadList);
            doodadList.m_count = doodadList.m_alloc = 9, doodadList.m_data = list;
            *reinterpret_cast<int32_t*>(off::CWorld::detailDoodadTest) = 0;
        }
    };

    inline void Install()
    {
        wxl::stock::Stub(off::CDetailDoodadInst::AddDoodad, reinterpret_cast<const void*>(&AddDoodad));
        wxl::stock::Stub(off::CDetailDoodad::AllocInst, reinterpret_cast<const void*>(&AllocInst));
        wxl::stock::Stub(off::CDetailDoodad::LoadModel, reinterpret_cast<const void*>(&LoadModel));
    }

    inline void Density(uint32_t cells) { *reinterpret_cast<uint32_t*>(off::World::s_detailDoodadDensity) = cells; }

    /// A chunk of the client's own layout: heights, vertex colours and shadow (each optional), layers naming the
    /// effects, its low-quality map, no-doodad cells and holes; its MCNK (the header, then MPTX/MCDD when given).
    struct Chunk
    {
        uint8_t mcnk[8 + 128 + 2 * 24]{};
        CMapChunk chunk{};
        float heights[145]{};
        uint32_t colours[145]{};
        uint8_t shadow[512]{};
        SMLayer layers[8]{};

        SMChunk& Header() { return *reinterpret_cast<SMChunk*>(mcnk + 8); }

        void Make(std::mt19937& rng, uint32_t layerCount, bool colour, bool shade)
        {
            std::memcpy(mcnk, "KNCM", 4);
            const uint32_t size = 128;
            std::memcpy(mcnk + 4, &size, 4);
            chunk.m_chunkInfoBeginPtr = mcnk;
            chunk.m_header = &Header();
            chunk.m_lowQualityTexMap = Header().m_lowQualityTextureMap;
            chunk.m_predTexture = reinterpret_cast<uint8_t*>(&Header().m_predTex);
            chunk.m_height = heights;
            chunk.m_layers = layers;
            chunk.m_vertexShading = colour ? colours : nullptr;
            chunk.m_shadowMap = shade ? shadow : nullptr;
            chunk.m_cOffset = {static_cast<int32_t>(rng() % 1024), static_cast<int32_t>(rng() % 1024)};
            std::uniform_real_distribution<float> h(-20.0f, 20.0f);
            const float slope = static_cast<float>(rng() % 5) * 0.75f;
            for (int k = 0; k < 145; ++k)
                heights[k] = h(rng) * (rng() % 3 == 0 ? 1.0f : 0.05f) + slope * static_cast<float>(k % 17);
            for (uint32_t& c : colours)
                c = rng() & 0x00FFFFFF;
            for (uint8_t& s : shadow)
                s = static_cast<uint8_t>(rng());
            Header().m_nLayers = layerCount;
            for (uint32_t k = 0; k < 8; ++k)
                layers[k].m_offectId = rng() % 7 == 0 ? 0 : 100 + rng() % 8;
            for (int row = 0; row < 8; ++row)
            {
                uint16_t bits = 0;
                for (int col = 0; col < 8; ++col)
                    bits |= static_cast<uint16_t>((layerCount ? rng() % layerCount : 0) << (2 * col));
                std::memcpy(Header().m_lowQualityTextureMap + 2 * row, &bits, 2);
            }
            Header().m_predTex = rng() % 2 ? static_cast<uint32_t>(rng() & rng()) : 0;
            Header().m_holes = rng() % 2 ? static_cast<uint16_t>(rng() & rng()) : 0;
        }

        /// Appends a root sub-chunk (MPTX, MCDD) after the header, as a split root holds it.
        void Sub(const char (&tag)[5], const void* data, uint32_t size)
        {
            uint32_t at;
            std::memcpy(&at, mcnk + 4, 4);
            const char reversed[4] = {tag[3], tag[2], tag[1], tag[0]};
            std::memcpy(mcnk + 8 + at, reversed, 4);
            std::memcpy(mcnk + 12 + at, &size, 4);
            std::memcpy(mcnk + 16 + at, data, size);
            at += 8 + size;
            std::memcpy(mcnk + 4, &at, 4);
        }
    };

    using Create = void(__fastcall*)(CMapChunk*, void*);
    inline Create StockCreate() { return reinterpret_cast<Create>(off::CMapChunk::CreateDetailDoodads); }

    /// The detail doodads `create` makes of a chunk.
    inline std::vector<Add> Run(Create create, CMapChunk& chunk)
    {
        g_adds.clear();
        chunk.m_detailDoodadInst = nullptr;
        create(&chunk, nullptr);
        return g_adds;
    }

    /// A one-chunk split area, so the chunk reads its layer count and root sub-chunks as a split tile's.
    struct SplitOne
    {
        alignas(8) uint8_t area[sizeof(CMapArea)]{};
        CMapBaseObjLink parent{};
        wxl_modern_adt::bind::SplitArea* split = nullptr;

        void Attach(CMapChunk& chunk, uint32_t layers)
        {
            split = wxl_modern_adt::bind::BeginSplit(area);
            wxl_modern_adt::bind::SplitChunks* block = wxl_modern_adt::bind::MakeChunks(split);
            chunk.m_aIndex = {3, 5};
            block->layers[16 * 5 + 3] = static_cast<uint8_t>(layers);
            chunk.m_header->m_nLayers = 0;   // a split root counts none
            parent.m_ref = reinterpret_cast<CMapBaseObj*>(area);
            chunk.m_parentLinkList.m_terminator.m_next = &parent;
        }
        ~SplitOne()
        {
            if (split)
                wxl_modern_adt::bind::EndSplit(split);
        }
    };
}
