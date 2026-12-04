// SPDX-License-Identifier: GPL-3.0-or-later
// The retail fog's frame: its state, the light state at the camera, the world's views and the record published (see
// RetailFog.hpp for the moment and the order, RetailFogModel.hpp for the formulas and their sources).

#include "fog/FogShared.hpp"

#include "draw/Gx.hpp"
#include "fog/ViewDistance.hpp"

#include "wxl/Log.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/DayNight.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/free/S.hpp"

#include <windows.h>

#include <cmath>
#include <cstdio>
#include <string>

namespace wxl_modern_adt::fog
{
    using namespace detail;

    namespace off = ::wxl::offsets;

    namespace
    {
        /// The scene owns RetailFogHoldLight; its default. The last light state at the camera on this map is held while
        /// wxl.light has none (outside every Light of a map without a global one, as Quillgrave past its lights), instead of
        /// no fog at all.
        constexpr bool kSceneHoldLight = true;
        /// The scene owns RetailFogLinearHeightCurve; its default. FogHeightCoefficients all 0 read as the line
        /// (FogScene::linearHeightCurve).
        constexpr bool kSceneLinearHeightCurve = true;
        WXL_LightState g_heldState{};
        int32_t g_heldMap = -1;

        const wxl::Light* LightNow()
        {
            static const wxl::Service<wxl::Light> light;
            return light.Get();
        }

        std::string Colour(const WXL_LightRgb& c)
        {
            char text[48];
            std::snprintf(text, sizeof text, "(%.3f, %.3f, %.3f)", c.r, c.g, c.b);
            return text;
        }

        /// The light row the fog is drawn with, told when its set or its light changes (at most once a second) and every
        /// minute of the game's clock.
        void TellLight(const WXL_LightState& s, const RecordNotes& notes, uint32_t servedParams, float cameraZ, float opaque)
        {
            const wxl::Light* service = LightNow();
            const float t = service && service->Table()->WorldTimeHalfMinutes ? service->Table()->WorldTimeHalfMinutes() : 0.0f;
            const int halfMinutes = static_cast<int>(t);
            static uint64_t s_key = ~0ull, s_last = 0;
            const uint64_t key = (uint64_t{s.paramsId} << 32) ^ (uint64_t{s.lightId} << 12) ^ static_cast<uint64_t>(halfMinutes / 2);
            const uint64_t now = GetTickCount64();
            if (key == s_key || (s_last && now - s_last < 1000))
                return;
            s_key = key;
            s_last = now;
            const float* h = s.fogHeightCoefficients;
            wxl::Log::Info("retail fog: LightData of LightParams {} (Light {}) at {:02}:{:02} (wxl.light's state at the camera; the client's "
                           "lighting set is retail {}): FogDensity {:.4g}, FogHeight {:.4g}, FogHeightScaler {:.4g}, FogHeightDensity {:.4g}, "
                           "FogEnd {:.4g} ({}), MainFogStartDist {:.4g}, FogStartOffset {:.4g}, FogZScalar {:.4g}, EndFogColorDistance {:.4g} "
                           "({}), SunFogAngle {:.4g}, SunFogStrength {:.4g} ({}), FogHeightCoefficients [{:.5g}, {:.5g}, {:.5g}, {:.5g}]; "
                           "SkyFogColor {}, EndFogColor {}, FogHeightColor {}, EndFogHeightColor {}, SunFogColor {}; density unit {} a yard "
                           "(a chosen value), the registers' columns in fog/RetailFogModel.cpp (not confirmed)",
                           s.paramsId, s.lightId, halfMinutes / 120, (halfMinutes % 120) / 2, servedParams, s.fogDensity, s.fogHeight,
                           s.fogHeightScaler, s.fogHeightDensity, s.fogEnd, notes.endGiven ? "end ramp on" : "no end ramp", s.mainFogStartDist,
                           s.fogStartOffset, s.fogZScalar, s.endFogColorDistance, notes.endColourGiven ? "colour toward EndFogColor" : "near colours only",
                           s.sunFogAngle, s.sunFogStrength, notes.sunGiven ? "sun fog on" : "no sun fog", h[0], h[1], h[2], h[3],
                           Colour(s.skyFog), Colour(s.endFogColor), Colour(s.fogHeightColor), Colour(s.endFogHeightColor), Colour(s.sunFogColor),
                           kDensityUnit);
            wxl::Log::Info("retail fog: LightParams {}: the height factor shaped by {}; the camera {:.0f} yards {} "
                           "FogHeight; 5% of the scene left at {:.0f} yards along the ground (a chosen threshold)",
                           s.paramsId, notes.heightCurveLinear ? "the line (FogHeightCoefficients all 0)" : "FogHeightCoefficients as they are",
                           std::fabs(cameraZ - s.fogHeight), cameraZ >= s.fogHeight ? "above" : "below", opaque);
        }
    }

