// SPDX-License-Identifier: GPL-3.0-or-later
// CMapRenderChunk::CreateShaderTexture. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/CWorld.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto CMapRenderChunk_UnpackAlphaShadowBits = reinterpret_cast<void(__fastcall*)(CMapRenderChunk*, void*, void *, int32_t, int32_t, uint32_t, CMapRenderChunk_SLayerAlpha *, int32_t, uint8_t *, int32_t, int32_t)>(::wxl::offsets::CMapRenderChunk::UnpackAlphaShadowBits);
            inline auto& CMap_header = *reinterpret_cast<SMMapHeader*>(::wxl::offsets::CMap::header);
            inline auto& CWorld_enables = *reinterpret_cast<uint32_t*>(::wxl::offsets::CWorld::enables);
            inline uint32_t* const CMapRenderChunk_s_defaultTex = reinterpret_cast<uint32_t*>(::wxl::offsets::CMapRenderChunk::s_defaultTex);
        }
    }

    // TSLink<CMapBaseObjLink>::Next, inlined in Wow.exe: a function of its own here.
    static CMapBaseObjLink * __cdecl TSLink_CMapBaseObjLink_Next(TSLink_CMapBaseObjLink* self)
    {
        using T [[maybe_unused]] = CMapBaseObjLink;
        return (reinterpret_cast<uintptr_t>(self->m_next) & 1) ? nullptr : self->m_next;
    }

    // TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink>>::Head, inlined in Wow.exe: a function of its own here.
    static CMapBaseObjLink * __cdecl TSList_CMapBaseObjLink_TSGetExplicitLink_Head(TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink* self)
    {
        using T [[maybe_unused]] = CMapBaseObjLink;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CMapBaseObjLink;
        return TSLink_CMapBaseObjLink_Next(&(self->m_terminator));
    }

    // CMapRenderChunk::CreateShaderTexture, Wow.exe 0x007B99B0 (thiscall).
    void __fastcall CMapRenderChunk_CreateShaderTexture(CMapRenderChunk* self, void* /* edx */)
    {
        int32_t genFormat = 3;

        if (stock::CMap_header.m_flags & 0x4) {
            genFormat = 2;
        }

        CMapChunk* chunk = self->m_mapChunks[0];
        uint32_t layerCount = chunk->m_header->m_nLayers;
        uint8_t* shadowMap = nullptr;
        CMapRenderChunk_SLayerAlpha layers[4];
        layers[0].m_alphaData = nullptr;
        layers[1].m_alphaData = nullptr;
        layers[2].m_alphaData = nullptr;
        layers[3].m_alphaData = nullptr;

        for (uint32_t i = 0; i < layerCount; i++) {
            uint32_t layerFlags = chunk->m_layers[i].m_flags;

            if (layerFlags & 0x100) {
                layers[i].m_alphaData = &chunk->m_additionalShadowmap[chunk->m_layers[i].m_offsetInMCAL];
            }

            layers[i].m_flags = layerFlags;
        }

        uint32_t chunkFlags = chunk->m_header->m_flags;

        if ((chunkFlags & 0x1) && (stock::CWorld_enables & Enable_Shadow)) {
            shadowMap = chunk->m_shadowMap;
        }

        CMapArea* area = static_cast<CMapArea*>(TSList_CMapBaseObjLink_TSGetExplicitLink_Head(&(chunk->m_parentLinkList))->m_ref);
        int32_t size = 64 >> area->m_header->m_mampValue;
        int32_t pitch = size;

        if (self->m_unkFlags & 0x2) {
            pitch = size * 2;
        }

        if (self->m_renderFlags & 0x8) {
            pitch >>= 1;
        }

        stock::CMapRenderChunk_UnpackAlphaShadowBits(self, nullptr, stock::CMapRenderChunk_s_defaultTex, 0, pitch, size, layers, 0, shadowMap, genFormat, chunkFlags & 0x8000);

        if (!self->m_mapChunks[1]) {
            return;
        }

        SMChunk* header = self->m_mapChunks[1]->m_header;
        int32_t alphaSlot = 0;
        layers[0].m_alphaData = nullptr;
        layers[1].m_alphaData = nullptr;
        layers[2].m_alphaData = nullptr;
        layers[3].m_alphaData = nullptr;
        uint32_t chunkLayerCount = header->m_nLayers;

        for (uint32_t j = 0; j < chunkLayerCount; j++) {
            SMLayer* chunkLayer = &self->m_mapChunks[1]->m_layers[j];

            for (uint32_t i = 0; i < self->m_layersCount; i++) {
                if (self->m_layers[i].m_textureId != chunkLayer->m_textureId) {
                    continue;
                }

                uint32_t layerFlags = chunkLayer->m_flags;

                if (layerFlags & 0x100) {
                    layers[i].m_alphaData = &self->m_mapChunks[1]->m_additionalShadowmap[chunkLayer->m_offsetInMCAL];
                }

                layers[i].m_flags = layerFlags;

                if (j == 0) {
                    alphaSlot = i;
                }

                break;
            }
        }

        uint32_t chunk2Flags = header->m_flags;
        uint8_t* shadowMap2 = nullptr;

        if ((chunk2Flags & 0x1) && (stock::CWorld_enables & Enable_Shadow)) {
            shadowMap2 = self->m_mapChunks[1]->m_shadowMap;
        }

        int32_t offset = 0;

        if (self->m_unkFlags & 0x1) {
            offset = size * size;

            if (self->m_renderFlags & 0x8) {
                offset >>= 2;
            }
        } else if (self->m_unkFlags & 0x2) {
            offset = size;

            if (self->m_renderFlags & 0x8) {
                offset = size >> 1;
            }
        }

        stock::CMapRenderChunk_UnpackAlphaShadowBits(self, nullptr, stock::CMapRenderChunk_s_defaultTex, offset, pitch, size, layers, alphaSlot, shadowMap2, genFormat, chunk2Flags & 0x8000);
    }
}
