// SPDX-License-Identifier: GPL-3.0-or-later
// The map lights the native passes share, packed and uploaded once a frame (see SharedLights.hpp).

#include "fog/SharedLights.hpp"

#include "fog/NativeLight.hpp"
#include "lights/MapLightUse.hpp"

#include "wxl/GxNative.hpp"
#include "wxl/Log.hpp"

#include <algorithm>

namespace wxl_modern_adt::fog
{
    namespace
    {
        constexpr uint32_t kMaxLights = WXL_MAP_LIGHT_SHARED_MAX;

        uint32_t g_hostFrame = ~0u;
        uint32_t g_worldFrame = ~0u;
        bool g_ok = false;
        bool g_told = false;
        uint32_t g_refusal = WXL_GX_NATIVE_OK;

        lights::MapLightUse& Map()
        {
            static lights::MapLightUse use("the native passes' shared lights");
            return use;
        }

        bool Push(const wxl::GxNative& gx)
        {
            if (!gx.Available() || gx.ApiVersion() < 4)
                return false;
            const WXL_GxNativeFrame nf = gx.Frame();
            if (!nf.inFrame)
                return false;
            // The scene makes the set once for each world frame: its number tells whether this frame's was uploaded.
            const wxl::MapLight* map = Map().Get();
            uint32_t worldFrame = 0;
            if (map)
                map->Shared(nullptr, 0, &worldFrame);
            if (g_hostFrame == nf.frame && g_worldFrame == worldFrame)
                return g_ok;

            WXL_MapLightRows rows[kMaxLights];
            WXL_GxNativeLight packed[kMaxLights];
            const uint32_t count = map ? std::min(map->Shared(rows, kMaxLights, &worldFrame), kMaxLights) : 0u;
            for (uint32_t k = 0; k < count; ++k)
                packed[k] = PackNativeLight(rows[k]);
            const uint32_t result = gx.SetSceneLights(count ? packed : nullptr, count);
            g_hostFrame = nf.frame;
            g_worldFrame = worldFrame;
            g_ok = result == WXL_GX_NATIVE_OK;
            if (!g_ok) {
                if (result != g_refusal) {
                    g_refusal = result;
                    wxl::Log::Warn("shared lights (native v4): SetSceneLights refused ({}): {}; the passes carry their own lamps", result,
                                   gx.LastError());
                }
                return false;
            }
            g_refusal = WXL_GX_NATIVE_OK;
            if (!g_told && count > 0u) {
                g_told = true;
                wxl::Log::Info("shared lights (native v4): the scene's map lights uploaded once a frame with SetSceneLights ({} lights, up "
                               "to {}); water_shade and vfog_integrate read them from the frame block",
                               count, kMaxLights);
            }
            return true;
        }
    }

    void UploadSharedLights()
    {
        static const wxl::Service<wxl::GxNative> native;
        if (const wxl::GxNative* gx = native.Get())
            Push(*gx);
    }

    bool SharedLightsActive(const wxl::GxNative& gx)
    {
        return Push(gx);
    }

    void ForgetSharedLights()
    {
        g_hostFrame = ~0u;
        g_worldFrame = ~0u;
        g_ok = false;
    }
}
