// SPDX-License-Identifier: GPL-3.0-or-later
// A chunk's liquids, native and Wow.exe's own CMapChunk::CreateLiquids (thiscall, by its address) on the same chunk
// with the same stand-ins: the old format's MCLQ blocks (each liquid bit alone and mixed, on Outland's map and on
// another, the blocks taken in order), alone and beside the tile's MH2O instances; a chunk whose list already holds
// two liquids (the first one only freed). Then what the native function does on its own: a chunk entry past the
// tile's MH2O data leaves the chunk's deep and fishable bits as they were. Included by LiquidsTest.cpp, after its
// helpers; its headers come from there, before the client's names are brought in.

namespace
{
    namespace cleanroom_liquids
    {
        /// What one call left in the chunk: each liquid (links cleared) with the first bytes of its vertex reader
        /// (the size of the smaller reader, the MCLQ one), the deep and fishable bits, the liquid box.
        struct Outcome
        {
            std::vector<CChunkLiquid> liquids;
            std::vector<std::vector<uint8_t>> readers;
            CBitArray deep{}, fishable{};
            CAaBox bounds{};
        };

        bool SameBytes(const void* a, const void* b, size_t n) { return std::memcmp(a, b, n) == 0; }

        bool operator==(const Outcome& a, const Outcome& b)
        {
            return a.liquids.size() == b.liquids.size() &&
                   (a.liquids.empty() || SameBytes(a.liquids.data(), b.liquids.data(), a.liquids.size() * sizeof(CChunkLiquid))) &&
                   a.readers == b.readers && SameBytes(&a.deep, &b.deep, sizeof a.deep) &&
                   SameBytes(&a.fishable, &b.fishable, sizeof a.fishable) && SameBytes(&a.bounds, &b.bounds, sizeof a.bounds);
        }

        std::vector<CChunkLiquid*> ListOf(Tile& t)
        {
            std::vector<CChunkLiquid*> all;
            auto& list = t.chunk.m_liquidChunkLinkList;
            for (CChunkLiquid* l = list.m_terminator.m_next; !(reinterpret_cast<uintptr_t>(l) & 1);
                 l = reinterpret_cast<TSLink_CChunkLiquid*>(reinterpret_cast<uint8_t*>(l) + list.m_linkoffset)->m_next)
                all.push_back(l);
            return all;
        }

        Outcome Collect(Tile& t)
        {
            Outcome o;
            for (CChunkLiquid* l : ListOf(t))
            {
                CChunkLiquid copy = *l;
                std::vector<uint8_t> reader(sizeof(Liquid::CChunkVertexData), 0);
                if (l->m_vertexData)
                    std::memcpy(reader.data(), l->m_vertexData, reader.size());
                copy.m_vertexData = nullptr;
                copy.m_link = copy.m_updateLink = copy.m_chunkLink = {};
                o.liquids.push_back(copy);
                o.readers.push_back(reader);
            }
            o.deep = t.chunk.m_deepBits;
            o.fishable = t.chunk.m_fishableBits;
            o.bounds = t.chunk.m_liquidBounds;
            return o;
        }

        /// One call on chunk c from an empty list.
        Outcome RunOn(CreateFn fn, Tile& t, int32_t c)
        {
            t.At(c);
            t.chunk.m_deepBits = {};
            t.chunk.m_fishableBits = {};
            fn(&t.chunk, nullptr, false);
            return Collect(t);
        }

        int32_t& MapId() { return *reinterpret_cast<int32_t*>(off::s_mapId); }

        /// Four MCLQ blocks, each told apart by its heights, its vertices and its tiles.
        std::vector<SMLiquidChunk> Blocks()
        {
            std::vector<SMLiquidChunk> blocks(4);
            for (uint32_t k = 0; k < blocks.size(); ++k)
            {
                SMLiquidChunk& b = blocks[k];
                std::memset(&b, 0, sizeof b);
                b.m_minHeight = 10.0f + static_cast<float>(k);
                b.m_maxHeight = 20.0f + static_cast<float>(k);
                for (uint32_t v = 0; v < 81; ++v)
                {
                    // Both halves of a vertex read as a sane float, whichever of them a reader takes as its height.
                    const float half[2] = {100.0f + static_cast<float>(k) + 0.5f * static_cast<float>(v), 3.0f + static_cast<float>(k)};
                    std::memcpy(&b.m_verts[v], half, sizeof half);
                }
                for (uint32_t y = 0; y < 8; ++y)
                    for (uint32_t x = 0; x < 8; ++x)
                        b.m_tiles.m_tiles[y][x] = static_cast<char>((x + 3 * y + k) % 4 + (x == y ? 0x40 : 0));
            }
            return blocks;
        }

