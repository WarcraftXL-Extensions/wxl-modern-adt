// SPDX-License-Identifier: GPL-3.0-or-later
// A chunk's liquids made by the native CreateLiquids beside Wow.exe's own: the client's formats byte for byte, the
// newer ones read where they lie, instances the client's tables or the tile's data cannot take left out.

#include "Check.hpp"
#include "StockImage.hpp"
#include "bind/Liquids.hpp"
#include "native/Natives.hpp"

#include "wxl/offsets/CChunkLiquid.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/S.hpp"

#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace
{
    namespace stock = wxl::stock;
    namespace off = wxl::offsets;
    namespace native = wxl_modern_adt::native;
    namespace limits = wxl_modern_adt::limits;
    namespace bind = wxl_modern_adt::bind;
    using namespace wxl_modern_adt::client;
    using test::Check;

    // --- the client's memory and chunk liquid pool, stood in for ---

    int g_live = 0;
    void* __stdcall Alloc(size_t bytes, const char*, int32_t, uint32_t) { return ++g_live, std::calloc(1, bytes ? bytes : 1); }
    int32_t __stdcall Free(void* p, const char*, int32_t, uint32_t) { return p ? (--g_live, std::free(p), 1) : 0; }

    CChunkLiquid* __cdecl AllocLiquid()
    {
        auto* l = static_cast<CChunkLiquid*>(Alloc(sizeof(CChunkLiquid), nullptr, 0, 0));
        l->m_sphere.r = -1.0f;
        return l;
    }
    /// As the client: the liquid's vertex data deleted through its interface, then the liquid freed.
    void __cdecl FreeLiquid(CChunkLiquid* l)
    {
        if (l->m_vertexData)
            reinterpret_cast<void*(__fastcall*)(void*, void*, uint32_t)>(l->m_vertexData->vftable[0])(l->m_vertexData, nullptr, 1);
        Free(l, nullptr, 0, 0);
    }

    // --- the client's liquid tables: its own 26 types (material 1 water, 2 magma, 3 procedural water) ---

    LiquidTypeRec g_types[26];
    LiquidTypeRec* g_typesById[181];
    LiquidMaterialRec g_materials[3] = {{1, 0, 1}, {2, 1, 0}, {3, 0, 1}};
    LiquidMaterialRec* g_materialsById[3] = {&g_materials[0], &g_materials[1], &g_materials[2]};

    void Tables()
    {
        const int32_t ids[26] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 17, 19, 20, 21, 41, 61, 81, 100, 121, 141, 181};
        const int32_t mats[26] = {1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 1, 2, 2, 2, 1, 1, 1, 3, 2, 2, 1};
        for (int i = 0; i < 26; ++i)
        {
            g_types[i].m_id = ids[i];
            g_types[i].m_materialID = mats[i];
            g_typesById[ids[i] - 1] = &g_types[i];
        }
        auto& types = *reinterpret_cast<WowClientDB_LiquidTypeRec*>(off::g_liquidTypeDB);
        types.m_minID = 1, types.m_maxID = 181, types.m_recordsById = g_typesById;
        auto& materials = *reinterpret_cast<WowClientDB_LiquidMaterialRec*>(off::g_liquidMaterialDB);
        materials.m_minID = 1, materials.m_maxID = 3, materials.m_recordsById = g_materialsById;
    }

    // --- a made-up MH2O: chunk c gets its instances, attributes, exists bitmaps and vertex data in file order ---

    struct Spec
    {
        uint16_t type, field;
        uint8_t x, y, w, h;
        int32_t bytesPerVertex = 0;   ///< vertex data written: 0 none, else 1, 5, 8, 9 (or any, for a bad room)
        int32_t layout = 0;           ///< the format those bytes follow
        bool bitmap = false;
        uint32_t forceVertices = 0;   ///< a vertex data offset written as is
    };

    float Height(uint32_t k) { return 100.0f + 0.25f * k; }
    uint8_t Depth(uint32_t k) { return static_cast<uint8_t>(3 * k + 1); }
    uint16_t U(uint32_t k) { return static_cast<uint16_t>(7 * k); }
    uint16_t V(uint32_t k) { return static_cast<uint16_t>(11 * k + 2); }

    std::vector<uint8_t> Vertices(const Spec& s)
    {
        const uint32_t n = (s.w + 1u) * (s.h + 1u);
        std::vector<uint8_t> out;
        auto put = [&](const void* p, size_t b) { out.insert(out.end(), static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + b); };
        const bool heights = s.layout != limits::kDepthOnly, uvs = s.layout == limits::kHeightUv || s.layout == limits::kHeightUvDepth;
        const bool depths = s.layout != limits::kHeightUv;
        for (uint32_t k = 0; heights && k < n; ++k) { const float h = Height(k); put(&h, 4); }
        for (uint32_t k = 0; uvs && k < n; ++k) { const uint16_t uv[2] = {U(k), V(k)}; put(uv, 4); }
        for (uint32_t k = 0; depths && k < n; ++k) { const uint8_t d = Depth(k); put(&d, 1); }
        out.resize(static_cast<size_t>(s.bytesPerVertex) * n, 0x5A);
        return out;
    }

    /// The chunk's bytes as a tile buffer holds them: "MH2O", its size, its data.
    std::vector<uint8_t> Build(const std::vector<std::vector<Spec>>& chunks)
    {
        std::vector<uint8_t> d(limits::kChunkTableBytes, 0);
        auto u32 = [&](size_t at, uint32_t v) { std::memcpy(&d[at], &v, 4); };
        for (size_t c = 0; c < chunks.size(); ++c)
        {
            const auto& list = chunks[c];
            if (list.empty())
                continue;
            const uint32_t instancesAt = static_cast<uint32_t>(d.size());
            d.resize(d.size() + limits::kInstanceBytes * list.size() + limits::kAttributeBytes, 0);
            const uint32_t attributesAt = instancesAt + limits::kInstanceBytes * static_cast<uint32_t>(list.size());
            for (int b = 0; b < 16; ++b)
                d[attributesAt + b] = static_cast<uint8_t>(0x11 * (b + 1) + c);
            u32(12 * c, instancesAt), u32(12 * c + 4, static_cast<uint32_t>(list.size())), u32(12 * c + 8, attributesAt);
            for (size_t k = 0; k < list.size(); ++k)
            {
                const Spec& s = list[k];
                limits::Instance i{s.type, s.field, 1.0f, 2.0f, s.x, s.y, s.w, s.h, 0, 0};
                if (s.bitmap)
                {
                    i.existsAt = static_cast<uint32_t>(d.size());
                    for (uint32_t b = 0; b < (s.w * s.h + 7u) / 8; ++b)
                        d.push_back(static_cast<uint8_t>(0xF7 - b));
                }
                const auto v = Vertices(s);
                if (!v.empty())
                    i.verticesAt = static_cast<uint32_t>(d.size()), d.insert(d.end(), v.begin(), v.end());
                if (s.forceVertices)
                    i.verticesAt = s.forceVertices;
                std::memcpy(&d[instancesAt + limits::kInstanceBytes * k], &i, sizeof i);
            }
        }
        std::vector<uint8_t> file = {'O', '2', 'H', 'M', 0, 0, 0, 0};
        const uint32_t size = static_cast<uint32_t>(d.size());
        std::memcpy(&file[4], &size, 4);
        file.insert(file.end(), d.begin(), d.end());
        return file;
    }

    // --- a tile area and one chunk of it ---

    struct Tile
    {
        std::vector<uint8_t> file;
        Liquid::CAreaData data{};
        CMapArea area{};
        CMapBaseObjLink link{};
        SMChunk header{};
        CMapChunk chunk{};

        void Set(std::vector<uint8_t> bytes)
        {
            file = std::move(bytes);
            data.m_data = file.data() + 8;
            area.m_liquid = &data;
            link.m_ref = reinterpret_cast<CMapBaseObj*>(&area);
            chunk.m_parentLinkList.m_terminator.m_next = &link;
            chunk.m_header = &header;
            auto& list = chunk.m_liquidChunkLinkList;
            list.m_linkoffset = offsetof(CChunkLiquid, m_chunkLink);
            list.m_terminator.m_prevLink = &list.m_terminator;
            list.m_terminator.m_next = reinterpret_cast<CChunkLiquid*>(reinterpret_cast<uintptr_t>(&list.m_terminator) | 1);
        }
        /// The chunk's liquids freed and its list emptied (the client makes a chunk's liquids once).
        void Clear()
        {
            auto& list = chunk.m_liquidChunkLinkList;
            std::vector<CChunkLiquid*> all;
            for (CChunkLiquid* l = list.m_terminator.m_next; !(reinterpret_cast<uintptr_t>(l) & 1);
                 l = reinterpret_cast<TSLink_CChunkLiquid*>(reinterpret_cast<uint8_t*>(l) + list.m_linkoffset)->m_next)
                all.push_back(l);
            for (CChunkLiquid* l : all)
                FreeLiquid(l);
            list.m_terminator.m_prevLink = &list.m_terminator;
            list.m_terminator.m_next = reinterpret_cast<CChunkLiquid*>(reinterpret_cast<uintptr_t>(&list.m_terminator) | 1);
        }
        void At(int32_t c)
        {
            Clear();
            chunk.m_aIndex = {c % 16, c / 16};
            chunk.m_cOffset = {c / 16, c % 16};
            chunk.m_topLeftCoords = {1000.0f - 33.333332f * (c % 16), 2000.0f, 10.0f};
            chunk.m_bbox = {{1.0f, 2.0f, 3.0f}, {4.0f, 5.0f, 6.0f}};
        }
    };

    struct Made
    {
        CChunkLiquid liquid;
        uint8_t vertices[0x14];
    };

    using CreateFn = void(__fastcall*)(CMapChunk*, void*, bool);

    std::vector<Made> Run(CreateFn fn, Tile& t, int32_t c)
    {
        t.At(c);
        fn(&t.chunk, nullptr, false);
        std::vector<Made> out;
        auto& list = t.chunk.m_liquidChunkLinkList;
        for (CChunkLiquid* l = list.m_terminator.m_next; !(reinterpret_cast<uintptr_t>(l) & 1);
             l = reinterpret_cast<TSLink_CChunkLiquid*>(reinterpret_cast<uint8_t*>(l) + list.m_linkoffset)->m_next)
        {
            Made m;
            m.liquid = *l;
            std::memset(m.vertices, 0, sizeof m.vertices);
            if (l->m_vertexData)
                std::memcpy(m.vertices, l->m_vertexData, sizeof m.vertices);
            m.liquid.m_vertexData = nullptr;
            m.liquid.m_link = m.liquid.m_updateLink = m.liquid.m_chunkLink = {};
            out.push_back(m);
        }
        return out;
    }

    bool Same(const std::vector<Made>& a, const std::vector<Made>& b)
    {
        return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(Made)) == 0);
    }

    const CreateFn kTheirs = reinterpret_cast<CreateFn>(off::CMapChunk::CreateLiquids);
    const CreateFn kOurs = &native::CMapChunk_CreateLiquids;

    CChunkLiquid* First(Tile& t)
    {
        CChunkLiquid* l = t.chunk.m_liquidChunkLinkList.m_terminator.m_next;
        return reinterpret_cast<uintptr_t>(l) & 1 ? nullptr : l;
    }

    float GetHeight(Liquid::IVertexData* v, uint32_t k) { return reinterpret_cast<float(__fastcall*)(void*, void*, uint32_t)>(v->vftable[1])(v, nullptr, k); }
    uint8_t GetDepth(Liquid::IVertexData* v, uint32_t k) { return reinterpret_cast<uint8_t(__fastcall*)(void*, void*, uint32_t)>(v->vftable[2])(v, nullptr, k); }
    const uint16_t* GetUv(Liquid::IVertexData* v, uint32_t k) { return reinterpret_cast<const uint16_t*(__fastcall*)(void*, void*, uint32_t)>(v->vftable[3])(v, nullptr, k); }

    /// The client's formats: every case Wow.exe's own reads, the native's liquids byte for byte the same.
    void ClientFormats()
    {
        Tile t;
        t.Set(Build({
            {{1, 0, 0, 0, 8, 8, 5, 0}},                                         // water: heights + depths
            {{2, 2, 0, 0, 8, 8, 0, 2}},                                         // ocean: no vertex data
            {{3, 1, 2, 1, 3, 4, 8, 1, true}, {5, 2, 0, 0, 2, 2, 1, 2}},         // magma with uv + bitmap; depths
            {{4, 1, 0, 0, 8, 8, 8, 1}, {81, 0, 1, 1, 6, 6, 5, 0, true}, {100, 0, 3, 3, 1, 1, 5, 0}},
            {},                                                                 // dry chunk
            {{141, 0, 0, 0, 1, 8, 0, 0}},                                       // heights + depths, no data
        }));
        bool same = true;
        size_t made = 0;
        for (int32_t c = 0; c < 6; ++c)
        {
            const auto theirs = Run(kTheirs, t, c);
            const CBitArray deep = t.chunk.m_deepBits, fishable = t.chunk.m_fishableBits;
            const CAaBox bounds = t.chunk.m_liquidBounds;
            const auto ours = Run(kOurs, t, c);
            same &= Same(theirs, ours) && !std::memcmp(&deep, &t.chunk.m_deepBits, sizeof deep) &&
                    !std::memcmp(&fishable, &t.chunk.m_fishableBits, sizeof fishable) &&
                    !std::memcmp(&bounds, &t.chunk.m_liquidBounds, sizeof bounds);
            made += ours.size();
        }
        Check(same && made == 8, "the client's formats 0-2: the same liquids, vertex readers, tiles, bits and bounds as Wow.exe's");
        t.Clear();
    }

    /// The newer formats read where they lie, through the client's own interface and its own height query.
    void NewerFormats()
    {
        Tile t;
        t.Set(Build({
            {{2, 42, 0, 0, 8, 8, 1, 2}},           // an ocean object, depths only
            {{1, 500, 0, 0, 8, 8, 5, 0}},          // a liquid object, heights + depths
            {{1, 3, 1, 2, 4, 3, 9, 3, true}},      // the full format, given as such
            {{5, 777, 0, 0, 8, 8, 8, 1}},          // a liquid object, heights + uv
            {{2, 42, 0, 0, 8, 8, 0, 2}},           // an ocean object without data
        }));
        const uint32_t full = 81;

        Run(kOurs, t, 0);
        CChunkLiquid* l = First(t);
        bool ok = l && l->m_vertexFormat == limits::kDepthOnly;
        for (uint32_t k = 0; ok && k < full; ++k)
            ok = GetHeight(l->m_vertexData, k) == 0.0f && GetDepth(l->m_vertexData, k) == Depth(k);
        const auto theirs0 = Run(kTheirs, t, 0);
        const bool misread = theirs0.size() == 1 && theirs0[0].liquid.m_vertexFormat == 42;
        Check(ok && misread, "an ocean object: depths only, read from the data (Wow.exe's own reads it as format 42: depth 0)");

        Run(kOurs, t, 1);
        l = First(t);
        ok = l && l->m_vertexFormat == limits::kHeightDepth;
        for (uint32_t k = 0; ok && k < full; ++k)
            ok = GetHeight(l->m_vertexData, k) == Height(k) && GetDepth(l->m_vertexData, k) == Depth(k) &&
                 std::fabs(l->m_verts[k].z - (Height(k) - t.chunk.m_topLeftCoords.z)) < 1e-4f;
        float h = 0.0f;
        const C2Vector pos{3.25f, 2.75f};
        const bool found = reinterpret_cast<bool(__fastcall*)(CMapChunk*, void*, const C2Vector&, float*)>(
            off::CMapChunk::GetLiquidHeight)(&t.chunk, nullptr, pos, &h);
        const float top = Height(21) + (Height(22) - Height(21)) * 0.25f;
        const float want = top + (Height(30) + (Height(31) - Height(30)) * 0.25f - top) * 0.75f;
        Check(ok && found && std::fabs(h - want) < 1e-3f,
              "a liquid object of heights and depths: read from the data; Wow.exe's height query finds its height");

        Run(kOurs, t, 2);
        l = First(t);
        const uint32_t n = 5 * 4;
        ok = l && l->m_vertexFormat == limits::kHeightUvDepth;
        for (uint32_t k = 0; ok && k < n; ++k)
        {
            const uint16_t* uv = GetUv(l->m_vertexData, k);
            ok = GetHeight(l->m_vertexData, k) == Height(k) && GetDepth(l->m_vertexData, k) == Depth(k) && uv[0] == U(k) && uv[1] == V(k);
        }
        Check(ok, "the full format (heights, coordinates, depths): each read where it lies, the tile rectangle kept");

        Run(kOurs, t, 3);
        l = First(t);
        ok = l && l->m_vertexFormat == limits::kHeightUv;
        for (uint32_t k = 0; ok && k < full; ++k)
        {
            const uint16_t* uv = GetUv(l->m_vertexData, k);
            ok = GetHeight(l->m_vertexData, k) == Height(k) && GetDepth(l->m_vertexData, k) == 0 && uv[0] == U(k) && uv[1] == V(k);
        }
        Check(ok, "a liquid object of heights and coordinates: read as the client's own format 1");

        Run(kOurs, t, 4);
        l = First(t);
        ok = l && l->m_vertexFormat == limits::kDepthOnly;
        for (uint32_t k = 0; ok && k < full; ++k)
            ok = GetHeight(l->m_vertexData, k) == 0.0f && GetDepth(l->m_vertexData, k) == 0xFF;
        Check(ok, "an ocean object without data: depths only, deep everywhere at height 0, as the client's own ocean");

        t.Clear();   // the last liquids freed through their interface, as the client frees them
    }

    /// What the client's tables or the tile's data cannot take: no liquid, nothing read past its data.
    void LeftOut()
    {
        Tile t;
        t.Set(Build({
            {{947, 42, 0, 0, 8, 8, 5, 0}},                                     // a type past the client's table
            {{16, 0, 0, 0, 8, 8, 5, 0}},                                       // a type the table has no row for
            {{1, 600, 0, 0, 8, 8, 7, 0}},                                      // no format fits its data's room
            {{1, 0, 6, 0, 4, 8, 5, 0}},                                        // its rectangle past the chunk
            {{1, 0, 0, 0, 8, 8, 0, 0, false, 0x7FFFFF00}},                     // its vertex data past the tile's data
            {{2, 2, 0, 0, 8, 8, 0, 2}, {950, 42, 0, 0, 8, 8, 1, 2}},           // one kept beside one left out
        }));
        const bind::LiquidCounts before = bind::Counts();
        size_t made = 0;
        for (int32_t c = 0; c < 5; ++c)
            made += Run(kOurs, t, c).size();
        const auto kept = Run(kOurs, t, 5);
        const bind::LiquidCounts& after = bind::Counts();
        Check(made == 0 && kept.size() == 1 && kept[0].liquid.m_type == 2 && after.unknownType - before.unknownType == 3 &&
                  after.unknownFormat - before.unknownFormat == 1 && after.outside - before.outside == 2,
              "unknown types, unknown formats and blocks past the data: left out and counted, the others kept");
        Check(Run(kTheirs, t, 0).size() == 1 && Run(kTheirs, t, 0)[0].liquid.m_type == 947,
              "Wow.exe's own makes a liquid of type 947, which its readers look up past its table");
        t.Clear();
    }

    /// A fog volume (its material visual-only, as a newer client's material 10): no liquid made, a water instance
    /// of the same chunk still made, the volume read back from the tile's data.
    void Fog()
    {
        static LiquidTypeRec types[2];
        static LiquidTypeRec* byId[943];
        static LiquidMaterialRec materials[2] = {{1, 0, 1}, {10, 0, 3}};
        static LiquidMaterialRec* materialsById[10] = {&materials[0], nullptr, nullptr, nullptr, nullptr,
                                                       nullptr, nullptr, nullptr, nullptr, &materials[1]};
        types[0].m_id = 1, types[0].m_materialID = 1, byId[0] = &types[0];
        types[1].m_id = 943, types[1].m_materialID = 10, byId[942] = &types[1];
        auto& typeDb = *reinterpret_cast<WowClientDB_LiquidTypeRec*>(off::g_liquidTypeDB);
        auto& materialDb = *reinterpret_cast<WowClientDB_LiquidMaterialRec*>(off::g_liquidMaterialDB);
        const auto savedTypes = typeDb;
        const auto savedMaterials = materialDb;
        typeDb.m_minID = 1, typeDb.m_maxID = 943, typeDb.m_recordsById = byId;
        materialDb.m_minID = 1, materialDb.m_maxID = 10, materialDb.m_recordsById = materialsById;

        Tile t;
        t.Set(Build({{{943, 42, 1, 2, 4, 3, 5, 0}, {1, 0, 0, 0, 8, 8, 5, 0}}}));
        const bind::LiquidCounts before = bind::Counts();
        const auto made = Run(kOurs, t, 0);
        const bind::LiquidCounts& after = bind::Counts();
        Check(made.size() == 1 && made[0].liquid.m_type == 1 && after.fog - before.fog == 1 &&
                  after.unknownType == before.unknownType,
              "a fog volume (visual-only material): no liquid made, counted as fog; the chunk's water still made");
        bind::FogVolume v[4];
        const uint32_t n = bind::FogVolumes(&t.data, 0, 0, v, 4);
        Check(n == 1 && v[0].type == 943 && v[0].x == 1 && v[0].y == 2 && v[0].width == 4 && v[0].height == 3 &&
                  v[0].instance && bind::FogVolumes(&t.data, 1, 0, v, 4) == 0,
              "the fog volume read back from the tile's data: its type, rectangle and instance, none in another chunk");
        t.Clear();
        typeDb = savedTypes;
        materialDb = savedMaterials;
    }

    /// The format from the room the vertex data takes, over every count of vertices an instance can have.
    void FormatFromRoom()
    {
        bool ok = true;
        for (uint8_t w = 1; w <= 8 && ok; ++w)
            for (uint8_t h = 1; h <= 8 && ok; ++h)
                for (int32_t f = 0; f < limits::kFormats && ok; ++f)
                {
                    const auto file = Build({{{1, 500, 0, 0, w, h, static_cast<int32_t>(limits::kVertexBytes[f]), f, true}},
                                             {{1, 0, 0, 0, 1, 1, 5, 0}}});
                    const limits::Liquids m{file.data() + 8, static_cast<uint32_t>(file.size() - 8)};
                    uint32_t at, count, attributes;
                    m.Chunk(0, at, count, attributes);
                    ok = limits::VertexFormat(m, m.At(at)) == f;
                }
        Check(ok, "the vertex format from its data's room: exact for every rectangle and format");
    }
}

#include "CleanroomLiquidsTest.inl"

int main(int argc, char** argv)
{
    const char* exe = stock::ExePath(argc, argv);
    if (!exe)
    {
        std::printf("no Wow.exe (argument or WXL_WOW_EXE): skipped\n");
        return stock::kSkipped;
    }
    std::string why;
    if (!stock::Map(exe, why))
    {
        Check(false, why.c_str());
        return test::Result();
    }
    Tables();
    stock::Stub(off::SMemAlloc, reinterpret_cast<const void*>(&Alloc));
    stock::Stub(off::SMemFree, reinterpret_cast<const void*>(&Free));
    stock::Stub(off::CMap::AllocChunkLiquid, reinterpret_cast<const void*>(&AllocLiquid));
    stock::Stub(off::CMap::FreeChunkLiquid, reinterpret_cast<const void*>(&FreeLiquid));
    ClientFormats();
    NewerFormats();
    LeftOut();
    Fog();
    FormatFromRoom();
    CleanroomLiquids();
    Check(g_live == 0, "every liquid and vertex reader freed (the newer formats' through the client's interface)");
    return test::Result();
}
