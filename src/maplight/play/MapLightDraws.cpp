// SPDX-License-Identifier: GPL-3.0-or-later
// The map lights of the world's scene (see MapLightScene.hpp): the hook after CM2Scene::SelectLights, the choice of a draw's lights
// and the marks that tell which kind of draw asks.

#include "maplight/play/MapLightSceneShared.hpp"

#include "wxl/Log.hpp"

#include <intrin.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace wxl_modern_adt::maplight
{
    using namespace detail;

    namespace
    {
        /// The return addresses after those calls (each a 5-byte E8).
        Kind KindOf(void* const* stack)
        {
            for (int i = 0; i < 64; ++i)
                switch (reinterpret_cast<uintptr_t>(stack[i]))
                {
                    case 0x00831B5D: return Kind::Model;
                    case 0x0079672C: return Kind::Group;
                    case 0x007D0099:
                    case 0x007D0577: return Kind::Terrain;
                    case 0x0079856A: return Kind::Clutter;
                    case 0x007D50EF: return Kind::Liquid;
                    default: break;
                }
            return Kind::Other;
        }

        uint64_t g_countSince = 0;
        /// Inside CMapRenderChunk::SetVertexShader (0x007D0050): the draw asking for lights is a terrain chunk; inside
        /// CM2Model::SetupLighting (0x00831AF0) a model; inside CWorldScene::RenderMapObjDefGroups (0x007964A0) a map object
        /// group (the frame profile's stubs keep the client's return addresses off the stack, KindOf's way).
        int g_terrainDepth = 0, g_modelDepth = 0, g_groupDepth = 0;
        uint32_t g_choiceGiven = 0;
    }

    namespace detail
    {
        wxl::Hook<stock::SelectFn> g_select;
        Count g_count, g_mapCount;
        uint64_t g_choiceSkipped = 0;   ///< the minute's chunks whose 4 lights were not chosen (MapLightTerrainSkipChoice)
        wxl::Hook<SetupLightingFn> g_setupLighting;
        wxl::Hook<RenderGroupsFn> g_renderGroups;
        wxl::Hook<SetVertexShaderFn> g_setVertexShader;
    }

    namespace
    {
        /// The draw's places filled again (MapLightSelect): the client's kept lights (black ones and, with
        /// MapLightDropModelLights, model ones left out) and every map light whose reach touches the sphere, the most each
        /// gives the draw first (maplight/MapLights.hpp, Score).
        ///
        /// MapLightChoiceKeep: with no client light left, the choice is a function of the sphere, the map's lights and
        /// their scale alone (each light's score is its made brightness times the scale times its level over the sphere:
        /// the flicker is not in it), so the choice kept for the very same sphere under the same lights and scale is given
        /// without choosing; one in kCheckEvery given is chosen again and compared. With MapLightCost and the keeping off,
        /// the choices are kept all the same and each one found is compared, never given (what the keeping would do, told).
        uint32_t Choose(Lighting* lighting, const Pool& pool, Kind kind, uint32_t& dark, uint32_t& dropped, uint32_t& offered)
        {
            static std::vector<Pick> picks;
            picks.clear();
            const Vec3 c = lighting->centre;
            const float r = lighting->radius;
            const uint32_t count = std::min(lighting->count, 4u);
            for (uint32_t i = 0; i < count; ++i)
            {
                SceneLight* l = lighting->lights[i];
                if (Dark(l))
                {
                    ++dark;
                    continue;
                }
                if (IsModelLight(l))
                {
                    ++dropped;
                    continue;
                }
                picks.push_back({l, Score({l->position, {l->constant, l->linear, l->quadratic}, Brightness(l->colour)}, c, r),
                                 Distance2(l->position, c)});
            }
            const float scale = ScaleNow(); // before the stamp is read: a new scale changes it
            const size_t kk = static_cast<size_t>(kind);
            const SceneLight* first = pool.lights.get();
            const bool keeping = g_options.choiceKeep;
            const bool kept = pool.keepable && (keeping || g_options.cost);
            const bool alone = picks.empty();
            const float sphere[4] = {c.x, c.y, c.z, r};
            const KeptChoice* before = nullptr;
            if (kept && alone)
            {
                ++g_cost.alone[kk];
                before = g_choices.Find(sphere, g_choiceStamp, g_frame);
                if (before)
                {
                    ++g_cost.found[kk];
                    if (keeping && (++g_choiceGiven % kCheckEvery) != 0)
                    {
                        for (uint32_t i = 0; i < before->count; ++i)
                        {
                            lighting->lights[i] = const_cast<SceneLight*>(first + before->light[i]);
                            lighting->distance[i] = before->distance2[i];
                        }
                        lighting->count = before->count;
                        offered = before->offered;
                        ++g_cost.given;
                        return before->offered;
                    }
                }
            }
            else if (kept)
                ++g_cost.withClient[kk];
            pool.reach.Query(c, r, [&](uint32_t i) {
                const SceneLight& l = pool.lights[i];
                // A spot only through our programs (its cone): the client's would light all around it.
                if (pool.spot[i] || !Reaches(l.position, pool.ends[i], c, r))
                    return;
                ++offered;
                picks.push_back({&l, Score({l.position, {l.constant, l.linear, l.quadratic}, pool.brightness[i] * scale}, c, r),
                                 Distance2(l.position, c)});
            });
            const uint32_t keep = KeepBest(picks, 4);
            for (uint32_t i = 0; i < keep; ++i)
            {
                lighting->lights[i] = const_cast<SceneLight*>(static_cast<const SceneLight*>(picks[i].light));
                lighting->distance[i] = picks[i].distance2;
            }
            lighting->count = keep;
            if (kept && alone && offered <= 0xFFFF)
            {
                KeptChoice now;
                now.count = static_cast<uint8_t>(keep);
                now.offered = static_cast<uint16_t>(offered);
                for (uint32_t i = 0; i < keep; ++i)
                {
                    now.light[i] = static_cast<uint16_t>(static_cast<const SceneLight*>(picks[i].light) - first);
                    now.distance2[i] = picks[i].distance2;
                }
                const bool same = before && *before == now;
                if (before)
                {
                    ++g_cost.checked;
                    g_cost.differing += same ? 0 : 1;
                }
                if (!same)
                    g_choices.Store(sphere, g_choiceStamp, g_frame) = now;
            }
            return static_cast<uint32_t>(picks.size());
        }
    }

    namespace detail
    {
        void __fastcall SelectLights(void* scene, void* edx, Lighting* lighting)
        {
            // Only the world's scene, only while lights are made and on: any other scene (a model frame's) is the client's alone.
            Pool* pool = g_active;
            const bool ours = pool && g_options.on && lighting && ForWorld(scene, stock::WorldScene());
            if (!ours) {
                g_select(scene, edx, lighting);
                return;
            }
            // MapLightCost: the call's parts off the time stamp counter (start, the client's function, our choice, the end).
            const bool timed = g_options.cost;
            const uint64_t tStart = timed ? __rdtsc() : 0;
            ModelLights models;
            const Kind kind = g_terrainDepth ? Kind::Terrain
                            : g_modelDepth   ? Kind::Model
                            : g_groupDepth   ? Kind::Group
                                             : KindOf(reinterpret_cast<void* const*>(_AddressOfReturnAddress()));
            const size_t kk = static_cast<size_t>(kind);
            if (g_options.probe)
                models = ReadModelLights(scene, lighting);
            const uint64_t tClient = timed ? __rdtsc() : 0;
            g_select(scene, edx, lighting);
            const uint64_t tOurs = timed ? __rdtsc() : 0;
            // MapLightTerrainSkipChoice: a chunk TerrainLightsVertex draws (TerrainProgram, after the client's SetVertexShader)
            // reads every map light reaching it from its own rows, never the 4 chosen here; the choice (some 5 us a chunk,
            // TerrainStats 2026-11-07) left out, the client's own lights left as SelectLights gave them.
            if (kind == Kind::Terrain && g_options.terrainSkipChoice) {
                ++g_choiceSkipped;
                if (timed) {
                    ++g_cost.calls[kk];
                    g_cost.client[kk] += tOurs - tClient;
                    g_cost.rest[kk] += tClient - tStart;
                }
                return;
            }
            uint32_t dark = 0, dropped = 0, offered = 0;
            const uint32_t candidates = Choose(lighting, *pool, kind, dark, dropped, offered);
            const uint64_t tChosen = timed ? __rdtsc() : 0;
            const uint32_t count = std::min(lighting->count, 4u);
            const SceneLight* first = pool->lights.get();
            uint32_t mine = 0;
            for (uint32_t i = 0; i < count; ++i)
                mine += (lighting->lights[i] >= first && lighting->lights[i] < first + pool->made.size()) ? 1 : 0;
            for (Count* c : {&g_count, &g_mapCount})
            {
                ++c->draws;
                c->lit += mine ? 1 : 0;
                c->kept += mine;
                c->full += count >= 4 ? 1 : 0;
                c->clientKept += count - mine;
                c->clientDark += dark;
                c->modelDropped += dropped;
                c->offered += offered;
                c->modelFresh += models.fresh;
                c->modelStale += models.stale;
                ++c->kindDraws[kk];
                c->kindFull[kk] += count >= 4 ? 1 : 0;
                c->kindOver[kk] += candidates > 4 ? 1 : 0;
                c->kindLeft[kk] += candidates > count ? candidates - count : 0;
            }
            if (g_options.probe)
                Probe(scene, kind, lighting, *pool, models);
            if (timed) {
                const uint64_t tEnd = __rdtsc();
                ++g_cost.calls[kk];
                g_cost.client[kk] += tOurs - tClient;
                g_cost.choice[kk] += tChosen - tOurs;
                g_cost.rest[kk] += (tClient - tStart) + (tEnd - tChosen);
            }
        }

        void TellMinute()
        {
            const uint64_t now = GetTickCount64();
            if (!g_countSince)
                g_countSince = now;
            if (now - g_countSince < 60000)
                return;
            g_countSince = now;
            const Count c = g_count;
            g_count = {};
            if (!g_active || !c.draws)
                return;
            wxl::Log::Info("map lights: last minute: {} draws asked the world's scene for lights, {} kept a map light ({:.1f}%), {:.2f} "
                           "map lights kept per lit draw ({:.2f} offered per draw), {} draws at 4 lights; {} client point lights "
                           "kept, {} black client lights given up, {} client model lights left out; "
                           "lights chosen by what each gives the draw",
                           c.draws, c.lit, 100.0 * static_cast<double>(c.lit) / static_cast<double>(c.draws),
                           c.lit ? static_cast<double>(c.kept) / static_cast<double>(c.lit) : 0.0,
                           static_cast<double>(c.offered) / static_cast<double>(c.draws), c.full, c.clientKept, c.clientDark,
                           c.modelDropped);
            {
                std::string byKind;
                for (size_t k = 0; k < kKinds; ++k) {
                    if (!c.kindDraws[k])
                        continue;
                    char text[200];
                    std::snprintf(text, sizeof text, "%s%s %llu (%llu at 4 lights, %llu offered more than 4, %llu lights left out)",
                                  byKind.empty() ? "" : ", ", kKindName[k], static_cast<unsigned long long>(c.kindDraws[k]),
                                  static_cast<unsigned long long>(c.kindFull[k]), static_cast<unsigned long long>(c.kindOver[k]),
                                  static_cast<unsigned long long>(c.kindLeft[k]));
                    byKind += text;
                }
                wxl::Log::Info("map lights draws: last minute by kind: {}", byKind);
            }
            if (!g_options.probe)
                return;
            std::string kinds;
            for (size_t k = 0; k < kKinds; ++k)
            {
                if (!c.compared[k])
                    continue;
                kinds += (kinds.empty() ? "" : ", ") + std::string(kKindName[k]) + " " + std::to_string(c.changed[k]) + " of " +
                         std::to_string(c.compared[k]) + " (" + std::to_string(c.byModel[k]) + " with their client model lights changed)";
            }
            wxl::Log::Info("map lights probe: last minute: draws lit again with the same sphere the next frame whose lights changed: "
                           "{}; client model lights met in the draws' cells: {} of models animated this frame, {} of models not "
                           "animated (out of the view: the client leaves them out)",
                           kinds.empty() ? "none compared" : kinds, c.modelFresh, c.modelStale);
        }

        void __fastcall SetupLighting(void* model, void* edx)
        {
            ++g_modelDepth;
            g_setupLighting(model, edx);
            --g_modelDepth;
        }

        void __cdecl RenderGroups()
        {
            ++g_groupDepth;
            g_renderGroups();
            --g_groupDepth;
        }

        /// CMapRenderChunk::SetVertexShader: the lights SelectLights gives inside are a terrain chunk's (the probe's kind),
        /// then the program ours.
        void __cdecl SetVertexShader(void* renderChunk, int32_t layerCount, int32_t a3)
        {
            ++g_terrainDepth;
            g_setVertexShader(renderChunk, layerCount, a3);
            --g_terrainDepth;
            TerrainProgram(renderChunk);
        }
    }
}
