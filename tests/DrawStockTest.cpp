// SPDX-License-Identifier: GPL-3.0-or-later
// The terrain's layer draws and chunk lists' draw beside Wow.exe's own on the client's data: the same device calls.

#include "Check.hpp"
#include "DrawScene.hpp"

#include "draw/BlendMeshes.hpp"
#include "draw/Heights.hpp"
#include "draw/LayerPass.hpp"
#include "native/Natives.hpp"

#include <algorithm>
#include <cstdio>
#include <string>

namespace
{
    using namespace drawfx;
    namespace native = wxl_modern_adt::native;
    namespace draw = wxl_modern_adt::draw;
    using test::Check;

    using ThisFn = void(__fastcall*)(CMapRenderChunk*, void*);
    using ChunkFn = void(__cdecl*)(CMapRenderChunk*);

    struct LayerDraw
    {
        const char* name;
        uintptr_t stock;
        ThisFn nativeThis;
        ChunkFn nativeChunk;
    };

    const LayerDraw kDraws[] = {
        {"RenderSinglePassVertexPixelShader", off::CMapRenderChunk::RenderSinglePassVertexPixelShader,
         &native::CMapRenderChunk_RenderSinglePassVertexPixelShader, nullptr},
        {"RenderSinglePassPixelShader", off::CMapRenderChunk::RenderSinglePassPixelShader, &native::CMapRenderChunk_RenderSinglePassPixelShader,
         nullptr},
        {"RenderMultiPassPixelShader", off::CMapRenderChunk::RenderMultiPassPixelShader, nullptr, &native::CMapRenderChunk_RenderMultiPassPixelShader},
        {"RenderMultiPassPixelShaderBigAlpha", off::CMapRenderChunk::RenderMultiPassPixelShaderBigAlpha, nullptr,
         &native::CMapRenderChunk_RenderMultiPassPixelShaderBigAlpha},
        {"RenderMultiPassVertexPixelShader", off::CMapRenderChunk::RenderMultiPassVertexPixelShader, nullptr,
         &native::CMapRenderChunk_RenderMultiPassVertexPixelShader},
        {"RenderMultiPassVertexPixelShaderBigAlpha", off::CMapRenderChunk::RenderMultiPassVertexPixelShaderBigAlpha, nullptr,
         &native::CMapRenderChunk_RenderMultiPassVertexPixelShaderBigAlpha},
        {"RenderMultiPassAlpha", off::CMapRenderChunk::RenderMultiPassAlpha, nullptr, &native::CMapRenderChunk_RenderMultiPassAlpha},
        {"RenderMultiPassAdditive", off::CMapRenderChunk::RenderMultiPassAdditive, nullptr, &native::CMapRenderChunk_RenderMultiPassAdditive},
    };

    void RunDraw(const LayerDraw& d, bool stock, CMapRenderChunk* render)
    {
        if (d.nativeThis)
            (stock ? reinterpret_cast<ThisFn>(d.stock) : d.nativeThis)(render, nullptr);
        else
            (stock ? reinterpret_cast<ChunkFn>(d.stock) : d.nativeChunk)(render);
    }

    /// Layer flag sets: plain, animated (direction and speed), unlit, cube-mapped, all three.
    constexpr uint32_t kFlagSets[][4] = {
        {0, 0x100, 0x100, 0x100},
        {0x40 | 0x3 | 0x10, 0x140 | 0x5 | 0x28, 0x100, 0x140 | 0x7},
        {0x80, 0x180, 0x100, 0x180},
        {0x400, 0x100, 0x500, 0x100},
        {0x40 | 0x80 | 0x2, 0x1C0 | 0x38, 0x100, 0x100},
    };
    constexpr int16_t kRenderFlags[] = {0, 0x1, 0x4, 0x5, 0x8};