        /// The types the liquid bits make, in bit order: water 1, ocean 2, magma 3 (15 on Outland's map), slime 4.
        std::vector<int32_t> TypesOf(uint32_t flags, int32_t map)
        {
            std::vector<int32_t> types;
            for (int32_t k = 0; k < 4; ++k)
                if (flags & (0x4u << k))
                    types.push_back(k == 2 && map == 530 ? 15 : k + 1);
            return types;
        }

        int32_t LvfOf(int32_t type)
        {
            const LiquidTypeRec* row = g_typesById[type - 1];
            return g_materialsById[row->m_materialID - 1]->m_lvf;
        }

        /// The old format beside Wow.exe's own: each liquid bit alone and mixed, Outland's map and another; the blocks
        /// taken one per bit set, in order.
        void OldFormat()
        {
            std::vector<SMLiquidChunk> blocks = Blocks();
            Tile t;
            t.Set(Build({{}}));
            t.area.m_liquid = nullptr;   // no MH2O: the MCLQ blocks alone
            t.chunk.m_liquid = blocks.data();
            const int32_t savedMap = MapId();
            const uint32_t flagSets[] = {0x4, 0x8, 0x10, 0x20, 0x14, 0x28, 0x24, 0x3C};
            const int32_t maps[] = {530, 0};
            bool same = true, ours = true, outland = false, other = false;
            for (int32_t map : maps)
                for (uint32_t flags : flagSets)
                {
                    MapId() = map;
                    t.header.m_flags = flags;
                    const Outcome theirs = RunOn(kTheirs, t, 3);
                    const Outcome mine = RunOn(kOurs, t, 3);
                    same = same && theirs == mine;
                    const std::vector<int32_t> types = TypesOf(flags, map);
                    bool fields = mine.liquids.size() == types.size();
                    for (size_t j = 0; fields && j < types.size(); ++j)
                    {
                        const CChunkLiquid& l = mine.liquids[j];
                        fields = l.m_type == types[j] && l.m_vertexFormat == LvfOf(types[j]) && l.m_height.x == blocks[j].m_minHeight &&
                                 l.m_height.y == blocks[j].m_maxHeight && l.m_tiles == reinterpret_cast<uint8_t*>(&blocks[j].m_tiles) &&
                                 l.m_tileBegin.x == 0 && l.m_tileBegin.y == 0 && l.m_tileEnd.x == 8 && l.m_tileEnd.y == 8 &&
                                 l.m_owner == &t.chunk && !l.m_tileBits.m_array;
                        outland = outland || (map == 530 && l.m_type == 15);
                        other = other || (map != 530 && l.m_type == 3);
                    }
                    ours = ours && fields;
                }
            Check(same, "MCLQ: each liquid bit alone and mixed, on map 530 and another: Wow.exe's liquids, readers, bits and box");
            Check(ours && outland && other,
                  "MCLQ: one liquid a bit set, in bit order, block k taken for the k-th; magma type 15 on map 530, 3 elsewhere");

            // The MCLQ blocks first, then the tile's MH2O instances of the chunk.
            t.Clear();
            t.Set(Build({{{1, 0, 0, 0, 8, 8, 5, 0}, {5, 2, 2, 1, 3, 4, 1, 2, true}}}));
            t.chunk.m_liquid = blocks.data();
            MapId() = 0;
            t.header.m_flags = 0x4 | 0x10;
            const Outcome theirs = RunOn(kTheirs, t, 0);
            const Outcome mine = RunOn(kOurs, t, 0);
            Check(theirs == mine && mine.liquids.size() == 4 && mine.liquids[0].m_type == 1 && mine.liquids[1].m_type == 3 &&
                      mine.liquids[2].m_type == 1 && mine.liquids[3].m_type == 5,
                  "MCLQ beside MH2O: the blocks' liquids first, then the instances', as Wow.exe's");
            t.Clear();
            t.chunk.m_liquid = nullptr;
            t.header.m_flags = 0;
            MapId() = savedMap;
        }

        // --- a list not empty on entry: what is purged and freed ---

        struct Purged
        {
            CChunkLiquid* liquid;
            TSLink_CChunkLiquid link;   ///< its chunk link when purged
        };
        std::vector<Purged> g_purged;
        std::vector<CChunkLiquid*> g_freed;
        void __fastcall RecordPurge(CChunkLiquid* l, void*) { g_purged.push_back({l, l->m_chunkLink}); }
        void __cdecl RecordFree(CChunkLiquid* l)
        {
            g_freed.push_back(l);
            FreeLiquid(l);
        }

        void Swap(uintptr_t at, const void* with)
        {
            stock::Unstub(at);
            stock::Stub(at, with);
        }

        struct Refill
        {
            CChunkLiquid* first = nullptr;
            CChunkLiquid* second = nullptr;
            std::vector<Purged> purged;
            std::vector<CChunkLiquid*> freed, left;
            Outcome outcome;
        };

