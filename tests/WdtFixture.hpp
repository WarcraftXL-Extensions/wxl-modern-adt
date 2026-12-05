// SPDX-License-Identifier: GPL-3.0-or-later
// The map file load's stand-ins, shared by Wow.exe's load and the native one: the file layer over in-memory files, the
// placement table, allocators and list, the terrain's set-up and the fatal error, each call logged in order; WDT files
// built from their chunks; the globals reset to known values and read back after a load.

#pragma once

#include "Check.hpp"
#include "StockImage.hpp"
#include "X87Fixture.hpp"
#include "client/Types.hpp"
#include "native/Natives.hpp"

#include "wxl/formats/Chunks.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapObj.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/TSHashTable.hpp"
#include "wxl/offsets/TSList.hpp"
#include "wxl/offsets/free/S.hpp"

#include <algorithm>
#include <cstdarg>
#include <cstring>
#include <initializer_list>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace wdt_fixture
{
    namespace off = wxl::offsets;
    namespace native = wxl_modern_adt::native;
    using namespace wxl_modern_adt::client;
    using test::x87::Rng;

    inline const uintptr_t kLinkToTail =
        off::TSList_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH_TSGetExplicitLink_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH::LinkToTail;
    inline constexpr char kWdt[] = "World\\Maps\\Test\\Test.wdt";

    // --- the stand-ins: every call is logged in order ---

    inline std::map<std::string, std::vector<uint8_t>> g_files;
    inline std::vector<std::string> g_events;
    struct Open { std::vector<uint8_t>* bytes; size_t at; };
    inline Open g_open[8];
    inline bool g_oddArguments = false;   // a size or read call given more than the spec's null pointers

    alignas(16) inline uint8_t g_def[sizeof(CMapObjDef)];      // the placement AllocMapObjDef gives
    alignas(16) inline uint8_t g_cached[sizeof(CMapObjDef)];   // the placement the table holds, when it holds one
    inline bool g_hasCached = false;
    inline CMapBaseObjLink g_link;
    inline std::string g_fatal;

    inline void Log(const std::string& what) { g_events.push_back(what); }

    inline int32_t __stdcall FakeOpen(const char* name, void** file)
    {
        Log(std::string("open ") + name);
        *file = nullptr;
        auto it = g_files.find(name);
        if (it == g_files.end())
            return 0;
        for (Open& o : g_open)
            if (!o.bytes)
                return o = {&it->second, 0}, *file = &o, 1;
        return 0;
    }
    inline uint32_t __stdcall FakeSize(void* file, uint32_t* high)
    {
        Log("size");
        g_oddArguments |= high != nullptr;
        return static_cast<uint32_t>(static_cast<Open*>(file)->bytes->size());
    }
    inline int32_t __stdcall FakeRead(void* file, void* to, uint32_t size, uint32_t* read, void* overlapped, uint32_t last)
    {
        Log("read " + std::to_string(size));
        g_oddArguments |= read != nullptr || overlapped != nullptr || last != 0;
        Open& o = *static_cast<Open*>(file);
        const size_t n = std::min<size_t>(size, o.bytes->size() - o.at);
        std::memcpy(to, o.bytes->data() + o.at, n);
        o.at += n;
        if (read)
            *read = static_cast<uint32_t>(n);
        return n == size;
    }
    inline int32_t __stdcall FakeClose(void* file) { return Log("close"), static_cast<Open*>(file)->bytes = nullptr, 1; }
    inline void __cdecl FakeValidate() { Log("validate"); }
    inline void __cdecl FakeFormat(uint32_t format) { Log("format " + std::to_string(format)); }
    inline CMapObjDef* __fastcall FakeHashPtr(void*, void*, uint32_t id, const void*)
    {
        Log("ptr " + std::to_string(id));
        return g_hasCached ? reinterpret_cast<CMapObjDef*>(g_cached) : nullptr;
    }
    inline void __fastcall FakeHashInsert(void*, void*, void* def, uint32_t id, const void*)
    {
        Log(std::string(def == g_def ? "insert " : "insert? ") + std::to_string(id));
    }
    inline CMapObjDef* __cdecl FakeAllocObjDef() { return Log("alloc"), std::memset(g_def, 0xCD, sizeof g_def), reinterpret_cast<CMapObjDef*>(g_def); }
    inline CMapBaseObjLink* __cdecl FakeAllocLink(void* def)
    {
        Log(def == g_def ? "link new" : def == g_cached ? "link cached" : "link ?");
        std::memset(&g_link, 0xAB, sizeof g_link);
        return &g_link;
    }
    inline void __fastcall FakeLinkToTail(void* list, void*, void* node)
    {
        Log(list == reinterpret_cast<void*>(off::CMap::mapObjDefLinkList) && node == &g_link ? "tail" : "tail ?");
    }
    inline void* __cdecl FakeObjCreate(char* name) { return Log(std::string("create ") + name), reinterpret_cast<void*>(0x5A5A0000); }
    inline void __cdecl FakeFatal(const char* format, ...)
    {
        va_list args;
        va_start(args, format);
        g_fatal = std::string(format) + "|" + va_arg(args, const char*);
        va_end(args);
        Log("fatal");
    }

    inline const std::pair<uintptr_t, const void*> kStubs[] = {
        {off::SFileOpenFile, reinterpret_cast<const void*>(&FakeOpen)},
        {off::SFileGetFileSize, reinterpret_cast<const void*>(&FakeSize)},
        {off::SFileReadFile, reinterpret_cast<const void*>(&FakeRead)},
        {off::SFileCloseFile, reinterpret_cast<const void*>(&FakeClose)},
        {off::SErrDisplayAppFatal, reinterpret_cast<const void*>(&FakeFatal)},
        {off::CMap::ValidateShaders, reinterpret_cast<const void*>(&FakeValidate)},
        {off::CMapRenderChunk::SetVertexFormat, reinterpret_cast<const void*>(&FakeFormat)},
        {off::TSHashTable_CMapObjDef_HASHKEY_NONE::Ptr, reinterpret_cast<const void*>(&FakeHashPtr)},
        {off::TSHashTable_CMapObjDef_HASHKEY_NONE::Insert, reinterpret_cast<const void*>(&FakeHashInsert)},
        {off::CMap::AllocMapObjDef, reinterpret_cast<const void*>(&FakeAllocObjDef)},
        {off::CMap::AllocBaseObjLink, reinterpret_cast<const void*>(&FakeAllocLink)},
        {kLinkToTail, reinterpret_cast<const void*>(&FakeLinkToTail)},
        {off::CMapObj::Create, reinterpret_cast<const void*>(&FakeObjCreate)},
    };

    // --- the files ---

    inline void Put(std::vector<uint8_t>& out, const char (&tag)[5], const void* data, size_t size)
    {
        const uint32_t head[2] = {wxl::formats::Tag(tag), static_cast<uint32_t>(size)};
        out.insert(out.end(), reinterpret_cast<const uint8_t*>(head), reinterpret_cast<const uint8_t*>(head) + 8);
        out.insert(out.end(), static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
    }

    struct WdtParts
    {
        uint32_t flags = 0;
        std::vector<uint8_t> main = std::vector<uint8_t>(64 * 64 * 8, 0);
        std::vector<uint8_t> maid;
        std::string mwmo;                 // written with its zero unless `mwmoBare`
        bool hasMwmo = false, mwmoBare = false;
        std::vector<SMMapObjDef> modf;
    };

    inline void Flag(WdtParts& w, uint32_t x, uint32_t y, uint32_t flags, uint32_t unused = 0)
    {
        std::memcpy(&w.main[(y * 64 + x) * 8], &flags, 4);
        std::memcpy(&w.main[(y * 64 + x) * 8 + 4], &unused, 4);
    }

    /// MVER, MPHD, MAIN in the client's order, then MAID, MWMO, MODF when given.
    inline std::vector<uint8_t> Wdt(const WdtParts& w)
    {
        const uint32_t version = 18, header[8] = {w.flags};
        std::vector<uint8_t> out;
        Put(out, "MVER", &version, 4);
        Put(out, "MPHD", header, sizeof header);
        Put(out, "MAIN", w.main.data(), w.main.size());
        if (!w.maid.empty())
            Put(out, "MAID", w.maid.data(), w.maid.size());
        if (w.hasMwmo)
            Put(out, "MWMO", w.mwmo.c_str(), w.mwmo.size() + (w.mwmoBare ? 0 : 1));
        if (!w.modf.empty())
            Put(out, "MODF", w.modf.data(), w.modf.size() * sizeof(SMMapObjDef));
        return out;
    }

    inline WdtParts GlobalObject(const SMMapObjDef& def, uint32_t flags = 0x1)
    {
        WdtParts w;
        w.flags = flags;
        w.mwmo = "World\\wmo\\Test\\Global.wmo", w.hasMwmo = true;
        w.modf = {def};
        return w;
    }

    // --- one load and what it leaves ---

    struct State
    {
        uint32_t version;
        SMMapHeader header;
        std::vector<SMAreaInfo> areas;
        int32_t uniqueId, dungeon;
        std::string format;
        std::vector<uint8_t> placement;   // m_position up to m_nameId, of the placement made or found
        bool Same(const State& o) const
        {
            return version == o.version && !std::memcmp(&header, &o.header, sizeof header) &&
                   !std::memcmp(areas.data(), o.areas.data(), areas.size() * sizeof(SMAreaInfo)) && uniqueId == o.uniqueId &&
                   dungeon == o.dungeon && format == o.format && placement == o.placement;
        }
    };

    inline auto& Version() { return *reinterpret_cast<uint32_t*>(off::CMap::version); }
    inline auto& Header() { return *reinterpret_cast<SMMapHeader*>(off::CMap::header); }
    inline SMAreaInfo* Areas() { return reinterpret_cast<SMAreaInfo*>(off::CMap::m_areaInfo); }
    inline auto& UniqueId() { return *reinterpret_cast<int32_t*>(off::CMap::uniqueId); }
    inline auto& Dungeon() { return *reinterpret_cast<int32_t*>(off::CMap::bDungeon); }

    /// Every global and stand-in set to the same known values before a load.
    inline void Reset()
    {
        g_events.clear(), g_fatal.clear(), g_oddArguments = false;
        for (Open& o : g_open)
            o = {};
        Version() = 0xA5A5A5A5;
        std::memset(&Header(), 0x5A, sizeof(SMMapHeader));
        for (uint32_t i = 0; i < 4096; ++i)
            Areas()[i] = {0xF0F0F000u | (i & 0xF0), 0xC0C00000u | i};
        UniqueId() = -7;
        Dungeon() = 0;
        std::memset(g_def, 0xEE, sizeof g_def);
        Rng rng{5};
        for (uint8_t& b : g_cached)
            b = static_cast<uint8_t>(rng.Next());
    }

    inline State Load(void(__cdecl* load)())
    {
        Reset();
        load();
        State s{Version(), Header(), {Areas(), Areas() + 4096}, UniqueId(), Dungeon(), {}, {}};
        for (const std::string& e : g_events)
            if (e.rfind("format ", 0) == 0)
                s.format = e;
        const auto* def = g_hasCached ? reinterpret_cast<const CMapObjDef*>(g_cached) : reinterpret_cast<const CMapObjDef*>(g_def);
        const auto* from = reinterpret_cast<const uint8_t*>(&def->m_position);
        s.placement.assign(from, reinterpret_cast<const uint8_t*>(&def->m_nameId));
        return s;
    }

    inline void __cdecl StockLoad() { reinterpret_cast<void(__cdecl*)()>(off::CMap::LoadWdt)(); }
    inline void __cdecl NativeLoad() { native::CMap_LoadWdt(); }

    inline bool SameAsStock(const std::vector<uint8_t>& file)
    {
        g_files[kWdt] = file;
        const State a = Load(&StockLoad);
        const State b = Load(&NativeLoad);
        return a.Same(b);
    }

    inline std::vector<std::string> Events(std::initializer_list<const char*> list) { return {list.begin(), list.end()}; }
}