    namespace detail
    {
        bool g_active = false;
        bool g_drawn = false;
        uint32_t g_frames = 0;
        uint32_t g_terrainRows = 0, g_batchRows = 0, g_batchKept = 0, g_liquidPasses = 0;
        bool g_inWorld = false;
        uint32_t g_frameDraws = 0, g_frameWorld = 0, g_frameModels = 0;
        FrameFog g_state;
        bool g_fogBadTold = false, g_clientFogBadTold = false;
        float g_minOpaque = 0.0f, g_maxK = 0.0f, g_minLateEnd = 0.0f, g_minClientEnd = 0.0f;
        uint32_t g_rampRefused = 0, g_lateRefused = 0;
        bool g_told[kReasons] = {};
        bool g_heldThisFrame = false;
        FogRecord g_record{};
        uint32_t g_recordFrame = ~0u;
        WXL_LightState g_frameState{};
        uint32_t g_frameStateFrame = ~0u;

        int32_t MapId() { return *reinterpret_cast<const int32_t*>(::wxl::offsets::s_mapId); }
        void Tell(Reason reason, const char* why)
        {
            if (g_told[reason])
                return;
            g_told[reason] = true;
            wxl::Log::Info("retail fog: {}", why);
        }

        DayNight::DNInfo& Info() { return *reinterpret_cast<DayNight::DNInfo*>(off::DayNight::g_dnInfo); }

        wxl::Scene* SceneNow()
        {
            static const wxl::Service<wxl::Scene> scene;
            return scene.Get();
        }

        /// Whether wxl.light has a state at the camera (the world is lit by the retail tables), and its LightParams set.
        bool RetailServed(uint32_t* paramsId)
        {
            const wxl::Light* service = LightNow();
            WXL_LightState state{};
            if (!service || !service->Table()->Current || !service->Table()->Current(&state) || !state.valid)
                return false;
            if (paramsId)
                *paramsId = state.paramsId;
            return true;
        }

        /// Whether the client's fog this frame is the sky's: what UpdateFog (0x007F16F0) makes from the light's bands when no
        /// override, no liquid around the camera and no map object's fog changes it (end = min(band end, far clip), start =
        /// end * start fraction, rate = the band rate; the interior fog the same).
        /// Liquid::GetUnderwaterDarkenInfo (0x00780620, cdecl (float* depth)): the liquid type the camera is under, 0 when none
        /// (DayNight::UpdateFog 0x007F16F0 calls it with 0 and then takes the liquid's fog).
        int32_t UnderwaterLiquid() { return reinterpret_cast<int32_t(__cdecl*)(float*)>(off::World::SceneCamLiquidStatus)(nullptr); }

