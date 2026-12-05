// SPDX-License-Identifier: GPL-3.0-or-later
// CMapRenderChunk::CreateShadowTex wrapped: a chunk without a shadow map read as an unshadowed one by the client's.

#include "native/Natives.hpp"
#include "native/Originals.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        /// The chunk header's flag that says the chunk holds a shadow map (MCNK 0x1).
        constexpr uint32_t kShadowed = 0x1;

        /// The bits of a 64 by 64 shadow map with no cell shadowed (the expanders only read it).
        uint8_t g_unshadowed[64 * 64 / 8] = {};
    }

    // CMapRenderChunk::CreateShadowTex, Wow.exe 0x007B9950 (thiscall).
    void __fastcall CMapRenderChunk_CreateShadowTex(CMapRenderChunk* self, void* edx)
    {
        // The client reads the chunk's map when its header flags one, else none, and expands it without a test for
        // null: for the call, a chunk without a map (unflagged, or a split chunk whose _tex0 holds no MCSH) is flagged
        // and given an unshadowed one, then put back as it was.
        CMapChunk* chunk = self->m_mapChunks[0];
        SMChunk* header = chunk->m_header;
        const uint32_t flags = header->m_flags;
        uint8_t* const shadowMap = chunk->m_shadowMap;
        const bool absent = !(flags & kShadowed) || !shadowMap;
        if (absent)
        {
            header->m_flags = flags | kShadowed;
            chunk->m_shadowMap = g_unshadowed;
        }
        g_original.createShadowTex(self, edx);
        if (absent)
        {
            header->m_flags = flags;
            chunk->m_shadowMap = shadowMap;
        }
    }
}
