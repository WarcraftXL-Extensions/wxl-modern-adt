// SPDX-License-Identifier: GPL-3.0-or-later
// The map lights of the world's scene (see MapLightScene.hpp): MapLightProbe, what a draw kept against the same draw the frame
// before.

#include "maplight/play/MapLightSceneShared.hpp"

#include "wxl/Log.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <unordered_map>

namespace wxl_modern_adt::maplight
{
    using namespace detail;

    namespace
    {
        uint64_t Mix(uint64_t v)
        {
            v ^= v >> 33;
            v *= 0xFF51AFD7ED558CCDull;
            v ^= v >> 33;
            v *= 0xC4CEB9FE1A85EC53ull;
            v ^= v >> 33;
            return v;
        }

        struct KeptLight
        {
            Vec3 position{};
            int64_t id = -1; ///< the file's light id; -1 a client light
            bool model = false;
        };

        struct DrawState
        {
            uint32_t frame = 0;
            uint64_t kept = 0;
            uint64_t models = 0;
            uint32_t modelsFresh = 0;
            uint32_t count = 0;
            KeptLight lights[4];
            Vec3 camera{};
        };
        std::unordered_map<uint64_t, DrawState> g_draws;
        uint64_t g_lastDetail = 0;
        uint32_t g_detailsThisMinute = 0;
        uint64_t g_detailMinute = 0;

        std::string Describe(const KeptLight* lights, uint32_t count)
        {
            if (!count)
                return "none";
            std::string out;
            for (uint32_t i = 0; i < count; ++i)
            {
                char text[96];
                const KeptLight& k = lights[i];
                if (k.id >= 0)
                    std::snprintf(text, sizeof(text), "map #%lld", static_cast<long long>(k.id));
                else
                    std::snprintf(text, sizeof(text), "%s at (%.1f %.1f %.1f)", k.model ? "model light" : "client light",
                                  k.position.x, k.position.y, k.position.z);
                out += (i ? ", " : "") + std::string(text);
            }
            return out;
        }
    }

    namespace detail
    {
        // --- MapLightProbe: what a draw kept, against the same draw the frame before ----------------------------------

        ModelLights ReadModelLights(const void* scene, const Lighting* lighting)
        {
            ModelLights out;
            const uint8_t* base = static_cast<const uint8_t*>(scene);
            SceneLight* const* grid = *reinterpret_cast<SceneLight* const* const*>(base + kSceneLightGrid);
            if (!grid)
                return out;
            const uint32_t stamp = *reinterpret_cast<const uint32_t*>(base + kSceneFrameStamp);
            const float cx = lighting->centre.x, cy = lighting->centre.y, r = lighting->radius;
            if (!std::isfinite(cx) || !std::isfinite(cy) || !std::isfinite(r) || std::fabs(cx) > 1e6f || std::fabs(cy) > 1e6f || r > 1e6f)
                return out;
            const auto cell = [](float v) { return static_cast<uint32_t>(static_cast<int32_t>(std::floor(v))) & 63u; };
            const uint32_t maxX = cell((cx + r) * kGridScale + 0.5f);
            const uint32_t minY = cell((cy - r) * kGridScale - 0.5f);
            const uint32_t maxY = cell((cy + r) * kGridScale + 0.5f);
            const uint32_t minX = cell((cx - r) * kGridScale - 0.5f);
            for (uint32_t x = minX, nx = 0; nx < 64; x = (x + 1) & 63u, ++nx)
            {
                for (uint32_t y = minY, ny = 0; ny < 64; y = (y + 1) & 63u, ++ny)
                {
                    for (const SceneLight* l = grid[x + 64 * y]; l; l = l->next)
                    {
                        if (!IsModelLight(l))
                            continue;
                        if (l->stamp == stamp)
                        {
                            ++out.fresh;
                            out.sign += Mix(reinterpret_cast<uintptr_t>(l));
                        }
                        else
                            ++out.stale;
                    }
                    if (y == maxY)
                        break;
                }
                if (x == maxX)
                    break;
            }
            return out;
        }

