// SPDX-License-Identifier: GPL-3.0-or-later
// The layer draws' texture scale beside Wow.exe's own (called by address) on the same chunks, the device stood in for:
// single pass with the fixed vertex path (an animated layer scaled, a specular chunk's layer 0 scaled), multi-pass with
// pixel programs with and without big alpha (a plain then an animated layer scaled, both fog paths, no layer at all),
// single pass with the vertex program (an animated layer scaled, then the vertex program's rows in memory). Included by
// LayerPassTest.cpp after its helpers, run after its own checks.

#include <cstring>
#include <string>
#include <vector>

namespace
{
    // --- one run of a draw: its log, the device left, the vertex program's rows left ---

    struct Side
    {
        std::vector<std::string> log;
        std::string after;
        std::vector<uint8_t> consts;
    };

    template <class F>
    Side RunSide(F&& draw, int32_t caps)
    {
        ResetDevice(caps);
        Side side;
        side.log = Run(draw);
        side.after = Snapshot();
        const auto* consts = reinterpret_cast<const uint8_t*>(off::CMapRenderChunk::s_vertexShaderConsts);
        side.consts.assign(consts, consts + sizeof(CMapRenderChunk_SVertexShaderConstants));
        return side;
    }

    float FloatOf(const std::string& hex)
    {
        const uint32_t bits = static_cast<uint32_t>(std::stoul(hex, nullptr, 16));
        float f;
        std::memcpy(&f, &bits, 4);
        return f;
    }

    /// A device state (a draw's, after `prefix` tokens, or a snapshot's) the same as Wow.exe's but for one transform's u
    /// and v (the first two elements of its four rows, translation included), Wow.exe's times `factor`; and different.
    bool ScaledAt(const std::string& theirs, const std::string& ours, size_t prefix, uint32_t xform, float factor)
    {
        const auto a = Tokens(theirs), b = Tokens(ours);
        if (a.size() != b.size() || theirs == ours)
            return false;
        const size_t first = prefix + GxRenderStates_Last + 1 + xform * 16;
        for (size_t t = 0; t < a.size(); ++t) {
            const bool uv = t >= first && t < first + 16 && (t - first) % 4 < 2;
            if (uv ? FloatOf(b[t]) != FloatOf(a[t]) * factor : a[t] != b[t])
                return false;
        }
        return true;
    }

    /// Two logs the same line for line but for draw number `draw` (counted from 0), scaled as ScaledAt says.
    bool OnlyDrawScaled(const std::vector<std::string>& theirs, const std::vector<std::string>& ours, uint32_t draw, uint32_t xform,
                        float factor)
    {
        if (theirs.size() != ours.size() || theirs.empty())
            return false;
        uint32_t draws = 0;
        bool met = false;
        for (size_t k = 0; k < theirs.size(); ++k) {
            const bool isDraw = theirs[k].rfind("draw ", 0) == 0;
            if (isDraw && draws++ == draw) {
                met = ScaledAt(theirs[k], ours[k], 3, xform, factor);
                if (!met)
                    return false;
            } else if (theirs[k] != ours[k])
                return false;
        }
        return met;
    }