        /// The rows taking world axes to view space (the client's view matrix, row vectors: view = rel.x r0 + rel.y r1 +
        /// rel.z r2) and their inverse; false when the matrix cannot be inverted.
        bool ViewRows(float (&toView)[3][4], float (&toWorld)[3][4])
        {
            const C44Matrix& m = draw::gx::Top(GxXform_View);
            const float a[3][3] = {{m.a0, m.a1, m.a2}, {m.b0, m.b1, m.b2}, {m.c0, m.c1, m.c2}};
            const float det = a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1]) - a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0]) +
                              a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]);
            if (!(std::fabs(det) > 1.0e-6f))
                return false;
            const float inv = 1.0f / det;
            const float b[3][3] = {
                {(a[1][1] * a[2][2] - a[1][2] * a[2][1]) * inv, (a[0][2] * a[2][1] - a[0][1] * a[2][2]) * inv, (a[0][1] * a[1][2] - a[0][2] * a[1][1]) * inv},
                {(a[1][2] * a[2][0] - a[1][0] * a[2][2]) * inv, (a[0][0] * a[2][2] - a[0][2] * a[2][0]) * inv, (a[0][2] * a[1][0] - a[0][0] * a[1][2]) * inv},
                {(a[1][0] * a[2][1] - a[1][1] * a[2][0]) * inv, (a[0][1] * a[2][0] - a[0][0] * a[2][1]) * inv, (a[0][0] * a[1][1] - a[0][1] * a[1][0]) * inv},
            };
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 4; ++c) {
                    toView[r][c] = c < 3 ? a[r][c] : 0.0f;
                    toWorld[r][c] = c < 3 ? b[r][c] : 0.0f;
                }
            return true;
        }

        C3Vector CameraPosition() { return *reinterpret_cast<const C3Vector*>(off::CWorldScene::s_camPos); }

        FogScene SceneOf(const C3Vector& camera)
        {
            const DayNight::DNInfo& info = Info();
            FogScene s;
            s.cameraZ = camera.z;
            s.farClip = info.m_farClip;
            s.linearHeightCurve = kSceneLinearHeightCurve;
            // Ours: the scene fades into the fog's colour toward the view's end (fog/ViewDistance.hpp; RetailViewFog).
            view::Ramp(s.viewStart, s.viewEnd);
            // Into the client's own fog colour (its sky's horizon: DayNight's sky colour 5, the older client's fog colour).
            const auto* sky = reinterpret_cast<const uint8_t*>(&info.m_bands.m_skyColors[5]);   // b, g, r, a
            s.viewColour[0] = sky[2] / 255.0f;
            s.viewColour[1] = sky[1] / 255.0f;
            s.viewColour[2] = sky[0] / 255.0f;
            // Towards the sun: the direct light's direction (DNInfo::m_light0, the way its light goes) reversed.
            const C3Vector d = info.m_light0.m_dir;
            const float len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
            if (len > 1.0e-6f) {
                s.sunDir[0] = -d.x / len;
                s.sunDir[1] = -d.y / len;
                s.sunDir[2] = -d.z / len;
            }
            return s;
        }

        /// The light state at the camera: wxl.light's, else the map's last one held (the scene's RetailFogHoldLight);
        /// then the fog style at the camera (fog/FogStyleFile.hpp) applied to its fog columns. False: no retail fog this frame.
        bool CameraState(WXL_LightState& state, const C3Vector& camera)
        {
            const wxl::Light* service = LightNow();
            if (!service || !service->Table()->Current(&state) || !state.valid) {
                if (!kSceneHoldLight || g_heldMap != MapId() || !g_heldState.valid) {
                    Tell(kNoLight, "wxl.light has no state at the camera: no retail fog");
                    return false;
                }
                state = g_heldState;
                g_heldThisFrame = true;
                if (!g_told[kNoLight]) {
                    g_told[kNoLight] = true;
                    wxl::Log::Info("retail fog: wxl.light has no state at the camera (map {}, camera {:.1f} {:.1f} {:.1f}: outside every Light of a "
                                   "map without a global one): the last state held (Light {}, LightParams {}; RetailFogHoldLight)",
                                   MapId(), CameraPosition().x, CameraPosition().y, CameraPosition().z, state.lightId, state.paramsId);
                }
            } else {
                g_heldState = state;
                g_heldMap = MapId();
            }
            styles::Frame(state, MapId(), camera.x, camera.y);
            g_frameState = state;
            g_frameStateFrame = g_frames;
            return true;
        }

        /// This frame's fog recorded (where it is all but opaque along the ground at the camera's height: 5% left, a chosen
        /// threshold) and the ramp handed to the client's draws, the light row told.
        void PublishFrame(const FogRecord& record, const WXL_LightState& state, const RecordNotes& notes, uint32_t servedParams,
                          const C3Vector& camera)
        {
            const float farClip = Info().m_farClip;
            const float opaque = OpaqueDistance(record, 0.05f, farClip);
            TellLight(state, notes, servedParams, camera.z, opaque);
            g_state.active = true;
            ++g_state.frame;
            g_state.paramsId = state.paramsId;
            g_state.opaqueDistance = opaque;
            g_state.density = opaque > 0.0f ? std::log(20.0f) / opaque : 0.0f;
            g_state.farClip = farClip;
            RetailRows(record, opaque);
            // The colour the ramp fogs toward (RetailRows: the retail colour at the opaque distance).
            g_state.colourValid = g_retailRowValid;
            for (int i = 0; i < 3; ++i)
                g_state.colour[i] = g_retailRowValid ? g_retailColour[i] : 0.0f;
        }
    }

    bool LastFogRecord(FogRecord& out)
    {
        if (g_recordFrame != g_frames)
            return false;
        out = g_record;
        return true;
    }
}