    void LayerDraws()
    {
        Scene scene;
        for (const LayerDraw& d : kDraws) {
            int cases = 0, same = 0;
            size_t draws = 0, lines = 0;
            std::string first;
            for (uint32_t layers = 1; layers <= 4; ++layers)
                for (const auto& flags : kFlagSets)
                    for (int16_t renderFlags : kRenderFlags)
                        for (int32_t caps = 0; caps < 2; ++caps) {
                            MakeScene(scene, layers, flags, renderFlags);
                            ResetDevice(caps);
                            const auto theirs = Run([&] { RunDraw(d, true, &scene.render); });
                            ResetDevice(caps);
                            const auto ours = Run([&] { RunDraw(d, false, &scene.render); });
                            ++cases;
                            lines += theirs.size();
                            for (const std::string& line : theirs)
                                draws += line.rfind("draw ", 0) == 0;
                            if (theirs == ours && !theirs.empty())
                                ++same;
                            else if (first.empty()) {
                                const int at = FirstDifference(theirs, ours);
                                first = "    first at line " + std::to_string(at) + ": Wow.exe '" +
                                        (at < static_cast<int>(theirs.size()) ? theirs[at].substr(0, 120) : "") + "' native '" +
                                        (at < static_cast<int>(ours.size()) ? ours[at].substr(0, 120) : "") + "'";
                            }
                        }
            char what[200];
            std::snprintf(what, sizeof what, "%s: %d of %d layer sets, Wow.exe's own device calls and draws (%zu calls, %zu draws)",
                          d.name, same, cases, lines, draws);
            Check(same == cases && draws >= static_cast<size_t>(cases), what);
            if (!first.empty())
                std::printf("%s\n", first.c_str());
        }
    }

    void ChunkLists()
    {
        auto& header = Global<SMMapHeader>(off::CMap::header);
        auto& vertex = Global<bool>(off::CMap::enableTerrainShaderVertex);
        auto& pixel = Global<bool>(off::CMap::gTerrainPixelShadersValid);
        auto& specular = Global<bool>(off::CMap::enableSpecularTerrain);
        int cases = 0, same = 0;
        for (uint32_t mapFlags : {0u, 0x4u, 0x86u})
            for (int v = 0; v < 2; ++v)
                for (int p = 0; p < 2; ++p)
                    for (int sp = 0; sp < 2; ++sp)
                        for (int caps = 0; caps < 4; ++caps) {
                            header.m_flags = mapFlags, vertex = v, pixel = p, specular = sp;
                            ResetDevice(caps & 1);
                            Device().m_caps.unk_0138 = caps >> 1;
                            const auto theirs = Run([] { reinterpret_cast<void(__cdecl*)()>(off::CWorldScene::RenderChunks)(); });
                            ResetDevice(caps & 1);
                            Device().m_caps.unk_0138 = caps >> 1;
                            const auto ours = Run([] { native::CWorldScene_RenderChunks(); });
                            ++cases;
                            same += theirs == ours && theirs.size() > 4;
                        }
        char what[128];
        std::snprintf(what, sizeof what, "RenderChunks: %d of %d device set-ups, Wow.exe's own calls, states and list draws", same, cases);
        Check(same == cases, what);

        // A map flagged upside down: its lists drawn culled the other way; the flag alone (setting off) changes nothing.
        header.m_flags = 0x84 | draw::kUpsideDown, vertex = true, pixel = true;
        ResetDevice();
        const auto theirs = Run([] { reinterpret_cast<void(__cdecl*)()>(off::CWorldScene::RenderChunks)(); });
        ResetDevice();
        const auto ours = Run([] { native::CWorldScene_RenderChunks(); });
        draw::g_draw.upsideDown = false;
        ResetDevice();
        const auto flagOnly = Run([] { native::CWorldScene_RenderChunks(); });
        draw::g_draw.upsideDown = true;
        auto has = [](const std::vector<std::string>& log, const char* line) {
            for (const std::string& l : log)
                if (l == line)
                    return true;
            return false;
        };
        Check(has(theirs, "single pass culling 1") && has(ours, "single pass culling 2") && has(ours, "solid culling 2") &&
                  has(ours, "zone culling 2") && ours.front() == "push" && ours.back() == "pop" && flagOnly == theirs,
              "upside-down map: Wow.exe draws its lists culled as set (1); native culled the other way (2) inside the push/pop");
        Check(std::count(ours.begin(), ours.end(), "push") == std::count(ours.begin(), ours.end(), "pop"),
              "upside-down map: every push of the render states popped");
        ResetDevice();
        g_states[GxRs_Culling].m_value.m_data.i[0] = 0;
        const auto none = Run([] { native::CWorldScene_RenderChunks(); });
        Check(has(none, "single pass culling 0"), "upside-down map, culling off: left off");
        header.m_flags = 0;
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
    // Every drawing feature on, the height blend too: the client's data must still give the client's draws.
    draw::g_draw = {true, true, true};
    draw::g_height.on = true;
    draw::g_blend.on = true;   // a one-file tile has no blend meshes: the stock draw stays the client's
    LayerDraws();
    ChunkLists();
    return test::Result();
}
