// SPDX-License-Identifier: GPL-3.0-or-later
// CMapChunk::CanMergeChunkLayers on the layers each chunk holds (a split tile's in its _tex0).

// baseline: gen/CMapChunk_CanMergeChunkLayers.gen.cpp 0x465e93b9021f42e6

#include "gen/Types.gen.hpp"
#include "bind/ChunkLayers.hpp"
#include "draw/LayerPass.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMap.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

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

        // The layers behind each chunk's m_layers (a split tile's root header counts none).
        const uint32_t layersA = bind::LayerCount(chunkA);
        const uint32_t layersB = bind::LayerCount(chunkB);

        // A chunk with layers past four is drawn alone: the pass over its four reads one chunk's alphas.
        if (draw::g_draw.layerPass && (layersA > 4 || layersB > 4)) {
            return false;
        }

        if (stock::CMap_header.m_flags & 4) {
            uint32_t count = layersB;
            SMLayer* layerA = chunkA->m_layers;

            for (uint32_t i = 0; i < layersA; i++, layerA++) {
                if (layerA->m_flags & 0x4C0) {
                    return false;
                }

                SMLayer* layerB = chunkB->m_layers;
                bool found = false;

                for (uint32_t j = 0; j < layersB; j++, layerB++) {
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

        uint32_t layerCount = layersA;

        if (layersB != layerCount) {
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
