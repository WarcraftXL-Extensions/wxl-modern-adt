// SPDX-License-Identifier: GPL-3.0-or-later
// The side table of split tiles: per area, the reads of its _tex0, _obj0 and _obj1 and what the client's fields point into.

#pragma once

#include "client/Types.hpp"

#include <cstddef>
#include <cstdint>

namespace wxl_modern_adt::bind
{
    inline constexpr uint32_t kChunks = 256;

    /// The files of a split tile, in the order they are read.
    enum TilePart : uint8_t
    {
        kRoot,
        kTex0,
        kObj0,
        kObj1, ///< read only for the far doodads (FarCreate), freed once its table is made
        kTileParts,
    };

    struct SplitArea;

    /// One file of a split tile: its read while in flight, and the buffer it is read into (the root's is the
    /// area's own m_fileBuffer; _tex0's and _obj0's are kept here until the area goes).
    struct SplitFile
    {
        void* object = nullptr;
        void* buffer = nullptr;
        uint32_t size = 0;
        bool reading = false;
        uint8_t part = 0;
        /// The state it is a file of (a read's callback is given the file alone).
        SplitArea* owner = nullptr;
    };

    /// What a split tile's chunks need beyond the client's fields: one block, made once the three files are in.
    struct SplitChunks
    {
        /// The client's chunk index (it reads offset and flags): the root's MCNKs, as MCIN would give them.
        client::SMChunkInfo info[kChunks];
        /// Where each chunk's MCNK starts in _tex0 and _obj0 (its tag), or kNone.
        uint32_t tex0[kChunks];
        uint32_t obj0[kChunks];
        /// The MCLY entries of each chunk's _tex0 MCNK.
        uint8_t layers[kChunks];
        /// The chunks whose root MCNK holds blend mesh batches (MCBB), one bit each (bind::BlendBatchesOf finds them).
        uint32_t blendChunks[kChunks / 32];
    };
    inline constexpr uint32_t kNone = 0xFFFFFFFFu;

    /// A split tile's state, from its load to its free.
    struct SplitArea
    {
        const void* area = nullptr;
        SplitFile files[kTileParts];
        SplitChunks* chunks = nullptr;
        /// MDID's textures by name (the client's texture names point into it), or null when MTEX names them.
        char* names = nullptr;
        uint32_t namesSize = 0;
        /// Texture flags (MTXP, 16-byte entries, or MTXF, 4-byte ones) in _tex0: entries and their stride in dwords.
        const uint32_t* textureFlags = nullptr;
        uint32_t textureFlagCount = 0;
        uint32_t textureFlagStride = 0;
        /// The same flags in MTXF's layout, one dword a texture (zero past _tex0's entries): the client reads them
        /// through area->m_textureFlags. Null when _tex0 has no flags.
        uint32_t* clientTextureFlags = nullptr;
        uint32_t clientTextureFlagCount = 0;
        /// The root's blend meshes (MBMH, MBNV, MBMI), where they lie in the root (null when it has none).
        const uint8_t* blendMeshes = nullptr;
        uint32_t blendMeshCount = 0;
        const uint8_t* blendVertices = nullptr;
        uint32_t blendVertexCount = 0;
        const uint16_t* blendIndices = nullptr;
        uint32_t blendIndexCount = 0;
        /// MHID: each texture's height texture by FileDataID (0: none), or null when _tex0 has none.
        const uint32_t* heightIds = nullptr;
        uint32_t heightIdCount = 0;
        /// The height blend's view of each texture (draw/Heights): made when the map blends by height, else null.
        void* heights = nullptr;
        uint32_t heightCount = 0;
        /// _tex0's MAMP value (the alpha and shadow textures' side is 64 >> it), or -1 when _tex0 has no MAMP.
        int16_t mamp = -1;
        /// The name tables' sizes in _obj0 (bytes of MMDX/MWMO, entries of MMID/MWID), for the placements' bounds.
        uint32_t m2NamesSize = 0, m2NameCount = 0, wmoNamesSize = 0, wmoNameCount = 0;
        /// The root counted as kept (bytes), so its free is counted once.
        uint32_t rootKept = 0;
        /// What _obj1 tells about the tile's doodads (distance::AreaTable, native/FarCreate), or null.
        void* farTable = nullptr;
        /// The next state of its chain in the table.
        SplitArea* next = nullptr;
    };

    /// A new split tile's state for an area (the area's own when it has one). The table has no bound of its own: the
    /// client holds one area a tile of the map file at most (CMap::m_areaTable, 64 x 64; CMap::PreUpdateAreas
    /// 0x007B5950 sorts 1024 at most), and each state is its own block. Null only when that block cannot be had
    /// (counted: SplitCounts::noState).
    SplitArea* BeginSplit(const void* area);

    /// The split tile state of an area, or null (one-file tile, or none).
    SplitArea* FindSplit(const void* area);

    /// The state a read of it belongs to.
    SplitArea* SplitOf(const SplitFile* file);

    /// The chunk block of a split area, made empty (every entry kNone), or null when it cannot be had.
    SplitChunks* MakeChunks(SplitArea* split);

    /// MDID's names block of a split area (`size` bytes), or null.
    char* MakeNames(SplitArea* split, uint32_t size);

    /// The client's texture flags of a split area (`count` dwords, zeroed), made again on each call, or null.
    uint32_t* MakeTextureFlags(SplitArea* split, uint32_t count);

    /// The height blend's block of a split area (`count` entries of kHeightEntryBytes, zeroed), or null.
    inline constexpr uint32_t kHeightEntryBytes = 12;
    void* MakeHeights(SplitArea* split, uint32_t count, uint32_t entryBytes = kHeightEntryBytes);

    /// Forgets an area: its blocks, names, texture flags and slot (the caller has freed its buffers and ended its reads).
    void EndSplit(SplitArea* split);

    /// Whether any area is split (the fast path of every lookup).
    bool AnySplit();

    size_t SplitAreasInUse();

    /// The table's counts, for the log and the tests: the states held now and at most since ResetSplitPeak, those that
    /// could not be had (BeginSplit's nulls), the tiles refused whole (CountRefusedTile).
    struct SplitCounts
    {
        uint32_t live, peak, noState, refused;
    };
    SplitCounts SplitCountsNow();

    /// The peak back to none (told: the next line counts from here).
    void ResetSplitPeak();

    /// One more tile refused whole (native/SplitReads.hpp, RefuseTile); the count so far.
    uint32_t CountRefusedTile();

    /// For the tests: the next `states` BeginSplit of a new area and the next `chunkBlocks` MakeChunks of a new block
    /// fail, as when their memory cannot be had.
    void FailSplits(uint32_t states, uint32_t chunkBlocks);

    /// Memory accounts: "adt.root", "adt.tex0", "adt.obj0", "adt.obj1" (a split tile's files) and "adt.side" (blocks, names).
    void CountFile(TilePart part, uint32_t bytes);
    void CountFileFreed(TilePart part, uint32_t bytes);

    /// The live bytes of an account (for the tests and the log).
    struct SplitMemory
    {
        uint64_t root, tex0, obj0, side;
        uint64_t peakRoot, peakTex0, peakObj0, peakSide;
    };
    SplitMemory SplitMemoryNow();
}
