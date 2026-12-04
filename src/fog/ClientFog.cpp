// SPDX-License-Identifier: GPL-3.0-or-later
// The client's fog taken off the opaque world and given back (see RetailFog.hpp for the moment and the order): its rows, the
// sky's fog, the ramp of wxl.scene.fog that stands for the retail fog in the draws the pass does not reach.

#include "fog/FogShared.hpp"

#include "draw/Gx.hpp"

#include "wxl/offsets/CShaderEffect.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace wxl_modern_adt::fog
{
    using namespace detail;

    namespace off = ::wxl::offsets;

    namespace
    {
        // The sky's fog while the opaque liquids draw (liquid pass 0): a ramp from 200000 to 300000 yards, 1 everywhere.
        constexpr float kFarStart = 200000.0f, kFarEnd = 300000.0f;

        /// The opaque liquids' fog, kept while liquid pass 0 draws with the sky's pushed away.
        DNFogInfo g_savedFog{}, g_savedInterior{};

        bool Near(float a, float b) { return std::fabs(a - b) <= 1.0e-3f * std::max(1.0f, std::fabs(b)); }

        /// The sky's fog row as SetFogParams (0x00873210) makes it: -s_fogMul / (end - start), end / (end - start), rate, 0.
        void SkyRow(float (&row)[4])
        {
            const DNFogInfo& sky = Info().m_fog;
            const float span = sky.m_end - sky.m_start;
            const float inv = span != 0.0f ? 1.0f / span : 0.0f;
            row[0] = -*reinterpret_cast<const float*>(off::CShaderEffect::s_fogMul) * inv;
            row[1] = sky.m_end * inv;
            row[2] = sky.m_density;
            row[3] = 0.0f;
        }
    }

    namespace detail
    {
        Row30 g_row30 = Row30::Other;
        bool g_swapped = false;
        bool g_retailRowValid = false;
        float g_retailRow[4] = {};
        float g_retailColour[3] = {};

        void SetRow(uintptr_t at) { std::memcpy(reinterpret_cast<void*>(at), kNeutralRow, sizeof kNeutralRow); }

        /// CShaderEffect::SetFogParams (cdecl: start, end, rate, CImVector* colour), after it ran: its row is the sky's fog of
        /// a model or map object batch; while the opaque world draws, (0, 1, 1, 0). A batch with another fog (a map object's
        /// own, a model lit for an interior) keeps it.
        void AfterSetFog(float start, float end, float rate)
        {
            if (g_inWorld && g_drawn) {
                LateSnapshot& s = g_snapNow;
                if (!s.setFogCalls++) {
                    s.setFogMinStart = start, s.setFogMinEnd = s.setFogMaxEnd = end, s.setFogMaxRate = rate;
                } else {
                    s.setFogMinStart = std::min(s.setFogMinStart, start);
                    s.setFogMinEnd = std::min(s.setFogMinEnd, end);
                    s.setFogMaxEnd = std::max(s.setFogMaxEnd, end);
                    s.setFogMaxRate = std::max(s.setFogMaxRate, rate);
                }
            }
            if (!g_active || g_drawn || !*reinterpret_cast<const int32_t*>(off::CShaderEffect::s_enableShaders))
                return;
            const DNFogInfo& sky = Info().m_fog;
            if (Near(start, sky.m_start) && Near(end, sky.m_end) && Near(rate, sky.m_density)) {
                SetRow(off::CShaderEffect::s_fogParams);
                ++g_batchRows;
            } else {
                ++g_batchKept;
            }
        }

        /// The opaque liquids (liquid pass 0) read the sky's fog when they draw (Liquid::CClientEnv::SetupFogAndLight
        /// 0x007D4F40: CM2Lighting::SetFog from DNInfo::m_fog or m_fogInterior): pushed past the far clip for that pass only.
        void SwapLiquidFog(bool on)
        {
            DayNight::DNInfo& info = Info();
            if (on && g_active && !g_drawn && !g_swapped) {
                g_savedFog = info.m_fog;
                g_savedInterior = info.m_fogInterior;
                info.m_fog.m_start = info.m_fogInterior.m_start = kFarStart;
                info.m_fog.m_end = info.m_fogInterior.m_end = kFarEnd;
                g_swapped = true;
                ++g_liquidPasses;
            } else if (!on && g_swapped) {
                info.m_fog = g_savedFog;
                info.m_fogInterior = g_savedInterior;
                g_swapped = false;
            }
        }

        /// CShaderEffect::SetFogEnabled (cdecl: on), after it ran: what c30 now holds.
        void AfterFogEnabled(uint32_t on)
        {
            if (!on) {
                g_row30 = Row30::Off;
                return;
            }
            g_row30 = std::memcmp(reinterpret_cast<const void*>(off::CShaderEffect::s_fogParams), kNeutralRow, sizeof kNeutralRow) == 0 ? Row30::Neutral
                                                                                                                              : Row30::Other;
        }

        CImVector ColourInt(const float (&rgb)[3])
        {
            CImVector c{};
            auto* bytes = reinterpret_cast<uint8_t*>(&c);
            for (int i = 0; i < 3; ++i)
                bytes[2 - i] = static_cast<uint8_t>(std::clamp(rgb[i], 0.0f, 1.0f) * 255.0f + 0.5f);
            bytes[3] = 0xFF;
            return c;
        }

        void TakeRamp(const WXL_SceneFogState& state)
        {
            g_opaque = state.opaqueDistance;
            if (!(state.opaqueDistance > 0.0f)) {
                g_retailRowValid = false;
                return;
            }
            g_minOpaque = g_minOpaque > 0.0f ? std::min(g_minOpaque, state.opaqueDistance) : state.opaqueDistance;
            g_maxK = std::max(g_maxK, state.density);
            if (!state.rampValid || !state.colourValid) {
                // An opaque distance whose ramp the scene refused (nearer than its bound: every draw it reached would turn the
                // fog's colour); the scene tells it.
                g_retailRowValid = false;
                ++g_rampRefused;
                return;
            }
            std::memcpy(g_retailRow, state.rampRow, sizeof g_retailRow);
            std::memcpy(g_retailColour, state.colour, sizeof g_retailColour);
            g_retailRowValid = true;
        }

        /// The sky's own client fog, whatever the camera's: what DayNight::UpdateFog (0x007F16F0) makes from the light's bands
        /// when no map object's fog moves it (end = min(band end, far clip), start = end * start fraction, rate = the band rate;
        /// colour = sky colour 5, 0x00D38BF4), as SetFogParams makes its row; and its colour row (pixel c2, its w the shader
        /// effect's alpha reference kept).
        void OutdoorRows(float (&row)[4], float (&colour)[4], CImVector& colourInt)
        {
            const DayNight::DNInfo& info = Info();
            const DayNight::CurrentLight& bands = info.m_bands;
            const float end = std::min(bands.m_fogEnd, info.m_farClip);
            const float start = end * bands.m_fogStartMul;
            const float span = end - start;
            const float inv = span != 0.0f ? 1.0f / span : 0.0f;
            row[0] = -*reinterpret_cast<const float*>(off::CShaderEffect::s_fogMul) * inv;
            row[1] = end * inv;
            row[2] = bands.m_fogRate;
            row[3] = 0.0f;
            colourInt = bands.m_skyColors[5];
            const auto* bytes = reinterpret_cast<const uint8_t*>(&colourInt);   // b, g, r, a (SetFogParams: [2], [1], [0] / 255)
            const float* current = reinterpret_cast<const float*>(off::CShaderEffect::s_fogColorAlphaRef);
            colour[0] = bytes[2] / 255.0f;
            colour[1] = bytes[1] / 255.0f;
            colour[2] = bytes[0] / 255.0f;
            colour[3] = current[3];
        }

        /// The client's fog back for what is drawn next: the shader effect's row made again from the sky's fog, as the next
        /// batch would make it, and the row c30 holds (sent by SetFogEnabled, which a draw after the pass may not call again).
        void GiveFogBack()
        {
            const DNFogInfo& sky = Info().m_fog;
            CImVector colour = sky.m_color;
            reinterpret_cast<void(__cdecl*)(float, float, float, const CImVector*)>(off::CShaderEffect::SetFogParams)(sky.m_start, sky.m_end,
                                                                                                                     sky.m_density, &colour);
            if (g_row30 == Row30::Neutral) {
                float row[4];
                SkyRow(row);
                draw::gx::Rows(GxSh_Vertex, 30, row, 1);
                g_row30 = Row30::Other;
            }
        }
    }
}
