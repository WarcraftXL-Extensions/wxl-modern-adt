// SPDX-License-Identifier: GPL-3.0-or-later
// CMapArea::ProcessIffChunks wrapped: a split tile's tables where its three files keep them, a one-file tile left to
// the client. A tile that cannot be read (a root cut short, no chunk index and no state for it, no chunk) is refused whole.

#include "client/Types.hpp"
#include "bind/FileNames.hpp"
#include "bind/SplitTile.hpp"
#include "draw/Heights.hpp"
#include "native/FarCreate.hpp"
#include "native/Natives.hpp"
#include "native/Originals.hpp"
#include "native/SplitReads.hpp"

#include "wxl/Log.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>

#include "wxl/offsets/CMapArea.hpp"
#include "wxl/offsets/Liquid.hpp"
#include "wxl/offsets/free/S.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace stock
        {
            inline const auto SMemAlloc = reinterpret_cast<void*(__stdcall*)(size_t, const char*, int32_t, uint32_t)>(::wxl::offsets::SMemAlloc);
            inline const auto Liquid_CAreaData_ctor = reinterpret_cast<void(__fastcall*)(Liquid::CAreaData*, void*, const void*)>(::wxl::offsets::Liquid::CAreaData::ctor);
            inline const auto Liquid_CAreaData_SetData = reinterpret_cast<void(__fastcall*)(Liquid::CAreaData*, void*, const void*)>(::wxl::offsets::Liquid::CAreaData::SetData);
            inline const auto CMapArea_LoadTextures = reinterpret_cast<void(__fastcall*)(CMapArea*, void*, char*, uint32_t)>(::wxl::offsets::CMapArea::LoadTextures);
        }

        /// MHDR's flag for a tile with flight bounds (MFBO).
        constexpr uint32_t kHasFlightBounds = 0x1;
        /// The source name SMemAlloc records for the block of an area's liquids (the client's own for its areas).
        constexpr const char* kAreaBlockName = ".\\MapArea.cpp";
        /// An MTXP entry's dwords (the flags first); an MTXF entry is the flags alone.
        constexpr uint32_t kMtxpDwords = 4;

        /// The data of the root chunk MHDR places at `offset` (counted from the header's start to the chunk's tag).
        template <class T>
        T* RootChunkData(uint8_t* header, uint32_t offset)
        {
            return reinterpret_cast<T*>(header + offset + offsetof(SIffChunk, m_data));
        }

        uint32_t RootChunkSize(const uint8_t* header, uint32_t offset)
        {
            return reinterpret_cast<const SIffChunk*>(header + offset)->m_size;
        }

        /// A table of _tex0 or _obj0 where it lies, as the client's field points at it; null when the file lacks it.
        template <class T>
        T* TableOf(const wxl::formats::Chunk& chunk)
        {
            return chunk.Size() ? reinterpret_cast<T*>(const_cast<uint8_t*>(chunk.data.data())) : nullptr;
        }

        /// The span of a split tile's file (empty when the tile has none).
        std::span<const uint8_t> FileOf(const bind::SplitArea* split, bind::TilePart part)
        {
            const bind::SplitFile& file = split->files[part];
            return file.buffer ? std::span<const uint8_t>(static_cast<const uint8_t*>(file.buffer), file.size) : std::span<const uint8_t>();
        }

        /// MDID's textures by name, into the split area's names block: the client's texture names point there.
        uint32_t NameTextures(bind::SplitArea* split, const wxl::formats::Chunk& mdid, uint32_t& unnamed)
        {
            char name[bind::kNameSize];
            uint32_t size = 0;
            unnamed = 0;

            for (uint32_t id : mdid.Array<uint32_t>()) {
                unnamed += bind::NameOf(id, "blp", name) ? 0 : 1;
                size += static_cast<uint32_t>(std::strlen(name)) + 1;
            }

            char* names = bind::MakeNames(split, size);

            if (!names) {
                return 0;
            }

            for (uint32_t id : mdid.Array<uint32_t>()) {
                bind::NameOf(id, "blp", name);
                const size_t length = std::strlen(name) + 1;
                std::memcpy(names, name, length);
                names += length;
            }

            return size;
        }

        /// The textures the client makes for the tile: one per name of MTEX (each up to its NUL), one per MDID entry.
        uint32_t TextureCount(const bind::SplitTables& tables)
        {
            if (!tables.mtex.Size()) {
                return tables.mdid.Size() / 4;
            }

            const std::span<const uint8_t> names(tables.mtex.data.data(), tables.mtex.Size());
            uint32_t count = 0;

            for (size_t at = 0; at < names.size(); ++count) {
                const auto end = std::find(names.begin() + static_cast<std::ptrdiff_t>(at), names.end(), uint8_t{0});
                at = static_cast<size_t>(end - names.begin()) + 1;
            }

            return count;
        }

        /// The texture flags where _tex0 keeps them (MTXP, or MTXF), for the height blend and the layer draws; and the
        /// same flags in MTXF's layout, owned by the tile, for the client's own readers (area->m_textureFlags, read by
        /// texture index): one dword for each texture the tile names, zero past _tex0's entries.
        void KeepTextureFlags(CMapArea* self, bind::SplitArea* split, const bind::SplitTables& tables)
        {
            const wxl::formats::Chunk& flags = tables.mtxp.Size() ? tables.mtxp : tables.mtxf;

            if (!flags.Size()) {
                return;
            }

            split->textureFlags = reinterpret_cast<const uint32_t*>(flags.data.data());
            split->textureFlagStride = tables.mtxp.Size() ? kMtxpDwords : 1;
            split->textureFlagCount = flags.Size() / (4 * split->textureFlagStride);

            const uint32_t count = std::max(TextureCount(tables), split->textureFlagCount);
            uint32_t* clientFlags = bind::MakeTextureFlags(split, count);

            if (!clientFlags) {
                if (count) {
                    wxl::Log::Warn("terrain: tile {},{}: no memory for its texture flags: its textures loaded without them", self->m_index.x, self->m_index.y);
                }

                return;
            }

            for (uint32_t i = 0; i < split->textureFlagCount; i++) {
                clientFlags[i] = split->textureFlags[i * split->textureFlagStride];
            }

            self->m_textureFlags = reinterpret_cast<int32_t*>(clientFlags);
        }

        /// The tile's liquids (MH2O) in the client's own area data: its block, made by its constructor, filled by its
        /// SetData. Null when the block cannot be had.
        Liquid::CAreaData* MakeLiquids(const void* mh2o)
        {
            auto* liquids = static_cast<Liquid::CAreaData*>(stock::SMemAlloc(sizeof(Liquid::CAreaData), kAreaBlockName, 0, 0));

            if (!liquids) {
                return nullptr;
            }

            stock::Liquid_CAreaData_ctor(liquids, nullptr, nullptr);
            stock::Liquid_CAreaData_SetData(liquids, nullptr, mh2o);
            return liquids;
        }

        /// The tables of a split tile, where they lie: the header, flight bounds (MFBO) and liquids (MH2O) where the
        /// root's header places them, the chunk index of the root's MCNKs, textures, their flags and the alpha scale
        /// from _tex0, placements from _obj0. Null, or why the tile cannot be read (nothing of the area is written then).
        const char* ProcessSplit(CMapArea* self, uint8_t* header, bind::SplitArea* split)
        {
            const bind::SplitTileFiles files = {FileOf(split, bind::kRoot), FileOf(split, bind::kTex0), FileOf(split, bind::kObj0)};
            bind::SplitChunks* chunks = bind::MakeChunks(split);

            if (!chunks) {
                return "no memory for its chunks' block";
            }

            bind::SplitTables tables;
            bind::ReadSplitTile(files, *chunks, tables);

            // A root without one chunk has no first chunk to repeat: its index would name the file's first bytes.
            if (!tables.rootChunks) {
                return "its root holds no chunk";
            }

            SMAreaHeader* areaHeader = reinterpret_cast<SMAreaHeader*>(header);
            self->m_header = areaHeader;

            if (areaHeader->m_flags & kHasFlightBounds) {
                self->m_flyingBbox = RootChunkData<int16_t>(header, areaHeader->m_mfbo);
            }

            if (areaHeader->m_mh2o && RootChunkSize(header, areaHeader->m_mh2o)) {
                self->m_liquid = MakeLiquids(RootChunkData<const void>(header, areaHeader->m_mh2o));
            }

            self->m_chunkInfo = chunks->info;

            // A root short of 256 chunks: the missing ones repeat its first (told: such a file is broken).
            if (tables.rootChunks < bind::kChunks) {
                wxl::Log::Error("terrain: tile {},{} holds {} of 256 chunks: the others repeat its first", self->m_index.x, self->m_index.y, tables.rootChunks);

                for (uint32_t i = tables.rootChunks; i < bind::kChunks; i++) {
                    chunks->info[i] = chunks->info[0];
                }
            }

            if (!files.tex0.empty() && tables.tex0Chunks < bind::kChunks) {
                wxl::Log::Warn("terrain: tile {},{}: its _tex0 holds {} of 256 chunks: the others have no layers", self->m_index.x, self->m_index.y, tables.tex0Chunks);
            }

            if (!files.obj0.empty() && tables.obj0Chunks < bind::kChunks) {
                wxl::Log::Warn("terrain: tile {},{}: its _obj0 holds {} of 256 chunks: the others place nothing", self->m_index.x, self->m_index.y, tables.obj0Chunks);
            }

            // Placements and their name tables point into _obj0.
            self->m_doodadDef = TableOf<SMDoodadDef>(tables.mddf);
            self->m_mapObjDef = TableOf<SMMapObjDef>(tables.modf);
            self->m_m2FileNames = TableOf<char>(tables.mmdx);
            self->m_wmoFileNames = TableOf<char>(tables.mwmo);
            self->m_modelFilenamesOffsets = TableOf<uint32_t>(tables.mmid);
            self->m_wmoFilenamesOffsets = TableOf<uint32_t>(tables.mwid);
            split->m2NamesSize = tables.mmdx.Size();
            split->m2NameCount = tables.mmid.Size() / 4;
            split->wmoNamesSize = tables.mwmo.Size();
            split->wmoNameCount = tables.mwid.Size() / 4;
            self->m_doodadDefCount = static_cast<int32_t>(tables.mddf.Size() / sizeof(SMDoodadDef));
            self->m_mapObjDefCount = static_cast<int32_t>(tables.modf.Size() / sizeof(SMMapObjDef));

            // The alpha and shadow textures' scale: _tex0's MAMP overrides the root header's value, written into the
            // root's header where the client reads a one-file tile's.
            split->mamp = tables.mamp.Size() ? static_cast<int16_t>(tables.mamp.data[0]) : int16_t(-1);

            if (tables.mamp.Size()) {
                areaHeader->m_mampValue = tables.mamp.data[0];
            }

            // The flags before the textures: the client loads each texture by its flags.
            KeepTextureFlags(self, split, tables);

            // Textures by name (MTEX) or by FileDataID (MDID, named here).
            if (tables.mtex.Size()) {
                stock::CMapArea_LoadTextures(self, nullptr, TableOf<char>(tables.mtex), tables.mtex.Size());
            } else if (tables.mdid.Size()) {
                uint32_t unnamed = 0;
                const uint32_t size = NameTextures(split, tables.mdid, unnamed);

                if (unnamed) {
                    wxl::Log::Warn("terrain: tile {},{}: {} of its textures named by no FileDataID table", self->m_index.x, self->m_index.y, unnamed);
                }

                stock::CMapArea_LoadTextures(self, nullptr, split->names, size);
            }

            // On a map that blends by height: each texture's _h texture (MHID, else the diffuse's name) and MTXP numbers.
            if (tables.mhid.Size()) {
                split->heightIds = reinterpret_cast<const uint32_t*>(tables.mhid.data.data());
                split->heightIdCount = tables.mhid.Size() / 4;
            }

            draw::LoadHeights(self, *split);

            // The root's blend meshes, where they lie: drawn with their chunks (draw/BlendMeshes) when the setting is on.
            bind::KeepBlendMeshes(tables, *split);

            // The far file (read for FarCreate): what it tells of the doodads kept, its buffer freed.
            TakeFarFile(self, *split);
            return nullptr;
        }
    }

    // CMapArea::ProcessIffChunks, Wow.exe 0x007D6EF0 (thiscall).
    void __fastcall CMapArea_ProcessIffChunks(CMapArea* self, void* edx)
    {
        // A root too short for its version chunk and its header: neither is read.
        const uint32_t fileSize = static_cast<uint32_t>(self->m_fileSize);
        SIffChunk* version = static_cast<SIffChunk*>(self->m_fileBuffer);

        if (fileSize < offsetof(SIffChunk, m_data) ||
            uint64_t{version->m_size} + 2 * offsetof(SIffChunk, m_data) + sizeof(SMAreaHeader) > fileSize) {
            RefuseTile(self, "its root is cut short before its header");
            return;
        }

        uint8_t* header = reinterpret_cast<uint8_t*>(&version->m_data) + version->m_size + offsetof(SIffChunk, m_data);

        // A split tile (its _tex0/_obj0 read beside it, or a root without MCIN): its tables where they lie.
        bind::SplitArea* split = bind::FindSplit(self);

        if (!split && !reinterpret_cast<SMAreaHeader*>(header)->m_mcin) {
            split = bind::BeginSplit(self);

            // Without MCIN the client's own reading would take the header's fields for the chunk index (its first
            // chunk the file's first bytes, the next ones anywhere): never read that way.
            if (!split) {
                RefuseTile(self, "no memory for the state of a root without a chunk index");
                return;
            }

            split->files[bind::kRoot].buffer = self->m_fileBuffer;
            split->files[bind::kRoot].size = fileSize;
        }

        // A one-file tile with its chunk index: the client's own reading.
        if (!split) {
            g_original.areaChunks(self, edx);
            return;
        }

        if (const char* why = ProcessSplit(self, header, split)) {
            RefuseTile(self, why);
        }
    }
}
