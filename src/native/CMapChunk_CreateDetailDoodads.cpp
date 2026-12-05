// SPDX-License-Identifier: GPL-3.0-or-later
// CMapChunk::CreateDetailDoodads replaced whole: a chunk's detail doodads (ground clutter). Cells are drawn at random
// from a seed of the chunk's place; each new cell gets its four triangles' planes and colour gradients in the client's
// statics. Each drawn cell then hands the doodads of its predominant layer's ground effect to the chunk's batches, with
// place, turn, size, normal, triangle and colour. Layers, no-doodad cells and 8x8 holes are read where newer files keep
// them; a layer past the chunk's count and a doodad the client's list lacks are left out. Counts are logged.
// Float steps follow Wow.exe's x87 at double precision: doubles where it keeps a value, a float cast where it stores.

#include "bind/ChunkLayers.hpp"
#include "bind/GroundEffects.hpp"
#include "limits/Holes.hpp"
#include "native/Natives.hpp"

#include "wxl/Log.hpp"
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

#include <cmath>
#include <cstdint>

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace stock
        {
            namespace off = ::wxl::offsets;
            inline const auto Random = reinterpret_cast<uint32_t(__cdecl*)(CRndSeed*)>(off::CRandom::uint32);
            inline const auto AllocInst = reinterpret_cast<CDetailDoodadInst*(__cdecl*)()>(off::CDetailDoodad::AllocInst);
            // C4Plane::From3Pos (thiscall on the plane): the three points.
            inline const auto PlaneFrom3Pos = reinterpret_cast<void(__fastcall*)(C4Plane*, void*, const C3Vector*, const C3Vector*,
                                                                                 const C3Vector*)>(off::C4Plane::From3Pos);
            // CDetailDoodadInst::AddDoodad (thiscall on the instance): id, place, turn, size, normal, triangle, colour.
            inline const auto AddDoodad =
                reinterpret_cast<void(__fastcall*)(CDetailDoodadInst*, void*, uint32_t, const C3Vector*, float, float, const C3Vector*,
                                                   uint16_t, const CImVector*)>(off::CDetailDoodadInst::AddDoodad);

            template <class T>
            T* At(uintptr_t address)
            {
                return reinterpret_cast<T*>(address);
            }

            // The client's tables of a cell's corners and triangles (each triangle a pair of corners and a pair of
            // vertex steps from the cell's corner in the grid of 17), and its per-column bit tables.
            inline const C3Vector* CellCorners() { return At<const C3Vector>(off::CMap::s_subchunkCoords); }
            inline const uint32_t* TriangleCorners() { return At<const uint32_t>(off::CMap::s_subchunkIndices); }
            inline const uint32_t* TriangleVertices() { return At<const uint32_t>(off::CMap::s_fanIndices); }
            inline const uint16_t* NoDoodadMask() { return At<const uint16_t>(off::s_bitMask); }
            inline const uint32_t* NoDoodadShift() { return At<const uint32_t>(off::s_bitShift); }
            inline const uint32_t* HoleMask() { return At<const uint32_t>(off::CMap::s_holeMask); }
            inline const uint16_t* LayerMask() { return At<const uint16_t>(off::CMap::s_2bitSplatMask); }
            inline const uint32_t* LayerShift() { return At<const uint32_t>(off::CMap::s_2bitSplatShft); }
        }

        constexpr float kCell = 4.1666665f;
        constexpr float kHalfCell = 2.0833333f;
        constexpr float kShadowScale = 1.92f;
        constexpr float kPi = 3.1415927f;
        constexpr float kSizeSpread = 0.33f;
        constexpr float kSteepest = 0.4f;
        constexpr uint32_t kTriangles = 256;
        constexpr int32_t kDefaultDensity = 8;
        constexpr int32_t kWhiteFlag = 0x2;
        constexpr uint32_t kTrackedMissing = 16;
        constexpr uint32_t kLogEvery = 512;

        /// The nearest integer, ties to even, as the x87 stores it: 0x80000000 for NaN and out of range.
        int32_t NearestInt(double v)
        {
            const double r = std::nearbyint(v);
            return r >= -2147483648.0 && r <= 2147483647.0 ? static_cast<int32_t>(r) : INT32_MIN;
        }

        /// The generator's seed of a chunk: its cell offset folded into 32 bits.
        CRndSeed SeedOf(const CMapChunk* chunk)
        {
            const uint32_t s = static_cast<uint32_t>(chunk->m_cOffset.x) | static_cast<uint32_t>(chunk->m_cOffset.y) << 16;
            CRndSeed seed;
            seed.rndacc = s;
            seed.rndvls = (s % 59) << 10 | (s % 61) << 2 | (s % 53) << 18 | (s % 47) << 26;
            return seed;
        }

        /// A draw as a float of [-1, 1]: the low 23 bits a mantissa of [1, 2), the high bit its side.
        float SignedDraw(CRndSeed& seed)
        {
            const uint32_t bits = stock::Random(&seed);
            const float unit = std::bit_cast<float>(0x3F800000u | (bits & 0x007FFFFFu));
            return (bits & 0x80000000u) ? 2.0f - unit : unit - 2.0f;
        }

        /// The statics' first clearing, once a process, each table behind its own bit of the guard.
        void ClearStatics()
        {
            namespace off = ::wxl::offsets;
            uint32_t& built = *stock::At<uint32_t>(off::CMapChunk::s_detailStaticsBuilt);
            if (!(built & 0x1))
            {
                built |= 0x1;
                C4Plane* planes = stock::At<C4Plane>(off::CMapChunk::s_planes);
                for (uint32_t i = 0; i < kTriangles; ++i)
                    planes[i].n = {0.0f, 0.0f, 1.0f}, planes[i].d = 0.0f;
            }
            if (!(built & 0x2))
            {
                built |= 0x2;
                C2iVector* cells = stock::At<C2iVector>(off::CMapChunk::s_cells);
                for (uint32_t i = 0; i < kTriangles; ++i)
                    cells[i] = {0, 0};
            }
            const uintptr_t colours[3] = {off::CMapChunk::s_colorBase, off::CMapChunk::s_colorEdgeA, off::CMapChunk::s_colorEdgeB};
            for (uint32_t t = 0; t < 3; ++t)
                if (!(built & (0x4u << t)))
                {
                    built |= 0x4u << t;
                    C3Vector* table = stock::At<C3Vector>(colours[t]);
                    for (uint32_t i = 0; i < kTriangles; ++i)
                        table[i] = {0.0f, 0.0f, 0.0f};
                }
        }

        /// Twice the red, green and blue of vertex colour `to` less those of `from` (BGRA words).
        C3Vector Doubled(uint32_t to, uint32_t from)
        {
            const auto channel = [&](uint32_t shift) {
                const int32_t delta = static_cast<int32_t>(to >> shift & 0xFF) - static_cast<int32_t>(from >> shift & 0xFF);
                return static_cast<float>(2 * delta);
            };
            return {channel(16), channel(8), channel(0)};
        }

        /// The planes and colour gradients of cell (col, row)'s four triangles.
        void BuildCell(const CMapChunk* chunk, uint32_t col, uint32_t row)
        {
            namespace off = ::wxl::offsets;
            const C3Vector* corners = stock::CellCorners();
            const uint32_t* pairs = stock::TriangleCorners();
            const uint32_t* steps = stock::TriangleVertices();
            const double offX = static_cast<double>(row) * static_cast<double>(-kCell);
            const double offY = static_cast<double>(col) * static_cast<double>(-kCell);
            const float offXf = static_cast<float>(offX), offYf = static_cast<float>(offY);
            const uint32_t corner = 17 * row + col, inner = corner + 9;
            const uint32_t cell = col + 8 * row;

            C3Vector centre;
            centre.x = static_cast<float>(corners[4].x + offX);
            centre.y = static_cast<float>(corners[4].y + offY);
            centre.z = chunk->m_height[inner];
            for (uint32_t j = 0; j < 4; ++j)
            {
                const C3Vector& ca = corners[pairs[2 * j]];
                const C3Vector& cb = corners[pairs[2 * j + 1]];
                const uint32_t va = corner + steps[2 * j], vb = corner + steps[2 * j + 1];
                // The first triangle adds the offsets as computed, the others as stored.
                const double dx = j == 0 ? offX : offXf, dy = j == 0 ? offY : offYf;
                C3Vector a, b;
                a.x = static_cast<float>(ca.x + dx), a.y = static_cast<float>(ca.y + dy), a.z = chunk->m_height[va];
                b.x = static_cast<float>(cb.x + dx), b.y = static_cast<float>(cb.y + dy), b.z = chunk->m_height[vb];
                const uint32_t tri = 4 * cell + j;
                stock::PlaneFrom3Pos(&stock::At<C4Plane>(off::CMapChunk::s_planes)[tri], nullptr, &centre, &b, &a);
                if (const uint32_t* shade = chunk->m_vertexShading)
                {
                    stock::At<C3Vector>(off::CMapChunk::s_colorBase)[tri] = Doubled(shade[inner], 0);
                    stock::At<C3Vector>(off::CMapChunk::s_colorEdgeA)[tri] = Doubled(shade[va], shade[inner]);
                    stock::At<C3Vector>(off::CMapChunk::s_colorEdgeB)[tri] = Doubled(shade[vb], shade[va]);
                }
            }
        }

        /// A cell the client's or the file's maps keep bare: no-doodad bit, or hole.
        bool Bare(const CMapChunk* chunk, uint32_t col, uint32_t row)
        {
            const uint8_t cells = bind::NoDoodadCells(chunk)[row];
            if ((cells & stock::NoDoodadMask()[col]) >> (stock::NoDoodadShift()[col] & 31))
                return true;
            const SMChunk* header = chunk->m_header;
            if (g_groundEffects.holes)
                return limits::IsHole(header, header->m_flags, header->m_holes, stock::HoleMask(), static_cast<int>(row),
                                      static_cast<int>(col));
            return (header->m_holes & stock::HoleMask()[4 * (row / 2) + col / 2]) != 0;
        }

        /// The layer cell (col, row) is mostly drawn with: a split tile's eight, else the client's 2-bit map.
        uint32_t CellLayer(const CMapChunk* chunk, const uint16_t* extra, uint32_t col, uint32_t row)
        {
            if (extra)
                return bind::PredominantLayer(chunk, extra, static_cast<int>(row), static_cast<int>(col));
            const uint16_t word = reinterpret_cast<const uint16_t*>(chunk->m_lowQualityTexMap)[row];
            return (word & stock::LayerMask()[col]) >> (stock::LayerShift()[col] & 31);
        }

        /// The ground effect record of an id, or null when the client's table has no row for it.
        const GroundEffectTextureRec* EffectRecord(int32_t id)
        {
            const auto& db = *stock::At<const WowClientDB_GroundEffectTextureRec>(::wxl::offsets::g_groundEffectTextureDB);
            if (id < db.m_minID || id > db.m_maxID || !db.m_recordsById)
                return nullptr;
            return db.m_recordsById[static_cast<uint32_t>(id) - static_cast<uint32_t>(db.m_minID)];
        }

        /// A colour channel from its triangle's gradient at (g, h), doubled values clamped to 255.
        uint8_t Channel(float base, float edgeA, float edgeB, float g, double gh)
        {
            float value = static_cast<float>(static_cast<double>(edgeA) * g + base + static_cast<double>(edgeB) * gh);
            if (value > 255.0f)
                value = 255.0f;
            return static_cast<uint8_t>(NearestInt(static_cast<double>(value) - 0.5) & 0xFF);
        }

        /// A shadow map coordinate (0 to 63) of a place `along` a cell's side and `cellStart` its cell's start.
        uint32_t ShadowCoord(double along, float cellStart)
        {
            const float scaled = static_cast<float>((along + cellStart) * static_cast<double>(kShadowScale));
            return static_cast<uint32_t>(NearestInt(static_cast<double>(scaled) - 0.5));
        }

        struct Counts
        {
            uint64_t chunks = 0, cellsWithRow = 0, cellsWithoutRow = 0, added = 0, emptySlots = 0, missingIds = 0, steep = 0;
        };
        Counts g_total;
        uint32_t g_missingSeen[kTrackedMissing];
        uint32_t g_missingSeenCount = 0;

        /// Warns once for each of the first doodad ids the client's list lacks.
        void WarnMissing(uint32_t id, int32_t effect)
        {
            for (uint32_t i = 0; i < g_missingSeenCount; ++i)
                if (g_missingSeen[i] == id)
                    return;
            if (g_missingSeenCount == kTrackedMissing)
                return;
            g_missingSeen[g_missingSeenCount++] = id;
            wxl::Log::Warn("ground effects: doodad {} of ground effect {} is not in the client's doodad list: left out", id, effect);
        }
    }

    // CMapChunk::CreateDetailDoodads (thiscall: the chunk in ecx).
    void __fastcall CMapChunk_CreateDetailDoodads(CMapChunk* self, void* /*edx*/)
    {
        namespace off = ::wxl::offsets;
        const uint32_t layerCount = bind::LayerCount(self);
        if (!layerCount || !CMapChunk_LoadDetailDoodadModels(self, nullptr))
            return;

        CRndSeed seed = SeedOf(self);
        CDetailDoodadInst* inst = stock::AllocInst();
        self->m_detailDoodadInst = inst;
        inst->m_chunk = self;
        if (*stock::At<const int32_t>(off::CWorld::detailDoodadTest))
            return;
        ClearStatics();

        // The cells: each draw a column and a row; a cell drawn again keeps the triangles it has.
        const uint32_t density = *stock::At<const uint32_t>(off::World::s_detailDoodadDensity);
        C2iVector* cells = stock::At<C2iVector>(off::CMapChunk::s_cells);
        uint64_t built = 0;
        for (uint32_t k = 0; k < density; ++k)
        {
            const uint32_t col = stock::Random(&seed) & 7;
            const uint32_t row = stock::Random(&seed) & 7;
            cells[k] = {static_cast<int32_t>(col), static_cast<int32_t>(row)};
            const uint64_t bit = uint64_t{1} << (col + 8 * row);
            if (built & bit)
                continue;
            built |= bit;
            BuildCell(self, col, row);
        }

        // The doodads of each drawn cell, a cell drawn twice planting twice.
        Counts counts;
        int32_t firstMissingEffect = 0;
        const uint16_t* extra = bind::ExtraLayerBits(self);
        const C4Plane* planes = stock::At<const C4Plane>(off::CMapChunk::s_planes);
        const C3Vector* colourBase = stock::At<const C3Vector>(off::CMapChunk::s_colorBase);
        const C3Vector* colourEdgeA = stock::At<const C3Vector>(off::CMapChunk::s_colorEdgeA);
        const C3Vector* colourEdgeB = stock::At<const C3Vector>(off::CMapChunk::s_colorEdgeB);
        const auto& doodadList = *stock::At<const TSGrowableArray_CDetailDoodadData_ptr>(off::CDetailDoodad::s_doodadList);
        for (uint32_t k = 0; k < density; ++k)
        {
            const uint32_t col = static_cast<uint32_t>(cells[k].x), row = static_cast<uint32_t>(cells[k].y);
            if (Bare(self, col, row))
                continue;
            const uint32_t layer = CellLayer(self, extra, col, row);
            if (layer >= layerCount)
                continue;
            const int32_t effect = static_cast<int32_t>(self->m_layers[layer].m_offectId);
            const GroundEffectTextureRec* record = EffectRecord(effect);
            if (!record)
            {
                if (!counts.cellsWithoutRow++)
                    firstMissingEffect = effect;
                continue;
            }
            ++counts.cellsWithRow;
            const int32_t count = record->m_density ? record->m_density : kDefaultDensity;
            int32_t slots[16];
            bind::FillDoodadSlots(record, slots);

            const uint32_t cell = col + 8 * row;
            const float rowStart = static_cast<float>(row) * kCell, colStart = static_cast<float>(col) * kCell;
            for (int32_t q = 0; q < count; ++q)
            {
                const float t1 = SignedDraw(seed), t2 = SignedDraw(seed);
                const double d1 = static_cast<double>(t1) * kHalfCell + kHalfCell;
                const double d2 = static_cast<double>(t2) * kHalfCell + kHalfCell;
                const uint32_t id = static_cast<uint32_t>(slots[(k + static_cast<uint32_t>(q)) % 16]);
                if (!id)
                {
                    ++counts.emptySlots;
                    continue;
                }
                if (!bind::HasDoodad(id))
                {
                    ++counts.missingIds;
                    WarnMissing(id, effect);
                    continue;
                }

                const bool upper = (-d1) - (-d2) < 0.0;
                const bool across = (d1 - static_cast<double>(kCell)) - (-d2) > 0.0;
                const uint32_t tri = 4 * cell + (upper ? 1 : 0) + (across ? 2 : 0);
                const C4Plane& plane = planes[tri];
                if (plane.n.z < kSteepest)
                {
                    ++counts.steep;
                    continue;
                }

                CImVector colour;
                const bool white = !self->m_vertexShading || (doodadList.m_data[id]->m_record->m_flags & kWhiteFlag);
                if (white)
                    colour.r = colour.g = colour.b = 255;
                else
                {
                    const bool firstLarger = std::fabs(t1) > std::fabs(t2);
                    const float g = firstLarger ? std::fabs(t1) : std::fabs(t2);
                    const float other = firstLarger ? t2 : t1;
                    float h = 0.5f - other * 0.5f;
                    if (upper)
                        h = 1.0f - h;
                    const double gh = static_cast<double>(g) * h;
                    const C3Vector& base = colourBase[tri];
                    const C3Vector& edgeA = colourEdgeA[tri];
                    const C3Vector& edgeB = colourEdgeB[tri];
                    colour.r = Channel(base.x, edgeA.x, edgeB.x, g, gh);
                    colour.g = Channel(base.y, edgeA.y, edgeB.y, g, gh);
                    colour.b = Channel(base.z, edgeA.z, edgeB.z, g, gh);
                }

                const float d1f = static_cast<float>(d1), d2f = static_cast<float>(d2);
                colour.a = 255;
                if (const uint8_t* shadow = self->m_shadowMap)
                {
                    const uint32_t u = ShadowCoord(white ? d1 : static_cast<double>(d1f), colStart);
                    const uint32_t v = ShadowCoord(d2f, rowStart);
                    if (shadow[8 * v + u / 8] >> (u % 8) & 1)
                        colour.a = 0;
                }

                const double x = -static_cast<double>(d2f) - rowStart;
                const double y = -static_cast<double>(d1f) - colStart;
                C3Vector position;
                position.x = static_cast<float>(x);
                position.y = static_cast<float>(y);
                position.z = static_cast<float>(-((x * plane.n.x + y * plane.n.y + plane.d) / plane.n.z));
                const float rotation = static_cast<float>((static_cast<double>(SignedDraw(seed)) + 1.0) * kPi);
                const float scale = static_cast<float>(static_cast<double>(SignedDraw(seed)) * kSizeSpread + 1.0);
                stock::AddDoodad(inst, nullptr, id, &position, rotation, scale, &plane.n, static_cast<uint16_t>(tri), &colour);
                ++counts.added;
            }
        }

        const uint64_t chunk = g_total.chunks++;
        g_total.cellsWithRow += counts.cellsWithRow, g_total.cellsWithoutRow += counts.cellsWithoutRow;
        g_total.added += counts.added, g_total.emptySlots += counts.emptySlots;
        g_total.missingIds += counts.missingIds, g_total.steep += counts.steep;
        if (chunk < 4 || chunk % kLogEvery == 0)
            wxl::Log::Info("ground effects: chunk {},{}: {} layers, {} cells with a ground effect row, {} without (first effect {}), "
                           "{} doodads added, {} empty slots, {} ids not in the doodad list, {} too steep; {} chunks so far: "
                           "{} cells with a row, {} without, {} doodads, {} empty slots, {} missing ids, {} too steep",
                           self->m_cOffset.x, self->m_cOffset.y, layerCount, counts.cellsWithRow, counts.cellsWithoutRow,
                           firstMissingEffect, counts.added, counts.emptySlots, counts.missingIds, counts.steep, chunk + 1,
                           g_total.cellsWithRow, g_total.cellsWithoutRow, g_total.added, g_total.emptySlots, g_total.missingIds,
                           g_total.steep);
    }
}