        void ForgetDraws() { g_draws.clear(); }

        void Probe(const void* scene, Kind kind, const Lighting* lighting, const Pool& pool, const ModelLights& models)
        {
            const uint32_t frame = *reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(scene) + kSceneFrameStamp);
            const uint32_t count = std::min(lighting->count, 4u);
            const SceneLight* first = pool.lights.get();
            DrawState now;
            now.frame = frame;
            now.count = count;
            now.models = models.sign;
            now.modelsFresh = models.fresh;
            now.camera = Camera();
            uint64_t sign = 0x9E3779B97F4A7C15ull;
            for (uint32_t i = 0; i < count; ++i)
            {
                const SceneLight* l = lighting->lights[i];
                sign = Mix(sign ^ reinterpret_cast<uintptr_t>(l));
                KeptLight& k = now.lights[i];
                k.position = l->position;
                const bool ours = l >= first && l < first + pool.made.size();
                k.id = ours ? static_cast<int64_t>(pool.made[static_cast<size_t>(l - first)].seed) : -1;
                k.model = !ours && IsModelLight(l);
            }
            now.kept = sign;
            // The same draw: the same caller and sphere (to a 16th of a yard).
            const auto q = [](float v) { return static_cast<uint64_t>(static_cast<int64_t>(std::lround(v * 16.0f))); };
            const uint64_t key = Mix(Mix(Mix(Mix(static_cast<uint64_t>(kind)) ^ q(lighting->centre.x)) ^ q(lighting->centre.y)) ^
                                     q(lighting->centre.z)) ^ q(lighting->radius);
            if (g_draws.size() > 200000)
                g_draws.clear();
            auto [it, added] = g_draws.try_emplace(key, now);
            if (added)
                return;
            DrawState& before = it->second;
            if (before.frame == frame)
                return; // asked again in the same frame (a multi-pass chunk): the frame's first call stands
            const size_t k = static_cast<size_t>(kind);
            if (before.frame + 1 == frame)
            {
                for (Count* c : {&g_count, &g_mapCount})
                    ++c->compared[k];
                if (before.kept != now.kept)
                {
                    const bool byModel = before.models != now.models;
                    for (Count* c : {&g_count, &g_mapCount})
                    {
                        ++c->changed[k];
                        c->byModel[k] += byModel ? 1 : 0;
                    }
                    const uint64_t tick = GetTickCount64();
                    if (tick / 60000 != g_detailMinute)
                    {
                        g_detailMinute = tick / 60000;
                        g_detailsThisMinute = 0;
                    }
                    const float nearby = 60.0f + lighting->radius;
                    if (tick - g_lastDetail >= 1000 && g_detailsThisMinute < 30 && Distance2(now.camera, lighting->centre) < nearby * nearby)
                    {
                        g_lastDetail = tick;
                        ++g_detailsThisMinute;
                        const float moved = std::sqrt(Distance2(now.camera, before.camera));
                        wxl::Log::Info("map lights probe: {} at ({:.1f} {:.1f} {:.1f}) radius {:.1f}, the same sphere as the frame before: its "
                                       "lights changed; the camera moved {:.2f} yd since (now at {:.1f} {:.1f} {:.1f}); client model "
                                       "lights in its cells of models animated this frame: {} (before {}){}, of models not animated: {}; "
                                       "before: {}; now: {}; lights chosen by what each gives the draw, model lights left out",
                                       kKindName[k], lighting->centre.x, lighting->centre.y, lighting->centre.z, lighting->radius, moved,
                                       now.camera.x, now.camera.y, now.camera.z, models.fresh, before.modelsFresh,
                                       byModel ? ", that set changed" : ", the same set", models.stale,
                                       Describe(before.lights, before.count), Describe(now.lights, now.count));
                    }
                }
            }
            before = now;
        }
    }
}
