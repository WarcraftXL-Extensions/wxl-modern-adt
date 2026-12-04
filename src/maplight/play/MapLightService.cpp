// SPDX-License-Identifier: GPL-3.0-or-later
// The map lights of the world's scene (see MapLightScene.hpp): the wxl.maplight service, the lights the native passes read and
// the shared lights wxl.gxnative v4 gets once a frame.

#include "maplight/play/MapLightSceneShared.hpp"

#include "api/GxNative.hpp"

#include "wxl/Log.hpp"

#include <algorithm>
#include <vector>

namespace wxl_modern_adt::maplight
{
    using namespace detail;

    namespace
    {
        uint32_t __cdecl ApiLightsInBox(const float box[6], const float camera[3], WXL_MapLightRows* out, uint32_t max, uint32_t* reached)
        {
            if (reached)
                *reached = 0;
            const Pool* pool = g_active;
            if (!pool || !g_options.on || !box || !camera || !out || !max)
                return 0;
            const uint64_t start = Ticks();
            const Box b{{box[0], box[1], box[2]}, {box[3], box[4], box[5]}};
            static std::vector<Pick> picks;
            const uint32_t n = InBox(*pool, b, picks, max);
            if (reached)
                *reached = n;
            const Vec3 eye{camera[0], camera[1], camera[2]};
            for (size_t k = 0; k < picks.size(); ++k) {
                const SceneLight& l = *static_cast<const SceneLight*>(picks[k].light);
                const size_t i = static_cast<size_t>(&l - pool->lights.get());
                LightRows(reinterpret_cast<float*>(&out[k]), l.position, eye, pool->ends[i], l.colour, {l.constant, l.linear, l.quadratic},
                          pool->spot[i] ? &pool->cones[i] : nullptr);
            }
            ++g_served.calls;
            g_served.lights += picks.size();
            g_served.truncated += n > max ? 1 : 0;
            const uint64_t spent = Ticks() - start;
            g_served.ticks += spent;
            g_served.worst = std::max(g_served.worst, spent);
            return static_cast<uint32_t>(picks.size());
        }
        float __cdecl ApiColourScale() { return g_options.on ? Scale() : 0.0f; }
        uint32_t __cdecl ApiGeneration() { return g_generation; }
        uint32_t __cdecl ApiColourStamp() { return g_colourStamp; }
    }

    namespace detail
    {
        Served g_served;

        /// The lights of `pool` whose reach touches `box` into `picks` (the most each gives the box first when more than
        /// `max`: Score over the box's sphere, as MapLightSelect); the count reaching.
        uint32_t InBox(const Pool& pool, const Box& box, std::vector<Pick>& picks, uint32_t max)
        {
            picks.clear();
            const Vec3 c{(box.b.x + box.t.x) * 0.5f, (box.b.y + box.t.y) * 0.5f, (box.b.z + box.t.z) * 0.5f};
            pool.reach.Query(c, std::max(box.t.x - box.b.x, box.t.y - box.b.y) * 0.5f, [&](uint32_t i) {
                if (ReachesBox(pool.lights[i].position, pool.ends[i], box))
                    picks.push_back({&pool.lights[i], 0.0f, Distance2(pool.lights[i].position, c)});
            });
            const uint32_t reached = static_cast<uint32_t>(picks.size());
            if (reached > max) {
                const float r = std::sqrt(Distance2(box.t, c));
                for (Pick& p : picks) {
                    const SceneLight& l = *static_cast<const SceneLight*>(p.light);
                    p.score = Score({l.position, {l.constant, l.linear, l.quadratic}, Brightness(l.colour)}, c, r);
                }
                picks.resize(KeepBest(picks, max));
            }
            return reached;
        }

        WXL_MapLightApi g_api{sizeof(WXL_MapLightApi), WXL_MAPLIGHT_API_VERSION, &ApiLightsInBox, &ApiColourScale, &ApiGeneration,
                              &ApiColourStamp};
        uint32_t g_sharedHostFrame = ~0u;
        uint32_t g_sharedWorldFrame = ~0u;
        bool g_sharedOk = false;
    }

    float ColourScale() { return g_options.on ? Scale() : 0.0f; }

    bool Spots() { return true; }

