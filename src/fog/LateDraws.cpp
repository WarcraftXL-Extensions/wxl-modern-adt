// SPDX-License-Identifier: GPL-3.0-or-later
// The draws after the retail fog's pass and the draws it does not reach (see RetailFog.hpp for the moment and the order): the
// client's fog put in their place, the fog of the unfogged draws, and the count of both.

#include "fog/FogShared.hpp"

#include "draw/Gx.hpp"
#include "water/RetailWater.hpp"

#include "wxl/Log.hpp"
#include "wxl/offsets/CShaderEffect.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace wxl_modern_adt::fog
{
    using namespace detail;

    namespace off = ::wxl::offsets;

    namespace
    {
        DNFogInfo g_lateSaved{};

        /// A draw after the pass whose material turned the client's fog off (SetFogEnabled(0): the M2 batches marked unfogged,
        /// 40 a frame on Floodgate after the pass, the cliffs' waterfalls among them): in a retail fog it would stand out of it
        /// (a modulating one darkening what the pass fogged), so it gets the retail fog for this draw, its colour by its blend
        /// as the client gives a fogged batch (black where it adds, white where it multiplies, grey where it multiplies by
        /// two; not confirmed: the newer client has no such flag on these materials). RetailFogUnfoggedDraws.
        void __fastcall UnfoggedDraw(void* self, void* edx, void* batch, int32_t indexed)
        {
            const auto blend = static_cast<uint32_t>(reinterpret_cast<intptr_t>(draw::gx::State(GxRs_BlendingMode)));
            float colour[4] = {g_retailColour[0], g_retailColour[1], g_retailColour[2],
                               reinterpret_cast<const float*>(off::CShaderEffect::s_fogColorAlphaRef)[3]};
            switch (blend) {
            case GxBlend_Add: case GxBlend_ModAdd: case GxBlend_InvSrcAlphaAdd: case GxBlend_NoAlphaAdd:
                colour[0] = colour[1] = colour[2] = 0.0f;
                break;
            case GxBlend_Mod:
                colour[0] = colour[1] = colour[2] = 1.0f;
                break;
            case GxBlend_Mod2x:
                colour[0] = colour[1] = colour[2] = 0.5f;
                break;
            default:
                break;
            }
            if (blend < 12)
                ++g_escape.unfoggedBlend[blend];
            const float rgb[3] = {colour[0], colour[1], colour[2]};
            const CImVector colourInt = ColourInt(rgb);
            void* const savedColour = draw::gx::State(GxRs_FogColor);
            void* const savedFog = draw::gx::State(GxRs_Fog);
            draw::gx::Rows(GxSh_Vertex, 30, g_retailRow, 1);
            draw::gx::Rows(GxSh_Pixel, 2, colour, 1);
            draw::gx::Set(GxRs_FogColor, *reinterpret_cast<const int32_t*>(&colourInt));
            draw::gx::Set(GxRs_Fog, 1);
            g_draw(self, edx, batch, indexed);
            draw::gx::Rows(GxSh_Vertex, 30, kNeutralRow, 1);
            draw::gx::Rows(GxSh_Pixel, 2, reinterpret_cast<const float*>(off::CShaderEffect::s_fogColorAlphaRef), 1);
            draw::gx::Set(GxRs_FogColor, savedColour);
            draw::gx::Set(GxRs_Fog, savedFog);
        }

        void CountDraw(bool depthless, bool ours)
        {
            if (!g_inWorld)
                return;
            if (g_drawn) {
                ++g_escape.after[g_cat];
                if (g_row30 == Row30::Off)
                    ++g_escape.afterNone[g_cat];
                ++g_snapNow.draws[g_cat];
                if (g_row30 == Row30::Off)
                    ++g_snapNow.unfogged[g_cat];
                if (!depthless)
                    ++g_snapNow.depthWriting[g_cat];
                const auto blend = static_cast<uint32_t>(reinterpret_cast<intptr_t>(draw::gx::State(GxRs_BlendingMode)));
                if (blend < 12)
                    ++g_snapNow.blends[blend];
            } else if (g_active) {
                if (!depthless)
                    ++g_escape.depth[g_cat];
                else if (ours)
                    ++g_escape.depthlessOurs[g_cat];
                else if (g_row30 == Row30::Off)
                    ++g_escape.depthlessNone[g_cat];
                else
                    ++g_escape.depthlessClient[g_cat];
            }
        }
    }

    namespace detail
    {
        bool g_lateOn = false;
        uint32_t g_lateMask = 15;
        bool g_lateArmed = false;
        Category g_cat = kCatWorld;
        EscapeTally g_escape;
        bool g_late = false;
        LateSnapshot g_snapNow, g_snapLast;
        wxl::Hook<DrawFn> g_draw;
        uint32_t g_depthlessDraws = 0;

        void __fastcall DrawDetour(void* self, void* edx, void* batch, int32_t indexed)
        {
            if (!g_inWorld) {
                // The retail fog is the world's alone: nothing of ours may reach the interface's draws.
                ++g_escape.outside;
                if (g_late) {
                    ++g_escape.outsideLate;
                    LateFog(false);
                }
                if (g_row30 == Row30::Neutral)
                    ++g_escape.outsideRows;
                return g_draw(self, edx, batch, indexed);
            }
            ++g_frameDraws;
            if (g_cat == kCatWorld)
                ++g_frameWorld;
            else if (g_cat == kCatM2Pass0 || g_cat == kCatM2Pass1 || g_cat == kCatM2Pass2)
                ++g_frameModels;
            if (water::NativeDepthOnly()) {
                void* const savedDepthWrite = draw::gx::State(GxRs_DepthWrite);
                void* const savedColorWrite = draw::gx::State(GxRs_ColorWrite);
                draw::gx::Set(GxRs_DepthWrite, 1);
                draw::gx::Set(GxRs_ColorWrite, 0);
                g_draw(self, edx, batch, indexed);
                draw::gx::Set(GxRs_DepthWrite, savedDepthWrite);
                draw::gx::Set(GxRs_ColorWrite, savedColorWrite);
                return;
            }
            // Semi-transparent alpha-blended M2 draws (e.g. zoom-faded player character) that still write depth punch
            // near-depth holes into post-process fog and mist (X-ray vision through the zoomed-in player). Suppress
            // depth write on them while preserving depth testing; opaque (0) and binary cutout AlphaKey (1) draws are
            // untouched, and 3D overhead unit names draw after volumetric fog / mist (at CM2Scene::Draw(1) end).
            const bool writesNone = reinterpret_cast<intptr_t>(draw::gx::State(GxRs_DepthWrite)) == 0;
            const auto blendMode = static_cast<uint32_t>(reinterpret_cast<intptr_t>(draw::gx::State(GxRs_BlendingMode)));
            const bool isM2Cat = g_cat == kCatM2Pass0 || g_cat == kCatM2Pass1 || g_cat == kCatM2Pass2;
            const bool suppressTranslucentDepth = !writesNone && g_nativeOn && isM2Cat &&
                                                  (blendMode == GxBlend_Alpha || blendMode == GxBlend_ConstantAlpha);
            void* const savedTranslucentDepth = suppressTranslucentDepth ? draw::gx::State(GxRs_DepthWrite) : nullptr;
            if (suppressTranslucentDepth)
                draw::gx::Set(GxRs_DepthWrite, 0);
            const bool depthless = g_active && !g_drawn && g_row30 == Row30::Neutral && (writesNone || suppressTranslucentDepth);
            CountDraw(writesNone || suppressTranslucentDepth, depthless);
            if (g_inWorld && g_drawn && g_late && g_row30 == Row30::Off && g_retailRowValid) {
                UnfoggedDraw(self, edx, batch, indexed);
                if (suppressTranslucentDepth)
                    draw::gx::Set(GxRs_DepthWrite, savedTranslucentDepth);
                return;
            }
            if (!depthless) {
                g_draw(self, edx, batch, indexed);
                if (suppressTranslucentDepth)
                    draw::gx::Set(GxRs_DepthWrite, savedTranslucentDepth);
                return;
            }
            // The retail fog in the client's terms when it is known (the last pass's): the client's ramp made an exponential,
            // so the batch fades as the pass fades what is behind it; else the sky's client fog (never the camera's, which
            // inside a map object with fogs is the group's MFOG).
            float row[4], colour[4];
            CImVector colourInt{};
            OutdoorRows(row, colour, colourInt);
            if (g_retailRowValid) {
                std::memcpy(row, g_retailRow, sizeof row);
                colour[0] = g_retailColour[0], colour[1] = g_retailColour[1], colour[2] = g_retailColour[2];
                colourInt = ColourInt(g_retailColour);
            }
            void* const savedColour = draw::gx::State(GxRs_FogColor);
            draw::gx::Rows(GxSh_Vertex, 30, row, 1);
            draw::gx::Rows(GxSh_Pixel, 2, colour, 1);
            draw::gx::Set(GxRs_FogColor, *reinterpret_cast<int32_t*>(&colourInt));
            g_draw(self, edx, batch, indexed);
            draw::gx::Rows(GxSh_Vertex, 30, kNeutralRow, 1);
            draw::gx::Rows(GxSh_Pixel, 2, reinterpret_cast<const float*>(off::CShaderEffect::s_fogColorAlphaRef), 1);
            draw::gx::Set(GxRs_FogColor, savedColour);
            if (suppressTranslucentDepth)
                draw::gx::Set(GxRs_DepthWrite, savedTranslucentDepth);
            ++g_depthlessDraws;
        }

        void LateFog(bool on)
        {
            DayNight::DNInfo& info = Info();
            if (on && !g_late && g_lateOn && g_retailRowValid) {
                // The ramp's order n (row z) and k (-row x times n): the sky fog from 0 to n s_fogMul / k at rate n.
                const float mul = *reinterpret_cast<const float*>(off::CShaderEffect::s_fogMul);
                const float order = g_retailRow[2];
                const float k = -g_retailRow[0] * order;
                if (!(k > 0.0f) || !(mul > 0.0f))
                    return;
                const float end = order * mul / k;
                g_minLateEnd = g_minLateEnd > 0.0f ? std::min(g_minLateEnd, end) : end;
                if (!std::isfinite(end) || end < 10.0f) {
                    ++g_lateRefused;
                    if (!g_fogBadTold) {
                        g_fogBadTold = true;
                        wxl::Log::Warn("retail fog: the sky fog for the draws after the pass is aberrant: end {} (k {}, s_fogMul {}, row {} {} {} {}), "
                                       "not handed on; the client's {}..{} rate {}",
                                       end, k, mul, g_retailRow[0], g_retailRow[1], g_retailRow[2], g_retailRow[3], info.m_fog.m_start,
                                       info.m_fog.m_end, info.m_fog.m_density);
                    }
                    return;
                }
                g_lateSaved = info.m_fog;
                info.m_fog.m_start = 0.0f;
                info.m_fog.m_end = end;
                info.m_fog.m_density = order;
                info.m_fog.m_color = ColourInt(g_retailColour);
                g_late = true;
                ++g_escape.lateFrames;
                g_snapNow.swapped = true;
                g_snapNow.ours = info.m_fog;
                g_snapNow.client = g_lateSaved;
                g_snapNow.k = k;
            } else if (!on && g_late) {
                info.m_fog = g_lateSaved;
                g_late = false;
            }
        }

        /// A category in the late mask: the late fog in place while it draws (when the mask holds no 8: not already in place).
        void LateCategory(uint32_t bit, bool on)
        {
            if (!g_inWorld || !g_drawn || !g_lateArmed || (g_lateMask & 8u) || !(g_lateMask & bit))
                return;
            LateFog(on);
            if (on && g_late)
                GiveFogBack();
        }

        void TellEscapes()
        {
            const uint64_t now = GetTickCount64();
            if (!g_escape.since)
                g_escape.since = now;
            if (now - g_escape.since < 60000)
                return;
            const EscapeTally e = g_escape;
            g_escape = {};
            g_escape.since = now;
            if (!e.frames)
                return;
            std::string text;
            const double f = static_cast<double>(e.frames);
            for (uint32_t c = 0; c < kCatCount; ++c) {
                const uint32_t all = e.depth[c] + e.depthlessOurs[c] + e.depthlessClient[c] + e.depthlessNone[c] + e.after[c];
                if (!all)
                    continue;
                char line[400];
                std::snprintf(line, sizeof line,
                              "%s%s: %.1f writing depth (fogged by the pass), %.1f writing none with our ramp, %.1f with the client's own "
                              "fog, %.1f unfogged, %.1f after the pass (%.1f of them unfogged)",
                              text.empty() ? "" : "; ", kCatNames[c], e.depth[c] / f, e.depthlessOurs[c] / f, e.depthlessClient[c] / f,
                              e.depthlessNone[c] / f, e.after[c] / f, e.afterNone[c] / f);
                text += line;
            }
            wxl::Log::Info("retail fog: the last minute's draws a frame, by what the client draws ({} frames; the draws after the pass "
                           "{} the retail fog through the client's own in {} frames, RetailFogLateDraws): {}",
                           e.frames, g_lateOn ? "took" : "did not take", e.lateFrames, text);
            static constexpr const char* kBlends[12] = {"opaque", "alpha key", "alpha", "add", "mod", "mod2x", "mod add", "inv src alpha add",
                                                        "inv src alpha opaque", "src alpha opaque", "no alpha add", "constant alpha"};
            std::string blends;
            for (uint32_t b = 0; b < 12; ++b)
                if (e.unfoggedBlend[b]) {
                    char part[64];
                    std::snprintf(part, sizeof part, "%s%s %.1f", blends.empty() ? "" : ", ", kBlends[b], e.unfoggedBlend[b] / f);
                    blends += part;
                }
            if (!blends.empty())
                wxl::Log::Info("retail fog: the unfogged draws after the pass given the retail fog a frame, by blend (RetailFogUnfoggedDraws): {}",
                               blends);
            wxl::Log::Info("retail fog: the minute's fog handed to the client: nearest opaque distance {:.1f} yd (k at most {:.4f}), the late sky "
                           "fog's end at least {} yd, the client's own at least {:.0f} yd; ramps refused {}, late fogs refused {}",
                           g_minOpaque, g_maxK, g_minLateEnd > 0.0f ? std::to_string(static_cast<int>(g_minLateEnd)) : std::string("(none put: RetailFogLateDraws off)"),
                           g_minClientEnd, g_rampRefused, g_lateRefused);
            g_minOpaque = g_maxK = g_minLateEnd = g_minClientEnd = 0.0f;
            g_rampRefused = g_lateRefused = 0;
            wxl::Log::Info("retail fog: outside the world (the interface, its model scenes) {:.1f} draws a frame, {:.2f} of them met the sky "
                           "fog still ours (given back at once), {:.2f} the models' fog row still neutral",
                           e.outside / f, e.outsideLate / f, e.outsideRows / f);
        }
    }
}
