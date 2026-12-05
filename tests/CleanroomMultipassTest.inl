// SPDX-License-Identifier: GPL-3.0-or-later
// The four multi-pass layer draws with one layer's texture at scale 2, native and Wow.exe's own (called by address) on
// the same scenes. Through the vertex program: the scaled layer's rows 18 and 13 sent around its draw, x and y a quarter
// of what Wow.exe holds there before it and as held after it, every other line Wow.exe's (both fog forms of the big alpha
// variant). On the fixed path: the scaled layer's stage 0 u and v columns a quarter of Wow.exe's at its draw, translation
// included, every other line Wow.exe's (shadow pass too); the first layer of a specular chunk never scaled. Included by
// LayerPassTest.cpp after its helpers, run after its own checks.

namespace
{
    using MultipassFn = void(__cdecl*)(CMapRenderChunk*);

    constexpr uint32_t kMpOffsetRow = 13, kMpScaleRow = 18;
    constexpr float kQuarter = 0.25f;
    /// An animated layer's flags: direction 5, speed 5.
    constexpr uint32_t kMpAnimated = 0x40 | 0x5 | 0x28;

    struct MultipassLogs
    {
        std::vector<std::string> theirs, ours;
    };

    /// Four layers, layer `scaled`'s texture flagged scale 2 (drawn four times larger), animated or not.
    void ScaledScene(Scene& s, uint32_t scaled, bool animated, int16_t renderFlags)
    {
        uint32_t flags[4] = {0, 0x100, 0x100, 0x100};
        if (animated)
            flags[scaled] |= kMpAnimated;
        MakeScene(s, 4, flags, renderFlags);
        s.textureFlags[scaled] = 2 << 4;
    }

    MultipassLogs RunBoth(uintptr_t stock, MultipassFn nativeFn, CMapRenderChunk* render, int32_t caps)
    {
        MultipassLogs logs;
        ResetDevice(caps);
        logs.theirs = Run([&] { reinterpret_cast<MultipassFn>(stock)(render); });
        ResetDevice(caps);
        logs.ours = Run([&] { nativeFn(render); });
        return logs;
    }

    /// The index of a log's n-th draw line (from 0), or -1.
    int DrawLine(const std::vector<std::string>& log, uint32_t n)
    {
        for (size_t k = 0; k < log.size(); ++k)
            if (log[k].rfind("draw ", 0) == 0 && n-- == 0)
                return static_cast<int>(k);
        return -1;
    }

    /// A row line's four floats, when it is the row of that target and index.
    bool RowValues(const std::string& line, uint32_t target, uint32_t index, float (&v)[4])
    {
        const std::vector<std::string> t = Tokens(line);
        if (t.size() != 7 || t[0] != "row" || t[1] != std::to_string(target) || t[2] != std::to_string(index))
            return false;
        for (int k = 0; k < 4; ++k) {
            const uint32_t bits = static_cast<uint32_t>(std::stoul(t[3 + k], nullptr, 16));
            std::memcpy(&v[k], &bits, 4);
        }
        return true;
    }

    /// The vertex row last sent before a line of a log (what the program holds there).
    bool LastVertexRow(const std::vector<std::string>& log, size_t before, uint32_t index, float (&v)[4])
    {
        for (size_t k = before; k-- > 0;)
            if (RowValues(log[k], 0, index, v))
                return true;
        return false;
    }

