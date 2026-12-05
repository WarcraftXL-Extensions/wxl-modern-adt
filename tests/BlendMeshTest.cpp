// SPDX-License-Identifier: GPL-3.0-or-later
// Blend meshes on a made-up split tile: the root's MBMH, MBNV, MBMI and each chunk's MCBB read where they lie; each
// batch drawn after its chunk with its placed map object's matrix and material, straight from the root; every batch
// a missing placement, material or texture, or a bad range leaves out counted; with the setting off, the draw unchanged.

#include "Check.hpp"
#include "DrawScene.hpp"
#include "SplitFixture.hpp"

#include "bind/SplitArea.hpp"
#include "bind/SplitTile.hpp"
#include "draw/BlendMeshes.hpp"
#include "draw/Heights.hpp"
#include "draw/LayerPass.hpp"
#include "draw/ProgramSlots.hpp"
#include "draw/Programs.hpp"
#include "native/Natives.hpp"

#include "wxl/offsets/CGxShader.hpp"
#include "wxl/offsets/free/S.hpp"
#include "wxl/offsets/CMapObj.hpp"
#include "wxl/offsets/TSHashTable.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace
{
    using namespace drawfx;
    namespace native = wxl_modern_adt::native;
    namespace draw = wxl_modern_adt::draw;
    namespace bind = wxl_modern_adt::bind;
    namespace slots = wxl_modern_adt::draw::slots;
    using split::Bytes;
    using test::Check;

    auto& MapFlags() { return Global<SMMapHeader>(off::CMap::header).m_flags; }

    // --- the client's ShaderCreate, placements, map object materials and vertex streams, stood in for ---

    CGxShader g_pool[256];
    uint32_t g_poolUsed = 0;
    bool g_refuse = false;
    std::map<const CGxShader*, std::string> g_names;
    std::vector<std::string> g_folders;

    /// The client's heap, which the programs' embedded code is allocated from.
    void* __stdcall HeapAlloc(size_t size, const char*, int32_t, uint32_t) { return std::calloc(size ? size : 1, 1); }
    int32_t __stdcall HeapFree(void* p, const char*, int32_t, uint32_t) { std::free(p); return 1; }

    void __fastcall ShaderCreate(void*, void*, CGxShader** shaders, uint32_t, const char* path, const char* name, uint32_t count)
    {
        g_folders.emplace_back(path);
        for (uint32_t k = 0; k < count && g_poolUsed < 256; ++k) {
            CGxShader& s = g_pool[g_poolUsed++];
            std::memset(&s, 0, sizeof s);
            s.m_loaded = 1;
            s.m_valid = g_refuse ? 0 : 1;
            shaders[k] = &s;
            g_names[&s] = std::string(name) + ":" + std::to_string(k);
        }
    }

    std::map<uint32_t, CMapObjDef*> g_placed;
    CMapObjDef* __fastcall HashPtr(void*, void*, uint32_t uid, const void*)
    {
        const auto it = g_placed.find(uid);
        return it == g_placed.end() ? nullptr : it->second;
    }

    CTexture* g_made = nullptr;   // what CreateMaterial gives a material without its texture
    void __fastcall CreateMaterial(CMapObj* mapObj, void*, int32_t index)
    {
        Log("create material %d", index);
        mapObj->m_materialList[index].m_runTimeData[2] = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(g_made));
    }

    struct Stream
    {
        uint32_t count;
        const void* pos;
        uint32_t posStride;
        const void* normal;
        uint32_t normalStride;
        const void* color;
        uint32_t colorStride;
        const void* tex0;
        uint32_t tex0Stride;
        const void* tex1;
        uint32_t tex1Stride;
    };
    std::vector<Stream> g_streams;
    std::vector<std::vector<uint16_t>> g_indices;
    std::vector<CGxBatch> g_batches;

    void __cdecl VertexPtr(uint32_t count, const void* pos, uint32_t posStride, const void* normal, uint32_t normalStride, const void* color,
                           uint32_t colorStride, const void* tex0, uint32_t tex0Stride, const void* tex1, uint32_t tex1Stride)
    {
        g_streams.push_back({count, pos, posStride, normal, normalStride, color, colorStride, tex0, tex0Stride, tex1, tex1Stride});
        Log("vertices %u %p", count, pos);
    }
    void __cdecl IndexPtr(uint32_t count, const uint16_t* indices)
    {
        g_indices.emplace_back(indices, indices + count);
        Log("indices %u %p", count, static_cast<const void*>(indices));
    }
    void __fastcall DrawBatch(void* device, void* edx, CGxBatch* batch, int32_t count)
    {
        g_batches.push_back(*batch);
        drawfx::Draw(device, edx, batch, count);
    }

    // --- reading the device log ---

    std::vector<std::string> Tokens(const std::string& line)
    {
        std::istringstream in(line);
        std::vector<std::string> out;
        for (std::string t; in >> t;)
            out.push_back(t);
        return out;
    }
    uint32_t StateAt(const std::string& draw, uint32_t state) { return std::stoul(Tokens(draw)[3 + state], nullptr, 16); }
    std::vector<std::string> Draws(const std::vector<std::string>& log)
    {
        std::vector<std::string> out;
        for (const std::string& l : log)
            if (l.rfind("draw ", 0) == 0)
                out.push_back(l);
        return out;
    }
    uint32_t GxOf(const void* texture) { return texture ? static_cast<uint32_t>(reinterpret_cast<uintptr_t>(texture) + 0x100) : 0; }
    std::string NameOf(const std::string& draw, uint32_t state)
    {
        const auto* s = reinterpret_cast<const CGxShader*>(static_cast<uintptr_t>(StateAt(draw, state)));
        const auto it = g_names.find(s);
        return it == g_names.end() ? "the client's" : it->second;
    }
    bool RowWritten(const std::vector<std::string>& log, uint32_t target, uint32_t index, const float* v)
    {
        char line[96];
        std::snprintf(line, sizeof line, "row %u %u %X %X %X %X", target, index, Bits(v[0]), Bits(v[1]), Bits(v[2]), Bits(v[3]));
        for (const std::string& l : log)
            if (l == line)
                return true;
        return false;
    }

    // --- a split root with two blend meshes and two batches in its first chunk ---

    constexpr uint32_t kUid0 = 7001, kUid1 = 7002;
    const bind::BlendMesh kMeshes[2] = {
        {kUid0, 2, 0, 24, 10, 0, 0},    // material 2: its texture made already
        {kUid1, 0, 0, 12, 6, 24, 10},   // material 0: made by CreateMaterial
    };
    const bind::BlendBatch kBatches[2] = {
        {0, 12, 6, 6, 2},   // mesh 0: indices 6..17, vertices 2..7 of the mesh's
        {1, 6, 0, 4, 0},    // mesh 1: indices 0..5, vertices 0..3
    };

    struct Root
    {
        Bytes bytes;
        size_t batchesAt = 0;
    };

    Root MakeRoot(bool withBlend)
    {
        Root r;
        split::Put(r.bytes, "MVER", {18, 0, 0, 0});
        split::Put(r.bytes, "MHDR", Bytes(64));
        Bytes mcnk(bind::kMcnkHeader);
        split::Put(mcnk, "MCVT", Bytes(8));
        const size_t mcbb = split::Put(mcnk, "MCBB", split::Of(kBatches, 2));
        const size_t mcnkAt = split::Put(r.bytes, "MCNK", mcnk);
        r.batchesAt = mcnkAt + 8 + mcbb + 8;
        split::Put(r.bytes, "MCNK", Bytes(bind::kMcnkHeader));
        if (!withBlend)
            return r;
        split::Put(r.bytes, "MBMH", split::Of(kMeshes, 2));
        split::Put(r.bytes, "MBBB", Bytes(2 * 28));
        Bytes vertices(16 * bind::kBlendVertexBytes);
        for (size_t k = 0; k < vertices.size(); ++k)
            vertices[k] = static_cast<uint8_t>(k * 13);
        split::Put(r.bytes, "MBNV", vertices);
        uint16_t indices[36];
        for (uint16_t k = 0; k < 24; ++k)
            indices[k] = static_cast<uint16_t>(2 + k % 6);   // inside mesh 0's batch: vertices 2..7
        for (uint16_t k = 24; k < 36; ++k)
            indices[k] = static_cast<uint16_t>(k % 4);       // inside mesh 1's batch: vertices 0..3
        split::Put(r.bytes, "MBMI", split::Of(indices, 36));
        return r;
    }

    void Reader()
    {
        const Root r = MakeRoot(true);
        bind::SplitChunks chunks;
        std::memset(chunks.blendChunks, 0xFF, sizeof chunks.blendChunks);
        bind::SplitTables tables;
        bind::ReadSplitTile({r.bytes, {}, {}}, chunks, tables);
        bind::SplitArea found{};
        found.chunks = &chunks;
        found.files[bind::kRoot].buffer = const_cast<uint8_t*>(r.bytes.data());
        found.files[bind::kRoot].size = static_cast<uint32_t>(r.bytes.size());
        uint32_t count0 = 0, count1 = 9;
        const bind::BlendBatch* batches0 = bind::BlendBatchesOf(found, 0, count0);
        const bind::BlendBatch* batches1 = bind::BlendBatchesOf(found, 1, count1);
        Check(tables.rootChunks == 2 && (chunks.blendChunks[0] & 3) == 1 && count0 == 2 &&
                  reinterpret_cast<const uint8_t*>(batches0) == r.bytes.data() + r.batchesAt && !batches1 && count1 == 0 &&
                  std::memcmp(batches0, kBatches, sizeof kBatches) == 0,
              "MCBB: a chunk's batches found among its sub-chunks after the header, where they lie (one bit a chunk kept); a chunk without none");
        bind::SplitArea area{};
        bind::KeepBlendMeshes(tables, area);
        Check(area.blendMeshCount == 2 && area.blendVertexCount == 16 && area.blendIndexCount == 36 &&
                  area.blendMeshes == tables.mbmh.data.data() && area.blendVertices == tables.mbnv.data.data() &&
                  reinterpret_cast<const uint8_t*>(area.blendIndices) == tables.mbmi.data.data() && tables.mbbb.Size() == 56,
              "MBMH, MBNV, MBMI kept where they lie in the root (2 meshes, 16 vertices, 36 indices), nothing copied");

        // A root without vertices: no meshes kept.
        Root broken = MakeRoot(false);
        split::Put(broken.bytes, "MBMH", split::Of(kMeshes, 2));
        split::Put(broken.bytes, "MBMI", Bytes(8));
        bind::SplitTables none;
        bind::ReadSplitTile({broken.bytes, {}, {}}, chunks, none);
        bind::SplitArea empty{};
        bind::KeepBlendMeshes(none, empty);
        Check(!empty.blendMeshes && empty.blendMeshCount == 0, "meshes without MBNV: none kept (their chunks draw as before)");
    }

    // --- the draw ---

    struct World
    {
        Scene scene;
        Root root;
        CMapObj mapObj{};
        SMOMaterial materials[3]{};
        CMapObjDef defs[2]{};
    };

    /// The scene's area made a split tile holding `root`, its two map objects placed.
    void Make(World& w, uint32_t layers, const uint32_t* flags, bool withBlend)
    {
        MakeScene(w.scene, layers, flags, 0);
        w.root = MakeRoot(withBlend);
        bind::SplitArea* split = bind::BeginSplit(&w.scene.area);
        split->files[bind::kRoot].buffer = w.root.bytes.data();
        split->files[bind::kRoot].size = static_cast<uint32_t>(w.root.bytes.size());
        bind::SplitTables tables;
        bind::ReadSplitTile({w.root.bytes, {}, {}}, *bind::MakeChunks(split), tables);
        bind::KeepBlendMeshes(tables, *split);

        w.mapObj = {};
        w.mapObj.m_materialList = w.materials;
        w.mapObj.m_materialsCount = 3;
        for (SMOMaterial& m : w.materials)
            m = {};
        w.materials[2].m_runTimeData[2] = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(FakeTexture(30)));
        g_made = FakeTexture(31);
        for (uint32_t k = 0; k < 2; ++k) {
            w.defs[k] = {};
            w.defs[k].m_owner = &w.mapObj;
            float* m = &w.defs[k].m_mat.a0;
            for (int i = 0; i < 16; ++i)
                m[i] = static_cast<float>(i + 1) * (k ? -0.5f : 0.25f);
        }
        g_placed = {{kUid0, &w.defs[0]}, {kUid1, &w.defs[1]}};
    }

    void End(World& w)
    {
        if (bind::SplitArea* split = bind::FindSplit(&w.scene.area))
            bind::EndSplit(split);
    }

    std::vector<std::string> DrawOnce(World& w)
    {
        ResetDevice();
        g_streams.clear(), g_indices.clear(), g_batches.clear();
        draw::ResetBlendCounters();
        return Run([&] { native::CMapRenderChunk_RenderSinglePassVertexPixelShader(&w.scene.render, nullptr); });
    }

    bool NothingLeftBound()
    {
        bool ok = g_states[GxRs_PixelShader].m_value.m_data.p == &g_shaders[5] && g_states[GxRs_VertexShader].m_value.m_data.p == &g_shaders[6] &&
                  g_states[GxRs_Culling].m_value.m_data.i[0] == 1;
        for (uint32_t s = 0; s < slots::kSamplers; ++s)
            ok = ok && !g_states[GxRs_Texture0 + s].m_value.m_data.p;
        return ok;
    }

    const float* VertexRow(uint32_t row)
    {
        return reinterpret_cast<const float*>(off::CMapRenderChunk::s_vertexShaderConsts) + 4 * row;
    }

    void Drawn()
    {
        for (const bool big : {false, true})
            for (const bool env : {false, true})
                for (uint32_t layers = 1; layers <= 4; ++layers) {
                    MapFlags() = big ? 0x4 : 0;
                    World w;
                    const uint32_t flags[8] = {env ? 0x400u : 0u, 0x100, 0x100, 0x100};
                    Make(w, layers, flags, true);
                    const auto log = DrawOnce(w);
                    const auto draws = Draws(log);
                    const auto n = draw::BlendNow();
                    const std::string pixel = "TerrainBlendMesh:" + std::to_string(draw::BlendProgramIndex(layers, big, env, false));
                    const slots::Map map = slots::BlendMeshMap(layers, false);
                    const bind::SplitArea* split = bind::FindSplit(&w.scene.area);
                    bool ok = draws.size() == 3 && n.drawn == 2 && NameOf(draws[0], GxRs_PixelShader) == "the client's" && g_batches.size() == 3 &&
                              g_streams.size() == 2 && g_indices.size() == 2;
                    for (uint32_t b = 0; ok && b < 2; ++b) {
                        const std::string& d = draws[1 + b];
                        const bind::BlendBatch& batch = kBatches[b];
                        const bind::BlendMesh& mesh = kMeshes[batch.mesh];
                        // Our programs, the chunk's layers and alpha texture, the material at its sampler.
                        ok = NameOf(d, GxRs_PixelShader) == pixel && NameOf(d, GxRs_VertexShader) == "TerrainBlendMeshVertex:0" && StateAt(d, GxRs_Culling) == 0 &&
                             StateAt(d, GxRs_Texture0 + map.blend) == GxOf(w.scene.render.m_terrainBlendTexture) &&
                             StateAt(d, GxRs_Texture0 + map.material) == GxOf(b == 0 ? FakeTexture(30) : FakeTexture(31));
                        for (uint32_t k = 0; ok && k < layers; ++k)
                            ok = StateAt(d, GxRs_Texture0 + map.layer[k]) == GxOf(FakeTexture(k));
                        // The batch's own vertices from the root in place, its indices from its first vertex.
                        const uint8_t* vertices = split->blendVertices + bind::kBlendVertexBytes * (mesh.vertexFirst + batch.vertexFirst);
                        const Stream& s = g_streams[b];
                        ok = ok && s.count == batch.vertexCount && s.pos == vertices && s.posStride == 44 && s.normal == vertices + 12 &&
                             s.normalStride == 44 && s.color == vertices + 32 && s.colorStride == 44 && s.tex0 == vertices + 24 &&
                             s.tex0Stride == 44 && !s.tex1 && g_indices[b].size() == batch.indexCount;
                        const uint16_t* file = split->blendIndices + mesh.indexFirst + batch.indexFirst;
                        for (uint32_t k = 0; ok && k < batch.indexCount; ++k)
                            ok = g_indices[b][k] == file[k] - batch.vertexFirst;
                        const CGxBatch& gb = g_batches[1 + b];
                        ok = ok && gb.m_primType == GxPrim_Triangles && gb.m_start == 0 && gb.m_count == batch.indexCount && gb.m_minIndex == 0 &&
                             gb.m_maxIndex == batch.vertexCount - 1;
                        // Each mesh with its placement's matrix (scale included), shaded by its colours, the alpha coordinates.
                        const float* m = &w.defs[batch.mesh].m_mat.a0;
                        for (uint32_t row = 0; ok && row < 4; ++row)
                            ok = RowWritten(log, 0, draw::kBlendPlacementRow + row, m + 4 * row);
                    }
                    const float shade[4] = {1, 0, 0, 0};
                    ok = ok && RowWritten(log, 0, draw::kBlendShadeRow, shade) && RowWritten(log, 0, draw::kBlendAlphaScaleRow, VertexRow(18 + layers)) &&
                         RowWritten(log, 0, draw::kBlendAlphaOffsetRow, VertexRow(13 + layers)) && NothingLeftBound();
                    char what[200];
                    std::snprintf(what, sizeof what, "%u layer(s)%s%s: both batches drawn after the chunk by %s, their vertices from the root in place, "
                                  "each with its placement and material, both faces, every state back", layers, big ? ", big alpha" : "", env ? ", cube map" : "",
                                  pixel.c_str());
                    Check(ok, what);
                    End(w);
                }
        MapFlags() = 0;
        bool noContainer = !g_folders.empty();
        for (const std::string& f : g_folders)
            noContainer = noContainer && f.rfind("\\\\", 0) == 0 && f.find("Shaders") == std::string::npos;
        uint32_t filled = 0;
        for (uint32_t k = 0; k < g_poolUsed; ++k)
            filled += *reinterpret_cast<const uint32_t*>(reinterpret_cast<const uint8_t*>(&g_pool[k]) + off::CGxShader::fields::m_code_m_count) != 0;
        Check(noContainer && filled > 0, "the programs' folders name no container on disk (vertex and pixel alike), their code the embedded bytecode");
    }

    void LeftOut()
    {
        const uint32_t flags[8] = {0, 0x100};
        struct Case
        {
            const char* what;
            void (*change)(World&);
            uint64_t drawn, notPlaced, notLoaded, noMaterial, badRange, noProgram;
        };
        const Case cases[] = {
            {"a mesh's map object not placed", [](World&) { g_placed.erase(kUid1); }, 1, 1, 0, 0, 0, 0},
            {"its map object not loaded yet", [](World& w) { w.mapObj.m_materialList = nullptr; }, 0, 0, 2, 0, 0, 0},
            {"a material it lacks", [](World& w) { w.mapObj.m_materialsCount = 2; }, 1, 0, 0, 1, 0, 0},
            {"its texture still loading", [](World&) { g_made = nullptr; }, 1, 0, 1, 0, 0, 0},
            {"an index outside its batch",
             [](World& w) {
                 auto* split = bind::FindSplit(&w.scene.area);
                 const_cast<uint16_t*>(split->blendIndices)[24] = 9;
             },
             1, 0, 0, 0, 1, 0},
            {"a batch past its mesh's indices",
             [](World& w) {
                 auto* split = bind::FindSplit(&w.scene.area);
                 uint32_t count = 0;
                 const_cast<bind::BlendBatch*>(bind::BlendBatchesOf(*split, 0, count))[0].indexFirst = 20;
             },
             1, 0, 0, 0, 1, 0},
        };
        for (const Case& c : cases) {
            World w;
            Make(w, 2, flags, true);
            c.change(w);
            const auto log = DrawOnce(w);
            const auto n = draw::BlendNow();
            Check(Draws(log).size() == 1 + c.drawn && n.drawn == c.drawn && n.notPlaced == c.notPlaced && n.notLoaded == c.notLoaded &&
                      n.noMaterial == c.noMaterial && n.badRange == c.badRange && n.noProgram == c.noProgram && NothingLeftBound(),
                  (std::string(c.what) + ": that batch left out and counted, the others drawn, every state back").c_str());
            End(w);
        }

        // Programs the device refuses: the chunk as before, nothing drawn over it.
        World w;
        Make(w, 2, flags, true);
        draw::programs::Forget();
        g_refuse = true;
        const auto log = DrawOnce(w);
        g_refuse = false;
        draw::programs::Forget();
        Check(Draws(log).size() == 1 && draw::BlendNow().noProgram == 1 && NothingLeftBound(),
              "programs the device refuses: no blend mesh drawn, the chunk as before");
        End(w);
    }

    void Setting()
    {
        const uint32_t flags[8] = {0, 0x100, 0x100};
        // The same scene (the log holds its addresses): with blend meshes and the setting off, then without them.
        World w;
        Make(w, 3, flags, true);
        draw::g_blend.on = false;
        const auto off = DrawOnce(w);
        End(w);
        Make(w, 3, flags, false);
        draw::g_blend.on = true;
        const auto none = DrawOnce(w);
        End(w);
        Check(off == none && Draws(off).size() == 1, "setting off: the chunk's draw call for call as on a tile without blend meshes");

        World again;
        Make(again, 3, flags, true);
        draw::g_blend.vertexColor = false;
        const auto even = DrawOnce(again);
        draw::g_blend.vertexColor = true;
        const float shade[4] = {0, 0, 0, 0};
        Check(Draws(even).size() == 3 && RowWritten(even, 0, draw::kBlendShadeRow, shade),
              "BlendMeshVertexColor off: the meshes shaded evenly (the shading row 0), followed from one draw to the next");
        End(again);
    }
}

