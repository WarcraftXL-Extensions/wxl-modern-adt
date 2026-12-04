// SPDX-License-Identifier: GPL-3.0-or-later
// CMapRenderChunk::CreateLayer. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CGxDevice.hpp"
#include "wxl/offsets/CMapArea.hpp"
#include "wxl/offsets/free/G.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto CMapArea_LoadTerrainTexture = reinterpret_cast<void(__fastcall*)(CMapArea*, void*, CMapAreaTexture *, int32_t)>(::wxl::offsets::CMapArea::LoadTerrainTexture);
            inline const auto CGxDevice_Caps = reinterpret_cast<CGxCaps &(__fastcall*)(CGxDevice*, void*)>(::wxl::offsets::BSN::BSNEncodedObject_Battlenet_Presence_FieldVal_Protocol::GetEncoder);
            inline auto& g_theGxDevicePtr = *reinterpret_cast<CGxDevice **>(::wxl::offsets::g_theGxDevicePtr);
        }
    }

    // TSBaseArray<CMapAreaTexture>::operator[], inlined in Wow.exe: a function of its own here.
    static CMapAreaTexture & __cdecl TSBaseArray_CMapAreaTexture_operator(TSBaseArray_CMapAreaTexture* self, uint32_t index)
    {
        using T [[maybe_unused]] = CMapAreaTexture;
        return self->m_data[index];
    }

    // CMapRenderChunk::CreateLayer, Wow.exe 0x007B9250 (thiscall).
    void __fastcall CMapRenderChunk_CreateLayer(CMapRenderChunk* self, void* /* edx */, CMapArea * area, SMLayer * layer, int32_t checkDuplicate)
    {
        if (checkDuplicate) {
            for (int32_t i = 0; i < self->m_layersCount; i++) {
                if (self->m_layers[i].m_textureId == layer->m_textureId) {
                    return;
                }
            }
        }

        CMapRenderChunkLayer* renderLayer = &self->m_layers[self->m_layersCount];
        renderLayer->m_flags = layer->m_flags;
        renderLayer->m_layerIndex = self->m_layersCount;

        CMapAreaTexture* areaTexture = &TSBaseArray_CMapAreaTexture_operator(&(area->m_textures), layer->m_textureId);

        if (!areaTexture->m_texture) {
            stock::CMapArea_LoadTerrainTexture(area, nullptr, areaTexture, layer->m_textureId);
        }

        renderLayer->m_texture = areaTexture->m_texture;
        renderLayer->m_textureId = layer->m_textureId;
        renderLayer->m_layerTexture = nullptr;
        renderLayer->m_owner = self;

        if (renderLayer->m_flags & 0x80) {
            self->m_renderFlags |= 0x1;
        }

        if (stock::CGxDevice_Caps(stock::g_theGxDevicePtr, nullptr).m_texTarget[1] && stock::CGxDevice_Caps(stock::g_theGxDevicePtr, nullptr).m_shaderTargets[0] && stock::CGxDevice_Caps(stock::g_theGxDevicePtr, nullptr).m_shaderTargets[4] && (renderLayer->m_flags & 0x400)) {
            self->m_renderFlags |= 0x4;
        }

        self->m_layersCount++;
    }
}
