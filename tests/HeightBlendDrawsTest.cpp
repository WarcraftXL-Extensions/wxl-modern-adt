// SPDX-License-Identifier: GPL-3.0-or-later
// The height blend's draws on made-up retail chunks: our programs bound beside the client's on every family, one draw up
// to four layers and parts past them; the raw alpha texture; the client's own draw wherever the height blend does not
// apply (the stand-ins: HeightBlendFixture.hpp).

#include "HeightBlendFixture.hpp"

#include "draw/ExtraAlpha.hpp"
#include "draw/Heights.hpp"
#include "draw/LayerPass.hpp"
#include "draw/ProgramSlots.hpp"
#include "draw/Programs.hpp"
#include "native/Natives.hpp"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace height_blend_test
{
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