    /// Ours is theirs with two rows before the scaled layer's draw (18 then 13, x and y times f, ahead of its channel
    /// row) and the same two after it (as Wow.exe holds them), nothing else.
    bool RowsAround(const MultipassLogs& logs, uint32_t layer, float f, std::string& why)
    {
        const std::vector<std::string>& ours = logs.ours;
        const std::vector<std::string>& theirs = logs.theirs;
        const int at = DrawLine(ours, layer);
        if (at < 3 || static_cast<size_t>(at) + 2 >= ours.size() || ours.size() != theirs.size() + 4) {
            why = "draw " + std::to_string(layer) + " or the four added rows missing (" + std::to_string(ours.size()) + " lines, Wow.exe " +
                  std::to_string(theirs.size()) + ")";
            return false;
        }
        const size_t d = static_cast<size_t>(at);
        std::vector<std::string> trimmed;
        for (size_t k = 0; k < ours.size(); ++k)
            if (k != d - 3 && k != d - 2 && k != d + 1 && k != d + 2)
                trimmed.push_back(ours[k]);
        if (trimmed != theirs) {
            const int first = FirstDifference(theirs, trimmed);
            why = "the four rows taken out, line " + std::to_string(first) + " differs: Wow.exe '" +
                  (first >= 0 && static_cast<size_t>(first) < theirs.size() ? theirs[first].substr(0, 100) : "") + "'";
            return false;
        }
        float scale[4], offset[4];
        if (!LastVertexRow(theirs, d - 2, kMpScaleRow, scale) || !LastVertexRow(theirs, d - 2, kMpOffsetRow, offset)) {
            why = "no row 18 or 13 in Wow.exe's log before the draw";
            return false;
        }
        const float scaledScale[4] = {scale[0] * f, scale[1] * f, scale[2], scale[3]};
        const float scaledOffset[4] = {offset[0] * f, offset[1] * f, offset[2], offset[3]};
        const bool ok = ours[d - 3] == Row(0, kMpScaleRow, scaledScale) && ours[d - 2] == Row(0, kMpOffsetRow, scaledOffset) &&
                        ours[d + 1] == Row(0, kMpScaleRow, scale) && ours[d + 2] == Row(0, kMpOffsetRow, offset);
        if (!ok)
            why = "added rows '" + ours[d - 3] + "' '" + ours[d - 2] + "' '" + ours[d + 1] + "' '" + ours[d + 2] + "'";
        return ok;
    }

    /// Ours is theirs line for line but for draw `scaledDraw`'s stage 0 u and v columns (a0 b0 c0 d0, a1 b1 c1 d1),
    /// f times Wow.exe's to the bit; no draw scaled when scaledDraw is -1.
    bool ColumnsScaled(const MultipassLogs& logs, int scaledDraw, float f, std::string& why)
    {
        const std::vector<std::string>& ours = logs.ours;
        const std::vector<std::string>& theirs = logs.theirs;
        if (ours.size() != theirs.size()) {
            why = std::to_string(ours.size()) + " lines, Wow.exe " + std::to_string(theirs.size());
            return false;
        }
        const size_t tex0 = 3 + GxRenderStates_Last + 1 + GxXform_Tex0 * 16;
        int n = -1;
        for (size_t k = 0; k < theirs.size(); ++k) {
            const bool isDraw = theirs[k].rfind("draw ", 0) == 0;
            n += isDraw ? 1 : 0;
            if (!isDraw || n != scaledDraw) {
                if (theirs[k] != ours[k]) {
                    why = "line " + std::to_string(k) + ": Wow.exe '" + theirs[k].substr(0, 100) + "' native '" + ours[k].substr(0, 100) + "'";
                    return false;
                }
                continue;
            }
            const std::vector<std::string> a = Tokens(theirs[k]), b = Tokens(ours[k]);
            if (a.size() != b.size() || a.size() < tex0 + 16) {
                why = "draw " + std::to_string(n) + " not a draw line of the same form";
                return false;
            }
            for (size_t t = 0; t < a.size(); ++t) {
                const bool uv = t >= tex0 && t < tex0 + 16 && (t - tex0) % 4 < 2;
                const bool same = uv ? Bits(MatrixAt(ours[k], GxXform_Tex0, static_cast<uint32_t>(t - tex0))) ==
                                           Bits(MatrixAt(theirs[k], GxXform_Tex0, static_cast<uint32_t>(t - tex0)) * f)
                                     : a[t] == b[t];
                if (!same) {
                    why = "draw " + std::to_string(n) + ", token " + std::to_string(t) + ": Wow.exe " + a[t] + " native " + b[t];
                    return false;
                }
            }
        }
        return true;
    }

