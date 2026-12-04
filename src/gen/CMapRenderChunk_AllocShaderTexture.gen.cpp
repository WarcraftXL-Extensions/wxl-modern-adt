// SPDX-License-Identifier: GPL-3.0-or-later
// CMapRenderChunk::AllocShaderTexture. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/H.hpp"
#include "wxl/offsets/free/T.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto HandleClose = reinterpret_cast<void(__cdecl*)(HOBJECT__ *)>(::wxl::offsets::HandleClose);
            inline const auto CMapRenderChunk_AllocTexture = reinterpret_cast<CTexture *(__cdecl*)(uint32_t, uint32_t, void *, void*, EGxTexFormat, EGxTexFormat)>(::wxl::offsets::CMapRenderChunk::AllocTexture);
            inline const auto GxTexUpdate = reinterpret_cast<void(__cdecl*)(CGxTex *, int32_t, int32_t, int32_t, int32_t, int32_t)>(::wxl::offsets::GxTexUpdate_681F20);
            inline const auto TextureGetGxTex = reinterpret_cast<CGxTex *(__cdecl*)(CTexture *, int32_t, CStatus *)>(::wxl::offsets::TextureGetGxTex);
            inline const auto CMapRenderChunk_UpdateShaderGxTexture = reinterpret_cast<void*>(::wxl::offsets::CMapRenderChunk::UpdateShaderGxTexture);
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

    // CMapRenderChunk::AllocShaderTexture, Wow.exe 0x007B9F90 (thiscall).
    void __fastcall CMapRenderChunk_AllocShaderTexture(CMapRenderChunk* self, void* /* edx */)
    {
        if (self->m_terrainBlendTexture) {
            stock::HandleClose(reinterpret_cast<HOBJECT__ *>(self->m_terrainBlendTexture));
        }

        self->m_terrainBlendTexture = nullptr;

        int32_t width = 64 >> static_cast<CMapArea*>(TSList_CMapBaseObjLink_TSGetExplicitLink_Head(&(self->m_mapChunks[0]->m_parentLinkList))->m_ref)->m_header->m_mampValue;
        int32_t height = width;

        if (self->m_renderFlags & 0x8) {
            width /= 2;
            height = width;
        }

        if (self->m_unkFlags & 0x1) {
            height *= 2;
        } else if (self->m_unkFlags & 0x2) {
            width *= 2;
        }

        CTexture* texture;

        if (stock::CMap_header.m_flags & 0x4) {
            texture = stock::CMapRenderChunk_AllocTexture(width, height, self, stock::CMapRenderChunk_UpdateShaderGxTexture, GxTex_Argb8888, GxTex_Argb8888);
        } else {
            texture = stock::CMapRenderChunk_AllocTexture(width, height, self, stock::CMapRenderChunk_UpdateShaderGxTexture, GxTex_Argb4444, GxTex_Argb4444);
        }

        self->m_terrainBlendTexture = texture;
        stock::GxTexUpdate(stock::TextureGetGxTex(texture, 1, nullptr), 0, 0, width, height, 1);
    }
}