    uint32_t NearestWorldLamps(const float camera[3], float maxDist, WorldLampRows* out, uint32_t maxCount)
    {
        const Pool* pool = g_active;
        if (!pool || !g_options.on || !camera || !out || !maxCount || !(maxDist > 0.0f))
            return 0;

        const Vec3 eye{camera[0], camera[1], camera[2]};
        const Vec3 zero{0.0f, 0.0f, 0.0f};
        const Box box{{eye.x - maxDist, eye.y - maxDist, eye.z - maxDist},
                      {eye.x + maxDist, eye.y + maxDist, eye.z + maxDist}};

        static std::vector<Pick> picks;
        picks.clear();
        pool->reach.Query(eye, maxDist, [&](uint32_t i) {
            const SceneLight& l = pool->lights[i];
            if (Brightness(l.colour) <= kDark)
                return;
            if (ReachesBox(l.position, pool->ends[i], box))
                picks.push_back({&pool->lights[i], 0.0f, Distance2(l.position, eye)});
        });

        if (picks.size() > maxCount) {
            std::partial_sort(picks.begin(), picks.begin() + maxCount, picks.end(),
                              [](const Pick& a, const Pick& b) { return a.distance2 < b.distance2; });
            picks.resize(maxCount);
        }

        for (size_t k = 0; k < picks.size(); ++k) {
            const SceneLight& l = *static_cast<const SceneLight*>(picks[k].light);
            const size_t i = static_cast<size_t>(&l - pool->lights.get());
            LightRows(reinterpret_cast<float*>(out[k].rows), l.position, zero, pool->ends[i], l.colour,
                      {l.constant, l.linear, l.quadratic}, pool->spot[i] ? &pool->cones[i] : nullptr);
        }
        return static_cast<uint32_t>(picks.size());
    }

    namespace
    {
        constexpr uint32_t kMaxSharedLights = 128u;
        constexpr float kSharedLightRange = 220.0f;
        bool g_sharedTold = false;
        uint32_t g_sharedRefusal = WXL_GXNATIVE_OK;

        uint32_t GatherNativeLights(const Vec3& eye, WXL_GxNativeLight* out, uint32_t maxCount)
        {
            const Pool* pool = g_active;
            if (!pool || !g_options.on || !out || !maxCount)
                return 0;
            const Box box{{eye.x - kSharedLightRange, eye.y - kSharedLightRange, eye.z - kSharedLightRange},
                          {eye.x + kSharedLightRange, eye.y + kSharedLightRange, eye.z + kSharedLightRange}};

            static std::vector<Pick> picks;
            picks.clear();
            pool->reach.Query(eye, kSharedLightRange, [&](uint32_t i) {
                const SceneLight& l = pool->lights[i];
                if (Brightness(l.colour) <= kDark)
                    return;
                if (ReachesBox(l.position, pool->ends[i], box))
                    picks.push_back({&pool->lights[i], 0.0f, Distance2(l.position, eye)});
            });

            if (picks.size() > maxCount) {
                std::partial_sort(picks.begin(), picks.begin() + maxCount, picks.end(),
                                  [](const Pick& a, const Pick& b) { return a.distance2 < b.distance2; });
                picks.resize(maxCount);
            } else {
                std::sort(picks.begin(), picks.end(),
                          [](const Pick& a, const Pick& b) { return a.distance2 < b.distance2; });
            }

            for (size_t k = 0; k < picks.size(); ++k) {
                const SceneLight& l = *static_cast<const SceneLight*>(picks[k].light);
                const size_t i = static_cast<size_t>(&l - pool->lights.get());
                out[k] = PackNativeLight(l.position, pool->ends[i], l.colour,
                                         {l.constant, l.linear, l.quadratic}, pool->spot[i] ? &pool->cones[i] : nullptr);
            }
            return static_cast<uint32_t>(picks.size());
        }

        bool PushSharedLights(const GxNative& gx)
        {
            if (!gx.Available() || gx.ApiVersion() < 4)
                return false;
            const WXL_GxNativeFrame nf = gx.Frame();
            if (!nf.inFrame)
                return false;
            if (g_sharedHostFrame == nf.frame && g_sharedWorldFrame == g_frame)
                return g_sharedOk;

            const WXL_GxNativeScene sc = gx.Scene();
            const Vec3 eye = sc.world ? Vec3{sc.camera[0], sc.camera[1], sc.camera[2]} : Camera();
            WXL_GxNativeLight packed[kMaxSharedLights];
            const uint32_t count = GatherNativeLights(eye, packed, kMaxSharedLights);
            const uint32_t res = gx.SetSceneLights(count ? packed : nullptr, count);
            g_sharedHostFrame = nf.frame;
            g_sharedWorldFrame = g_frame;
            g_sharedOk = (res == WXL_GXNATIVE_OK);
            if (!g_sharedOk) {
                if (res != g_sharedRefusal) {
                    g_sharedRefusal = res;
                    wxl::Log::Warn("map lights (native v4): SetSceneLights refused ({}): {}; falling back to per-pass params",
                                   res, gx.LastError());
                }
            } else {
                g_sharedRefusal = WXL_GXNATIVE_OK;
                if (!g_sharedTold && count > 0u) {
                    g_sharedTold = true;
                    wxl::Log::Info("map lights (native v4): shared per-frame SetSceneLights active ({} lights uploaded, up to {}; "
                                   "water_shade & vfog_integrate read NativeFrame::lights BDA directly)",
                                   count, kMaxSharedLights);
                }
            }
            return g_sharedOk;
        }
    }

    void UploadSharedLights()
    {
        static const wxl::Service<GxNative> native;
        const GxNative* gx = native.Get();
        if (gx)
            PushSharedLights(*gx);
    }

    bool SharedLightsActive(const GxNative& gx)
    {
        return PushSharedLights(gx);
    }
}
