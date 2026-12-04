// SPDX-License-Identifier: GPL-3.0-or-later
// CMapChunk::ProcessIffChunks with split tiles: root MCNK i, then _tex0 MCNK i, by tag where they lie.

// baseline: gen/CMapChunk_ProcessIffChunks.gen.cpp 0x90ed2cd4a0cea06e

#include "gen/Types.gen.hpp"
#include "bind/ChunkLayers.hpp"
#include "bind/SplitTile.hpp"

#include <new>
#include <typeinfo>

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace stock
        {
        }
    }

    /// A split tile's chunk: the root MCNK's sub-chunks by tag, then _tex0 MCNK i's layers, alpha and shadow, all
    /// pointed to where they lie (nothing in the files is rewritten; _obj0's refs are read by CreateRefs).
    static void ProcessSplitChunk(CMapChunk* self, const bind::SplitArea* split)
    {
        SIffChunk* headerChunk = reinterpret_cast<SIffChunk*>(self->m_chunkInfoBeginPtr);
        self->m_header = reinterpret_cast<SMChunk*>(&headerChunk->m_data);
        const std::span<const uint8_t> mcnk(reinterpret_cast<const uint8_t*>(self->m_header), headerChunk->m_size);

        for (const wxl::formats::Chunk& sub : wxl::formats::Chunks(mcnk, bind::kMcnkHeader)) {
            uint8_t* data = const_cast<uint8_t*>(sub.data.data());

            switch (sub.tag) {
                case 0x4D434E52:
                    self->m_normals = reinterpret_cast<int8_t*>(data);
                    break;

                case 0x4D435654:
                    self->m_height = reinterpret_cast<float*>(data);
                    break;

                case 0x4D435345:
                    if (self->m_header->m_nSndEmitters) {
                        self->m_soundEmitters = reinterpret_cast<CWSoundEmitter*>(data);
                    }

                    break;

                case 0x4D434C51:
                    if (self->m_header->m_sizeLiquid > 8) {
                        self->m_liquid = reinterpret_cast<SMLiquidChunk*>(data);
                    }

                    break;

                case 0x4D434356:
                    self->m_vertexShading = reinterpret_cast<uint32_t*>(data);
                    break;
            }
        }

        const bind::SplitFile& tex0 = split->files[bind::kTex0];
        bind::SplitChunkParts parts;
        bind::ReadTex0Chunk({static_cast<const uint8_t*>(tex0.buffer), tex0.buffer ? tex0.size : 0}, split->chunks->tex0[bind::ChunkIndex(self)], parts);
        self->m_layers = parts.mcly ? reinterpret_cast<SMLayer*>(const_cast<uint8_t*>(parts.mcly)) : nullptr;
        self->m_additionalShadowmap = const_cast<uint8_t*>(parts.mcal);
        self->m_shadowMap = const_cast<uint8_t*>(parts.mcsh);
        self->m_mcrfPtr = nullptr;
    }

    // CMapChunk::ProcessIffChunks, Wow.exe 0x007C3A10 (thiscall).
    void __fastcall CMapChunk_ProcessIffChunks(CMapChunk* self, void* /* edx */, bool a3)
    {
        if (const bind::SplitArea* split = bind::SplitOfChunk(self)) {
            ProcessSplitChunk(self, split);
            return;
        }

        SIffChunk* headerChunk = reinterpret_cast<SIffChunk*>(self->m_chunkInfoBeginPtr);
        self->m_header = reinterpret_cast<SMChunk*>(&headerChunk->m_data);

        int32_t remaining = headerChunk->m_size - sizeof(SMChunk);
        SIffChunk* chunk = reinterpret_cast<SIffChunk*>(reinterpret_cast<uint8_t*>(self->m_header) + sizeof(SMChunk));

        while (remaining > 0) {
            uint8_t* data = reinterpret_cast<uint8_t*>(&chunk->m_data);
            remaining -= offsetof(SIffChunk, m_data);

            switch (chunk->m_token) {
                case 0x4D434E52:
                    self->m_normals = reinterpret_cast<int8_t*>(data);

                    if (a3) {
                        chunk->m_size = 448;
                    }

                    break;

                case 0x4D435348:
                    self->m_shadowMap = data;
                    break;

                case 0x4D435654:
                    self->m_height = reinterpret_cast<float*>(data);
                    break;

                case 0x4D435246:
                    self->m_mcrfPtr = data;
                    break;

                case 0x4D435345:
                    if (self->m_header->m_nSndEmitters) {
                        self->m_soundEmitters = reinterpret_cast<CWSoundEmitter*>(data);
                    }

                    break;

                case 0x4D434C59:
                    self->m_layers = reinterpret_cast<SMLayer*>(data);
                    break;

                case 0x4D434C51:
                    if (self->m_header->m_sizeLiquid > 8) {
                        self->m_liquid = reinterpret_cast<SMLiquidChunk*>(data);
                        chunk->m_size = self->m_header->m_sizeLiquid - 8;
                    }

                    break;

                case 0x4D43414C:
                    self->m_additionalShadowmap = data;

                    if (a3) {
                        chunk->m_size = self->m_header->m_sizeAlpha - 8;
                    }

                    break;

                case 0x4D434356:
                    self->m_vertexShading = reinterpret_cast<uint32_t*>(data);
                    break;
            }

            remaining -= chunk->m_size;
            chunk = reinterpret_cast<SIffChunk*>(data + chunk->m_size);
        }
    }
}
