// SPDX-License-Identifier: GPL-3.0-or-later
// CMapChunk::ProcessIffChunks wrapped: a split tile's chunk read by tag (root MCNK i, then _tex0 MCNK i), a one-file
// tile's chunk left to the client; either way the header's 4x4 holes word then summarizes its 8x8 holes.

#include "client/Types.hpp"
#include "bind/ChunkLayers.hpp"
#include "bind/SplitTile.hpp"
#include "native/HolePatches.hpp"
#include "native/Natives.hpp"
#include "native/Originals.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        using wxl::formats::Tag;

        constexpr uint32_t kNormals = Tag("MCNR"), kHeights = Tag("MCVT"), kSoundEmitters = Tag("MCSE"), kLiquid = Tag("MCLQ"),
                           kVertexShading = Tag("MCCV");
        /// An MCLQ chunk's size in the MCNK header counts its tag and size too: 8 bytes or less hold no liquid.
        constexpr uint32_t kChunkTagAndSize = 8;

        /// A split tile's chunk: the root MCNK's sub-chunks by tag, then _tex0 MCNK i's layers, alpha and shadow, all
        /// pointed to where they lie (nothing in the files is rewritten but the holes word, after; _obj0's refs are read by
        /// CreateRefs).
        void ProcessSplitChunk(CMapChunk* self, const bind::SplitArea* split)
        {
            SIffChunk* mcnk = reinterpret_cast<SIffChunk*>(self->m_chunkInfoBeginPtr);
            self->m_header = reinterpret_cast<SMChunk*>(&mcnk->m_data);
            const std::span<const uint8_t> body(reinterpret_cast<const uint8_t*>(self->m_header), mcnk->m_size);

            for (const wxl::formats::Chunk& sub : wxl::formats::Chunks(body, bind::kMcnkHeader)) {
                uint8_t* data = const_cast<uint8_t*>(sub.data.data());

                if (sub.tag == kNormals) {
                    self->m_normals = reinterpret_cast<int8_t*>(data);
                } else if (sub.tag == kHeights) {
                    self->m_height = reinterpret_cast<float*>(data);
                } else if (sub.tag == kSoundEmitters && self->m_header->m_nSndEmitters) {
                    self->m_soundEmitters = reinterpret_cast<CWSoundEmitter*>(data);
                } else if (sub.tag == kLiquid && self->m_header->m_sizeLiquid > kChunkTagAndSize) {
                    self->m_liquid = reinterpret_cast<SMLiquidChunk*>(data);
                } else if (sub.tag == kVertexShading) {
                    self->m_vertexShading = reinterpret_cast<uint32_t*>(data);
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
    }

    // CMapChunk::ProcessIffChunks, Wow.exe 0x007C3A10 (thiscall).
    void __fastcall CMapChunk_ProcessIffChunks(CMapChunk* self, void* edx, bool a3)
    {
        if (const bind::SplitArea* split = bind::SplitOfChunk(self))
            ProcessSplitChunk(self, split);
        else
            g_original.chunkChunks(self, edx, a3);

        // m_header is set on both ways, once per chunk and before any reader of its holes: the client's whole-chunk
        // tests (any hole, every cell a hole) read the 4x4 summary of a header with 8x8 holes (native/HolePatches.hpp).
        holes::Summarize(self->m_header);
    }
}
