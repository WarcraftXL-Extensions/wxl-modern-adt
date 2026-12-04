// SPDX-License-Identifier: GPL-3.0-or-later
// The map lights of the world's scene (see MapLightScene.hpp): MapLightCost, the minute's processor time told part by part and what
// the keeping of the choices did.

#include "maplight/play/MapLightSceneShared.hpp"

#include "wxl/Log.hpp"

#include <intrin.h>

#include <cstdio>
#include <string>

namespace wxl_modern_adt::maplight
{
    using namespace detail;

    namespace
    {
        uint64_t g_costTsc = 0, g_costQpc = 0; ///< the minute's start on both clocks (the counter's rate)
        uint64_t g_terrainSince = 0;

        /// MapLightCost's lines: the minute's processor time a frame by part, the draws' lights by kind, and what the keeping
        /// of the choices did (or, off, would do).
        void TellCost(const TerrainCount& terrain, const Served& served)
        {
            const uint64_t tsc = __rdtsc(), qpc = Ticks();
            const Cost c = g_cost;
            g_cost = {};
            // The counter's rate over the minute, against QueryPerformanceCounter.
            const double micros = g_costTsc && tsc > g_costTsc ? Micros(qpc - g_costQpc) / static_cast<double>(tsc - g_costTsc) : 0.0;
            g_costTsc = tsc, g_costQpc = qpc;
            if (!g_active || !c.frames)
                return;
            const double frames = static_cast<double>(c.frames);
            const auto each = [&](const uint64_t (&v)[kKinds]) {
                uint64_t sum = 0;
                for (uint64_t x : v)
                    sum += x;
                return sum;
            };
            if (g_options.cost && micros > 0.0) {
                const double choice = micros * static_cast<double>(each(c.choice)) / 1000.0 / frames;
                const double rest = micros * static_cast<double>(each(c.rest)) / 1000.0 / frames;
                const double client = micros * static_cast<double>(each(c.client)) / 1000.0 / frames;
                const double ground = Micros(terrain.groundTicks) / 1000.0 / frames, inBox = Micros(terrain.inBoxTicks) / 1000.0 / frames;
                const double rows = Micros(terrain.rowsTicks) / 1000.0 / frames;
                const double service = Micros(served.ticks) / 1000.0 / frames;
                const double colours = micros * static_cast<double>(c.colours) / 1000.0 / frames;
                wxl::Log::Info("map lights cost: last minute, {} frames, ms a frame: {:.3f} ours in all: the draws' lights after the "
                               "client's CM2Scene::SelectLights {:.3f} (our choice {:.3f}, our counts and the rest {:.3f}), the "
                               "terrain's program {:.3f} (a chunk's ground box {:.3f}, its lights {:.3f}, their rows and the program "
                               "{:.3f}), wxl.maplight {:.4f}, the lights' colours {:.4f} (written on {} of the frames, the others unchanged); beside ours, "
                               "the client's SelectLights "
                               "below our hook {:.3f} (its own choice in its cells, any other detour's with it); the measure's own "
                               "time stamps are in these, 4 a draw (MapLightCost)",
                               c.frames, choice + rest + ground + inBox + rows + service + colours, choice + rest, choice, rest,
                               ground + inBox + rows, ground, inBox, rows, service, colours, c.colourFrames, client);
                std::string byKind;
                for (size_t k = 0; k < kKinds; ++k) {
                    if (!c.calls[k])
                        continue;
                    const double calls = static_cast<double>(c.calls[k]);
                    char text[240];
                    std::snprintf(text, sizeof text, "%s%s %.1f calls, %.2f / %.2f / %.2f us (%.3f ms a frame ours)", byKind.empty() ? "" : "; ",
                                  kKindName[k], calls / frames, micros * static_cast<double>(c.client[k]) / calls,
                                  micros * static_cast<double>(c.choice[k]) / calls, micros * static_cast<double>(c.rest[k]) / calls,
                                  micros * static_cast<double>(c.choice[k] + c.rest[k]) / 1000.0 / frames);
                    byKind += text;
                }
                wxl::Log::Info("map lights cost: the draws' lights by kind, a frame: calls, us a call (the client's SelectLights / our "
                               "choice / our counts and the rest): {}",
                               byKind.empty() ? "none" : byKind);
            }
            if (!(g_options.choiceKeep || g_options.cost))
                return;
            const uint64_t alone = each(c.alone), found = each(c.found), withClient = each(c.withClient);
            std::string kinds;
            for (size_t k = 0; k < kKinds; ++k) {
                if (!c.alone[k])
                    continue;
                kinds += (kinds.empty() ? "" : ", ") + std::string(kKindName[k]) + " " + std::to_string(c.found[k]) + " of " +
                         std::to_string(c.alone[k]);
            }
            const uint64_t replaced = g_choices.TakeReplaced();
            if (g_options.choiceKeep)
                wxl::Log::Info("map lights cost: MapLightChoiceKeep on: last minute {} draws given the choice kept for their sphere "
                               "without choosing, {} chosen (a sphere not kept yet, or kept under other lights or another scale), "
                               "{} with a client light left chosen as before (never kept); of the kept ones {} chosen again to "
                               "compare (one in {}): {} differing; kept of those that can be, by kind: {}; {} kept choices pushed "
                               "out by another's ({} places), the lights or their scale changed {} times",
                               c.given, alone - found, withClient, c.checked, kCheckEvery, c.differing, kinds.empty() ? "none" : kinds,
                               replaced, ChoiceTable::kBuckets * ChoiceTable::kWays, c.stamps);
            else
                wxl::Log::Info("map lights cost: MapLightChoiceKeep off: every draw's lights chosen again; what keeping would do: of "
                               "{} choices among the map lights alone (no client light left in the draw: what can be kept), {} had "
                               "the very sphere of a choice kept under the same lights and scale ({:.1f}%), {} of them the same "
                               "lights, distances and count, {} differing; by kind: {}; {} choices with a client light left (never "
                               "kept); {} kept choices pushed out by another's ({} places), the lights or their scale changed {} "
                               "times",
                               alone, found, alone ? 100.0 * static_cast<double>(found) / static_cast<double>(alone) : 0.0,
                               c.checked - c.differing, c.differing, kinds.empty() ? "none" : kinds, withClient, replaced,
                               ChoiceTable::kBuckets * ChoiceTable::kWays, c.stamps);
        }
    }

