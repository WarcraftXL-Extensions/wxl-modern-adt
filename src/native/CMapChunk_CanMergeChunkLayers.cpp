// SPDX-License-Identifier: GPL-3.0-or-later
// CMapChunk::CanMergeChunkLayers replaced whole: whether two neighbouring map chunks can share one render chunk (one
// alpha texture and one layer list). Each chunk's layers are counted where it keeps them (bind::LayerCount: a split
// tile's _tex0); with the pass of layers 4 to 7 on, a chunk of more than four layers never shares. The entry point
// takes the chunks in EAX and ECX as the client's caller passes them.

#include "bind/ChunkLayers.hpp"
#include "bind/LayerSide.hpp"
#include "draw/LayerPass.hpp"
#include "native/Natives.hpp"

#include "wxl/offsets/CMap.hpp"

#include <cstdint>

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace off = ::wxl::offsets;

        constexpr uint32_t kBigAlpha = 0x4;          // SMMapHeader::m_flags
        constexpr uint32_t kUnmergedBigAlpha = 0x4C0;  // SMLayer::m_flags: animated (0x40), highlighted (0x80), cube reflection (0x400)
        constexpr uint32_t kUnmergedAligned = 0xC0;    // SMLayer::m_flags: animated, highlighted

        /// Big alpha: the two chunks' layers in one four-channel texture. False when a layer of A, or a layer of B
        /// looked at while searching for A's texture, carries a flag of kUnmergedBigAlpha; else whether B's layers and
        /// A's textures not found in B fit in four.
        bool FitInOneTexture(const CMapChunk* a, uint32_t countA, const CMapChunk* b, uint32_t countB)
        {
            uint32_t added = 0;
            for (uint32_t i = 0; i < countA; ++i)
            {
                const SMLayer& layerA = a->m_layers[i];
                if (layerA.m_flags & kUnmergedBigAlpha)
                    return false;
                bool found = false;
                for (uint32_t j = 0; j < countB && !found; ++j)
                {
                    const SMLayer& layerB = b->m_layers[j];
                    if (layerB.m_flags & kUnmergedBigAlpha)
                        return false;
                    found = layerB.m_textureId == layerA.m_textureId;
                }
                if (!found)
                    ++added;
            }
            return countB + added <= bind::kClientLayers;
        }

        /// One texture a chunk: the same count, and at each index the same texture with no flag of kUnmergedAligned.
        bool SameLayers(const CMapChunk* a, uint32_t countA, const CMapChunk* b, uint32_t countB)
        {
            if (countA != countB)
                return false;
            for (uint32_t i = 0; i < countA; ++i)
            {
                const SMLayer& layerA = a->m_layers[i];
                const SMLayer& layerB = b->m_layers[i];
                if (((layerA.m_flags | layerB.m_flags) & kUnmergedAligned) || layerA.m_textureId != layerB.m_textureId)
                    return false;
            }
            return true;
        }

        // The function the entry point calls, through memory as the repository's other naked code does.
        bool(__cdecl* const kMergeTarget)(CMapChunk*, CMapChunk*) = &CMapChunk_CanMergeChunkLayers;
    }

    bool __cdecl CMapChunk_CanMergeChunkLayers(CMapChunk* chunkA, CMapChunk* chunkB)
    {
        chunkB->m_bLoaded = 1;
        chunkA->m_bLoaded = 1;

        const uint32_t countA = bind::LayerCount(chunkA);
        const uint32_t countB = bind::LayerCount(chunkB);
        // The pass of layers 4 to 7 reads one chunk's alphas: a chunk past the client's four stays alone.
        if (draw::g_draw.layerPass && (countA > bind::kClientLayers || countB > bind::kClientLayers))
            return false;

        if (reinterpret_cast<const SMMapHeader*>(off::CMap::header)->m_flags & kBigAlpha)
            return FitInOneTexture(chunkA, countA, chunkB, countB);
        return SameLayers(chunkA, countA, chunkB, countB);
    }

    // Chunk A in EAX, chunk B in ECX, nothing on the stack; the answer in AL, ECX and EDX given back unchanged, nothing
    // popped.
    __declspec(naked) void CMapChunk_CanMergeChunkLayers_entry()
    {
        __asm {
            push ecx
            push edx
            push ecx
            push eax
            call dword ptr [kMergeTarget]
            add esp, 8
            pop edx
            pop ecx
            ret
        }
    }
}