    void SinglePassFixedScale()
    {
        using ThisFn = void(__fastcall*)(CMapRenderChunk*, void*);
        const auto stock = reinterpret_cast<ThisFn>(off::CMapRenderChunk::RenderSinglePassPixelShader);
        MapFlags() = 0;
        Scene scene;

        // Layer 2 animated, its texture of scale 2: stage 2's u and v (its move too) a quarter of Wow.exe's.
        const uint32_t animated[4] = {0, 0x100, 0x140 | 0x5 | 0x28, 0x100};
        for (int16_t renderFlags : {int16_t{0}, int16_t{0x1}}) {
            MakeScene(scene, 4, animated, renderFlags);
            scene.textureFlags[2] = 2 << 4;
            const Side theirs = RunSide([&] { stock(&scene.render, nullptr); }, 0);
            const Side ours = RunSide([&] { native::CMapRenderChunk_RenderSinglePassPixelShader(&scene.render, nullptr); }, 0);
            // Wow.exe's stage 2 moved off the layers' transform (stage 1, unanimated): the scaled translation is a move.
            const auto drawn = Draws(theirs.log);
            const bool moved = drawn.size() == 1 && (MatrixAt(drawn[0], GxXform_Tex2, 12) != MatrixAt(drawn[0], GxXform_Tex1, 12) ||
                                                     MatrixAt(drawn[0], GxXform_Tex2, 13) != MatrixAt(drawn[0], GxXform_Tex1, 13));
            char what[200];
            std::snprintf(what, sizeof what, "single pass fixed vertex, render flags %d: animated layer 2 of scale 2, stage 2's u and v and its "
                          "move a quarter of Wow.exe's, every other line and the stacks left Wow.exe's", renderFlags);
            Check(moved && OnlyDrawScaled(theirs.log, ours.log, 0, GxXform_Tex2, 0.25f) &&
                      ScaledAt(theirs.after, ours.after, 0, GxXform_Tex2, 0.25f),
                  what);
        }

        // A specular chunk's layer 0 is a reflection map: its texture's scale changes nothing.
        const uint32_t plain[4] = {0, 0x100, 0x100, 0x100};
        for (int16_t renderFlags : {int16_t{0x4}, int16_t{0x5}}) {
            MakeScene(scene, 4, plain, renderFlags);
            scene.textureFlags[0] = 2 << 4;
            const Side theirs = RunSide([&] { stock(&scene.render, nullptr); }, 0);
            const Side ours = RunSide([&] { native::CMapRenderChunk_RenderSinglePassPixelShader(&scene.render, nullptr); }, 0);
            char what[200];
            std::snprintf(what, sizeof what, "single pass fixed vertex, render flags %d: specular layer 0 of scale 2, Wow.exe's own calls, "
                          "draw and states left", renderFlags);
            Check(!theirs.log.empty() && theirs.log == ours.log && theirs.after == ours.after, what);
        }
    }

    void MultiPassScale(bool big)
    {
        using ChunkFn = void(__cdecl*)(CMapRenderChunk*);
        const auto stock = reinterpret_cast<ChunkFn>(big ? off::CMapRenderChunk::RenderMultiPassPixelShaderBigAlpha
                                                         : off::CMapRenderChunk::RenderMultiPassPixelShader);
        const ChunkFn ours = big ? &native::CMapRenderChunk_RenderMultiPassPixelShaderBigAlpha : &native::CMapRenderChunk_RenderMultiPassPixelShader;
        MapFlags() = big ? 0x4u : 0u;
        Scene scene;
        struct Case
        {
            uint32_t flags[4];
            uint32_t scaled;
            const char* name;
        };
        const Case cases[] = {{{0, 0x100, 0x100, 0x100}, 1, "layer 1"},
                              {{0x80, 0x100, 0x140 | 0x5 | 0x28, 0x180}, 2, "animated layer 2"},
                              {{0x40 | 0x3 | 0x10, 0x100, 0x100, 0x100}, 0, "animated layer 0"}};
        for (const Case& c : cases)
            for (int32_t caps = 0; caps < (big ? 2 : 1); ++caps) {
                MakeScene(scene, 4, c.flags, 0);
                scene.textureFlags[c.scaled] = 2 << 4;
                const Side theirs = RunSide([&] { stock(&scene.render); }, caps);
                const Side mine = RunSide([&] { ours(&scene.render); }, caps);
                char what[220];
                std::snprintf(what, sizeof what, "multi-pass pixel programs%s%s: %s of scale 2, its draw's stage 0 u and v a quarter of "
                              "Wow.exe's, every other line and the states left Wow.exe's", big ? ", big alpha" : "",
                              big ? (caps ? ", fog by state" : ", fog by row") : "", c.name);
                Check(OnlyDrawScaled(theirs.log, mine.log, c.scaled, GxXform_Tex0, 0.25f) && theirs.after == mine.after, what);
            }

        // A specular chunk's layer 0 of scale 2: not scaled, the layers' transform put back after its draw.
        const uint32_t plain[4] = {0, 0x100, 0x100, 0x100};
        MakeScene(scene, 4, plain, 0x5);
        scene.textureFlags[0] = 2 << 4;
        const Side theirs = RunSide([&] { stock(&scene.render); }, 0);
        const Side mine = RunSide([&] { ours(&scene.render); }, 0);
        Check(!theirs.log.empty() && theirs.log == mine.log && theirs.after == mine.after,
              big ? "multi-pass pixel programs, big alpha: specular layer 0 of scale 2, Wow.exe's own calls and states left"
                  : "multi-pass pixel programs: specular layer 0 of scale 2, Wow.exe's own calls and states left");
    }

