// SPDX-License-Identifier: GPL-3.0-or-later
// CMapChunk::ClipBufferUpdate. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/CWorldOcclusion.hpp"
#include "wxl/offsets/CWorldScene.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto CWorldOcclusion_UpdateBufferChunk = reinterpret_cast<void(__cdecl*)(const C3Vector *, const float *, const uint32_t *, int32_t, const C3Vector *, int32_t)>(::wxl::offsets::CWorldOcclusion::UpdateBufferChunk);
            inline auto& CWorldScene_s_activeWorldView = *reinterpret_cast<C3Vector*>(::wxl::offsets::CWorldScene::s_camPos);
            inline auto& CWorldScene_camTarget = *reinterpret_cast<C3Vector*>(::wxl::offsets::CWorldScene::camTarget);
            inline C3Vector* const CMapChunk_vertexList = reinterpret_cast<C3Vector*>(::wxl::offsets::CMapChunk::vertexList);
        }
    }

    // CMapChunk::ClipBufferUpdate, Wow.exe 0x007CFB10 (thiscall).
    void __fastcall CMapChunk_ClipBufferUpdate(CMapChunk* self, void* /* edx */)
    {
        uint32_t indices[9];
        uint32_t base = 0;

        if (stock::CWorldScene_s_activeWorldView.x > stock::CWorldScene_camTarget.x) {
            base = 136;
        }

        for (uint32_t i = 0; i < 9; i++) {
            indices[i] = i + base;
        }

        stock::CWorldOcclusion_UpdateBufferChunk(stock::CMapChunk_vertexList, self->m_height, indices, 9, &self->m_topLeftCoords, self->m_header->m_holes);

        base = 0;

        if (stock::CWorldScene_s_activeWorldView.y > stock::CWorldScene_camTarget.y) {
            base = 8;
        }

        for (uint32_t i = 0; i < 9; i++) {
            indices[i] = base;
            base += 17;
        }

        stock::CWorldOcclusion_UpdateBufferChunk(stock::CMapChunk_vertexList, self->m_height, indices, 9, &self->m_topLeftCoords, self->m_header->m_holes);
    }
}
