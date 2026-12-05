// SPDX-License-Identifier: GPL-3.0-or-later
// A terrain chunk's liquids made again: the first liquid already in its list freed, then one liquid for each
// liquid bit of its header (the old MCLQ blocks, taken in bit order), then one for each instance its tile's MH2O
// data holds for it (only the instances the client's tables and the data can take, bind/Liquids.hpp), each linked
// at the end of the chunk's list; the chunk's deep and fishable bits set from its MH2O entry, its liquid box
// updated, and a chunk that mixes liquid types told in the log.

#include "bind/Liquids.hpp"
#include "limits/LiquidInstances.hpp"
#include "native/Natives.hpp"

#include "wxl/Log.hpp"
#include "wxl/offsets/CBitArray.hpp"
#include "wxl/offsets/CChunkLiquid.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/Liquid.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/S.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace stock
        {
            namespace off = ::wxl::offsets;
            inline const auto AllocChunkLiquid = reinterpret_cast<CChunkLiquid*(__cdecl*)()>(off::CMap::AllocChunkLiquid);
            inline const auto FreeChunkLiquid = reinterpret_cast<void(__cdecl*)(CChunkLiquid*)>(off::CMap::FreeChunkLiquid);
            inline const auto Purge = reinterpret_cast<void(__fastcall*)(CChunkLiquid*, void*)>(off::CChunkLiquid::Purge);
            inline const auto CreateVertXY = reinterpret_cast<void(__fastcall*)(CChunkLiquid*, void*)>(off::CChunkLiquid::CreateVertXY);
            inline const auto SMemAlloc = reinterpret_cast<void*(__stdcall*)(size_t, const char*, int32_t, uint32_t)>(off::SMemAlloc);
            inline const auto ChunkVertexDataCtor =
                reinterpret_cast<void*(__fastcall*)(void*, void*, const void*, int32_t)>(off::Liquid::CChunkVertexData::ctor);
            inline const auto InstanceVertexDataCtor = reinterpret_cast<void*(__fastcall*)(void*, void*, const Liquid::CAreaData*,
                                                                                           const SMLiquidInstance*)>(off::Liquid::CInstanceVertexData::ctor);
            inline const auto HasData = reinterpret_cast<bool(__fastcall*)(const Liquid::CAreaData*, void*)>(off::Liquid::CAreaData::HasData);
            inline const auto GetChunkDesc = reinterpret_cast<const SMLiquidChunkDesc*(__fastcall*)(const Liquid::CAreaData*, void*, int32_t,
                                                                                                    int32_t)>(off::Liquid::CAreaData::GetChunkDesc);
            inline const auto GetDeepTable = reinterpret_cast<const void*(__fastcall*)(const Liquid::CAreaData*, void*,
                                                                                       const SMLiquidChunkDesc*)>(off::Liquid::CAreaData::GetDeepTable);
            inline const auto GetFishableTable = reinterpret_cast<const void*(__fastcall*)(const Liquid::CAreaData*, void*,
                                                                                           const SMLiquidChunkDesc*)>(off::Liquid::CAreaData::GetFishableTable);
            inline const auto GetInstanceDesc = reinterpret_cast<const SMLiquidInstance*(__fastcall*)(const Liquid::CAreaData*, void*,
                                                                                                      const SMLiquidChunkDesc*, uint32_t)>(
                off::Liquid::CAreaData::GetInstanceDesc);
            inline const auto GetExistsTable = reinterpret_cast<const void*(__fastcall*)(const Liquid::CAreaData*, void*,
                                                                                         const SMLiquidInstance*)>(off::Liquid::CAreaData::GetExistsTable);
            inline const auto SetRawData = reinterpret_cast<void(__fastcall*)(CBitArray*, void*, const void*, uint32_t, bool)>(off::CBitArray::SetRawData);
            inline const auto GetLiquidBounds = reinterpret_cast<void(__fastcall*)(CMapChunk*, void*, CAaBox*)>(off::CMapChunk::GetLiquidBounds);
            inline int32_t MapId() { return *reinterpret_cast<const int32_t*>(off::s_mapId); }
            inline const WowClientDB_LiquidTypeRec& TypeTable() { return *reinterpret_cast<const WowClientDB_LiquidTypeRec*>(off::g_liquidTypeDB); }
            inline const WowClientDB_LiquidMaterialRec& MaterialTable()
            {
                return *reinterpret_cast<const WowClientDB_LiquidMaterialRec*>(off::g_liquidMaterialDB);
            }
        }

        /// The source name and line the vertex data blocks are allocated under (the line is not the client's: 0).
        constexpr const char* kSourceName = ".\\MapChunk.cpp";
        constexpr int32_t kSourceLine = 0;

        /// The liquid bits of a chunk header's flags (water, ocean, magma, slime), one MCLQ block each.
        constexpr uint32_t kFirstLiquidBit = 0x4;
        constexpr uint32_t kLiquidBits = 4;
        /// Outland's map, whose magma is its own liquid type.
        constexpr int32_t kOutlandMap = 530;
        constexpr uint32_t kMagmaBit = 2;
        constexpr int32_t kOutlandMagmaType = 15;

        /// An MCLQ block covers the whole chunk.
        constexpr int32_t kChunkTiles = 8;
        /// Bits of a chunk's deep and fishable tables (8 x 8 tiles).
        constexpr uint32_t kChunkTileBits = 64;
        /// Chunks of a tile on each side.
        constexpr int32_t kTileChunks = 16;

        /// The liquids the mixed types log looks at (it prints the first four types), how many chunks it tells.
        constexpr uint32_t kLoggedLiquids = 8;
        constexpr uint32_t kToldChunks = 24;
        uint32_t g_mixedChunks = 0;

        constexpr float kFloatMax = 3.4028235e38f;

        // --- the chunk's liquid list: its links are the liquids' m_chunkLink, the terminator's address tagged by bit 0 ---

        bool IsLiquid(const CChunkLiquid* p) { return p && !(reinterpret_cast<uintptr_t>(p) & 1); }

        TSLink_CChunkLiquid* LinkOf(CChunkLiquid* liquid, ptrdiff_t linkOffset)
        {
            return reinterpret_cast<TSLink_CChunkLiquid*>(reinterpret_cast<uint8_t*>(liquid) + linkOffset);
        }

        /// The link after `link` in its list: the next liquid's link, or the terminator (a tagged address).
        TSLink_CChunkLiquid* NextLink(const TSLink_CChunkLiquid* link)
        {
            if (!link->m_next)
                return nullptr;
            if (!IsLiquid(link->m_next))
                return reinterpret_cast<TSLink_CChunkLiquid*>(reinterpret_cast<uintptr_t>(link->m_next) & ~uintptr_t{1});
            return LinkOf(link->m_next, offsetof(CChunkLiquid, m_chunkLink));
        }

        /// The liquid taken out of whatever list its chunk link is in; both its pointers zeroed.
        void Unlink(CChunkLiquid* liquid)
        {
            TSLink_CChunkLiquid& link = liquid->m_chunkLink;
            if (link.m_prevLink)
            {
                if (TSLink_CChunkLiquid* next = NextLink(&link))
                    next->m_prevLink = link.m_prevLink;
                link.m_prevLink->m_next = link.m_next;
            }
            link.m_prevLink = nullptr;
            link.m_next = nullptr;
        }

        /// The liquid linked last in the chunk's list, before its terminator.
        void LinkLast(CMapChunk* self, CChunkLiquid* liquid)
        {
            TSExplicitList_CChunkLiquid_112& list = self->m_liquidChunkLinkList;
            Unlink(liquid);
            TSLink_CChunkLiquid* link = LinkOf(liquid, list.m_linkoffset);
            TSLink_CChunkLiquid* last = list.m_terminator.m_prevLink;
            link->m_prevLink = last;
            link->m_next = last->m_next;
            last->m_next = liquid;
            list.m_terminator.m_prevLink = link;
        }

        CChunkLiquid* FirstLiquid(CMapChunk* self)
        {
            CChunkLiquid* first = self->m_liquidChunkLinkList.m_terminator.m_next;
            return IsLiquid(first) ? first : nullptr;
        }

        CChunkLiquid* NextLiquid(CMapChunk* self, CChunkLiquid* liquid)
        {
            CChunkLiquid* next = LinkOf(liquid, self->m_liquidChunkLinkList.m_linkoffset)->m_next;
            return IsLiquid(next) ? next : nullptr;
        }

        /// The first liquid of the list freed, if any: unlinked, purged, given back to the client's pool. The ones after
        /// it stay where they are.
        void FreeFirstLiquid(CMapChunk* self)
        {
            CChunkLiquid* first = FirstLiquid(self);
            if (!first)
                return;
            Unlink(first);
            stock::Purge(first, nullptr);
            stock::FreeChunkLiquid(first);
        }

        /// A new liquid of the client's pool, linked last in the chunk's list, with the fields every liquid shares. The
        /// floats are copied as bytes (a NaN kept bit for bit).
        CChunkLiquid* NewLiquid(CMapChunk* self, int32_t type, int32_t format, const float* minHeight, const float* maxHeight)
        {
            CChunkLiquid* liquid = stock::AllocChunkLiquid();
            LinkLast(self, liquid);
            liquid->m_type = type;
            liquid->m_owner = self;
            liquid->m_vertexFormat = format;
            std::memcpy(&liquid->m_topLeftCoords, &self->m_topLeftCoords, sizeof(C3Vector));
            std::memcpy(&liquid->m_height.x, minHeight, sizeof(float));
            std::memcpy(&liquid->m_height.y, maxHeight, sizeof(float));
            return liquid;
        }

        template <class Rec, class Table>
        const Rec* Row(const Table& table, int32_t id)
        {
            if (!table.m_recordsById || id < table.m_minID || id > table.m_maxID)
                return nullptr;
            return table.m_recordsById[id - table.m_minID];
        }

        /// The MCLQ blocks: one liquid for each liquid bit set in the header, the blocks taken in bit order.
        void OldFormatLiquids(CMapChunk* self)
        {
            SMLiquidChunk* block = self->m_liquid;
            if (!block)
                return;
            const uint32_t flags = self->m_header->m_flags;
            for (uint32_t k = 0; k < kLiquidBits; ++k)
            {
                if (!(flags & (kFirstLiquidBit << k)))
                    continue;
                int32_t type = static_cast<int32_t>(k) + 1;
                if (k == kMagmaBit && stock::MapId() == kOutlandMap)
                    type = kOutlandMagmaType;
                // The client's tables hold the base types; a missing row stops the process, as the client's would.
                const LiquidTypeRec* typeRow = Row<LiquidTypeRec>(stock::TypeTable(), type);
                const LiquidMaterialRec* material = typeRow ? Row<LiquidMaterialRec>(stock::MaterialTable(), typeRow->m_materialID) : nullptr;
                if (!material)
                    std::abort();
                const int32_t format = material->m_lvf;

                CChunkLiquid* liquid = NewLiquid(self, type, format, &block->m_minHeight, &block->m_maxHeight);
                liquid->m_tileBegin = {0, 0};
                liquid->m_tileEnd = {kChunkTiles, kChunkTiles};
                liquid->m_tiles = reinterpret_cast<uint8_t*>(&block->m_tiles);
                liquid->m_vertexData = nullptr;
                if (void* memory = stock::SMemAlloc(sizeof(Liquid::CChunkVertexData), kSourceName, kSourceLine, 0))
                {
                    stock::ChunkVertexDataCtor(memory, nullptr, block->m_verts, format);
                    liquid->m_vertexData = static_cast<Liquid::IVertexData*>(memory);
                }
                stock::CreateVertXY(liquid, nullptr);
                ++block;
            }
        }

        /// The chunk's number in its tile's MH2O table, or 256 (no entry) when its index lies outside the tile.
        uint32_t ChunkNumber(const CMapChunk* self)
        {
            const int32_t x = self->m_aIndex.x, y = self->m_aIndex.y;
            if (x < 0 || x >= kTileChunks || y < 0 || y >= kTileChunks)
                return 256;
            return static_cast<uint32_t>(x + kTileChunks * y);
        }

        /// One liquid for an MH2O instance the client can take, in the format `format`.
        void InstanceLiquid(CMapChunk* self, const Liquid::CAreaData* data, const SMLiquidInstance* instance, int32_t format)
        {
            bind::CountBound(instance->m_liquidType, format);
            CChunkLiquid* liquid = NewLiquid(self, instance->m_liquidType, format, &instance->m_minHeight, &instance->m_maxHeight);
            // The tile rectangle as the client keeps it: x from the instance's rows, y from its columns.
            liquid->m_tileBegin = {instance->m_yOffset, instance->m_xOffset};
            liquid->m_tileEnd = {instance->m_yOffset + instance->m_height, instance->m_xOffset + instance->m_width};
            if (bind::ClientReads(instance, format))
            {
                liquid->m_vertexData = nullptr;
                if (void* memory = stock::SMemAlloc(sizeof(Liquid::CInstanceVertexData), kSourceName, kSourceLine, 0))
                {
                    stock::InstanceVertexDataCtor(memory, nullptr, data, instance);
                    liquid->m_vertexData = static_cast<Liquid::IVertexData*>(memory);
                }
            }
            else
            {
                liquid->m_vertexData = bind::NewInstanceVertices(data, instance, format);
            }
            const uint32_t bits = static_cast<uint32_t>(instance->m_width) * instance->m_height;
            stock::SetRawData(&liquid->m_tileBits, nullptr, stock::GetExistsTable(data, nullptr, instance), bits, false);
            stock::CreateVertXY(liquid, nullptr);
        }

        /// The tile's MH2O instances of the chunk, when its entry lies inside the data: its deep and fishable bits, then
        /// one liquid for each instance bind::BindInstance keeps.
        void TileLiquids(CMapChunk* self)
        {
            const auto* area = reinterpret_cast<const CMapArea*>(self->m_parentLinkList.m_terminator.m_next->m_ref);
            const Liquid::CAreaData* data = area->m_liquid;
            if (!data || !stock::HasData(data, nullptr))
                return;
            if (!limits::ChunkFits(bind::LiquidsOf(data), ChunkNumber(self)))
                return;
            const SMLiquidChunkDesc* entry = stock::GetChunkDesc(data, nullptr, self->m_aIndex.x, self->m_aIndex.y);
            stock::SetRawData(&self->m_deepBits, nullptr, stock::GetDeepTable(data, nullptr, entry), kChunkTileBits, false);
            stock::SetRawData(&self->m_fishableBits, nullptr, stock::GetFishableTable(data, nullptr, entry), kChunkTileBits, false);
            for (uint32_t i = 0; i < entry->m_layerCount; ++i)
            {
                const SMLiquidInstance* instance = stock::GetInstanceDesc(data, nullptr, entry, i);
                const int32_t format = bind::BindInstance(data, instance);
                if (format < 0)
                    continue;
                InstanceLiquid(self, data, instance, format);
            }
        }

        /// A chunk whose first liquids are not all of one type: counted, and told for the first chunks.
        void TellMixedTypes(CMapChunk* self)
        {
            int32_t types[kLoggedLiquids] = {};
            uint32_t seen = 0;
            for (CChunkLiquid* l = FirstLiquid(self); l && seen < kLoggedLiquids; l = NextLiquid(self, l))
                types[seen++] = l->m_type;
            bool mixed = false;
            for (uint32_t i = 1; i < seen; ++i)
                mixed = mixed || types[i] != types[0];
            if (!mixed)
                return;
            if (g_mixedChunks < UINT32_MAX)
                ++g_mixedChunks;
            if (g_mixedChunks > kToldChunks)
                return;
            wxl::Log::Info("liquids: chunk ({}, {}) of its tile holds {} instances of several types: {} {} {} {}", self->m_aIndex.x,
                           self->m_aIndex.y, seen, types[0], types[1], types[2], types[3]);
        }

        void UpdateBounds(CMapChunk* self)
        {
            if (!FirstLiquid(self))
            {
                self->m_liquidBounds.b = {kFloatMax, kFloatMax, kFloatMax};
                self->m_liquidBounds.t = {-kFloatMax, -kFloatMax, -kFloatMax};
                return;
            }
            stock::GetLiquidBounds(self, nullptr, &self->m_liquidBounds);
        }
    }

    void __fastcall CMapChunk_CreateLiquids(CMapChunk* self, void* /*edx*/, bool /*firstUse*/)
    {
        FreeFirstLiquid(self);
        OldFormatLiquids(self);
        TileLiquids(self);
        TellMixedTypes(self);
        UpdateBounds(self);
    }
}
