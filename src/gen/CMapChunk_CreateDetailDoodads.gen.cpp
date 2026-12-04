// SPDX-License-Identifier: GPL-3.0-or-later
// CMapChunk::CreateDetailDoodads. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <span>
#include <typeinfo>
#include "wxl/offsets/C4Plane.hpp"
#include "wxl/offsets/CDetailDoodad.hpp"
#include "wxl/offsets/CDetailDoodadInst.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/CRandom.hpp"
#include "wxl/offsets/CWorld.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/S.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto CRandom_uint32 = reinterpret_cast<uint32_t(__cdecl*)(CRndSeed &)>(::wxl::offsets::CRandom::uint32);
            inline const auto CMapChunk_LoadDetailDoodadModels = reinterpret_cast<int32_t(__fastcall*)(CMapChunk*, void*)>(::wxl::offsets::CMapChunk::LoadDetailDoodadModels);
            inline const auto CDetailDoodad_AllocInst = reinterpret_cast<CDetailDoodadInst *(__cdecl*)()>(::wxl::offsets::CDetailDoodad::AllocInst);
            inline const auto C4Plane_From3Pos = reinterpret_cast<void(__fastcall*)(C4Plane*, void*, const C3Vector &, const C3Vector &, const C3Vector &)>(::wxl::offsets::C4Plane::From3Pos);
            inline const auto CDetailDoodadInst_AddDoodad = reinterpret_cast<void(__fastcall*)(CDetailDoodadInst*, void*, uint32_t, const C3Vector &, float, float, const C3Vector &, uint16_t, const CImVector &)>(::wxl::offsets::CDetailDoodadInst::AddDoodad);
            inline auto& CWorld_detailDoodadTest = *reinterpret_cast<int32_t*>(::wxl::offsets::CWorld::detailDoodadTest);
            inline auto& CMapChunk_s_detailStaticsBuilt = *reinterpret_cast<uint32_t*>(::wxl::offsets::CMapChunk::s_detailStaticsBuilt);
            inline C4Plane* const CMapChunk_s_planes = reinterpret_cast<C4Plane*>(::wxl::offsets::CMapChunk::s_planes);
            inline C3Vector* const CMapChunk_s_colorBase = reinterpret_cast<C3Vector*>(::wxl::offsets::CMapChunk::s_colorBase);
            inline C3Vector* const CMapChunk_s_colorEdgeA = reinterpret_cast<C3Vector*>(::wxl::offsets::CMapChunk::s_colorEdgeA);
            inline C3Vector* const CMapChunk_s_colorEdgeB = reinterpret_cast<C3Vector*>(::wxl::offsets::CMapChunk::s_colorEdgeB);
            inline auto& World_s_detailDoodadDensity = *reinterpret_cast<int32_t*>(::wxl::offsets::World::s_detailDoodadDensity);
            inline C2iVector* const CMapChunk_s_cells = reinterpret_cast<C2iVector*>(::wxl::offsets::CMapChunk::s_cells);
            inline C3Vector* const CMap_s_subchunkCoords = reinterpret_cast<C3Vector*>(::wxl::offsets::CMap::s_subchunkCoords);
            inline int32_t* const CMap_s_subchunkIndices = reinterpret_cast<int32_t*>(::wxl::offsets::CMap::s_subchunkIndices);
            inline int32_t* const CMap_s_fanIndices = reinterpret_cast<int32_t*>(::wxl::offsets::CMap::s_fanIndices);
            inline const uint16_t* const s_bitMask = reinterpret_cast<const uint16_t*>(::wxl::offsets::s_bitMask);
            inline const uint32_t* const s_bitShift = reinterpret_cast<const uint32_t*>(::wxl::offsets::s_bitShift);
            inline uint32_t* const CMap_s_holeMask = reinterpret_cast<uint32_t*>(::wxl::offsets::CMap::s_holeMask);
            inline uint16_t* const CMap_s_2bitSplatMask = reinterpret_cast<uint16_t*>(::wxl::offsets::CMap::s_2bitSplatMask);
            inline uint32_t* const CMap_s_2bitSplatShft = reinterpret_cast<uint32_t*>(::wxl::offsets::CMap::s_2bitSplatShft);
            inline auto& g_groundEffectTextureDB = *reinterpret_cast<WowClientDB_GroundEffectTextureRec*>(::wxl::offsets::g_groundEffectTextureDB);
            inline auto& CDetailDoodad_s_doodadList = *reinterpret_cast<TSGrowableArray_CDetailDoodadData_ptr*>(::wxl::offsets::CDetailDoodad::s_doodadList);
        }
    }

    // C3Vector::C3Vector, inlined in Wow.exe: a function of its own here.
    static void __cdecl C3Vector_ctor(C3Vector* self)
    {
        self->x = 0.0f;
        self->y = 0.0f;
        self->z = 0.0f;
    }

    // C3Vector::C3Vector, inlined in Wow.exe: a function of its own here.
    static void __cdecl C3Vector_ctor(C3Vector* self, float x, float y, float z)
    {
        self->x = x;
        self->y = y;
        self->z = z;
    }

    // CImVector::CImVector, inlined in Wow.exe: a function of its own here.
    static void __cdecl CImVector_ctor(CImVector* self)
    {
        self->b = 0;
        self->g = 0;
        self->r = 0;
        self->a = 0;
    }

    // TSBaseArray<CDetailDoodadData *>::operator[], inlined in Wow.exe: a function of its own here.
    static CDetailDoodadData *& __cdecl TSBaseArray_CDetailDoodadData_operator(TSBaseArray_CDetailDoodadData_ptr* self, uint32_t index)
    {
        using T [[maybe_unused]] = CDetailDoodadData *;
        return self->m_data[index];
    }

    // CMath::fint_, inlined in Wow.exe: a function of its own here.
    static int32_t __cdecl CMath_fint(float f)
    {
        return static_cast<int32_t>(lrintf(f));
    }

    // C4Plane::C4Plane, inlined in Wow.exe: a function of its own here.
    static void __cdecl C4Plane_ctor(C4Plane* self)
    {
        self->n.x = 0.0f;
        self->n.y = 0.0f;
        self->n.z = 1.0f;
        self->d = 0.0f;
    }

    // C3Vector::operator*=, inlined in Wow.exe: a function of its own here.
    static C3Vector & __cdecl C3Vector_op_mul_set(C3Vector* self, float s)
    {
        self->x = self->x * s;
        self->y = self->y * s;
        self->z = s * self->z;
        return *self;
    }

    // WowClientDB<GroundEffectTextureRec>::GetRecord, inlined in Wow.exe: a function of its own here.
    static GroundEffectTextureRec * __cdecl WowClientDB_GroundEffectTextureRec_GetRecord(WowClientDB_GroundEffectTextureRec* self, int32_t id)
    {
        using T [[maybe_unused]] = GroundEffectTextureRec;
        if (id < self->m_minID || id > self->m_maxID) {
            return nullptr;
        }

        return self->m_recordsById[id - self->m_minID];
    }

    // CRandom::sfloat_, inlined in Wow.exe: a function of its own here.
    static float __cdecl CRandom_sfloat(CRndSeed & seed)
    {
        uint32_t value = stock::CRandom_uint32(seed);
        uint32_t bits = (value & 0x7FFFFF) | 0x3F800000;
        float f = *reinterpret_cast<float*>(&bits);

        if (static_cast<int32_t>(value) >= 0) {
            return f - 2.0f;
        }

        return 2.0f - f;
    }

    // CRndSeed::SetSeed, Wow.exe passes it its arguments in registers: a function of its own here.
    static void __cdecl CRndSeed_SetSeed(CRndSeed* self, uint32_t seed)
    {
        self->rndacc = seed;
        self->rndvls = ((seed % 59) << 10) | ((seed % 61) << 2) | ((seed % 53) << 18) | ((seed % 47) << 26);
    }

    // CMapChunk::CreateDetailDoodads, Wow.exe 0x007D3390 (thiscall).
    void __fastcall CMapChunk_CreateDetailDoodads(CMapChunk* self, void* /* edx */)
    {
        if (!self->m_header->m_nLayers || !stock::CMapChunk_LoadDetailDoodadModels(self, nullptr)) {
            return;
        }

        CRndSeed seed;
        CRndSeed_SetSeed(&(seed), 0);
        CRndSeed_SetSeed(&(seed), self->m_cOffset.x | (self->m_cOffset.y << 16));

        self->m_detailDoodadInst = stock::CDetailDoodad_AllocInst();
        self->m_detailDoodadInst->m_chunk = self;
        CDetailDoodadInst* inst = self->m_detailDoodadInst;

        if (stock::CWorld_detailDoodadTest) {
            return;
        }

        if (!(stock::CMapChunk_s_detailStaticsBuilt & 0x1)) { stock::CMapChunk_s_detailStaticsBuilt |= 0x1; for (auto& wxl_e : std::span(stock::CMapChunk_s_planes, 256)) C4Plane_ctor(&wxl_e); }
        if (!(stock::CMapChunk_s_detailStaticsBuilt & 0x2)) { stock::CMapChunk_s_detailStaticsBuilt |= 0x2; for (auto& wxl_e : std::span(stock::CMapChunk_s_cells, 256)) wxl_e = {}; }
        C3Vector verts[3]; for (auto& wxl_e : verts) C3Vector_ctor(&wxl_e);
        if (!(stock::CMapChunk_s_detailStaticsBuilt & 0x4)) { stock::CMapChunk_s_detailStaticsBuilt |= 0x4; for (auto& wxl_e : std::span(stock::CMapChunk_s_colorBase, 256)) C3Vector_ctor(&wxl_e); }
        if (!(stock::CMapChunk_s_detailStaticsBuilt & 0x8)) { stock::CMapChunk_s_detailStaticsBuilt |= 0x8; for (auto& wxl_e : std::span(stock::CMapChunk_s_colorEdgeA, 256)) C3Vector_ctor(&wxl_e); }
        if (!(stock::CMapChunk_s_detailStaticsBuilt & 0x10)) { stock::CMapChunk_s_detailStaticsBuilt |= 0x10; for (auto& wxl_e : std::span(stock::CMapChunk_s_colorEdgeB, 256)) C3Vector_ctor(&wxl_e); }

        uint8_t used[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };

        for (uint32_t i = 0; i < stock::World_s_detailDoodadDensity; i++) {
            uint32_t x = stock::CRandom_uint32(seed) & 7;
            uint32_t y = stock::CRandom_uint32(seed) & 7;
            stock::CMapChunk_s_cells[i].x = x;
            stock::CMapChunk_s_cells[i].y = y;

            if (used[y] & (1 << x)) {
                continue;
            }

            used[y] |= 1 << x;

            uint32_t cell = x + 8 * y;
            float* height = &self->m_height[17 * y + x];
            uint8_t* shadeCorner = nullptr;
            uint8_t* shadeCenter = nullptr;

            if (self->m_vertexShading) {
                shadeCorner = reinterpret_cast<uint8_t*>(&self->m_vertexShading[17 * y + x]);
                shadeCenter = shadeCorner + 9 * sizeof(uint32_t);
            }

            float offsetX = y * -4.1666665f;
            float offsetY = x * -4.1666665f;

            verts[0] = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, stock::CMap_s_subchunkCoords[4].x + offsetX, stock::CMap_s_subchunkCoords[4].y + offsetY, stock::CMap_s_subchunkCoords[4].z); return wxl_t; }();
            verts[0].z = height[9];

            for (uint32_t j = 0; j < 4; j++) {
                const C3Vector& a = stock::CMap_s_subchunkCoords[stock::CMap_s_subchunkIndices[2 * j]];
                const C3Vector& b = stock::CMap_s_subchunkCoords[stock::CMap_s_subchunkIndices[2 * j + 1]];
                int32_t fanA = stock::CMap_s_fanIndices[2 * j];
                int32_t fanB = stock::CMap_s_fanIndices[2 * j + 1];

                verts[1] = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, offsetX + a.x, a.y + offsetY, a.z); return wxl_t; }();
                verts[2] = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, offsetX + b.x, offsetY + b.y, b.z); return wxl_t; }();
                verts[1].z = height[fanA];
                verts[2].z = height[fanB];

                stock::C4Plane_From3Pos(&(stock::CMapChunk_s_planes[4 * cell + j]), nullptr, verts[0], verts[2], verts[1]);

                if (self->m_vertexShading) {
                    uint8_t* shadeA = shadeCorner + fanA * sizeof(uint32_t);
                    uint8_t* shadeB = shadeCorner + fanB * sizeof(uint32_t);
                    uint32_t k = 4 * cell + j;

                    stock::CMapChunk_s_colorBase[k] = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, shadeCenter[2], shadeCenter[1], shadeCenter[0]); return wxl_t; }();
                    stock::CMapChunk_s_colorEdgeA[k] = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, shadeA[2] - shadeCenter[2], shadeA[1] - shadeCenter[1], shadeA[0] - shadeCenter[0]); return wxl_t; }();
                    stock::CMapChunk_s_colorEdgeB[k] = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, shadeB[2] - shadeA[2], shadeB[1] - shadeA[1], shadeB[0] - shadeA[0]); return wxl_t; }();

                    C3Vector_op_mul_set(&(stock::CMapChunk_s_colorBase[k]), 2.0f);
                    C3Vector_op_mul_set(&(stock::CMapChunk_s_colorEdgeA[k]), 2.0f);
                    C3Vector_op_mul_set(&(stock::CMapChunk_s_colorEdgeB[k]), 2.0f);
                }
            }
        }

        C3Vector position = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, 0.0f, 0.0f, 0.0f); return wxl_t; }();
        CImVector color = [&] { CImVector wxl_t; CImVector_ctor(&wxl_t); return wxl_t; }();

        for (uint32_t i = 0; i < stock::World_s_detailDoodadDensity; i++) {
            int32_t x = stock::CMapChunk_s_cells[i].x;
            int32_t y = stock::CMapChunk_s_cells[i].y;

            if ((self->m_predTexture[y] & stock::s_bitMask[x]) >> stock::s_bitShift[x]) {
                continue;
            }

            if (self->m_header->m_holes & stock::CMap_s_holeMask[4 * (y >> 1) + (x >> 1)]) {
                continue;
            }

            uint32_t layer = (reinterpret_cast<uint16_t*>(self->m_lowQualityTexMap)[y] & stock::CMap_s_2bitSplatMask[x]) >> stock::CMap_s_2bitSplatShft[x];
            GroundEffectTextureRec* record = WowClientDB_GroundEffectTextureRec_GetRecord(&(stock::g_groundEffectTextureDB), self->m_layers[layer].m_offectId);

            if (!record) {
                continue;
            }

            uint32_t count = record->m_density;

            if (!count) {
                count = 8;
            }

            int32_t doodads[16];
            uint32_t slot = 0;
            uint32_t filled = 0;

            for (uint32_t k = 0; k < 4; k++) {
                int32_t weight = record->m_doodadWeight[k];
                int32_t id = record->m_doodadID[k];

                if (weight) {
                    filled += weight;

                    do {
                        doodads[slot & 15] = id;
                        slot += 13;
                    } while (--weight);
                }
            }

            for (; filled < 16; filled++) {
                doodads[slot & 15] = record->m_doodadID[filled & 3];
                slot += 13;
            }

            uint32_t cellBase = 4 * (x + 8 * y);
            float cellX = x * 4.1666665f;
            float cellY = y * 4.1666665f;

            for (uint32_t j = 0; j < count; j++) {
                float u = CRandom_sfloat(seed);
                float v = CRandom_sfloat(seed);
                uint32_t id = doodads[(i + j) & 15];
                float px = u * 2.0833333f + 2.0833333f;
                float py = v * 2.0833333f + 2.0833333f;

                if (!id) {
                    continue;
                }

                CDetailDoodadData* data = TSBaseArray_CDetailDoodadData_operator(&(stock::CDetailDoodad_s_doodadList), id);
                position.x = -py;
                position.y = -px;

                uint32_t tri = 0;
                float diagonal = -px - -py;

                if (diagonal < 0.0f) {
                    tri = 1;
                }

                if (px - 4.1666665f - -py > 0.0f) {
                    tri += 2;
                }

                tri += cellBase;
                C4Plane& plane = stock::CMapChunk_s_planes[tri];

                if (plane.n.z < 0.4f) {
                    continue;
                }

                if ((data->m_record->m_flags & 2) || !self->m_vertexShading) {
                    color.r = 0xFF;
                    color.g = 0xFF;
                    color.b = 0xFF;
                } else {
                    float s;
                    float t;

                    if (fabs(v) < fabs(u)) {
                        s = fabs(u);
                        t = 0.5f - v * 0.5f;
                    } else {
                        s = fabs(v);
                        t = 0.5f - u * 0.5f;
                    }

                    if (diagonal < 0.0f) {
                        t = 1.0f - t;
                    }

                    float st = s * t;
                    C3Vector shade = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, stock::CMapChunk_s_colorEdgeA[tri].x * s + stock::CMapChunk_s_colorBase[tri].x + stock::CMapChunk_s_colorEdgeB[tri].x * st, stock::CMapChunk_s_colorEdgeA[tri].y * s + stock::CMapChunk_s_colorBase[tri].y + stock::CMapChunk_s_colorEdgeB[tri].y * st, stock::CMapChunk_s_colorEdgeA[tri].z * s + stock::CMapChunk_s_colorBase[tri].z + stock::CMapChunk_s_colorEdgeB[tri].z * st); return wxl_t; }();

                    if (shade.x > 255.0f) {
                        shade.x = 255.0f;
                    }

                    if (shade.y > 255.0f) {
                        shade.y = 255.0f;
                    }

                    if (shade.z > 255.0f) {
                        shade.z = 255.0f;
                    }

                    color.r = static_cast<uint8_t>(CMath_fint(shade.x - 0.5f));
                    color.g = static_cast<uint8_t>(CMath_fint(shade.y - 0.5f));
                    color.b = static_cast<uint8_t>(CMath_fint(shade.z - 0.5f));
                }

                color.a = 0xFF;

                if (self->m_shadowMap) {
                    float shadowX = (px + cellX) * 1.92f;
                    int32_t sx = CMath_fint(shadowX - 0.5f);
                    float shadowY = (py + cellY) * 1.92f;
                    int32_t sy = CMath_fint(shadowY - 0.5f);

                    if (self->m_shadowMap[8 * sy + (sx >> 3)] & (1 << (sx & 7))) {
                        color.a = 0;
                    }
                }

                position.x -= cellY;
                position.y -= cellX;
                position.z = -((position.x * plane.n.x + position.y * plane.n.y + plane.d) / plane.n.z);

                float rotation = (CRandom_sfloat(seed) + 1.0f) * 3.1415927f;
                float scale = CRandom_sfloat(seed) * 0.33f + 1.0f;

                stock::CDetailDoodadInst_AddDoodad(inst, nullptr, id, position, rotation, scale, plane.n, static_cast<uint16_t>(tri), color);
            }
        }
    }
}