int main(int argc, char** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const char* exe = wxl::stock::ExePath(argc, argv);
    if (!exe) {
        std::printf("no Wow.exe (argument or WXL_WOW_EXE): skipped\n");
        return wxl::stock::kSkipped;
    }
    std::string why;
    if (!wxl::stock::Map(exe, why)) {
        Check(false, why.c_str());
        return test::Result();
    }
    drawfx::Install();
    g_vtable[42] = reinterpret_cast<void*>(&DrawBatch);
    draw::programs::Adopt(draw::programs::Build({})); // the library the module compiles at start
    using wxl::stock::Stub;
    Stub(off::CGxDevice::ShaderCreate, reinterpret_cast<const void*>(&ShaderCreate));
    Stub(off::SMemAlloc, reinterpret_cast<const void*>(&HeapAlloc));
    Stub(off::SMemFree, reinterpret_cast<const void*>(&HeapFree));
    Stub(off::TSHashTable_CMapObjDef_HASHKEY_NONE::Ptr, reinterpret_cast<const void*>(&HashPtr));
    Stub(off::CMapObj::CreateMaterial, reinterpret_cast<const void*>(&CreateMaterial));
    Stub(off::GxPrimVertexPtr_682400, reinterpret_cast<const void*>(&VertexPtr));
    Stub(off::GxPrimIndexPtr, reinterpret_cast<const void*>(&IndexPtr));
    std::strcpy(reinterpret_cast<char*>(off::CMap::mapName), "Blend");
    draw::g_draw = {false, false, false};
    draw::g_height.on = false;
    draw::g_blend = {true, true};
    Reader();
    Drawn();
    LeftOut();
    Setting();
    return test::Result();
}
