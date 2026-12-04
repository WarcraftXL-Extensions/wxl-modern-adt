// SPDX-License-Identifier: GPL-3.0-or-later
// CMapChunk::ProcessIffChunks. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
        }
    }

    // CMapChunk::ProcessIffChunks, Wow.exe 0x007C3A10 (thiscall).
    void __fastcall CMapChunk_ProcessIffChunks(CMapChunk* self, void* /* edx */, bool a3)
    {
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
