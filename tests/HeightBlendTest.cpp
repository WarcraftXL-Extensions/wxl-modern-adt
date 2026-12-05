// SPDX-License-Identifier: GPL-3.0-or-later
// The height blend on made-up retail chunks: each texture's height from MTXP, MHID or its name; our programs bound
// beside the client's on every family, one draw up to four layers and parts past them; the raw alpha texture;
// the client's own draw wherever the height blend does not apply.

#include "Check.hpp"
#include "DrawScene.hpp"

#include "draw/ExtraAlpha.hpp"
#include "draw/Heights.hpp"
#include "draw/LayerPass.hpp"
#include "draw/ProgramSlots.hpp"
#include "draw/Programs.hpp"
#include "bind/FileNames.hpp"
#include "native/Natives.hpp"

#include "wxl/offsets/CGxShader.hpp"
#include "wxl/offsets/free/S.hpp"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <sstream>
#include <string>

namespace
{
    using namespace drawfx;
    namespace native = wxl_modern_adt::native;
    namespace draw = wxl_modern_adt::draw;
    namespace bind = wxl_modern_adt::bind;
    namespace slots = wxl_modern_adt::draw::slots;
    using test::Check;

    auto& MapFlags() { return Global<SMMapHeader>(off::CMap::header).m_flags; }

    // --- the client's ShaderCreate, file layer and texture loader, stood in for ---

    CGxShader g_pool[3000];
    uint32_t g_poolUsed = 0;
    bool g_refuse = false;
    std::map<const CGxShader*, std::string> g_names;
    std::string g_folder;

    /// The client's heap, which the programs' embedded code is allocated from.
    void* __stdcall HeapAlloc(size_t size, const char*, int32_t, uint32_t) { return std::calloc(size ? size : 1, 1); }
    int32_t __stdcall HeapFree(void* p, const char*, int32_t, uint32_t) { std::free(p); return 1; }

    void __fastcall ShaderCreate(void*, void*, CGxShader** shaders, uint32_t, const char* path, const char* name, uint32_t count)
    {
        g_folder = path;
        for (uint32_t k = 0; k < count && g_poolUsed < 3000; ++k) {
            CGxShader& s = g_pool[g_poolUsed++];
            std::memset(&s, 0, sizeof s);
            s.m_loaded = 1;
            s.m_valid = g_refuse ? 0 : 1;
            shaders[k] = &s;
            g_names[&s] = std::string(name) + ":" + std::to_string(k);
        }
    }

    std::set<std::string> g_present;
    std::vector<std::string> g_loaded;
    int32_t __stdcall OpenFile(const char* name, void** file)
    {
        std::string key(name);
        for (char& c : key)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return *file = g_present.count(key) ? reinterpret_cast<void*>(1) : nullptr, *file != nullptr;
    }
    int32_t __stdcall CloseFile(void*) { return 1; }
    CTexture* __cdecl LoadTexture(const char* name)
    {
        g_loaded.emplace_back(name);
        return FakeTexture(8 + static_cast<uint32_t>(g_loaded.size()) % 12);
    }
    int __cdecl NameOr(uint32_t id, const char* ext, char* out, uint32_t size)
    {
        if (id >= 100 && id < 200)
            return std::snprintf(out, size, "tileset\\byid\\%u_h.%s", id, ext), 1;
        return std::snprintf(out, size, "fdid\\%u.%s", id, ext), 0;
    }