    namespace detail
    {
        Cost g_cost;

        void TellTerrainMinute()
        {
            const uint64_t now = GetTickCount64();
            if (!g_terrainSince) {
                g_terrainSince = now;
                g_costTsc = __rdtsc(), g_costQpc = Ticks();
                g_cost = {};
            }
            if (now - g_terrainSince < 60000)
                return;
            g_terrainSince = now;
            const TerrainCount c = g_terrain;
            g_terrain = {};
            const Served served = g_served;
            g_served = {};
            const Cost kept = g_cost; // before TellCost empties it: the terrain's keeping is told with its time below
            TellCost(c, served);
            if (served.calls)
                wxl::Log::Info("map lights service: last minute: wxl.maplight asked {} times, {:.2f} lights given a call, {} calls with "
                               "more reaching than asked; {:.2f} us a call on average, at most {:.1f} ({:.1f} ms in the minute)",
                               served.calls, static_cast<double>(served.lights) / static_cast<double>(served.calls), served.truncated,
                               Micros(served.ticks) / static_cast<double>(served.calls), Micros(served.worst), Micros(served.ticks) / 1000.0);
            if (!c.chunks && !c.noLights && !c.otherProgram && !c.refused && !c.noHeights)
                return;
            wxl::Log::Info("map lights terrain: last minute: {} chunk draws by TerrainLightsVertex (MapLightTerrainVS), lights a chunk: "
                           "{:.2f} on average, {} at most ({} chunks past {}, their weakest left out); left to the client's program "
                           "(3 lights): {} without map lights (none on the map, or MapLights off), {} with another program bound, {} "
                           "ours refused; lights chosen by the chunks' ground box (heights): {} draws whose client sphere rose over 30 "
                           "yards above it (doodads' tops), {} without heights (the sphere used); {} chunks' 4 lights left unchosen "
                           "(MapLightTerrainSkipChoice: TerrainLightsVertex never reads them)",
                           c.chunks, c.chunks ? static_cast<double>(c.lights) / static_cast<double>(c.chunks) : 0.0, c.maxLights,
                           c.truncated, kTerrainMaxLights, c.noLights, c.otherProgram, c.refused, c.raised, c.noHeights, g_choiceSkipped);
            g_choiceSkipped = 0;
            if (c.chunks)
                wxl::Log::Info("map lights terrain: the processor time of a chunk drawn by TerrainLightsVertex: {:.2f} us on average "
                               "(its ground box {:.2f}, its lights {:.2f}, their rows and the program {:.2f}), at most {:.1f}; {:.1f} ms in "
                               "the minute; MapLightTerrainKeep {}: {} chunks given the ground and lights kept for their square, {} "
                               "worked out and kept, {} reached by more lights than the program reads worked out each time (never "
                               "kept), {} kept ones worked out again to compare (one in {}): {} differing",
                               Micros(c.groundTicks + c.inBoxTicks + c.rowsTicks) / static_cast<double>(c.chunks),
                               Micros(c.groundTicks) / static_cast<double>(c.chunks), Micros(c.inBoxTicks) / static_cast<double>(c.chunks),
                               Micros(c.rowsTicks) / static_cast<double>(c.chunks), Micros(c.worst),
                               Micros(c.groundTicks + c.inBoxTicks + c.rowsTicks) / 1000.0, g_options.terrainKeep ? "on" : "off",
                               kept.groundGiven, kept.groundMade, kept.groundPast, kept.groundChecked, kCheckEvery, kept.groundDiffering);
        }
    }
}
