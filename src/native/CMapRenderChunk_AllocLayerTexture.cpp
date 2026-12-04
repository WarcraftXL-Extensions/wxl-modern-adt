// SPDX-License-Identifier: GPL-3.0-or-later
// CMapRenderChunk::AllocLayerTexture at the tile's alpha scale (a split tile's _tex0 MAMP).

// baseline: gen/CMapRenderChunk_AllocLayerTexture.gen.cpp 0x3df974b9c6923b7f

#include "gen/Types.gen.hpp"
#include "bind/ChunkLayers.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/H.hpp"
#include "wxl/offsets/free/T.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace stock
        {
            inline const auto HandleClose = reinterpret_cast<void(__cdecl*)(HOBJECT__ *)>(::wxl::offsets::HandleClose);
            inline const auto CMapRenderChunk_AllocTexture = reinterpret_cast<CTexture *(__cdecl*)(uint32_t, uint32_t, void *, void*, EGxTexFormat, EGxTexFormat)>(::wxl::offsets::CMapRenderChunk::AllocTexture);
            inline const auto GxTexUpdate = reinterpret_cast<void(__cdecl*)(CGxTex *, int32_t, int32_t, int32_t, int32_t, int32_t)>(::wxl::offsets::GxTexUpdate_681F20);
            inline const auto TextureGetGxTex = reinterpret_cast<CGxTex *(__cdecl*)(CTexture *, int32_t, CStatus *)>(::wxl::offsets::TextureGetGxTex);
            inline const auto CMapRenderChunk_UpdateLayerGxTexture = reinterpret_cast<void*>(::wxl::offsets::CMapRenderChunk::UpdateLayerGxTexture);
            inline auto& CMap_header = *reinterpret_cast<SMMapHeader*>(::wxl::offsets::CMap::header);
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

    // CMapRenderChunk::AllocLayerTexture, Wow.exe 0x007B9DE0 (thiscall).
    void __fastcall CMapRenderChunk_AllocLayerTexture(CMapRenderChunk* self, void* /* edx */, CMapRenderChunkLayer * layer)
    {
        if (layer->m_layerTexture) {
            stock::HandleClose(reinterpret_cast<HOBJECT__ *>(layer->m_layerTexture));
        }

        layer->m_layerTexture = nullptr;

        uint32_t bigAlpha = (stock::CMap_header.m_flags >> 2) & 1;
        int32_t baseLayer = bigAlpha && layer->m_layerIndex == 0;

        if (!(layer->m_flags & 0x100) && !baseLayer) {
            return;
        }

        CMapChunk* chunk = self->m_mapChunks[0];
        CMapArea* area = static_cast<CMapArea*>(TSList_CMapBaseObjLink_TSGetExplicitLink_Head(&(chunk->m_parentLinkList))->m_ref);
        int32_t width = 64 >> bind::MampValue(area);
        int32_t height = 64 >> bind::MampValue(area);

        if (self->m_renderFlags & 0x8) {
            width /= 2;
            height /= 2;
        }

        CTexture* texture;

        if (bigAlpha) {
            texture = stock::CMapRenderChunk_AllocTexture(width, height, layer, stock::CMapRenderChunk_UpdateLayerGxTexture, GxTex_Argb8888, GxTex_Argb8888);
        } else {
            texture = stock::CMapRenderChunk_AllocTexture(width, height, layer, stock::CMapRenderChunk_UpdateLayerGxTexture, GxTex_Argb4444, GxTex_Argb4444);
        }

        layer->m_layerTexture = texture;
        stock::GxTexUpdate(stock::TextureGetGxTex(texture, 1, nullptr), 0, 0, width, height, 1);
    }
}
