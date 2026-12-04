// SPDX-License-Identifier: GPL-3.0-or-later
// The client's texture blob (<map>.tex, "TextureBlob") of newer clients, laid in the client's own blob fields.
//
// The client reads a blob as: a version chunk (TXVR), the texture table (TXBT, 12-byte entries), the file names
// (TXFN: the first dword of an entry is an offset in it) and the texture data (TXMD chunks; an entry's second dword
// is the offset of its chunk from the end of TXFN). Newer files have no TXFN: the first dword is the FileDataID and
// the data starts at the end of TXBT. Read as the client reads it, that dword is a name offset into data that holds no
// names: the hash of each "name" is made again on every unload from whatever bytes lie there, and the client's
// unload finds no node for an entry it hashed (access violation). Here the names come from the FileDataIDs and live
// in the one block the client frees with the blob, the entries pointing at them as it expects.

#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace wxl_modern_adt::bind::blob
{
    /// What the client keeps of a loaded blob (its CTextureBlob fields 0x104 to 0x114).
    struct Layout
    {
        std::vector<uint8_t> block;   ///< the one block the client frees (+0x104): the file, then ours
        uint32_t entries = 0;         ///< +0x108: offset in `block` of the table the client walks
        uint32_t count = 0;           ///< +0x10C
        uint32_t names = 0;           ///< +0x110: offset of the names the entries' first dwords are offsets in
        uint32_t data = 0;            ///< +0x114: offset of the texture data chunks' start
    };

    /// A FileDataID's name as the blob's hash keys it: the texture's path without its extension.
    using NameOf = std::function<std::string(uint32_t fileDataId)>;

    /// Why a file was not laid.
    enum class Result { Ok, Cut, NoTable, NoData };

    /// Lays a blob file for the client: unchanged, in place, when it names its textures (TXFN); with names made from
    /// its FileDataIDs when it does not. Entries whose data lies past the file's end are given an empty name (never
    /// found by a lookup).
    Result Lay(const uint8_t* file, uint32_t size, const NameOf& nameOf, Layout& out);

    /// Whether the file's third chunk is a TXFN (the client's own layout).
    bool NamesItself(const uint8_t* file, uint32_t size);
}
