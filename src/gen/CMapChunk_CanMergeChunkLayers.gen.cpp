// SPDX-License-Identifier: GPL-3.0-or-later
// CMapChunk::CanMergeChunkLayers. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMap.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline auto& CMap_header = *reinterpret_cast<SMMapHeader*>(::wxl::offsets::CMap::header);
        }
    }

    // CMapChunk::CanMergeChunkLayers, Wow.exe 0x007D66D0 (regparm: see CMapChunk_CanMergeChunkLayers_entry).
    bool __cdecl CMapChunk_CanMergeChunkLayers(CMapChunk * chunkA, CMapChunk * chunkB)
    {
        chunkB->m_bLoaded = 1;
        chunkA->m_bLoaded = 1;

        if (stock::CMap_header.m_flags & 4) {
            uint32_t count = chunkB->m_header->m_nLayers;
            SMLayer* layerA = chunkA->m_layers;

            for (uint32_t i = 0; i < chunkA->m_header->m_nLayers; i++, layerA++) {
                if (layerA->m_flags & 0x4C0) {
                    return false;
                }

                SMLayer* layerB = chunkB->m_layers;
                bool found = false;

                for (uint32_t j = 0; j < chunkB->m_header->m_nLayers; j++, layerB++) {
                    if (layerB->m_flags & 0x4C0) {
                        return false;
                    }

                    if (layerB->m_textureId == layerA->m_textureId) {
                        found = true;
                        break;
                    }
                }

                if (!found) {
                    count++;
                }
            }

            return count <= 4;
        }

        uint32_t layerCount = chunkA->m_header->m_nLayers;

        if (chunkB->m_header->m_nLayers != layerCount) {
            return false;
        }

        for (uint32_t i = 0; i < layerCount; i++) {
            SMLayer& layerA = chunkA->m_layers[i];
            SMLayer& layerB = chunkB->m_layers[i];

            if ((layerA.m_flags & 0xC0) || (layerB.m_flags & 0xC0) || layerB.m_textureId != layerA.m_textureId) {
                return false;
            }
        }

        return true;
    }

    // CMapChunk::CanMergeChunkLayers as Wow.exe calls it: EAX, ECX in registers, 0 on the stack, the caller pops them; ECX and EDX kept.
    __declspec(naked) void CMapChunk_CanMergeChunkLayers_entry()
    {
        __asm {
            push ecx
            push edx
            push ecx
            push eax
            call CMapChunk_CanMergeChunkLayers
            add esp, 8
            pop edx
            pop ecx
            ret
        }
    }
}
