// SPDX-License-Identifier: GPL-3.0-or-later
// CMapRenderChunk::AllocShadowTexture at the tile's alpha scale (a split tile's _tex0 MAMP), none without a shadow map.

// baseline: gen/CMapRenderChunk_AllocShadowTexture.gen.cpp 0x5d82f3a4132b97fd

#include "gen/Types.gen.hpp"
#include "bind/ChunkLayers.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/CWorld.hpp"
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
            inline const auto CMapRenderChunk_UpdateShadowGxTexture = reinterpret_cast<void*>(::wxl::offsets::CMapRenderChunk::UpdateShadowGxTexture);
            inline auto& CWorld_enables = *reinterpret_cast<uint32_t*>(::wxl::offsets::CWorld::enables);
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

    // CMapRenderChunk::AllocShadowTexture, Wow.exe 0x007B9EE0 (thiscall).
    void __fastcall CMapRenderChunk_AllocShadowTexture(CMapRenderChunk* self, void* /* edx */)
    {
        if (self->m_shadowTexture) {
            stock::HandleClose(reinterpret_cast<HOBJECT__ *>(self->m_shadowTexture));
        }

        self->m_shadowTexture = nullptr;

        if (!(stock::CWorld_enables & Enable_Shadow)) {
            return;
        }

        CMapChunk* chunk = self->m_mapChunks[0];

        // A split chunk flagged as shadowed whose _tex0 holds no MCSH has no shadow: no texture to fill from it.
        if (!(chunk->m_header->m_flags & 0x1) || !chunk->m_shadowMap) {
            return;
        }

        int32_t width = 64 >> bind::MampValue(static_cast<CMapArea*>(TSList_CMapBaseObjLink_TSGetExplicitLink_Head(&(chunk->m_parentLinkList))->m_ref));
        int32_t height = width;

        if (self->m_renderFlags & 0x8) {
            width /= 2;
            height = width;
        }

        CTexture* texture = stock::CMapRenderChunk_AllocTexture(width, height, self, stock::CMapRenderChunk_UpdateShadowGxTexture, GxTex_Argb4444, GxTex_Argb4444);
        self->m_shadowTexture = texture;
        stock::GxTexUpdate(stock::TextureGetGxTex(texture, 1, nullptr), 0, 0, width, height, 1);
    }
}
