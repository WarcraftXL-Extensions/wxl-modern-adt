// SPDX-License-Identifier: GPL-3.0-or-later
// CMapChunk::CreateRefs. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapDoodadDef.hpp"
#include "wxl/offsets/TSHashTable.hpp"
#include "wxl/offsets/TSList.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/free/S.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto TSHashTable_CMapObjDef_HASHKEY_NONE_Ptr = reinterpret_cast<CMapObjDef *(__fastcall*)(TSHashTable_CMapObjDef_HASHKEY_NONE*, void*, uint32_t, const HASHKEY_NONE &)>(::wxl::offsets::TSHashTable_CMapObjDef_HASHKEY_NONE::Ptr);
            inline const auto SysMsgPrintf = reinterpret_cast<int32_t(__cdecl*)(STATUS_TYPE, uint32_t, const char *, ...)>(::wxl::offsets::SysMsgPrintf);
            inline const auto World_FindOrCreateDestructibleProxy = reinterpret_cast<void(__cdecl*)(CDestructibleProxy *)>(::wxl::offsets::World::FindOrCreateDestructibleProxy);
            inline const auto CMap_CreateMapObjDef = reinterpret_cast<CMapObjDef *(__cdecl*)(char *, SMMapObjDef *, C3Vector *, bool)>(::wxl::offsets::CMap::CreateMapObjDef_7BF460);
            inline const auto CMap_AllocBaseObjLink = reinterpret_cast<CMapBaseObjLink *(__cdecl*)(CMapBaseObj *)>(::wxl::offsets::CMap::AllocBaseObjLink);
            inline const auto TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink_LinkToTail = reinterpret_cast<void(__fastcall*)(TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink*, void*, CMapBaseObjLink *)>(::wxl::offsets::TSList_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH_TSGetExplicitLink_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH::LinkToTail);
            inline const auto CMap_CreateDoodadDef = reinterpret_cast<CMapDoodadDef *(__cdecl*)(const char *, SMDoodadDef *, C3Vector *)>(::wxl::offsets::CMap::CreateDoodadDef_7BECD0);
            inline const auto CMapDoodadDef_ExtendBounds = reinterpret_cast<void(__cdecl*)(CMapDoodadDef *, CMapBaseObj *)>(::wxl::offsets::CMapDoodadDef::ExtendBounds);
            inline auto& CMap_mapObjDefHash = *reinterpret_cast<TSHashTable_CMapObjDef_HASHKEY_NONE*>(::wxl::offsets::CMap::mapObjDefHash);
            inline auto& CMap_s_mapObjDefHashKey = *reinterpret_cast<HASHKEY_NONE*>(::wxl::offsets::CMap::s_mapObjDefHashKey);
            inline auto& CMap_s_destructibleProxyList = *reinterpret_cast<TSExplicitList_CDestructibleProxy_4*>(::wxl::offsets::CMap::s_destructibleProxyList);
        }
    }

    // C3Vector::C3Vector, inlined in Wow.exe: a function of its own here.
    static void __cdecl C3Vector_ctor(C3Vector* self, float x, float y, float z)
    {
        self->x = x;
        self->y = y;
        self->z = z;
    }

    // C3Vector::SquaredMag, inlined in Wow.exe: a function of its own here.
    static float __cdecl C3Vector_SquaredMag(C3Vector* self)
    {
        return self->y * self->y + self->x * self->x + self->z * self->z;
    }

    // TSLink<CDestructibleProxy>::RawNext, inlined in Wow.exe: a function of its own here.
    static CDestructibleProxy * __cdecl TSLink_CDestructibleProxy_RawNext(TSLink_CDestructibleProxy* self)
    {
        using T [[maybe_unused]] = CDestructibleProxy;
        return self->m_next;
    }

    // TSGetExplicitLink<CDestructibleProxy>::Link, inlined in Wow.exe: a function of its own here.
    static TSLink_CDestructibleProxy * __cdecl TSGetExplicitLink_CDestructibleProxy_Link(CDestructibleProxy * nodeptr, ptrdiff_t linkoffset)
    {
        using T [[maybe_unused]] = CDestructibleProxy;
        return reinterpret_cast<TSLink_CDestructibleProxy*>(reinterpret_cast<uint8_t*>(nodeptr) + linkoffset);
    }

    // TSList<CDestructibleProxy, TSGetExplicitLink<CDestructibleProxy>>::Link, inlined in Wow.exe: a function of its own here.
    static TSLink_CDestructibleProxy * __cdecl TSList_CDestructibleProxy_TSGetExplicitLink_Link(TSList_CDestructibleProxy_TSGetExplicitLink_CDestructibleProxy* self, CDestructibleProxy * ptr)
    {
        using T [[maybe_unused]] = CDestructibleProxy;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CDestructibleProxy;
        return ptr ? TSGetExplicitLink_CDestructibleProxy_Link(ptr, self->m_linkoffset) : &self->m_terminator;
    }

    // TSList<CDestructibleProxy, TSGetExplicitLink<CDestructibleProxy>>::RawNext, inlined in Wow.exe: a function of its own here.
    static CDestructibleProxy * __cdecl TSList_CDestructibleProxy_TSGetExplicitLink_RawNext(TSList_CDestructibleProxy_TSGetExplicitLink_CDestructibleProxy* self, CDestructibleProxy * ptr)
    {
        using T [[maybe_unused]] = CDestructibleProxy;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CDestructibleProxy;
        return TSLink_CDestructibleProxy_RawNext(TSList_CDestructibleProxy_TSGetExplicitLink_Link(self, ptr));
    }

    // TSGetExplicitLink<CMapBaseObjLink>::Link, inlined in Wow.exe: a function of its own here.
    static TSLink_CMapBaseObjLink * __cdecl TSGetExplicitLink_CMapBaseObjLink_Link(CMapBaseObjLink * nodeptr, ptrdiff_t linkoffset)
    {
        using T [[maybe_unused]] = CMapBaseObjLink;
        return reinterpret_cast<TSLink_CMapBaseObjLink*>(reinterpret_cast<uint8_t*>(nodeptr) + linkoffset);
    }

    // TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink>>::Link, inlined in Wow.exe: a function of its own here.
    static TSLink_CMapBaseObjLink * __cdecl TSList_CMapBaseObjLink_TSGetExplicitLink_Link(TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink* self, CMapBaseObjLink * ptr)
    {
        using T [[maybe_unused]] = CMapBaseObjLink;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CMapBaseObjLink;
        return ptr ? TSGetExplicitLink_CMapBaseObjLink_Link(ptr, self->m_linkoffset) : &self->m_terminator;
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

    // TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink>>::LinkNode, inlined in Wow.exe: a function of its own here.
    static void __cdecl TSList_CMapBaseObjLink_TSGetExplicitLink_LinkNode(TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink* self, CMapBaseObjLink * ptr, uint32_t linktype, CMapBaseObjLink * existingptr)
    {
        using T [[maybe_unused]] = CMapBaseObjLink;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CMapBaseObjLink;
        TSLink_CMapBaseObjLink* link = TSList_CMapBaseObjLink_TSGetExplicitLink_Link(self, ptr);
        TSLink_CMapBaseObjLink_Unlink(link);

        TSLink_CMapBaseObjLink* existinglink = TSList_CMapBaseObjLink_TSGetExplicitLink_Link(self, existingptr);

        if (linktype == 1) {
            link->m_prevLink = existinglink;
            link->m_next = existinglink->m_next;
            TSLink_CMapBaseObjLink_NextLink(existinglink, self->m_linkoffset)->m_prevLink = link;
            existinglink->m_next = ptr;
        } else {
            link->m_prevLink = existinglink->m_prevLink;
            link->m_next = existinglink->m_prevLink->m_next;
            existinglink->m_prevLink->m_next = ptr;
            existinglink->m_prevLink = link;
        }
    }

    // TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink>>::LinkToTail, inlined in Wow.exe: a function of its own here.
    static void __cdecl TSList_CMapBaseObjLink_TSGetExplicitLink_LinkToTail(TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink* self, CMapBaseObjLink * ptr)
    {
        using T [[maybe_unused]] = CMapBaseObjLink;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CMapBaseObjLink;
        TSList_CMapBaseObjLink_TSGetExplicitLink_LinkNode(self, ptr, 2, nullptr);
    }

    // TSLink<CDestructibleProxy>::Next, inlined in Wow.exe: a function of its own here.
    static CDestructibleProxy * __cdecl TSLink_CDestructibleProxy_Next(TSLink_CDestructibleProxy* self)
    {
        using T [[maybe_unused]] = CDestructibleProxy;
        return (reinterpret_cast<uintptr_t>(self->m_next) & 1) ? nullptr : self->m_next;
    }

    // TSList<CDestructibleProxy, TSGetExplicitLink<CDestructibleProxy>>::Head, inlined in Wow.exe: a function of its own here.
    static CDestructibleProxy * __cdecl TSList_CDestructibleProxy_TSGetExplicitLink_Head(TSList_CDestructibleProxy_TSGetExplicitLink_CDestructibleProxy* self)
    {
        using T [[maybe_unused]] = CDestructibleProxy;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CDestructibleProxy;
        return TSLink_CDestructibleProxy_Next(&(self->m_terminator));
    }

    // TSList<CDestructibleProxy, TSGetExplicitLink<CDestructibleProxy>>::IsEnd, inlined in Wow.exe: a function of its own here.
    static int32_t __cdecl TSList_CDestructibleProxy_TSGetExplicitLink_IsEnd(CDestructibleProxy * ptr)
    {
        using T [[maybe_unused]] = CDestructibleProxy;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CDestructibleProxy;
        return (reinterpret_cast<uintptr_t>(ptr) & 1) || !ptr;
    }

    // C3Vector::C3Vector, inlined in Wow.exe: a function of its own here.
    static void __cdecl C3Vector_ctor(C3Vector* self)
    {
        self->x = 0.0f;
        self->y = 0.0f;
        self->z = 0.0f;
    }

    // operator+, inlined in Wow.exe: a function of its own here.
    static C3Vector __cdecl op_add(const C3Vector & l, const C3Vector & r)
    {
        C3Vector result = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t); return wxl_t; }();
        result.x = l.x + r.x;
        result.y = l.y + r.y;
        result.z = l.z + r.z;
        return result;
    }

    // C3Vector::operator*=, inlined in Wow.exe: a function of its own here.
    static C3Vector & __cdecl C3Vector_op_mul_set(C3Vector* self, float s)
    {
        self->x = self->x * s;
        self->y = self->y * s;
        self->z = s * self->z;
        return *self;
    }

    // operator-, inlined in Wow.exe: a function of its own here.
    static C3Vector __cdecl op_sub(const C3Vector & l, const C3Vector & r)
    {
        C3Vector result = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t); return wxl_t; }();
        result.x = l.x - r.x;
        result.y = l.y - r.y;
        result.z = l.z - r.z;
        return result;
    }

    // CMapChunk::CreateRefs, Wow.exe 0x007C6150 (thiscall).
    void __fastcall CMapChunk_CreateRefs(CMapChunk* self, void* /* edx */, CMapArea * area, uint32_t * mcrfPtr, uint32_t doodadRefs, uint32_t mapObjRefs)
    {
        C3Vector center = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, 17066.666f, 17066.666f, 0.0f); return wxl_t; }();
        uint32_t* mapObjRefList = &mcrfPtr[doodadRefs];

        for (uint32_t i = 0; i < mapObjRefs; i++) {
            SMMapObjDef* def = &area->m_mapObjDef[mapObjRefList[i]];

            if (def->m_flags & 0x1) {
                if (def->m_uniqueId != 0x5476ED || stock::TSHashTable_CMapObjDef_HASHKEY_NONE_Ptr(&(stock::CMap_mapObjDefHash), nullptr, 0x5476ED, stock::CMap_s_mapObjDefHashKey)) {
                    continue;
                }

                CDestructibleProxy* node = TSList_CDestructibleProxy_TSGetExplicitLink_Head(&(stock::CMap_s_destructibleProxyList));

                while (!TSList_CDestructibleProxy_TSGetExplicitLink_IsEnd(node) && node->m_uniqueId != def->m_uniqueId) {
                    node = TSList_CDestructibleProxy_TSGetExplicitLink_RawNext(&(stock::CMap_s_destructibleProxyList), node);
                }

                if (!TSList_CDestructibleProxy_TSGetExplicitLink_IsEnd(node)) {
                    continue;
                }

                CDestructibleProxy proxy;
                C3Vector b = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, center.x - def->m_extents.t.z, center.y - def->m_extents.t.x, center.z + def->m_extents.b.y); return wxl_t; }();
                C3Vector t = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, center.x - def->m_extents.b.z, center.y - def->m_extents.b.x, center.z + def->m_extents.t.y); return wxl_t; }();
                proxy.m_sphere.c = op_add(b, t);
                C3Vector_op_mul_set(&(proxy.m_sphere.c), 0.5f);
                proxy.m_uniqueId = def->m_uniqueId;
                proxy.m_sphere.r = sqrtf(C3Vector_SquaredMag(TemporaryAddress((op_sub(t, proxy.m_sphere.c)))));

                if (proxy.m_sphere.r < 0.001f) {
                    proxy.m_sphere.r = 50.0f;
                    stock::SysMsgPrintf(STATUS_ERROR, 2, "Destructible building WMO(%s) has invalid geobox", &area->m_wmoFileNames[area->m_wmoFilenamesOffsets[def->m_nameId]]);
                }

                stock::World_FindOrCreateDestructibleProxy(&proxy);
            } else {
                CMapObjDef* mapObjDef = stock::CMap_CreateMapObjDef(&area->m_wmoFileNames[area->m_wmoFilenamesOffsets[def->m_nameId]], def, &center, true);
                CMapBaseObjLink* link = stock::CMap_AllocBaseObjLink(mapObjDef);
                link->m_ref = self;
                stock::TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink_LinkToTail(&(self->m_mapObjDefLinkList), nullptr, link);
            }
        }

        for (uint32_t i = 0; i < doodadRefs; i++) {
            SMDoodadDef* def = &area->m_doodadDef[mcrfPtr[i]];
            CMapDoodadDef* doodadDef = stock::CMap_CreateDoodadDef(&area->m_m2FileNames[area->m_modelFilenamesOffsets[def->m_nameId]], def, &center);
            CMapBaseObjLink* link = stock::CMap_AllocBaseObjLink(doodadDef);
            link->m_ref = self;
            TSList_CMapBaseObjLink_TSGetExplicitLink_LinkToTail(&(self->m_doodadDefLinkList), link);
            doodadDef->m_diffuseLightScale = 1.0f;
            doodadDef->m_flags = static_cast<MapObjFlag>(doodadDef->m_flags | MAPOBJ_FLAG_EXTERIOR);

            if (doodadDef->m_flags & MAPOBJ_FLAG_PREPARED) {
                stock::CMapDoodadDef_ExtendBounds(doodadDef, self);
            }
        }
    }
}