    std::string Describe(const char* name, uint32_t scaled, bool animated, int16_t renderFlags, int32_t caps)
    {
        char line[160];
        std::snprintf(line, sizeof line, "    %s, layer %u scaled%s, render flags 0x%X, caps 0x134 %d: ", name, scaled,
                      animated ? " and animated" : "", static_cast<unsigned>(renderFlags), caps);
        return line;
    }

    // --- through the vertex program ---------------------------------------------------------------------------------

    void MultipassVertexScale(bool big)
    {
        const char* name = big ? "RenderMultiPassVertexPixelShaderBigAlpha" : "RenderMultiPassVertexPixelShader";
        const uintptr_t stock = big ? off::CMapRenderChunk::RenderMultiPassVertexPixelShaderBigAlpha : off::CMapRenderChunk::RenderMultiPassVertexPixelShader;
        const MultipassFn nativeFn = big ? &native::CMapRenderChunk_RenderMultiPassVertexPixelShaderBigAlpha
                                         : &native::CMapRenderChunk_RenderMultiPassVertexPixelShader;
        Scene scene;
        int cases = 0, same = 0;
        std::string first;
        for (int32_t caps = 0; caps < 2; ++caps)
            for (uint32_t scaled : {0u, 1u, 3u})
                for (bool animated : {false, true})
                    for (int16_t renderFlags : {int16_t(0), int16_t(0x4)}) {
                        ScaledScene(scene, scaled, animated, renderFlags);
                        const MultipassLogs logs = RunBoth(stock, nativeFn, &scene.render, caps);
                        std::string why;
                        ++cases;
                        if (RowsAround(logs, scaled, kQuarter, why))
                            ++same;
                        else if (first.empty())
                            first = Describe(name, scaled, animated, renderFlags, caps) + why;
                    }
        char what[240];
        std::snprintf(what, sizeof what, "%s, texture scale 2 (layer 0, 1 or 3; animated or not; specular or not; caps 0x134 0 and 1): "
                      "%d of %d, Wow.exe's log but rows 18 and 13 around the scaled draw, x and y a quarter", name, same, cases);
        Check(same == cases, what);
        if (!first.empty())
            std::printf("%s\n", first.c_str());

        // A layer animated and scaled: row 13 twice before its draw (the animation, then a quarter of it) and twice after
        // (as held, then back to 0), between the draws around it.
        ScaledScene(scene, 1, true, 0);
        const MultipassLogs logs = RunBoth(stock, nativeFn, &scene.render, big ? 1 : 0);
        const int d0 = DrawLine(logs.ours, 0), d1 = DrawLine(logs.ours, 1), d2 = DrawLine(logs.ours, 2);
        std::vector<size_t> before, after;
        for (int k = d0 + 1; d0 >= 0 && d1 > d0 && d2 > d1 && k < d2; ++k)
            if (logs.ours[k].rfind("row 0 13 ", 0) == 0)
                (k < d1 ? before : after).push_back(static_cast<size_t>(k));
        bool both = before.size() == 2 && after.size() == 2;
        float animatedRow[4] = {}, scaledRow[4] = {}, heldRow[4] = {}, resetRow[4] = {};
        both = both && RowValues(logs.ours[before[0]], 0, kMpOffsetRow, animatedRow) && RowValues(logs.ours[before[1]], 0, kMpOffsetRow, scaledRow) &&
               RowValues(logs.ours[after[0]], 0, kMpOffsetRow, heldRow) && RowValues(logs.ours[after[1]], 0, kMpOffsetRow, resetRow);
        both = both && animatedRow[0] != 0.0f && Bits(scaledRow[0]) == Bits(animatedRow[0] * kQuarter) &&
               Bits(scaledRow[1]) == Bits(animatedRow[1] * kQuarter) && Bits(heldRow[0]) == Bits(animatedRow[0]) &&
               Bits(heldRow[1]) == Bits(animatedRow[1]) && resetRow[0] == 0.0f && resetRow[1] == 0.0f;
        std::snprintf(what, sizeof what, "%s, layer 1 animated and scaled: row 13 twice before its draw (offset, a quarter of it), "
                      "twice after (offset, 0)", name);
        Check(both, what);
    }