        /// Chunk 0's two liquids made (by the native function), then `fn` on chunk 1 (dry) with that list.
        Refill RefillOn(CreateFn fn, Tile& t)
        {
            Refill r;
            t.At(0);
            kOurs(&t.chunk, nullptr, false);
            const std::vector<CChunkLiquid*> two = ListOf(t);
            if (two.size() != 2)
                return r;
            r.first = two[0], r.second = two[1];
            t.chunk.m_aIndex = {1, 0};
            t.chunk.m_cOffset = {0, 1};
            g_purged.clear(), g_freed.clear();
            fn(&t.chunk, nullptr, false);
            r.purged = g_purged, r.freed = g_freed;
            r.left = ListOf(t);
            r.outcome = Collect(t);
            t.Clear();
            return r;
        }

        void NonEmptyList()
        {
            Tile t;
            t.Set(Build({{{1, 0, 0, 0, 8, 8, 5, 0}, {5, 2, 0, 0, 2, 2, 1, 2}}, {}}));
            stock::Stub(off::CChunkLiquid::Purge, reinterpret_cast<const void*>(&RecordPurge));
            Swap(off::CMap::FreeChunkLiquid, reinterpret_cast<const void*>(&RecordFree));
            const Refill theirs = RefillOn(kTheirs, t), ours = RefillOn(kOurs, t);
            Swap(off::CMap::FreeChunkLiquid, reinterpret_cast<const void*>(&FreeLiquid));
            stock::Unstub(off::CChunkLiquid::Purge);
            auto firstOnly = [](const Refill& r) {
                return r.first && r.purged.size() == 1 && r.purged[0].liquid == r.first && !r.purged[0].link.m_prevLink &&
                       !r.purged[0].link.m_next && r.freed.size() == 1 && r.freed[0] == r.first && r.left.size() == 1 &&
                       r.left[0] == r.second;
            };
            Check(firstOnly(theirs) && firstOnly(ours),
                  "two liquids on entry: the first unlinked (links zeroed), purged and freed, the second left in the list, "
                  "by Wow.exe's and ours");
            Check(theirs.outcome == ours.outcome, "two liquids on entry: the same list, bits and box after, as Wow.exe's");
        }

        // --- a chunk entry past the tile's MH2O data (ours alone) ---

        void Patch(std::vector<uint8_t>& file, size_t at, uint32_t value) { std::memcpy(&file[8 + at], &value, sizeof value); }

        bool BitsKept(Tile& t, int32_t c)
        {
            const CBitArray mark{reinterpret_cast<char*>(uintptr_t{0x1230}), 77, false, {}};
            t.At(c);
            t.chunk.m_deepBits = mark;
            t.chunk.m_fishableBits = mark;
            kOurs(&t.chunk, nullptr, false);
            const CAaBox& box = t.chunk.m_liquidBounds;
            const bool kept = SameBytes(&t.chunk.m_deepBits, &mark, sizeof mark) && SameBytes(&t.chunk.m_fishableBits, &mark, sizeof mark);
            const bool empty = ListOf(t).empty() && box.b.x == FLT_MAX && box.b.z == FLT_MAX && box.t.x == -FLT_MAX && box.t.z == -FLT_MAX;
            t.chunk.m_deepBits = {};
            t.chunk.m_fishableBits = {};
            return kept && empty;
        }

        void EntryOutside()
        {
            Tile t;
            std::vector<uint8_t> file = Build({{{1, 0, 0, 0, 8, 8, 5, 0}}, {}, {{2, 2, 0, 0, 8, 8, 0, 2}}});
            Patch(file, 4, 0x01000000);   // chunk 0: its instances run past the data
            Patch(file, 12 * 2 + 8, 0x7FFFFF00);   // chunk 2: its attributes past the data
            t.Set(file);
            const bool past = BitsKept(t, 0) && BitsKept(t, 2);
            // Chunk 1 of the same data fits: its bits are set (the data is one the client calls a tile's).
            t.At(1);
            t.chunk.m_deepBits = {};
            kOurs(&t.chunk, nullptr, false);
            const bool control = t.chunk.m_deepBits.m_array != nullptr;
            t.Clear();
            t.chunk.m_deepBits = {};
            t.chunk.m_fishableBits = {};

            // Its size says 64 bytes; the buffer behind it is a whole chunk table of zeros, so no read leaves it.
            std::vector<uint8_t> shortFile = {'O', '2', 'H', 'M', 64, 0, 0, 0};
            shortFile.resize(8 + limits::kChunkTableBytes, 0);
            t.Set(shortFile);
            const bool small = BitsKept(t, 0);
            Check(past && control, "a chunk entry whose instances or attributes run past the MH2O data: no liquid, the deep "
                                   "and fishable bits kept, an empty box (a fitting entry of the same data sets them)");
            Check(small, "MH2O data shorter than its chunk table: no liquid, the deep and fishable bits kept");
        }
    }

    void CleanroomLiquids()
    {
        cleanroom_liquids::OldFormat();
        cleanroom_liquids::NonEmptyList();
        cleanroom_liquids::EntryOutside();
    }
}
