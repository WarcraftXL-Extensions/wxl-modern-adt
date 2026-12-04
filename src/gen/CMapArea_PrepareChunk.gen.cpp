// SPDX-License-Identifier: GPL-3.0-or-later
// CMapArea::PrepareChunk. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/TSList.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto CMap_AllocMapChunk = reinterpret_cast<CMapChunk *(__cdecl*)()>(::wxl::offsets::CMap::AllocMapChunk);
            inline const auto CMap_AllocBaseObjLink = reinterpret_cast<CMapBaseObjLink *(__cdecl*)(CMapBaseObj *)>(::wxl::offsets::CMap::AllocBaseObjLink);
            inline const auto TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink_LinkToTail = reinterpret_cast<void(__fastcall*)(TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink*, void*, CMapBaseObjLink *)>(::wxl::offsets::TSList_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH_TSGetExplicitLink_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH::LinkToTail);
            inline const auto CMapChunk_Create = reinterpret_cast<void(__fastcall*)(CMapChunk*, void*, SIffChunk *, bool)>(::wxl::offsets::CMapChunk::Create);
        }
    }

    // CMapArea::PrepareChunk, Wow.exe 0x007D6B30 (thiscall).
    CMapChunk * __fastcall CMapArea_PrepareChunk(CMapArea* self, void* /* edx */, int32_t chunkX, int32_t chunkY)
    {
        int32_t index = chunkX + 16 * chunkY;

        bool firstUse = true;

        if (self->m_chunkInfo[index].m_flags & 0x1) {
            firstUse = false;
        }

        self->m_chunkInfo[index].m_flags |= 0x1;

        CMapChunk* chunk = stock::CMap_AllocMapChunk();
        CMapBaseObjLink* link = stock::CMap_AllocBaseObjLink(chunk);
        link->m_ref = self;
        stock::TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink_LinkToTail(&(self->m_chunkLinkList), nullptr, link);

        chunk->m_aIndex.x = chunkX;
        chunk->m_flags = static_cast<MapObjFlag>(0);
        chunk->m_aIndex.y = chunkY;
        chunk->m_cOffset.x = chunkX + self->m_tileChunkIndex.x;
        chunk->m_cOffset.y = chunkY + self->m_tileChunkIndex.y;
        chunk->m_sOffset.x = 8 * (chunkX + self->m_tileChunkIndex.x);
        chunk->m_sOffset.y = 8 * (chunkY + self->m_tileChunkIndex.y);
        stock::CMapChunk_Create(chunk, nullptr, reinterpret_cast<SIffChunk*>(static_cast<uint8_t*>(self->m_fileBuffer) + self->m_chunkInfo[index].m_offset), firstUse);

        return chunk;
    }
}
