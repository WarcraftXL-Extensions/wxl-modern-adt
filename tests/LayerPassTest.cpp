// SPDX-License-Identifier: GPL-3.0-or-later
// Layers 4 to 7 and texture scale on made-up retail chunks: textures, weights, draws, states, lifetime.

#include "Check.hpp"
#include "DrawScene.hpp"

#include "draw/ExtraAlpha.hpp"
#include "draw/LayerPass.hpp"
#include "native/Natives.hpp"

#include <cmath>
#include <cstdio>
#include <sstream>
#include <string>

namespace
{
    using namespace drawfx;
    namespace native = wxl_modern_adt::native;
    namespace draw = wxl_modern_adt::draw;
    namespace bind = wxl_modern_adt::bind;
    using test::Check;

    auto& MapFlags() { return Global<SMMapHeader>(off::CMap::header).m_flags; }

    uint8_t Pattern(uint32_t layer, uint32_t at) { return static_cast<uint8_t>((at * (7 + 2 * layer) + layer * 41) % 256); }

    /// Big-alpha MCAL of `layers` layers past the first, 4096 bytes each, raw; alphas kept small enough to sum to 255.
    std::vector<uint8_t> BigAlpha(uint32_t layers)
    {
        std::vector<uint8_t> mcal(layers * 4096);
        for (uint32_t k = 0; k < layers; ++k)
            for (uint32_t t = 0; t < 4096; ++t)
                mcal[k * 4096 + t] = static_cast<uint8_t>(Pattern(k, t) / (layers + 1));
        return mcal;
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
    float MatrixAt(const std::string& draw, uint32_t xform, uint32_t element)
    {
        const uint32_t bits = std::stoul(Tokens(draw)[3 + GxRenderStates_Last + 1 + xform * 16 + element], nullptr, 16);
        float f;
        std::memcpy(&f, &bits, 4);
        return f;
    }
    std::vector<std::string> Draws(const std::vector<std::string>& log)
    {
        std::vector<std::string> out;
        for (const std::string& l : log)
            if (l.rfind("draw ", 0) == 0)
                out.push_back(l);
        return out;
    }
    uint32_t GxOf(const void* texture) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(texture) + 0x100); }
    std::string Row(uint32_t target, uint32_t index, const float* v)
    {
        char line[96];
        std::snprintf(line, sizeof line, "row %u %u %X %X %X %X", target, index, Bits(v[0]), Bits(v[1]), Bits(v[2]), Bits(v[3]));
        return line;
    }
    bool Has(const std::vector<std::string>& log, const std::string& line)
    {
        for (const std::string& l : log)
            if (l == line)
                return true;
        return false;
    }

    /// The log of a run with the pass on is the run without it with lines inserted in one place, ending the same.
    bool Inserted(const std::vector<std::string>& off, const std::vector<std::string>& on, size_t& added)
    {
        const int at = FirstDifference(off, on);
        if (at < 0 || on.size() < off.size())
            return false;
        added = on.size() - off.size();
        for (size_t k = static_cast<size_t>(at); k < off.size(); ++k)
            if (off[k] != on[k + added])
                return false;
        return true;
    }

    // --- the pass textures' texels where Wow.exe puts the alpha texture's -----------------------------------------

    void Sampling()
    {
        using UnpackFn = void(__fastcall*)(CMapRenderChunk*, void*, void*, int32_t, int32_t, uint32_t, CMapRenderChunk_SLayerAlpha*, int32_t,
                                           uint8_t*, int32_t, int32_t);
        const auto unpack = reinterpret_cast<UnpackFn>(off::CMapRenderChunk::UnpackAlphaShadowBits);
        uint8_t shadow[512];
        for (uint32_t k = 0; k < 512; ++k)
            shadow[k] = static_cast<uint8_t>(k * 37 + 11);
        struct Form
        {
            draw::AlphaForm form;
            int32_t genFormat, doNotFix;
            uint32_t flags;
            const char* name;
        };
        const Form forms[] = {{draw::AlphaForm::Big, 2, 1, 0x100, "big alpha, rows"},
                              {draw::AlphaForm::Big, 2, 1, 0x300, "big alpha, RLE"},
                              {draw::AlphaForm::Nibble, 3, 1, 0x100, "4-bit, as stored"},
                              {draw::AlphaForm::NibbleFixed, 3, 0, 0x100, "4-bit, the client's 63rd texel repeated"}};
        for (const Form& f : forms)
            for (int mip = 0; mip < 2; ++mip) {
                std::vector<uint8_t> data(8192);
                if (f.flags & 0x200) {
                    // Rows of runs and copies (one run of 0x7F crossing each row's end, cut there as the client cuts it).
                    size_t at = 0;
                    for (uint32_t row = 0; row < 64; ++row) {
                        data[at++] = 0x80 | 30, data[at++] = static_cast<uint8_t>(row * 3);
                        data[at++] = 20;
                        for (int k = 0; k < 20; ++k)
                            data[at++] = static_cast<uint8_t>(row + k * 5);
                        data[at++] = 0x80 | 0x7F, data[at++] = static_cast<uint8_t>(200 - row);
                    }
                } else
                    for (size_t k = 0; k < data.size(); ++k)
                        data[k] = static_cast<uint8_t>(k * 13 + k / 64);
                Scene scene;
                const uint32_t none[4] = {};
                MakeScene(scene, 2, none, static_cast<int16_t>(mip ? 0x8 : 0));
                CMapRenderChunk_SLayerAlpha cursors[4] = {{0, nullptr}, {f.flags, data.data()}, {0, nullptr}, {0, nullptr}};
                const uint32_t side = mip ? 32 : 64;
                auto* texels = reinterpret_cast<uint32_t*>(off::CMapRenderChunk::s_defaultTex);
                std::memset(texels, 0, 8192 * 4);
                unpack(&scene.render, nullptr, texels, 0, static_cast<int32_t>(side), 64, cursors, 0, shadow, f.genFormat, f.doNotFix);

                draw::ChunkAlpha alpha{data.data(), data.data() + data.size(), shadow, f.form, 64};
                const draw::LayerAlpha layer{f.flags, 0};
                static draw::ExtraPlanes planes;
                draw::DecodeExtra(alpha, &layer, 1, planes);
                const bool big = f.form == draw::AlphaForm::Big;
                static uint32_t ours[4096];
                draw::BuildPassTexels(planes, big, mip != 0, 0, ours);
                bool same = true;
                for (uint32_t t = 0; t < side * side; ++t) {
                    const uint32_t a = big ? texels[t] : reinterpret_cast<uint16_t*>(texels)[t];
                    const uint32_t b = big ? ours[t] : reinterpret_cast<uint16_t*>(ours)[t];
                    const uint32_t layerMask = big ? 0x00FF0000u : 0x0F00u, shadowMask = big ? 0xFF000000u : 0xF000u;
                    same = same && (a & layerMask) == (b & layerMask) && (a & shadowMask) == (b & shadowMask);
                }
                char what[160];
                std::snprintf(what, sizeof what, "pass texture, %s, %s: every texel's alpha and shadow where Wow.exe's own unpacker puts them",
                              f.name, mip ? "half-size mip" : "full size");
                Check(same && planes.cut == 0, what);
            }
    }

    // --- the two passes' weights ----------------------------------------------------------------------------------

    void Weights()
    {
        // The client's big-alpha program on the first pass (ground 1 - sat(r + g + b)), each later layer laid over.
        double worst = 0, worstLerp = 0;
        uint32_t seed = 12345;
        auto next = [&] { return seed = seed * 1103515245u + 12345u, (seed >> 16) & 0xFF; };
        for (int n = 0; n < 20000; ++n) {
            const uint32_t extra = 1 + n % 4;
            uint8_t a[8] = {};
            uint32_t sum = 0;
            for (uint32_t k = 1; k < 4 + extra; ++k)
                a[k] = static_cast<uint8_t>(next() % (256 - sum < 2 ? 1 : (256 - sum) / 2)), sum += a[k];
            uint8_t b[4];
            draw::PassAlphas(a + 4, extra, true, b);
            uint32_t extraSum = 0;
            for (uint32_t k = 0; k < extra; ++k)
                extraSum += a[4 + k];
            double w[8] = {};
            double first[4];
            const double r = draw::FirstPassAlpha(a[1], extraSum) / 255.0, g = draw::FirstPassAlpha(a[2], extraSum) / 255.0,
                         bl = draw::FirstPassAlpha(a[3], extraSum) / 255.0;
            first[0] = 1.0 - std::min(1.0, r + g + bl), first[1] = r, first[2] = g, first[3] = bl;
            double under = 1.0;
            for (uint32_t k = extra; k-- > 0;)
                w[4 + k] = b[k] / 255.0 * under, under *= 1.0 - b[k] / 255.0;
            for (int k = 0; k < 4; ++k)
                w[k] = first[k] * under;
            double want[8] = {};
            want[0] = 1.0 - sum / 255.0;
            for (uint32_t k = 1; k < 4 + extra; ++k)
                want[k] = a[k] / 255.0;
            for (int k = 0; k < 8; ++k)
                worst = std::max(worst, std::fabs(w[k] - want[k]));
            // Each layer over the ones below (no big alpha): the passes' alphas are the file's.
            uint8_t lerp[4];
            draw::PassAlphas(a + 4, extra, false, lerp);
            for (uint32_t k = 0; k < extra; ++k)
                worstLerp = std::max(worstLerp, std::fabs(lerp[k] - static_cast<double>(a[4 + k])));
        }
        char what[160];
        std::snprintf(what, sizeof what, "two passes, 20000 random 5..8-layer texels: each layer's weight within %.4f of the file's (<= 3/255)", worst);
        Check(worst <= 3.0 / 255.0, what);
        Check(worstLerp == 0, "no big alpha: the pass alphas are the file's, laid over as the client lays its own");
    }

    // --- the pass on each draw path ----------------------------------------------------------------------------

    struct Path
    {
        const char* name;
        bool chunkFn;
        uintptr_t nativeFn;
    };

    void RunPath(const Path& p, CMapRenderChunk* render)
    {
        if (p.chunkFn)
            reinterpret_cast<void(__cdecl*)(CMapRenderChunk*)>(p.nativeFn)(render);
        else
            reinterpret_cast<void(__fastcall*)(CMapRenderChunk*, void*)>(p.nativeFn)(render, nullptr);
    }

    void Passes(uint32_t layers, bool big)
    {
        MapFlags() = big ? 0x84u : 0u;
        Scene scene;
        uint32_t flags[8] = {0, 0x100, 0x100, 0x100, 0x100, 0x100 | 0x80, 0x100, 0x100};
        flags[4] |= 0x40 | 0x2 | 0x8;
        MakeScene(scene, layers, flags, 0);
        scene.chunkHeader.m_flags = 0x8000;   // alphas as stored (64 texels a row)
        std::vector<uint8_t> mcal = BigAlpha(layers - 1);
        if (!big)
            mcal.resize((layers - 1) * 2048);
        if (!big)
            for (uint32_t k = 0; k < layers - 1; ++k)
                scene.layers[k + 1].m_offsetInMCAL = k * 2048;
        GiveAlpha(scene, mcal);
        g_made.clear(), g_closed.clear();
        draw::ResetPassCounters();
        draw::AllocPassTextures(&scene.render);
        const uint32_t extra = layers - 4, textures = extra <= 3 ? 1 : 2;
        const auto counters = draw::PassNow();
        bool made = g_made.size() == textures && counters.textures == textures && counters.bytes == textures * 4096u * (big ? 4u : 2u);
        for (const Made& m : g_made)
            made = made && m.width == 64 && m.height == 64 && m.format == (big ? 2 : 3) && m.texels.size() == 4096u * (big ? 4u : 2u);
        // Spot texels against the weights worked out here: b_last = a_last, b_k = a_k / (1 - the ones above).
        for (uint32_t t = 0; made && t < 4096; t += 97) {
            double above = 0;
            uint8_t want[4] = {};
            for (uint32_t k = extra; k-- > 0;) {
                const uint8_t a = big ? mcal[(k + 3) * 4096 + t] : static_cast<uint8_t>(((t & 1) ? mcal[(k + 3) * 2048 + t / 2] & 0xF0
                                                                                                  : (mcal[(k + 3) * 2048 + t / 2] & 0x0F) << 4));
                want[k] = big ? static_cast<uint8_t>(std::min(255.0, std::floor(a * 255.0 / (255.0 - above) + 0.5))) : a;
                above += a;
            }
            const auto texel = [&](uint32_t tex) {
                return big ? reinterpret_cast<const uint32_t*>(g_made[tex].texels.data())[t] : reinterpret_cast<const uint16_t*>(g_made[tex].texels.data())[t];
            };
            if (big)
                made = made && ((texel(0) >> 16) & 0xFF) == want[0] && (extra < 2 || ((texel(0) >> 8) & 0xFF) == want[1]) &&
                       (extra < 4 || ((texel(1) >> 16) & 0xFF) == want[3]);
            else
                made = made && ((texel(0) >> 8) & 0xF) == (want[0] >> 4u) && (extra < 4 || ((texel(1) >> 8) & 0xF) == (want[3] >> 4u));
        }
        char what[200];
        std::snprintf(what, sizeof what, "%u layers%s: %u pass texture(s) of 64x64 (%s), the passes' alphas in red/green/blue, the shadow in alpha",
                      layers, big ? ", big alpha" : "", textures, big ? "ARGB8888" : "ARGB4444");
        Check(made, what);

        const Path paths[] = {
            {"single pass, vertex program", false, reinterpret_cast<uintptr_t>(&native::CMapRenderChunk_RenderSinglePassVertexPixelShader)},
            {"single pass, fixed vertex", false, reinterpret_cast<uintptr_t>(&native::CMapRenderChunk_RenderSinglePassPixelShader)},
            {"multi-pass, vertex program", true,
             reinterpret_cast<uintptr_t>(big ? &native::CMapRenderChunk_RenderMultiPassVertexPixelShaderBigAlpha
                                             : &native::CMapRenderChunk_RenderMultiPassVertexPixelShader)},
            {"multi-pass, fixed vertex", true,
             reinterpret_cast<uintptr_t>(big ? &native::CMapRenderChunk_RenderMultiPassPixelShaderBigAlpha : &native::CMapRenderChunk_RenderMultiPassPixelShader)},
        };
        for (const Path& p : paths) {
            draw::g_draw.layerPass = false;
            ResetDevice();
            const auto without = Run([&] { RunPath(p, &scene.render); });
            draw::g_draw.layerPass = true;
            ResetDevice();
            const auto with = Run([&] { RunPath(p, &scene.render); });
            size_t added = 0;
            const bool inserted = Inserted(without, with, added);
            const auto all = Draws(with), before = Draws(without);
            bool ok = inserted && all.size() == before.size() + extra;
            // The extra draws come right after the client's: their states, textures and channel rows.
            const bind::ExtraLayers* slot = bind::FindExtraLayers(&scene.render);
            for (uint32_t k = 0; ok && k < extra; ++k) {
                const std::string& d = all[before.size() + k];
                ok = StateAt(d, GxRs_BlendingMode) == GxBlend_Alpha &&
                     StateAt(d, GxRs_PixelShader) == static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_shaders[2])) &&
                     StateAt(d, GxRs_Texture0) == GxOf(FakeTexture(4 + k)) && StateAt(d, GxRs_Texture1) == GxOf(slot->passTexture[k / 3]);
            }
            static const float kChannels[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
            for (uint32_t k = 0; ok && k < extra; ++k)
                ok = Has(with, Row(1, 0, kChannels[k % 3]));
            // Every state as the client left it: the last lines the same, the final states the same.
            ResetDevice();
            Run([&] { RunPath(p, &scene.render); });
            const std::string afterOn = Snapshot();
            draw::g_draw.layerPass = false;
            ResetDevice();
            Run([&] { RunPath(p, &scene.render); });
            const std::string afterOff = Snapshot();
            draw::g_draw.layerPass = true;
            ok = ok && afterOn == afterOff;
            std::snprintf(what, sizeof what, "%u layers%s, %s: %u more draw(s) with Terrain0, alpha blended, each layer's texture and channel; "
                          "states put back (%zu calls added)", layers, big ? " big alpha" : "", p.name, extra, added);
            Check(ok, what);
        }

        // The first pass's alphas rescaled under the second (big alpha), untouched without it.
        if (big) {
            auto* texels = reinterpret_cast<uint32_t*>(off::CMapRenderChunk::s_defaultTex);
            std::vector<uint32_t> original(4096);
            for (uint32_t t = 0; t < 4096; ++t)
                original[t] = 0xFF000000u | (static_cast<uint32_t>(mcal[t]) << 16) | (static_cast<uint32_t>(mcal[4096 + t]) << 8) | mcal[2 * 4096 + t];
            std::memcpy(texels, original.data(), 4096 * 4);
            draw::RescaleFirstPass(&scene.render, texels, 64);
            bool rescaled = true;
            for (uint32_t t = 0; t < 4096; ++t) {
                uint32_t sum = 0;
                for (uint32_t k = 0; k < extra; ++k)
                    sum += mcal[(k + 3) * 4096 + t];
                const uint32_t want = 0xFF000000u | (static_cast<uint32_t>(draw::FirstPassAlpha(mcal[t], sum)) << 16) |
                                      (static_cast<uint32_t>(draw::FirstPassAlpha(mcal[4096 + t], sum)) << 8) |
                                      draw::FirstPassAlpha(mcal[2 * 4096 + t], sum);
                rescaled = rescaled && texels[t] == want;
            }
            draw::g_draw.layerPass = false;
            std::memcpy(texels, original.data(), 4096 * 4);
            draw::RescaleFirstPass(&scene.render, texels, 64);
            const bool untouched = std::memcmp(texels, original.data(), 4096 * 4) == 0;
            draw::g_draw.layerPass = true;
            std::snprintf(what, sizeof what, "%u layers, big alpha: the client's three alphas rescaled by 1 / (1 - the extra layers'), untouched with the pass off", layers);
            Check(rescaled && untouched, what);
        }

        bind::ReleaseRenderChunk(&scene.render);
        Check(g_closed.size() == textures && draw::PassNow().bytes == 0 && draw::PassNow().textures == 0,
              "render chunk freed: its pass textures closed, their bytes counted back");
    }

    // --- texture scale ---------------------------------------------------------------------------------------------

    void TextureScale()
    {
        MapFlags() = 0x84;
        Scene scene;
        const uint32_t flags[4] = {0, 0x100, 0x100, 0x100};
        MakeScene(scene, 4, flags, 0);
        scene.textureFlags[1] = 2 << 4;   // layer 1 drawn 4 times larger
        const float geoToTex = Global<float>(off::CMapChunk::s_geoToTex);
        const float scaled[4] = {-geoToTex * 0.25f, -geoToTex * 0.25f, 0.0f, 0.0f};

        ResetDevice();
        const auto single = Run([&] { native::CMapRenderChunk_RenderSinglePassVertexPixelShader(&scene.render, nullptr); });
        Check(Has(single, Row(0, 19, scaled)), "texture scale 2, single pass vertex program: layer 1's scale row (c19) a quarter");

        ResetDevice();
        const auto fixedOn = Draws(Run([&] { native::CMapRenderChunk_RenderSinglePassPixelShader(&scene.render, nullptr); }));
        ResetDevice();
        const auto fixedStock = Draws(Run([&] {
            reinterpret_cast<void(__fastcall*)(CMapRenderChunk*, void*)>(off::CMapRenderChunk::RenderSinglePassPixelShader)(&scene.render, nullptr);
        }));
        bool fixed = fixedOn.size() == 1 && fixedStock.size() == 1;
        for (uint32_t e = 0; fixed && e < 16; ++e) {
            const float want = MatrixAt(fixedStock[0], GxXform_Tex1, e) * ((e % 4) < 2 ? 0.25f : 1.0f);
            fixed = MatrixAt(fixedOn[0], GxXform_Tex1, e) == want && MatrixAt(fixedOn[0], GxXform_Tex0, e) == MatrixAt(fixedStock[0], GxXform_Tex0, e);
        }
        Check(fixed, "texture scale 2, single pass fixed vertex: stage 1's u and v a quarter of Wow.exe's, stage 0 Wow.exe's");

        ResetDevice();
        const auto multi = Run([&] { native::CMapRenderChunk_RenderMultiPassVertexPixelShaderBigAlpha(&scene.render); });
        const auto multiDraws = Draws(multi);
        bool rows = Has(multi, Row(0, 18, scaled)) && multiDraws.size() == 4;
        Check(rows, "texture scale 2, multi-pass vertex program: c18 a quarter for layer 1's draw");

        ResetDevice();
        const auto ffOn = Draws(Run([&] { native::CMapRenderChunk_RenderMultiPassAdditive(&scene.render); }));
        ResetDevice();
        const auto ffStock = Draws(Run([&] { reinterpret_cast<void(__cdecl*)(CMapRenderChunk*)>(off::CMapRenderChunk::RenderMultiPassAdditive)(&scene.render); }));
        bool ff = ffOn.size() == ffStock.size() && ffOn.size() == 4;
        for (uint32_t d = 0; ff && d < 4; ++d)
            for (uint32_t e = 0; ff && e < 16; ++e)
                ff = MatrixAt(ffOn[d], GxXform_Tex0, e) == MatrixAt(ffStock[d], GxXform_Tex0, e) * (d == 1 && (e % 4) < 2 ? 0.25f : 1.0f);
        Check(ff, "texture scale 2, no pixel programs: layer 1's draw at a quarter, the others Wow.exe's own");
    }
}

#include "CleanroomMultipassTest.inl"
#include "CleanroomLayerDrawTest.inl"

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
    draw::g_draw = {true, true, true};
    bind::SetReleaseHook(&draw::ReleasePassTextures);
    Sampling();
    Weights();
    for (uint32_t layers : {5u, 6u, 8u})
        Passes(layers, true);
    Passes(6, false);
    Passes(8, false);
    TextureScale();
    CleanroomMultipass();
    CleanroomLayerDraw();
    return test::Result();
}
