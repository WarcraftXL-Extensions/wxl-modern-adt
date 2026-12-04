// SPDX-License-Identifier: GPL-3.0-or-later
// The retail fog's frame: the fog state of wxl.scene.fog read for the passes and what they keep of it, the views and the
// sky's cover (see RetailFog.hpp for the moment and the order, wxl/abi/SceneFog.h for what the state holds).

#include "fog/FogShared.hpp"

#include "fog/FogStyleFile.hpp"

#include "wxl/Log.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/DayNight.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/free/S.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <iterator>

namespace wxl_modern_adt::fog
{
    using namespace detail;

    namespace off = ::wxl::offsets;

    namespace
    {
        static_assert(sizeof(FogRecord::f) == sizeof(WXL_SceneFogState::record), "the record as wxl.scene.fog publishes it");

        /// The maps whose sky is never meant to be seen (caverns): 2706, the value installed (validated; formerly
        /// RetailClosedMaps; not confirmed: no map file or table flags a map as closed).
        constexpr int32_t kClosedMaps[] = {2706};

        const wxl::Light* LightNow()
        {
            static const wxl::Service<wxl::Light> light;
            return light.Get();
        }

        const wxl::SceneFog* SceneFogNow()
        {
            static const wxl::Service<wxl::SceneFog> fog;
            return fog.Get();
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
        float g_opaque = 0.0f;
        bool g_fogBadTold = false, g_clientFogBadTold = false;
        float g_minOpaque = 0.0f, g_maxK = 0.0f, g_minLateEnd = 0.0f, g_minClientEnd = 0.0f;
        uint32_t g_rampRefused = 0, g_lateRefused = 0;
        bool g_told[kReasons] = {};
        bool g_heldThisFrame = false;
        FogRecord g_record{};
        uint32_t g_recordFrame = ~0u;
        float g_ambient[3] = {}, g_direct[3] = {};
        uint32_t g_lightFrame = ~0u;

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

        bool ReadFog(WXL_SceneFogState& out)
        {
            const wxl::SceneFog* fog = SceneFogNow();
            if (!fog) {
                Tell(kNoFogState, "wxl.scene.fog is not published (wxl-modern-scene not installed): the client's fog, no fog volumes");
                return false;
            }
            out = fog->State();
            if (out.structSize < offsetof(WXL_SceneFogState, clientFarClip) + sizeof out.clientFarClip) {
                Tell(kNoFogState, "wxl.scene.fog has no record, light or view rows (an older wxl-modern-scene): the client's fog, no fog "
                                  "volumes");
                return false;
            }
            return true;
        }

        bool FrameFog(WXL_SceneFogState& out, const C3Vector& camera)
        {
            if (!ReadFog(out))
                return false;
            if (!out.recordValid) {
                Tell(kNoRecord, "wxl.scene.fog holds no record this frame (no light state at the camera; see wxl-modern-scene's \"fog:\" "
                                "lines)");
                return false;
            }
            g_heldThisFrame = out.lightHeld != 0;
            std::memcpy(g_ambient, out.ambient, sizeof g_ambient);
            std::memcpy(g_direct, out.direct, sizeof g_direct);
            g_lightFrame = g_frames;
            styles::Frame(MapId(), camera.x, camera.y);
            return true;
        }

        FogRecord RecordIn(const WXL_SceneFogState& state)
        {
            FogRecord record;
            std::memcpy(record.f, state.record, sizeof record.f);
            return record;
        }

        bool ViewOf(const WXL_SceneFogState& state, float (&toView)[3][4], float (&toWorld)[3][4])
        {
            if (!state.viewValid)
                return false;
            std::memcpy(toView, state.toView, sizeof toView);
            std::memcpy(toWorld, state.toWorld, sizeof toWorld);
            return true;
        }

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

        /// Liquid::GetUnderwaterDarkenInfo (0x00780620, cdecl (float* depth)): the liquid type the camera is under, 0 when none
        /// (DayNight::UpdateFog 0x007F16F0 calls it with 0 and then takes the liquid's fog).
        int32_t UnderwaterLiquid() { return reinterpret_cast<int32_t(__cdecl*)(float*)>(off::World::SceneCamLiquidStatus)(nullptr); }

        C3Vector CameraPosition() { return *reinterpret_cast<const C3Vector*>(off::CWorldScene::s_camPos); }

        bool ClosedMap() { return std::find(std::begin(kClosedMaps), std::end(kClosedMaps), MapId()) != std::end(kClosedMaps); }

        bool CoverSky(const WXL_SceneFogState& state) { return state.viewCut != 0 || ClosedMap(); }
    }
    bool RecordDrawn() { return g_recordFrame == g_frames; }
}