    // --- the fixed vertex path --------------------------------------------------------------------------------------

    void MultipassFixedScale(bool additive)
    {
        const char* name = additive ? "RenderMultiPassAdditive" : "RenderMultiPassAlpha";
        const uintptr_t stock = additive ? off::CMapRenderChunk::RenderMultiPassAdditive : off::CMapRenderChunk::RenderMultiPassAlpha;
        const MultipassFn nativeFn = additive ? &native::CMapRenderChunk_RenderMultiPassAdditive : &native::CMapRenderChunk_RenderMultiPassAlpha;
        auto& enables = Global<uint32_t>(off::CWorld::enables);
        auto& shadowMod = Global<CTexture*>(off::CWorld::shadowModTexture);
        const uint32_t enablesBefore = enables;
        CTexture* const shadowModBefore = shadowMod;
        shadowMod = FakeTexture(22);

        Scene scene;
        int cases = 0, same = 0;
        std::string first;
        char what[240];
        for (bool shadows : {false, true}) {
            enables = shadows ? (enablesBefore | Enable_Shadow) : (enablesBefore & ~static_cast<uint32_t>(Enable_Shadow));
            const size_t draws = 4 + (shadows && !additive ? 1 : 0);
            for (uint32_t scaled : {0u, 1u, 3u})
                for (bool animated : {false, true})
                    for (int16_t renderFlags : {int16_t(0), int16_t(0x4)}) {
                        ScaledScene(scene, scaled, animated, renderFlags);
                        const MultipassLogs logs = RunBoth(stock, nativeFn, &scene.render, 0);
                        // The first layer of a specular chunk reads the reflection map: never scaled.
                        const bool reflected = scaled == 0 && (renderFlags & 0x4);
                        std::string why;
                        ++cases;
                        bool ok = ColumnsScaled(logs, reflected ? -1 : static_cast<int>(scaled), kQuarter, why);
                        if (ok && Draws(logs.ours).size() != draws)
                            ok = false, why = std::to_string(Draws(logs.ours).size()) + " draws, " + std::to_string(draws) + " expected";
                        if (ok)
                            ++same;
                        else if (first.empty())
                            first = Describe(name, scaled, animated, renderFlags, 0) + why;
                    }
        }
        std::snprintf(what, sizeof what, "%s, texture scale 2 (layer 0, 1 or 3; animated or not; specular or not; shadows on and off): "
                      "%d of %d, Wow.exe's log but the scaled draw's stage 0 u and v a quarter", name, same, cases);
        Check(same == cases, what);
        if (!first.empty())
            std::printf("%s\n", first.c_str());

        // The cases the specification names, each on its own line.
        enables = enablesBefore | Enable_Shadow;
        std::string why;
        ScaledScene(scene, 1, true, 0);
        const bool animatedScaled = ColumnsScaled(RunBoth(stock, nativeFn, &scene.render, 0), 1, kQuarter, why);
        std::snprintf(what, sizeof what, "%s, layer 1 animated and scaled: translated, then u and v a quarter of Wow.exe's at its draw; "
                      "the others%s Wow.exe's", name, additive ? "" : " and the shadow");
        Check(animatedScaled, what);
        for (bool animated : {false, true}) {
            ScaledScene(scene, 0, animated, 0x4);
            const MultipassLogs logs = RunBoth(stock, nativeFn, &scene.render, 0);
            std::snprintf(what, sizeof what, "%s, first layer of a specular chunk scaled%s: Wow.exe's own log", name, animated ? " and animated" : "");
            Check(logs.theirs == logs.ours && !logs.theirs.empty(), what);
        }

        enables = enablesBefore;
        shadowMod = shadowModBefore;
    }

    void CleanroomMultipass()
    {
        MultipassVertexScale(false);
        MultipassVertexScale(true);
        MultipassFixedScale(false);
        MultipassFixedScale(true);
    }
}
