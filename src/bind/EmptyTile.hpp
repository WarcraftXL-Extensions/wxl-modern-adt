// SPDX-License-Identifier: GPL-3.0-or-later
// An empty tile: what the client is given in place of a tile that cannot be read, so that it reads no file's bytes
// as a chunk index or a chunk header.

#pragma once

#include "bind/SplitArea.hpp"
#include "client/Types.hpp"

#include <cstdint>

namespace wxl_modern_adt::bind
{
    /// The one chunk of an empty tile: its tag and size, its 128-byte header, its heights (MCVT: 145 floats) and its
    /// normals (MCNR: the 448 bytes the client counts), nothing else.
    inline constexpr uint32_t kEmptyChunkBytes = 8 + 0x80 + (8 + 145 * 4) + (8 + 448);

    /// An empty tile's bytes: the client's chunk index (256 entries of 16 bytes), then the one chunk they all name.
    inline constexpr uint32_t kEmptyTileBytes = kChunks * 16 + kEmptyChunkBytes;

    /// Lays an empty tile at `buffer` (kEmptyTileBytes at least, the area's own file buffer: the index's offsets are
    /// from it, as the client adds them) and gives its chunk index. The client reads it as a one-file tile's: 256
    /// chunks, each the same flat chunk at height 0 whose every cell is a hole (CWorldScene::CullChunks draws none of
    /// it, the intersections and the height queries find no ground), without layer, liquid, shadow, sound emitter or
    /// placement. A chosen value: a hole rather than flat ground (a ground at height 0 would be as wrong and would be seen).
    client::SMChunkInfo* MakeEmptyTile(void* buffer);

    /// The area header of an empty tile: no flag, no table, no alpha scale (zeroes).
    client::SMAreaHeader* EmptyTileHeader();
}