    void BigAlphaNoLayer()
    {
        using ChunkFn = void(__cdecl*)(CMapRenderChunk*);
        const auto stock = reinterpret_cast<ChunkFn>(off::CMapRenderChunk::RenderMultiPassPixelShaderBigAlpha);
        MapFlags() = 0x4;
        Scene scene;
        const uint32_t none[1] = {};
        for (int32_t caps = 0; caps < 2; ++caps) {
            MakeScene(scene, 0, none, 0);
            const Side theirs = RunSide([&] { stock(&scene.render); }, caps);
            const Side ours = RunSide([&] { native::CMapRenderChunk_RenderMultiPassPixelShaderBigAlpha(&scene.render); }, caps);
            char what[160];
            std::snprintf(what, sizeof what, "multi-pass pixel programs, big alpha, no layer, fog by %s: the fog put back alone, Wow.exe's own "
                          "calls and states left", caps ? "state" : "row");
            Check(!theirs.log.empty() && Draws(theirs.log).empty() && theirs.log == ours.log && theirs.after == ours.after, what);
        }
    }

    /// The first logged row `index` of the vertex target, its four floats.
    bool VertexRow(const std::vector<std::string>& log, uint32_t index, float (&row)[4])
    {
        const std::string head = "row 0 " + std::to_string(index) + " ";
        for (const std::string& l : log)
            if (l.rfind(head, 0) == 0) {
                const auto t = Tokens(l);
                for (int k = 0; k < 4; ++k)
                    row[k] = FloatOf(t[3 + k]);
                return true;
            }
        return false;
    }

    void SinglePassVertexScale()
    {
        using ThisFn = void(__fastcall*)(CMapRenderChunk*, void*);
        const auto stock = reinterpret_cast<ThisFn>(off::CMapRenderChunk::RenderSinglePassVertexPixelShader);
        MapFlags() = 0;
        Scene scene;
        const uint32_t layer = 2;
        const uint32_t flags[4] = {0, 0x100, 0x140 | 0x5 | 0x28, 0x100};
        MakeScene(scene, 4, flags, 0x1);
        scene.textureFlags[layer] = 2 << 4;
        const Side theirs = RunSide([&] { stock(&scene.render, nullptr); }, 0);
        const Side ours = RunSide([&] { native::CMapRenderChunk_RenderSinglePassVertexPixelShader(&scene.render, nullptr); }, 0);

        // The rows the scale sends, from what Wow.exe's vertex program sent: c13..c16 then c18..c21, the layer's x and
        // y a quarter.
        std::vector<std::string> sent;
        bool rows = true;
        for (uint32_t r = 0; r < 8; ++r) {
            const uint32_t index = r < 4 ? 13 + r : 18 + (r - 4);
            float v[4] = {};
            rows = rows && VertexRow(theirs.log, index, v);
            if (r % 4 == layer)
                v[0] *= 0.25f, v[1] *= 0.25f;
            sent.push_back(Row(0, index, v));
        }
        size_t added = 0;
        const int at = FirstDifference(theirs.log, ours.log);
        bool inserted = rows && Inserted(theirs.log, ours.log, added) && added == 8 && at > 0 &&
                        theirs.log[static_cast<size_t>(at) - 1].rfind("row 0 36 ", 0) == 0;
        for (size_t k = 0; inserted && k < 8; ++k)
            inserted = ours.log[static_cast<size_t>(at) + k] == sent[k];
        Check(inserted && theirs.after == ours.after,
              "single pass vertex program: animated layer 2 of scale 2, two sends of 4 rows (c13, c18) after the vertex program, "
              "its offset and scale a quarter, every other line Wow.exe's");

        // The rows left in memory: Wow.exe's, but layer 2's scale row (m_texScale[3]) x and y a quarter.
        std::vector<uint8_t> expected = theirs.consts;
        auto& scaledRow = reinterpret_cast<CMapRenderChunk_SVertexShaderConstants*>(expected.data())->m_texScale[layer + 1];
        const bool rowSet = scaledRow.x != 0.0f && scaledRow.y != 0.0f;
        scaledRow.x *= 0.25f, scaledRow.y *= 0.25f;
        const auto& left = *reinterpret_cast<const CMapRenderChunk_SVertexShaderConstants*>(ours.consts.data());
        const bool memory = rowSet && expected == ours.consts && left.m_texOffset[layer].x == 0.0f && left.m_texOffset[layer].y == 0.0f;
        Check(memory, "single pass vertex program: s_vertexShaderConsts left as Wow.exe leaves it but layer 2's scale row, a quarter; "
                      "its offset cleared");
    }

    void CleanroomLayerDraw()
    {
        SinglePassFixedScale();
        MultiPassScale(false);
        MultiPassScale(true);
        BigAlphaNoLayer();
        SinglePassVertexScale();
        MapFlags() = 0;
    }
}
