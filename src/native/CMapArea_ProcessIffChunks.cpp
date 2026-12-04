// SPDX-License-Identifier: GPL-3.0-or-later
// CMapArea::ProcessIffChunks with split tiles: the root's tables as the client reads them, the others where _tex0 and _obj0 keep them.
// A tile that cannot be read (a root cut short, no chunk index and no state for it, no chunk) is refused whole.

// baseline: gen/CMapArea_ProcessIffChunks.gen.cpp 0x2ae4147abfb9053c

#include "gen/Types.gen.hpp"
#include "bind/FileNames.hpp"
#include "bind/SplitTile.hpp"
#include "draw/Heights.hpp"
#include "native/FarCreate.hpp"
#include "native/SplitReads.hpp"

#include "wxl/Log.hpp"

#include <cstring>

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMapArea.hpp"
#include "wxl/offsets/Liquid.hpp"
#include "wxl/offsets/free/S.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace stock
        {
            inline const auto SMemAlloc = reinterpret_cast<void *(__stdcall*)(size_t, const char *, int32_t, uint32_t)>(::wxl::offsets::SMemAlloc);
            inline const auto Liquid_CAreaData_ctor = reinterpret_cast<void(__fastcall*)(Liquid::CAreaData*, void*, const void *)>(::wxl::offsets::Liquid::CAreaData::ctor);
            inline const auto Liquid_CAreaData_SetData = reinterpret_cast<void(__fastcall*)(Liquid::CAreaData*, void*, const void *)>(::wxl::offsets::Liquid::CAreaData::SetData);
            inline const auto CMapArea_LoadTextures = reinterpret_cast<void(__fastcall*)(CMapArea*, void*, char *, uint32_t)>(::wxl::offsets::CMapArea::LoadTextures);
        }
    }

    /// The span of a split tile's file (empty when the tile has none).
    static std::span<const uint8_t> FileOf(const bind::SplitArea* split, bind::TilePart part)
    {
        const bind::SplitFile& file = split->files[part];
        return file.buffer ? std::span<const uint8_t>(static_cast<const uint8_t*>(file.buffer), file.size) : std::span<const uint8_t>();
    }

    /// MDID's textures by name, into the split area's names block: the client's texture names point there.
    static uint32_t NameTextures(bind::SplitArea* split, const wxl::formats::Chunk& mdid, uint32_t& unnamed)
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

    /// The tables of a split tile, where they lie: m_header, MFBO and MH2O from the root as the client reads them,
    /// the chunk index of the root's MCNKs, textures and their flags from _tex0, placements from _obj0. Null, or why
    /// the tile cannot be read (nothing of the area is written then).
    static const char* ProcessSplit(CMapArea* self, uint8_t* header, bind::SplitArea* split)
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

        self->m_header = reinterpret_cast<SMAreaHeader*>(header);

        if (self->m_header->m_flags & 0x1) {
            self->m_flyingBbox = reinterpret_cast<int16_t*>(&reinterpret_cast<SIffChunk*>(header + self->m_header->m_mfbo)->m_data);
        }

        if (self->m_header->m_mh2o && reinterpret_cast<SIffChunk*>(header + self->m_header->m_mh2o)->m_size) {
            void* mem = stock::SMemAlloc(sizeof(Liquid::CAreaData), ".\\MapArea.cpp", 0, 0);
            Liquid::CAreaData* liquid = mem ? (stock::Liquid_CAreaData_ctor(static_cast<Liquid::CAreaData*>(mem), nullptr, nullptr), static_cast<Liquid::CAreaData*>(mem)) : nullptr;
            self->m_liquid = liquid;
            stock::Liquid_CAreaData_SetData(liquid, nullptr, &reinterpret_cast<SIffChunk*>(header + self->m_header->m_mh2o)->m_data);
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
        self->m_doodadDef = tables.mddf.Size() ? const_cast<SMDoodadDef*>(reinterpret_cast<const SMDoodadDef*>(tables.mddf.data.data())) : nullptr;
        self->m_mapObjDef = tables.modf.Size() ? const_cast<SMMapObjDef*>(reinterpret_cast<const SMMapObjDef*>(tables.modf.data.data())) : nullptr;
        self->m_m2FileNames = tables.mmdx.Size() ? const_cast<char*>(reinterpret_cast<const char*>(tables.mmdx.data.data())) : nullptr;
        self->m_wmoFileNames = tables.mwmo.Size() ? const_cast<char*>(reinterpret_cast<const char*>(tables.mwmo.data.data())) : nullptr;
        self->m_modelFilenamesOffsets = tables.mmid.Size() ? const_cast<uint32_t*>(reinterpret_cast<const uint32_t*>(tables.mmid.data.data())) : nullptr;
        self->m_wmoFilenamesOffsets = tables.mwid.Size() ? const_cast<uint32_t*>(reinterpret_cast<const uint32_t*>(tables.mwid.data.data())) : nullptr;
        split->m2NamesSize = tables.mmdx.Size();
        split->m2NameCount = tables.mmid.Size() / 4;
        split->wmoNamesSize = tables.mwmo.Size();
        split->wmoNameCount = tables.mwid.Size() / 4;
        self->m_doodadDefCount = static_cast<int32_t>(tables.mddf.Size() / sizeof(SMDoodadDef));
        self->m_mapObjDefCount = static_cast<int32_t>(tables.modf.Size() / sizeof(SMMapObjDef));

        // The alpha and shadow textures' size: _tex0's MAMP overrides the root header's value.
        split->mamp = tables.mamp.Size() ? static_cast<int16_t>(tables.mamp.data[0]) : int16_t(-1);

        // Texture flags where _tex0 keeps them: MTXP (16-byte entries) or MTXF (4-byte ones), read at their stride.
        const wxl::formats::Chunk& flags = tables.mtxp.Size() ? tables.mtxp : tables.mtxf;

        if (flags.Size()) {
            split->textureFlags = reinterpret_cast<const uint32_t*>(flags.data.data());
            split->textureFlagStride = tables.mtxp.Size() ? 4 : 1;
            split->textureFlagCount = flags.Size() / (4 * split->textureFlagStride);
            self->m_textureFlags = reinterpret_cast<int32_t*>(const_cast<uint32_t*>(split->textureFlags));
        }

        // Textures by name (MTEX) or by FileDataID (MDID, named here).
        if (tables.mtex.Size()) {
            stock::CMapArea_LoadTextures(self, nullptr, const_cast<char*>(reinterpret_cast<const char*>(tables.mtex.data.data())), tables.mtex.Size());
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

    // CMapArea::ProcessIffChunks, Wow.exe 0x007D6EF0 (thiscall).
    void __fastcall CMapArea_ProcessIffChunks(CMapArea* self, void* /* edx */)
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

            // Without MCIN the client's own reading below would take the header's fields for the chunk index (its
            // first chunk the file's first bytes, the next ones anywhere): never read that way.
            if (!split) {
                RefuseTile(self, "no memory for the state of a root without a chunk index");
                return;
            }

            split->files[bind::kRoot].buffer = self->m_fileBuffer;
            split->files[bind::kRoot].size = fileSize;
        }

        if (split) {
            if (const char* why = ProcessSplit(self, header, split)) {
                RefuseTile(self, why);
            }

            return;
        }

        self->m_header = reinterpret_cast<SMAreaHeader*>(header);
        self->m_chunkInfo = reinterpret_cast<SMChunkInfo*>(&reinterpret_cast<SIffChunk*>(header + self->m_header->m_mcin)->m_data);
        char* textureNames = reinterpret_cast<char*>(&reinterpret_cast<SIffChunk*>(header + self->m_header->m_mtex)->m_data);
        self->m_doodadDef = reinterpret_cast<SMDoodadDef*>(&reinterpret_cast<SIffChunk*>(header + self->m_header->m_mddf)->m_data);
        self->m_mapObjDef = reinterpret_cast<SMMapObjDef*>(&reinterpret_cast<SIffChunk*>(header + self->m_header->m_modf)->m_data);
        self->m_m2FileNames = reinterpret_cast<char*>(&reinterpret_cast<SIffChunk*>(header + self->m_header->m_mmdx)->m_data);
        self->m_wmoFileNames = reinterpret_cast<char*>(&reinterpret_cast<SIffChunk*>(header + self->m_header->m_mwmo)->m_data);
        self->m_modelFilenamesOffsets = reinterpret_cast<uint32_t*>(&reinterpret_cast<SIffChunk*>(header + self->m_header->m_mmid)->m_data);
        self->m_wmoFilenamesOffsets = reinterpret_cast<uint32_t*>(&reinterpret_cast<SIffChunk*>(header + self->m_header->m_mwid)->m_data);

        if (self->m_header->m_flags & 0x1) {
            self->m_flyingBbox = reinterpret_cast<int16_t*>(&reinterpret_cast<SIffChunk*>(header + self->m_header->m_mfbo)->m_data);
        }

        if (self->m_header->m_mh2o && reinterpret_cast<SIffChunk*>(header + self->m_header->m_mh2o)->m_size) {
            void* mem = stock::SMemAlloc(sizeof(Liquid::CAreaData), ".\\MapArea.cpp", 0, 0);
            Liquid::CAreaData* liquid = mem ? (stock::Liquid_CAreaData_ctor(static_cast<Liquid::CAreaData*>(mem), nullptr, nullptr), static_cast<Liquid::CAreaData*>(mem)) : nullptr;
            self->m_liquid = liquid;
            stock::Liquid_CAreaData_SetData(liquid, nullptr, &reinterpret_cast<SIffChunk*>(header + self->m_header->m_mh2o)->m_data);
        }

        if (self->m_header->m_mtxf) {
            self->m_textureFlags = reinterpret_cast<int32_t*>(&reinterpret_cast<SIffChunk*>(header + self->m_header->m_mtxf)->m_data);
        }

        stock::CMapArea_LoadTextures(self, nullptr, textureNames, reinterpret_cast<SIffChunk*>(header + self->m_header->m_mtex)->m_size);

        self->m_doodadDefCount = reinterpret_cast<SIffChunk*>(header + self->m_header->m_mddf)->m_size / sizeof(SMDoodadDef);
        self->m_mapObjDefCount = reinterpret_cast<SIffChunk*>(header + self->m_header->m_modf)->m_size / sizeof(SMMapObjDef);
    }
}
