// SPDX-License-Identifier: GPL-3.0-or-later
// CMapChunk::CreateDetailDoodads on the layers, effect maps and 8x8 holes where the files keep them.

// baseline: gen/CMapChunk_CreateDetailDoodads.gen.cpp 0xd8084ae4b5890fb3

#include "gen/Types.gen.hpp"
#include "bind/ChunkLayers.hpp"
#include "bind/GroundEffects.hpp"
#include "limits/Holes.hpp"
#include "native/Natives.hpp"

#include "wxl/Log.hpp"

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

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace stock
        {
            inline const auto CRandom_uint32 = reinterpret_cast<uint32_t(__cdecl*)(CRndSeed &)>(::wxl::offsets::CRandom::uint32);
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
        // The layers behind m_layers (a split tile's in its _tex0), their models through the native loader.
        const uint32_t layerCount = bind::LayerCount(self);

        if (!layerCount || !CMapChunk_LoadDetailDoodadModels(self, nullptr)) {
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
        // What this chunk's cells came to, told in the log for the first chunks and one in many after.
        uint32_t cellsWithRow = 0, cellsNoRow = 0, noModel = 0, emptySlots = 0, tooSteep = 0, added = 0;
        uint32_t firstMissingEffect = 0;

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

            // Wow.exe keeps the cell's offsets unrounded on the x87 for the centre and the first triangle, then reads
            // back the floats it stored for the other three (native/X87.hpp).
            const double exactX = static_cast<double>(y) * -4.1666665f;
            const double exactY = static_cast<double>(x) * -4.1666665f;
            const float offsetX = static_cast<float>(exactX);
            const float offsetY = static_cast<float>(exactY);

            verts[0] = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, static_cast<float>(stock::CMap_s_subchunkCoords[4].x + exactX), static_cast<float>(stock::CMap_s_subchunkCoords[4].y + exactY), stock::CMap_s_subchunkCoords[4].z); return wxl_t; }();
            verts[0].z = height[9];

            for (uint32_t j = 0; j < 4; j++) {
                const C3Vector& a = stock::CMap_s_subchunkCoords[stock::CMap_s_subchunkIndices[2 * j]];
                const C3Vector& b = stock::CMap_s_subchunkCoords[stock::CMap_s_subchunkIndices[2 * j + 1]];
                int32_t fanA = stock::CMap_s_fanIndices[2 * j];
                int32_t fanB = stock::CMap_s_fanIndices[2 * j + 1];

                const double cellX = j ? offsetX : exactX;
                const double cellY = j ? offsetY : exactY;
                verts[1] = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, static_cast<float>(cellX + a.x), static_cast<float>(a.y + cellY), a.z); return wxl_t; }();
                verts[2] = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, static_cast<float>(cellX + b.x), static_cast<float>(cellY + b.y), b.z); return wxl_t; }();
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
        // Where the files keep what the client reads in the header: the no-doodad cells, the layer bits past four.
        const uint8_t* noDoodads = bind::NoDoodadCells(self);
        const uint16_t* extraLayers = bind::ExtraLayerBits(self);
        CImVector color = [&] { CImVector wxl_t; CImVector_ctor(&wxl_t); return wxl_t; }();

        for (uint32_t i = 0; i < stock::World_s_detailDoodadDensity; i++) {
            int32_t x = stock::CMapChunk_s_cells[i].x;
            int32_t y = stock::CMapChunk_s_cells[i].y;

            if ((noDoodads[y] & stock::s_bitMask[x]) >> stock::s_bitShift[x]) {
                continue;
            }

            const bool hole = g_groundEffects.holes
                ? limits::IsHole(self->m_header, self->m_header->m_flags, self->m_header->m_holes, stock::CMap_s_holeMask, y, x)
                : (self->m_header->m_holes & stock::CMap_s_holeMask[4 * (y >> 1) + (x >> 1)]) != 0;

            if (hole) {
                continue;
            }

            uint32_t layer = extraLayers ? bind::PredominantLayer(self, extraLayers, y, x)
                : (reinterpret_cast<uint16_t*>(self->m_lowQualityTexMap)[y] & stock::CMap_s_2bitSplatMask[x]) >> stock::CMap_s_2bitSplatShft[x];

            // Only a layer the chunk holds names the cell's ground effect.
            if (layer >= layerCount) {
                continue;
            }
            GroundEffectTextureRec* record = WowClientDB_GroundEffectTextureRec_GetRecord(&(stock::g_groundEffectTextureDB), self->m_layers[layer].m_offectId);

            if (!record) {
                if (!firstMissingEffect) {
                    firstMissingEffect = static_cast<uint32_t>(self->m_layers[layer].m_offectId);
                }
                cellsNoRow++;
                continue;
            }

            cellsWithRow++;
            uint32_t count = record->m_density;

            if (!count) {
                count = 8;
            }

            int32_t doodads[16];
            bind::FillDoodadSlots(record, doodads);

            uint32_t cellBase = 4 * (x + 8 * y);
            float cellX = x * 4.1666665f;
            float cellY = y * 4.1666665f;

            for (uint32_t j = 0; j < count; j++) {
                float u = CRandom_sfloat(seed);
                float v = CRandom_sfloat(seed);
                uint32_t id = doodads[(i + j) & 15];
                // The spot in the cell stays unrounded on the x87 for the triangle tests and, without colours, the
                // shadow; its stored floats give the position (native/X87.hpp).
                const double exactPx = static_cast<double>(u) * 2.0833333f + 2.0833333f;
                const double exactPy = static_cast<double>(v) * 2.0833333f + 2.0833333f;
                float px = static_cast<float>(exactPx);
                float py = static_cast<float>(exactPy);

                // A doodad the client's table lacks has no model to plant (the client reads past its list).
                if (!id || !bind::HasDoodad(id)) {
                    // A slot of id 0 is a bare spot the row leaves on purpose; an id the list lacks is a missing model.
                    if (!id) {
                        emptySlots++;
                    } else {
                        noModel++;
                        static uint32_t s_missing[16];
                        static uint32_t s_missingCount = 0;
                        bool known = false;
                        for (uint32_t m = 0; m < s_missingCount; m++) {
                            known = known || s_missing[m] == id;
                        }
                        if (!known && s_missingCount < 16) {
                            s_missing[s_missingCount++] = id;
                            ::wxl::Log::Warn("ground effects: doodad id {} (effect row {}) is not in the client's doodad list: no model", id, self->m_layers[layer].m_offectId);
                        }
                    }
                    continue;
                }

                CDetailDoodadData* data = TSBaseArray_CDetailDoodadData_operator(&(stock::CDetailDoodad_s_doodadList), id);
                position.x = -py;
                position.y = -px;

                uint32_t tri = 0;
                const double diagonal = -exactPx - -exactPy;

                if (diagonal < 0.0) {
                    tri = 1;
                }

                if (exactPx - 4.1666665f - -exactPy > 0.0) {
                    tri += 2;
                }

                tri += cellBase;
                C4Plane& plane = stock::CMapChunk_s_planes[tri];

                if (plane.n.z < 0.4f) {
                    tooSteep++;
                    continue;
                }

                double shadowPx = exactPx;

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

                    if (diagonal < 0.0) {
                        t = 1.0f - t;
                    }

                    // The gradient summed on the x87 from the unrounded s * t, each colour rounded where stored.
                    const double st = static_cast<double>(s) * t;
                    const C3Vector& edgeA = stock::CMapChunk_s_colorEdgeA[tri];
                    const C3Vector& base = stock::CMapChunk_s_colorBase[tri];
                    const C3Vector& edgeB = stock::CMapChunk_s_colorEdgeB[tri];
                    C3Vector shade = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, static_cast<float>(static_cast<double>(edgeA.x) * s + base.x + edgeB.x * st), static_cast<float>(static_cast<double>(edgeA.y) * s + base.y + edgeB.y * st), static_cast<float>(static_cast<double>(edgeA.z) * s + base.z + edgeB.z * st)); return wxl_t; }();
                    shadowPx = px;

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
                    float shadowX = static_cast<float>((shadowPx + cellX) * 1.92f);
                    int32_t sx = CMath_fint(shadowX - 0.5f);
                    float shadowY = static_cast<float>((static_cast<double>(py) + cellY) * 1.92f);
                    int32_t sy = CMath_fint(shadowY - 0.5f);

                    if (self->m_shadowMap[8 * sy + (sx >> 3)] & (1 << (sx & 7))) {
                        color.a = 0;
                    }
                }

                // The height from the plane through the unrounded differences, as Wow.exe keeps them on the x87.
                const double atX = static_cast<double>(position.x) - cellY;
                const double atY = static_cast<double>(position.y) - cellX;
                position.x = static_cast<float>(atX);
                position.y = static_cast<float>(atY);
                position.z = static_cast<float>(-((atX * plane.n.x + atY * plane.n.y + plane.d) / plane.n.z));

                float rotation = static_cast<float>((static_cast<double>(CRandom_sfloat(seed)) + 1.0f) * 3.1415927f);
                float scale = static_cast<float>(static_cast<double>(CRandom_sfloat(seed)) * 0.33f + 1.0f);

                stock::CDetailDoodadInst_AddDoodad(inst, nullptr, id, position, rotation, scale, plane.n, static_cast<uint16_t>(tri), color);
                added++;
            }
        }

        static uint32_t s_made = 0;
        static uint32_t s_totalAdded = 0, s_totalNoModel = 0, s_totalNoRow = 0;
        s_totalAdded += added, s_totalNoModel += noModel, s_totalNoRow += cellsNoRow;
        if (++s_made <= 4 || s_made % 512 == 0) {
            ::wxl::Log::Info("ground effects: chunk {}: {} layers, {} cells with an effect row, {} without (first effect id {}), {} doodads added, {} bare spots (slot id 0), {} skipped for a doodad id the list lacks, {} too steep; {} chunks so far: {} added, {} cells without a row, {} doodads without a model",
                             s_made, layerCount, cellsWithRow, cellsNoRow, firstMissingEffect, added, emptySlots, noModel, tooSteep, s_made, s_totalAdded, s_totalNoRow, s_totalNoModel);
        }
    }
}
