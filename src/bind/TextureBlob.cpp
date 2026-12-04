// SPDX-License-Identifier: GPL-3.0-or-later
#include "bind/TextureBlob.hpp"

#include <cstring>

namespace wxl_modern_adt::bind::blob
{
    namespace
    {
        constexpr uint32_t kEntry = 12;
        constexpr char kTable[4] = {'T', 'B', 'X', 'T'};   // TXBT as stored
        constexpr char kNames[4] = {'N', 'F', 'X', 'T'};   // TXFN as stored

        uint32_t Read32(const uint8_t* p)
        {
            uint32_t v;
            std::memcpy(&v, p, sizeof v);
            return v;
        }

        /// A chunk at `at`: its data offset and size; false when its header or data run past the file.
        bool Chunk(const uint8_t* file, uint32_t size, uint32_t at, uint32_t& data, uint32_t& length)
        {
            if (at > size || size - at < 8)
                return false;
            length = Read32(file + at + 4);
            data = at + 8;
            return length <= size - data;
        }
    }

    bool NamesItself(const uint8_t* file, uint32_t size)
    {
        uint32_t data, length;
        if (!Chunk(file, size, 0, data, length))
            return false;
        uint32_t table, tableLength;
        if (!Chunk(file, size, data + length, table, tableLength))
            return false;
        uint32_t third, thirdLength;
        return Chunk(file, size, table + tableLength, third, thirdLength) && std::memcmp(file + table + tableLength, kNames, 4) == 0;
    }

    Result Lay(const uint8_t* file, uint32_t size, const NameOf& nameOf, Layout& out)
    {
        uint32_t version, versionLength;
        if (!Chunk(file, size, 0, version, versionLength))
            return Result::Cut;
        const uint32_t tableAt = version + versionLength;
        uint32_t table, tableLength;
        if (!Chunk(file, size, tableAt, table, tableLength))
            return Result::Cut;
        if (std::memcmp(file + tableAt, kTable, 4) != 0)
            return Result::NoTable;
        const uint32_t third = table + tableLength;
        uint32_t names, namesLength;
        if (!Chunk(file, size, third, names, namesLength))
            return Result::NoData;
        const uint32_t count = tableLength / kEntry;

        if (std::memcmp(file + third, kNames, 4) == 0)
        {
            // The client's own layout: the file as it is, the entries read in it, the names after TXBT, the data after them.
            out.block.assign(file, file + size);
            out.entries = table;
            out.count = count;
            out.names = names;
            out.data = names + namesLength;
            return Result::Ok;
        }

        // Newer: the data starts where the table ends. Names from the ids, in the block after the file.
        const uint32_t dataStart = third;
        const uint32_t entriesAt = (size + 3) & ~3u;
        std::vector<std::string> list(count);
        uint32_t poolSize = 1;   // an empty name at 0
        for (uint32_t i = 0; i < count; ++i)
        {
            const uint8_t* e = file + table + i * kEntry;
            const uint32_t chunkAt = Read32(e + 4);
            // Its TXMD chunk's header must lie in the file; else the entry is never to be found.
            if (chunkAt <= size - dataStart && size - dataStart - chunkAt >= 8)
                list[i] = nameOf(Read32(e));
            poolSize += static_cast<uint32_t>(list[i].size()) + (list[i].empty() ? 0 : 1);
        }
        const uint32_t poolAt = entriesAt + count * kEntry;
        out.block.assign(poolAt + poolSize, 0);
        std::memcpy(out.block.data(), file, size);
        uint32_t next = 1;
        for (uint32_t i = 0; i < count; ++i)
        {
            uint8_t* e = out.block.data() + entriesAt + i * kEntry;
            std::memcpy(e, file + table + i * kEntry, kEntry);
            uint32_t offset = 0;
            if (!list[i].empty())
            {
                offset = next;
                std::memcpy(out.block.data() + poolAt + next, list[i].c_str(), list[i].size() + 1);
                next += static_cast<uint32_t>(list[i].size()) + 1;
            }
            std::memcpy(e, &offset, 4);
        }
        out.entries = entriesAt;
        out.count = count;
        out.names = poolAt;
        out.data = dataStart;
        return Result::Ok;
    }
}