    /// The client's single-pass program bound for the chunk: its name in the shader list.
    void BindClient(const char* key)
    {
        static char keys[8][32];
        static uint32_t at = 0;
        char* k = keys[at++ % 8];
        std::snprintf(k, 32, "%s", key);
        *reinterpret_cast<const char**>(reinterpret_cast<uint8_t*>(&g_shaders[5]) + ::wxl::offsets::CGxShader::fields::m_key_m_str) = k;
    }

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
    uint32_t Ptr(const void* p) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p)); }
    std::string NameAt(const std::string& draw)
    {
        const auto* s = reinterpret_cast<const CGxShader*>(static_cast<uintptr_t>(StateAt(draw, GxRs_PixelShader)));
        const auto it = g_names.find(s);
        return it == g_names.end() ? "the client's" : it->second;
    }
    bool RowWritten(const std::vector<std::string>& log, uint32_t index, const float v[4])
    {
        char line[96];
        std::snprintf(line, sizeof line, "row 1 %u %X %X %X %X", index, Bits(v[0]), Bits(v[1]), Bits(v[2]), Bits(v[3]));
        for (const std::string& l : log)
            if (l == line)
                return true;
        return false;
    }

    // --- a split tile's texture tables: MTXP (flags, heightScale, heightOffset, 0), MHID, names ---

    struct Tables
    {
        uint32_t mtxp[8][4] = {};
        uint32_t mhid[8] = {};
        char names[8][48] = {};
    };

    uint32_t FloatBits(float f) { return Bits(f); }
    float FloatOf(uint32_t bits)
    {
        float f;
        std::memcpy(&f, &bits, 4);
        return f;
    }

    /// The scene's area made a split tile with these tables, its heights loaded as the native ProcessIffChunks loads them.
    bind::SplitArea* Split(Scene& s, Tables& t, bool withMhid)
    {
        for (uint32_t k = 0; k < 8; ++k)
            s.textures[k].m_textureName = t.names[k];
        bind::SplitArea* split = bind::FindSplit(&s.area);
        if (!split)
            split = bind::BeginSplit(&s.area);
        split->textureFlags = &t.mtxp[0][0];
        split->textureFlagStride = 4;
        split->textureFlagCount = 8;
        split->heightIds = withMhid ? t.mhid : nullptr;
        split->heightIdCount = withMhid ? 8 : 0;
        draw::LoadHeights(&s.area, *split);
        return split;
    }

    void EndSplit(Scene& s)
    {
        if (bind::SplitArea* split = bind::FindSplit(&s.area)) {
            draw::ReleaseHeights(*split);
            bind::EndSplit(split);
        }
    }

    Tables Retail()
    {
        Tables t;
        const float scale[8] = {1.0f, 2.5f, 0.0f, 0.75f, 1.25f, 3.0f, 0.5f, 2.0f};
        const float offset[8] = {0.5f, 0.0f, 1.0f, 0.25f, 1.0f, 0.5f, 0.125f, 0.0f};
        for (uint32_t k = 0; k < 8; ++k) {
            t.mtxp[k][0] = (k % 3) << 4;   // texture scale 0, 1, 2
            t.mtxp[k][1] = FloatBits(scale[k]);
            t.mtxp[k][2] = FloatBits(offset[k]);
            t.mhid[k] = 100 + k;
            std::snprintf(t.names[k], sizeof t.names[k], k % 2 ? "tileset\\a\\t%u_s.blp" : "tileset\\a\\t%u.blp", k);
            g_present.insert("tileset\\byid\\" + std::to_string(100 + k) + "_h.blp");
        }
        return t;
    }

    // --- the heights each texture gets ---

    void Heights()
    {
        MapFlags() = 0x84;
        Scene scene;
        const uint32_t none[8] = {};
        MakeScene(scene, 4, none, 0);
        Tables t = Retail();
        // Texture 2 says "no _h" (0, 1); 3 is a cube map; 5's id is named by no FileDataID table; 6's file is absent.
        t.mtxp[3][0] |= 0x1;
        t.mhid[5] = 7;
        t.mhid[6] = 106;
        g_present.erase("tileset\\byid\\106_h.blp");
        draw::ResetHeightCounters();
        g_loaded.clear(), g_closed.clear();
        bind::SplitArea* split = Split(scene, t, true);
        const auto* h = static_cast<const draw::TextureHeight*>(split->heights);
        bool ok = split->heightCount == 8 && g_loaded.size() == 4;
        for (uint32_t k : {0u, 1u, 4u, 7u})
            ok = ok && h[k].texture && h[k].scale == FloatOf(t.mtxp[k][1]) &&
                 h[k].offset == FloatOf(t.mtxp[k][2]);
        for (uint32_t k : {2u, 3u, 5u, 6u})
            ok = ok && !h[k].texture && h[k].scale == 0.0f && h[k].offset == FloatOf(t.mtxp[k][2]);
        ok = ok && g_loaded[0] == "tileset\\byid\\100_h.blp" && g_loaded[3] == "tileset\\byid\\107_h.blp";
        const auto n = draw::HeightNow();
        Check(ok && n.loaded == 4 && n.open == 4 && n.unnamed == 1 && n.missing == 1,
              "MHID: four _h textures loaded by FileDataID with their MTXP numbers; no _h for (0, 1), a cube map, an id no FileDataID table names, "
              "an absent file (scale 0, counted)");
        EndSplit(scene);
        Check(g_closed.size() == 4 && draw::HeightNow().open == 0, "the tile's _h textures closed when it goes");

        // By name (no MHID): "b_s.blp" looks for "b_h.blp" first, then "b_s_h.blp"; "b.blp" for "b_h.blp".
        Tables byName = Retail();
        g_present.insert("tileset\\a\\t0_h.blp");
        g_present.insert("tileset\\a\\t1_h.blp");
        g_present.insert("tileset\\a\\t3_s_h.blp");
        g_loaded.clear();
        draw::ResetHeightCounters();
        Split(scene, byName, false);
        Check(g_loaded.size() == 3 && g_loaded[0] == "tileset\\a\\t0_h.blp" && g_loaded[1] == "tileset\\a\\t1_h.blp" &&
                  g_loaded[2] == "tileset\\a\\t3_s_h.blp" && draw::HeightNow().missing == 4,
              "MTEX names: a diffuse's _h beside it (a specular diffuse's _s replaced, else kept), the others counted absent");
        EndSplit(scene);

        // A map not flagged for height texturing: nothing loaded.
        MapFlags() = 0x4;
        g_loaded.clear();
        bind::SplitArea* stockMap = Split(scene, byName, true);
        Check(g_loaded.empty() && !stockMap->heights, "a map without MPHD 0x80: no heights, no _h texture");
        EndSplit(scene);
    }

    // --- the draws ---

    struct Family
    {
        const char* client;
        const char* ours;
        const char* parts;
        slots::Shadow shadow;
        uint32_t modes;
    };
    constexpr Family kFamilies[] = {
        {"Terrain1", "TerrainHeight1", "TerrainHeightPass1", slots::kNone, 1},
        {"Terrain2", "TerrainHeight2", "TerrainHeightPass2", slots::kTerrain2, 1},
        {"Terrain2_pcf", "TerrainHeight2_pcf", "TerrainHeightPass2_pcf", slots::kTerrain2Pcf, 1},
        {"Terrain3", "TerrainHeight3", "TerrainHeightPass3", slots::kTerrain3, 3},
        {"Terrain3_pcf", "TerrainHeight3_pcf", "TerrainHeightPass3_pcf", slots::kTerrain3Pcf, 3},
    };

    uint32_t ClientIndex(const Family& f, uint32_t layers, uint32_t mode, bool env, bool unlit)
    {
        if (f.shadow >= slots::kTerrain3)
            return 48 * unlit + 24 + 8 * (mode - 1) + 2 * (layers - 1) + env;
        return 16 * unlit + 8 + 2 * (layers - 1) + env;
    }

    void Draw(Scene& scene) { native::CMapRenderChunk_RenderSinglePassVertexPixelShader(&scene.render, nullptr); }

    uint8_t Pattern(uint32_t layer, uint32_t at) { return static_cast<uint8_t>((at * (7 + 2 * layer) + layer * 41) % 256); }

    std::vector<uint8_t> BigAlpha(uint32_t layers)
    {
        std::vector<uint8_t> mcal(layers * 4096);
        for (uint32_t k = 0; k < layers; ++k)
            for (uint32_t t = 0; t < 4096; ++t)
                mcal[k * 4096 + t] = static_cast<uint8_t>(Pattern(k, t) / (layers + 1));
        return mcal;
    }

    void OneDraw()
    {
        uint32_t right = 0, runs = 0;
        std::string first;
        for (const Family& f : kFamilies)
            for (uint32_t mode = 1; mode <= f.modes; ++mode)
                for (uint32_t layers = 1; layers <= 4; ++layers)
                    for (const bool env : {false, true}) {
                        ++runs;
                        MapFlags() = 0x84;
                        Scene scene;
                        uint32_t flags[8] = {env ? 0x400u : 0u, 0x100, 0x100, 0x100};
                        MakeScene(scene, layers, flags, 0);
                        Tables t = Retail();
                        bind::SplitArea* split = Split(scene, t, true);
                        const auto* h = static_cast<const draw::TextureHeight*>(split->heights);
                        const uint32_t index = ClientIndex(f, layers, mode, env, false);
                        BindClient((std::string(f.client) + ":" + std::to_string(index)).c_str());
                        ResetDevice();
                        const auto log = Run([&] { Draw(scene); });
                        const auto draws = Draws(log);
                        const slots::Map map = slots::MapOf(f.shadow, 0, layers, true, false, layers > 1 ? layers : 0);
                        bool ok = draws.size() == 1 && NameAt(draws[0]) == std::string(f.ours) + ":" + std::to_string(index);
                        // Heights at their samplers (the alpha texture where a layer has none), the rows written.
                        float scale[2][4] = {}, offset[2][4] = {};
                        for (uint32_t k = 0; ok && k < layers; ++k) {
                            const bool has = h[k].texture && !(k == 0 && env);
                            if (map.height[k] >= 0)
                                ok = StateAt(draws[0], GxRs_Texture0 + map.height[k]) == (has ? GxOf(h[k].texture) : GxOf(scene.render.m_terrainBlendTexture));
                            scale[k / 4][k % 4] = has ? h[k].scale : 0.0f;
                            offset[k / 4][k % 4] = h[k].offset;
                        }
                        const float on[4] = {1, 0, 0, 0};
                        ok = ok && RowWritten(log, slots::kHeightOnRow, on) && RowWritten(log, slots::kHeightScaleRow, scale[0]) &&
                             RowWritten(log, slots::kHeightOffsetRow, offset[0]);
                        // Afterwards the client's program, its samplers empty.
                        ok = ok && g_states[GxRs_PixelShader].m_value.m_data.p == &g_shaders[5];
                        for (uint32_t s = 0; s < slots::kSamplers; ++s)
                            ok = ok && (slots::ShadowSlot(f.shadow, s) || !g_states[GxRs_Texture0 + s].m_value.m_data.p);
                        right += ok ? 1 : 0;
                        if (!ok && first.empty())
                            first = std::string(f.client) + ":" + std::to_string(index) + " (" + std::to_string(draws.size()) + " draws, " +
                                    (draws.empty() ? "" : NameAt(draws[0])) + ")";
                        EndSplit(scene);
                    }
        char what[240];
        std::snprintf(what, sizeof what, "up to four layers: %u of %u client programs (every family, mode, layer count, cube map) drawn once by "
                      "ours beside them, heights and rows in place, the client's program back%s%s",
                      right, runs, first.empty() ? "" : ", first wrong: ", first.c_str());
        Check(right == runs, what);
    }

    void Parts()
    {
        uint32_t right = 0, runs = 0;
        std::string first;
        for (const Family& f : kFamilies)
            for (uint32_t mode = 1; mode <= f.modes; ++mode)
                for (uint32_t total = 5; total <= 8; ++total)
                    for (const bool env : {false, true}) {
                        ++runs;
                        MapFlags() = 0x84;
                        Scene scene;
                        uint32_t flags[8] = {env ? 0x400u : 0u, 0x100, 0x100, 0x100, 0x100 | 0x40 | 0x3, 0x100 | 0x80, 0x100, 0x100};
                        MakeScene(scene, total, flags, 0);
                        scene.chunkHeader.m_flags = 0x8000;
                        GiveAlpha(scene, BigAlpha(total - 1));
                        Tables t = Retail();
                        Split(scene, t, true);
                        g_made.clear();
                        draw::AllocPassTextures(&scene.render);
                        const bind::ExtraLayers* slot = bind::FindExtraLayers(&scene.render);
                        const uint32_t index = ClientIndex(f, 4, mode, env, false);
                        BindClient((std::string(f.client) + ":" + std::to_string(index)).c_str());
                        ResetDevice();
                        const auto log = Run([&] { Draw(scene); });
                        const auto draws = Draws(log);
                        const uint32_t per = slots::PartLayers(f.shadow, total), parts = slots::Parts(f.shadow, total);
                        bool ok = g_made.size() == 1 && slot && slot->rawAlphas && draws.size() == parts;
                        for (uint32_t p = 0; ok && p < parts; ++p) {
                            const std::string& d = draws[p];
                            const uint32_t from = p * per, count = std::min(per, total - from);
                            const slots::Map map = slots::MapOf(f.shadow, from, count, true, true, total);
                            ok = NameAt(d) == std::string(f.parts) + ":" + std::to_string(slots::PartIndex(mode, total, p, env)) &&
                                 StateAt(d, GxRs_BlendingMode) == (p ? GxBlend_NoAlphaAdd : GxBlend_Opaque) &&
                                 StateAt(d, GxRs_Texture0 + map.blend) == GxOf(scene.render.m_terrainBlendTexture) &&
                                 StateAt(d, GxRs_Texture0 + map.extra) == GxOf(slot->passTexture[0]);
                            for (uint32_t k = from; ok && k < from + count; ++k)
                                ok = StateAt(d, GxRs_Texture0 + map.layer[k]) == GxOf(FakeTexture(k));
                        }
                        // Layers 4.. lit by their flags (layer 5 unlit), their coordinates from the alpha texture's.
                        const float lit[4] = {1, 0, 1, 1};
                        float lit1[4] = {};
                        for (uint32_t k = 4; k < 8; ++k)
                            lit1[k - 4] = k < total ? lit[k - 4] : 0.0f;
                        ok = ok && RowWritten(log, slots::kLitMaskRow + 1, lit1);
                        // Every layer's height numbers (a cube-mapped layer 0's scale 0).
                        const auto* h = static_cast<const draw::TextureHeight*>(bind::FindSplit(&scene.area)->heights);
                        float scale[2][4] = {}, offset[2][4] = {};
                        for (uint32_t k = 0; k < total; ++k) {
                            scale[k / 4][k % 4] = h[k].texture && !(k == 0 && env) ? h[k].scale : 0.0f;
                            offset[k / 4][k % 4] = h[k].offset;
                        }
                        ok = ok && RowWritten(log, slots::kHeightScaleRow, scale[0]) && RowWritten(log, slots::kHeightScaleRow + 1, scale[1]) &&
                             RowWritten(log, slots::kHeightOffsetRow, offset[0]) && RowWritten(log, slots::kHeightOffsetRow + 1, offset[1]);
                        for (uint32_t p = 0; ok && p < parts; ++p) {
                            const uint32_t from = p * per;
                            const slots::Map map = slots::MapOf(f.shadow, from, std::min(per, total - from), true, true, total);
                            for (uint32_t k = 0; ok && k < total; ++k)
                                ok = StateAt(draws[p], GxRs_Texture0 + map.height[k]) ==
                                     (scale[k / 4][k % 4] != 0.0f ? GxOf(h[k].texture) : GxOf(scene.render.m_terrainBlendTexture));
                        }
                        // Afterwards: the client's program and blend mode, the samplers empty but the shadow maps'.
                        ok = ok && g_states[GxRs_PixelShader].m_value.m_data.p == &g_shaders[5] &&
                             g_states[GxRs_BlendingMode].m_value.m_data.i[0] == GxBlend_Opaque;
                        for (uint32_t s = 0; s < slots::kSamplers; ++s)
                            ok = ok && (slots::ShadowSlot(f.shadow, s) || !g_states[GxRs_Texture0 + s].m_value.m_data.p);
                        right += ok ? 1 : 0;
                        if (!ok && first.empty())
                            first = std::string(f.client) + ":" + std::to_string(index) + " total " + std::to_string(total) + " (" +
                                    std::to_string(draws.size()) + " draws)";
                        EndSplit(scene);
                    }
        char what[260];
        std::snprintf(what, sizeof what, "five to eight layers: %u of %u chunks drawn in parts (the first opaque, the others added), each part's "
                      "program, layers, alphas in place, every state back%s%s", right, runs, first.empty() ? "" : ", first wrong: ", first.c_str());
        Check(right == runs, what);
    }

    void RawAlphas()
    {
        MapFlags() = 0x84;
        Scene scene;
        uint32_t flags[8] = {0, 0x100, 0x100, 0x100, 0x100, 0x100, 0x100, 0x100};
        MakeScene(scene, 8, flags, 0);
        scene.chunkHeader.m_flags = 0x8000;
        const std::vector<uint8_t> mcal = BigAlpha(7);
        GiveAlpha(scene, mcal);
        g_made.clear();
        draw::AllocPassTextures(&scene.render);
        bool ok = g_made.size() == 1 && g_made[0].width == 64 && g_made[0].format == GxTex_Argb8888;
        for (uint32_t t = 0; ok && t < 4096; ++t) {
            const uint32_t texel = reinterpret_cast<const uint32_t*>(g_made[0].texels.data())[t];
            ok = ((texel >> 16) & 0xFF) == mcal[3 * 4096 + t] && ((texel >> 8) & 0xFF) == mcal[4 * 4096 + t] && (texel & 0xFF) == mcal[5 * 4096 + t] &&
                 (texel >> 24) == mcal[6 * 4096 + t];
        }
        Check(ok, "height blend, eight layers: one alpha texture, layers 4 to 7's alphas as the file has them in red, green, blue, alpha");
        uint32_t texels[64 * 64];
        for (uint32_t& v : texels)
            v = 0x80406020u;
        draw::RescaleFirstPass(&scene.render, texels, 64);
        bool kept = true;
        for (uint32_t v : texels)
            kept = kept && v == 0x80406020u;
        Check(kept, "height blend: the client's own alpha texture left as the file has it (no rescale for the layer pass)");
    }

    /// Where the height blend does not apply, the draw is the client's own (the same device calls as with the setting off).
    void ClientsOwn()
    {
        struct Case
        {
            const char* what;
            uint32_t mapFlags;
            const char* client;
            bool refuse;
        };
        const Case cases[] = {
            {"a map without MPHD 0x80", 0x4, "Terrain3:38", false},
            {"a program it has no counterpart for", 0x84, "UI:0", false},
            {"a chunk without big alpha", 0x84, "Terrain3:14", false},
            {"our programs refused by the device", 0x84, "Terrain3:38", true},
        };
        for (const Case& c : cases) {
            MapFlags() = c.mapFlags;
            Scene scene;
            uint32_t flags[8] = {0, 0x100, 0x100, 0x100};
            MakeScene(scene, 4, flags, 0);
            Tables t = Retail();
            Split(scene, t, true);
            BindClient(c.client);
            draw::programs::Forget();
            g_refuse = c.refuse;
            draw::g_height.on = false;
            ResetDevice();
            const auto off = Run([&] { Draw(scene); });
            draw::g_height.on = true;
            ResetDevice();
            const auto on = Run([&] { Draw(scene); });
            Check(off == on && Draws(on).size() == 1, (std::string(c.what) + ": the client's own draw, call for call").c_str());
            g_refuse = false;
            draw::programs::Forget();
            EndSplit(scene);
        }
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
    draw::programs::Adopt(draw::programs::Build({})); // the library the module compiles at start
    drawfx::Install();
    using wxl::stock::Stub;
    Stub(off::CGxDevice::ShaderCreate, reinterpret_cast<const void*>(&ShaderCreate));
    Stub(off::SMemAlloc, reinterpret_cast<const void*>(&HeapAlloc));
    Stub(off::SMemFree, reinterpret_cast<const void*>(&HeapFree));
    Stub(off::SFileOpenFile, reinterpret_cast<const void*>(&OpenFile));
    Stub(off::SFileCloseFile, reinterpret_cast<const void*>(&CloseFile));
    Stub(off::CMap::LoadTexture, reinterpret_cast<const void*>(&LoadTexture));
    static WXL_FdidApi names{sizeof(WXL_FdidApi), WXL_FDID_API_VERSION, nullptr, nullptr, &NameOr};
    bind::UseNames(&names);
    draw::g_draw = {true, true, true};
    draw::g_height.on = true;
    bind::SetReleaseHook(&draw::ReleasePassTextures);
    Heights();
    OneDraw();
    Parts();
    RawAlphas();
    ClientsOwn();
    uint32_t filled = 0;
    for (uint32_t k = 0; k < g_poolUsed; ++k)
        filled += *reinterpret_cast<const uint32_t*>(reinterpret_cast<const uint8_t*>(&g_pool[k]) + off::CGxShader::fields::m_code_m_count) != 0;
    Check(g_folder.rfind("\\\\", 0) == 0 && g_folder.find("Shaders") == std::string::npos && filled > 0,
          ("the programs' folder names no container on disk, and their code is the embedded bytecode (" + std::to_string(filled) + " filled): " + g_folder).c_str());
    bind::UseNames(nullptr);
    return test::Result();
}
