// SPDX-License-Identifier: GPL-3.0-or-later
// The view's end on retail maps (see ViewDistance.hpp).

#include "fog/ViewDistance.hpp"

#include "wxl/Log.hpp"
#include "wxl/SceneFog.hpp"
#include "wxl/game/World.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/free/S.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <vector>

namespace wxl_modern_adt::fog::view
{
    namespace
    {
        namespace off = ::wxl::offsets;

        /// World::ValidateFarClip's floor (0x00A3E708): a lower value is raised to it.
        constexpr float kFloor = 183.33333f;
        /// The scene owns RetailViewDistance (wxl.scene.fog); its default, used while the scene's state is not there.
        constexpr float kSceneViewDistance = 1000.0f;

        bool g_enabled = true;
        /// Where the end ramp starts, a share of the view's end: 0.7, the value installed (validated; formerly
        /// RetailViewFogStart 0.699999988, a chosen value).
        constexpr float g_start = 0.7f;
        float g_distance = kSceneViewDistance;

        float g_client = 0.0f;    // the client's own far clip (the CVar's, through LoadMap or SetFarClip)
        float g_written = -1.0f;  // what we last left in World::s_farClip
        bool g_lowered = false;
        /// The maps whose sky is never meant to be seen (caverns): 2706 (Terremine), the value installed (validated;
        /// formerly RetailClosedMaps; not confirmed: no map file or table flags a map as closed).
        constexpr int32_t g_closed[] = {2706};
        int32_t MapId() { return *reinterpret_cast<const int32_t*>(::wxl::offsets::s_mapId); }

        float FarClip() { return *reinterpret_cast<const float*>(off::World::s_farClip); }

        const char* MapName()
        {
            const char* name = reinterpret_cast<const char*>(off::CMap::mapName);
            return name && name[0] ? name : "?";
        }

        /// RetailViewDistance as the scene's fog state holds it (the far clip the scene brought the world to; 0: the client's
        /// own), else the scene's default; clamped as World::ValidateFarClip bounds it, 0 stays 0.
        float SceneDistance()
        {
            static const wxl::Service<wxl::SceneFog> scene;
            float distance = kSceneViewDistance;
            if (const wxl::SceneFog* fog = scene.Get()) {
                const WXL_SceneFogState state = fog->State();
                if (state.structSize >= offsetof(WXL_SceneFogState, viewDistance) + sizeof(float))
                    distance = state.viewDistance;
            }
            return distance > 0.0f ? std::clamp(distance, kFloor, 1583.3334f) : 0.0f;
        }

        void Set(float yards, const char* why)
        {
            const float before = FarClip();
            wxl::game::world::SetFarClip(yards);
            g_written = FarClip();
            wxl::Log::Info("view distance: map {}: the client's far clip {:.0f} -> {:.0f} yards ({}; the client's own {:.0f}). The frame "
                           "profile's draws (map object, M2, terrain) before and after this line show the cut",
                           MapName(), before, g_written, why, g_client);
        }
    }

    void Configure(bool enabled)
    {
        g_enabled = enabled;
    }

    void Update(bool retail)
    {
        g_distance = g_enabled ? SceneDistance() : 0.0f;
        const float now = FarClip();
        if (!std::isfinite(now) || now <= 0.0f)
            return;
        // A value we did not write is the client's (LoadMap on a new map, the farclip CVar).
        if (now != g_written) {
            g_client = now;
            g_lowered = false;
            g_written = now;
        }
        const float want = retail && g_distance > 0.0f ? std::min(g_distance, g_client) : g_client;
        if (want < now - 0.5f) {
            g_lowered = true;
            Set(want, "the scene's RetailViewDistance on a retail map");
            wxl::Log::Info("view distance: the sky (the cleared depth: the client's sky dome, its stars) {} while the far clip is cut "
                           "(the far walls the cut takes away would else open on it)",
                           g_enabled ? "covered by the view's end colour" : "left as it is");
        }
        else if (g_lowered && want > now + 0.5f) {
            // Given back at once: more than 10 yards up shows the client's loading screen once, as raising the CVar does.
            Set(want, retail ? "the scene's RetailViewDistance raised" : "not a retail map or the scene's RetailViewDistance 0: the client's own back");
            g_lowered = want < g_client;
        }
    }

    bool ClosedMap() { return std::find(std::begin(g_closed), std::end(g_closed), MapId()) != std::end(g_closed); }

    bool CoverSky() { return g_enabled && (g_lowered || ClosedMap()); }

    void FarClips(float& now, float& client)
    {
        now = FarClip();
        client = g_client;
    }

    void Ramp(float& start, float& end)
    {
        end = g_enabled ? FarClip() : 0.0f;
        start = end * g_start;
    }
}
