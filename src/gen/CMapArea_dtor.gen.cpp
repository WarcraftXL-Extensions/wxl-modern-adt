// SPDX-License-Identifier: GPL-3.0-or-later
// CMapArea::~CMapArea. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMapArea.hpp"
#include "wxl/offsets/CMapBaseObj.hpp"
#include "wxl/offsets/TSList.hpp"
#include "wxl/offsets/free/S.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink_UnlinkAll = reinterpret_cast<void(__fastcall*)(TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink*, void*)>(::wxl::offsets::TSList_Grunt_Timer_Event_TSGetExplicitLink_Grunt_Timer_Event::UnlinkAll);
            inline const auto SMemFree = reinterpret_cast<int32_t(__stdcall*)(void *, const char *, int32_t, uint32_t)>(::wxl::offsets::SMemFree);
            inline const auto CMapArea_FreeAsyncLoadBuffer = reinterpret_cast<void(__cdecl*)(void *, int32_t)>(::wxl::offsets::CMapArea::FreeAsyncLoadBuffer);
            inline const auto CMapBaseObj_dtor = reinterpret_cast<void(__fastcall*)(CMapBaseObj*, void*)>(::wxl::offsets::CMapBaseObj::dtor);
        }
    }

    // TSLink<CMapBaseObjLink>::NextLink, inlined in Wow.exe: a function of its own here.
    static TSLink_CMapBaseObjLink * __cdecl TSLink_CMapBaseObjLink_NextLink(TSLink_CMapBaseObjLink* self, ptrdiff_t linkoffset)
    {
        using T [[maybe_unused]] = CMapBaseObjLink;
        uintptr_t next = reinterpret_cast<uintptr_t>(self->m_next);

        if ((next & 1) || !next) {
            return reinterpret_cast<TSLink_CMapBaseObjLink*>(next & ~static_cast<uintptr_t>(1));
        }

        if (linkoffset < 0) {
            linkoffset = reinterpret_cast<uint8_t*>(self) - reinterpret_cast<uint8_t*>(self->m_prevLink->m_next);
        }

        return reinterpret_cast<TSLink_CMapBaseObjLink*>(reinterpret_cast<uint8_t*>(self->m_next) + linkoffset);
    }

    // TSLink<CMapBaseObjLink>::Unlink, inlined in Wow.exe: a function of its own here.
    static void __cdecl TSLink_CMapBaseObjLink_Unlink(TSLink_CMapBaseObjLink* self)
    {
        using T [[maybe_unused]] = CMapBaseObjLink;
        if (self->m_prevLink) {
            TSLink_CMapBaseObjLink_NextLink(self, -1)->m_prevLink = self->m_prevLink;
            self->m_prevLink->m_next = self->m_next;
            self->m_prevLink = nullptr;
            self->m_next = nullptr;
        }
    }

    // TSLink<CMapBaseObjLink>::~TSLink, inlined in Wow.exe: a function of its own here.
    static void __cdecl TSLink_CMapBaseObjLink_TSLink(TSLink_CMapBaseObjLink* self)
    {
        using T [[maybe_unused]] = CMapBaseObjLink;
        TSLink_CMapBaseObjLink_Unlink(self);
    }

    // TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink>>::~TSList, inlined in Wow.exe: a function of its own here.
    static void __cdecl TSList_CMapBaseObjLink_TSGetExplicitLink_TSList(TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink* self)
    {
        using T [[maybe_unused]] = CMapBaseObjLink;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CMapBaseObjLink;
        stock::TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink_UnlinkAll(self, nullptr);

        TSLink_CMapBaseObjLink_TSLink(&(*self).m_terminator);
    }

    // TSBaseArray<CMapAreaTexture>::MemFileName, inlined in Wow.exe: a function of its own here.
    static const char * __cdecl TSBaseArray_CMapAreaTexture_MemFileName(TSBaseArray_CMapAreaTexture* self)
    {
        using T [[maybe_unused]] = CMapAreaTexture;
        return typeid(T).name();
    }

    // TSBaseArray<CMapAreaTexture>::MemLineNo, inlined in Wow.exe: a function of its own here.
    static int32_t __cdecl TSBaseArray_CMapAreaTexture_MemLineNo(TSBaseArray_CMapAreaTexture* self)
    {
        using T [[maybe_unused]] = CMapAreaTexture;
        return -2;
    }

    // TSFixedArray<CMapAreaTexture>::~TSFixedArray, inlined in Wow.exe: a function of its own here.
    static void __cdecl TSFixedArray_CMapAreaTexture_TSFixedArray(TSFixedArray_CMapAreaTexture* self)
    {
        using T [[maybe_unused]] = CMapAreaTexture;
        for (uint32_t i = 0; i < self->m_count; i++) {
            (void)0;
        }

        if (self->m_data) {
            stock::SMemFree(self->m_data, TSBaseArray_CMapAreaTexture_MemFileName(self), TSBaseArray_CMapAreaTexture_MemLineNo(self), 0);
        }
    }

    // CMapArea::~CMapArea, Wow.exe 0x007D6E10 (thiscall).
    void __fastcall CMapArea_dtor(CMapArea* self, void* /* edx */)
    {
        if (self->m_liquid) {
            stock::SMemFree(self->m_liquid, ".\\MapArea.cpp", 0, 0);
            self->m_liquid = nullptr;
        }

        if (self->m_fileBuffer) {
            stock::CMapArea_FreeAsyncLoadBuffer(self->m_fileBuffer, self->m_fileSize);
        }

        self->unused_008C = 0;
        self->m_doodadDef = nullptr;
        self->m_mapObjDef = nullptr;
        self->m_chunkInfo = nullptr;
        self->m_doodadDefCount = 0;
        self->m_mapObjDefCount = 0;
        self->m_m2FileNames = nullptr;
        self->m_wmoFileNames = nullptr;
        self->m_modelFilenamesOffsets = nullptr;
        self->m_wmoFilenamesOffsets = nullptr;

        TSList_CMapBaseObjLink_TSGetExplicitLink_TSList(&(*self).m_chunkLinkList);
        TSFixedArray_CMapAreaTexture_TSFixedArray(&static_cast<TSFixedArray_CMapAreaTexture&>((*self).m_textures));
        stock::CMapBaseObj_dtor(&static_cast<CMapBaseObj&>((*self)), nullptr);
    }
}
