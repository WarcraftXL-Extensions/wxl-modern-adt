// SPDX-License-Identifier: GPL-3.0-or-later
// A tile's far object file (_obj1) by tag.

#include "far/Obj1.hpp"

#include "wxl/formats/Chunks.hpp"

#include <cstdio>
#include <cstring>

namespace wxl_modern_adt::distance
{
    using wxl::formats::Chunk;
    using wxl::formats::Chunks;
    using wxl::formats::Tag;

    namespace
    {
        /// The chunk's whole records; a ragged tail is ignored and named.
        template <class T>
        std::span<const T> Records(const Chunk& chunk, uint32_t& problems)
        {
            if (!chunk.Exact<T>())
                problems |= kRaggedChunk;
            return chunk.Array<T>();
        }

        /// A list that must hold one entry for each of another's records: kept when it does, else dropped and named.
        template <class T>
        void Paired(std::span<const T>& list, size_t count, uint32_t problem, uint32_t& problems)
        {
            if (list.empty())
                return;
            if (list.size() != count)
            {
                problems |= problem;
                list = {};
            }
        }

        bool RangeFits(uint32_t start, uint32_t count, size_t size)
        {
            return start <= size && count <= size - start;
        }

        int LevelOf(const uint32_t (&start)[3], const uint32_t (&count)[3], uint32_t index)
        {
            for (int level = 0; level < 3; ++level)
                if (index >= start[level] && index - start[level] < count[level])
                    return level;
            return -1;
        }
    }

    FarSet ReadFarSet(std::span<const uint8_t> file)
    {
        FarSet set;
        const Chunks chunks(file);
        bool haveVersion = false;
        const FarLevels* levels = nullptr;
        size_t levelBytes = 0;

        for (const Chunk& chunk : chunks)
        {
            switch (chunk.tag)
            {
            case Tag("MVER"):
                if (const uint32_t* version = chunk.As<uint32_t>())
                    set.version = *version, haveVersion = true;
                break;
            case Tag("MLDD"): set.doodads = Records<DoodadRecord>(chunk, set.problems); break;
            case Tag("MLDX"): set.doodadBounds = Records<FarBounds>(chunk, set.problems); break;
            case Tag("MLMD"): set.mapObjs = Records<FarMapObjRecord>(chunk, set.problems); break;
            case Tag("MLMX"): set.mapObjBounds = Records<FarBounds>(chunk, set.problems); break;
            case Tag("MLFD"):
                levels = chunk.As<FarLevels>();
                levelBytes = chunk.Size();
                break;
            case Tag("MLDL"): set.liquidHeights = Records<float>(chunk, set.problems); break;
            case Tag("MLDB"): set.doodadLodBits = chunk.Array<uint8_t>(); break;
            case Tag("MLMB"): set.mapObjLodBits = chunk.Array<uint8_t>(); break;
            case Tag("MWDR"): set.setRanges = Records<DoodadSetRange>(chunk, set.problems); break;
            case Tag("MWDS"): set.setIds = Records<uint16_t>(chunk, set.problems); break;
            case Tag("MDLI"): set.destructibleRefs = Records<uint32_t>(chunk, set.problems); break;
            case Tag("MDLD"): set.destructibles = chunk.Array<uint8_t>(); break;
            case Tag("MMDX"): set.modelNames = chunk.Array<char>(); break;
            case Tag("MMID"): set.modelNameOffsets = Records<uint32_t>(chunk, set.problems); break;
            case Tag("MWMO"): set.mapObjNames = chunk.Array<char>(); break;
            case Tag("MWID"): set.mapObjNameOffsets = Records<uint32_t>(chunk, set.problems); break;
            default: break;
            }
        }

        if (chunks.Error() != wxl::formats::ChunkError::None)
            set.problems |= kWalk;
        if (!haveVersion || set.version != 18)
        {
            set.problems |= kVersion;
            return set;
        }

        Paired(set.doodadBounds, set.doodads.size(), kDoodadBounds, set.problems);
        Paired(set.mapObjBounds, set.mapObjs.size(), kMapObjBounds, set.problems);
        Paired(set.liquidHeights, set.doodads.size(), kLiquidHeights, set.problems);
        Paired(set.doodadLodBits, set.doodads.size(), kDoodadLodBits, set.problems);
        Paired(set.mapObjLodBits, set.mapObjs.size(), kMapObjLodBits, set.problems);

        if (levelBytes)
        {
            bool fits = levels != nullptr;
            for (int level = 0; fits && level < 3; ++level)
                fits = RangeFits(levels->doodadStart[level], levels->doodadCount[level], set.doodads.size()) &&
                       RangeFits(levels->mapObjStart[level], levels->mapObjCount[level], set.mapObjs.size());
            if (fits)
                set.levels = levels;
            else
                set.problems |= kLevels;
        }
        return set;
    }

    int FarSet::DoodadLevel(uint32_t index) const
    {
        return levels ? LevelOf(levels->doodadStart, levels->doodadCount, index) : -1;
    }

    int FarSet::MapObjLevel(uint32_t index) const
    {
        return levels ? LevelOf(levels->mapObjStart, levels->mapObjCount, index) : -1;
    }

    bool FarSet::LiquidHeight(uint32_t index, float& height) const
    {
        if (index >= liquidHeights.size() || index >= doodads.size() || !(doodads[index].flags & kDoodadInLiquid))
            return false;
        height = liquidHeights[index];
        return true;
    }

    const char* ProblemText(uint32_t problems, char* out, uint32_t size)
    {
        static constexpr struct
        {
            uint32_t bit;
            const char* name;
        } kNames[] = {
            {kWalk, "cut short"},           {kVersion, "not version 18"},     {kDoodadBounds, "doodad bounds"},
            {kMapObjBounds, "map object bounds"}, {kLevels, "levels"},        {kLiquidHeights, "liquid heights"},
            {kDoodadLodBits, "doodad lod bits"},  {kMapObjLodBits, "map object lod bits"},
            {kRaggedChunk, "ragged chunk"},
        };
        if (!size)
            return out;
        out[0] = '\0';
        uint32_t used = 0;
        for (const auto& name : kNames)
        {
            if (!(problems & name.bit) || used >= size)
                continue;
            const int wrote = std::snprintf(out + used, size - used, "%s%s", used ? ", " : "", name.name);
            used += wrote > 0 ? static_cast<uint32_t>(wrote) : 0;
        }
        return out;
    }
}
