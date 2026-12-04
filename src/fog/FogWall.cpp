// SPDX-License-Identifier: GPL-3.0-or-later
// The fog wall at the frontier of a map's playable area (see FogWall.hpp).

#include "fog/FogWall.hpp"

#include "draw/OwnPrograms.hpp"
#include "fog/FogWallDevice.hpp"
#include "fog/FogWallFrontier.hpp"
#include "fog/FogWallShape.hpp"
#include "fog/FogStyleFile.hpp"
#include "fog/FogStyles.hpp"
#include "fog/VolumetricFog.hpp"
#include "maplight/play/MapLightScene.hpp"

#include "api/GxNative.hpp"

#include "wxl/Log.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace wxl_modern_adt::fog::wall
{
    namespace
    {
        bool g_on = true;
        int g_debug = 0;
        Params g_params;
        /// The centre pixel read back before and after the pass (a trace): at a map's first draw, then once a minute while the
        /// camera is in the wall's band or past it.
        bool g_probeDue = true;
        bool g_probeFirst = true;

        /// The veil (RetailFogWallVeil): after the camera jumps out of the wall's thick part (the server's teleport back), the
        /// whole screen stays the fog's colour for kVeilHold ms, then clears over g_veilMs (a smoothstep). Every number is a chosen value (not taken from the client's data).
        int g_veilMs = 1500;
        constexpr uint64_t kVeilHold = 250;
        /// A jump: the camera moved more than this many yards from one frame to the next.
        constexpr float kJumpYards = 100.0f;
        bool g_lastValid = false;
        float g_last[3] = {};
        float g_lastInside = 0.0f;
        uint64_t g_veilStart = 0;
        uint32_t g_veils = 0;

        float VeilNow(uint64_t now)
        {
            if (!g_veilStart || g_veilMs <= 0)
                return 0.0f;
            const uint64_t since = now - g_veilStart;
            if (since < kVeilHold)
                return 1.0f;
            const float x = std::clamp(static_cast<float>(since - kVeilHold) / static_cast<float>(g_veilMs), 0.0f, 1.0f);
            if (x >= 1.0f) {
                g_veilStart = 0;
                return 0.0f;
            }
            return 1.0f - x * x * (3.0f - 2.0f * x);
        }

        device::FogWallDevice g_gpu;

        /// The map whose frontier is made (-1: none yet), its shape, its field and the field's texels.
        int32_t g_map = -1;
        Shape g_shape;
        Field g_field;
        std::vector<uint16_t> g_texels;
        uint32_t g_version = 0;
        std::string g_source;

        /// The server's boundary file's name (map_boundary.json of its map-boundary tool, copied beside the DLL as it is).
        constexpr const char* kBoundaryFile = "map_boundary.json";

        /// The server's boundary file beside this extension's DLL (FogWallFrontier.hpp), read again at each new map.
        std::string BoundaryPath()
        {
            HMODULE module = nullptr;
            char path[MAX_PATH] = {};
            if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                    reinterpret_cast<LPCSTR>(&BoundaryPath), &module) ||
                !GetModuleFileNameA(module, path, MAX_PATH))
                return kBoundaryFile;
            std::string dir = path;
            const size_t slash = dir.find_last_of("\\/");
            return (slash == std::string::npos ? std::string() : dir.substr(0, slash + 1)) + kBoundaryFile;
        }

        /// The map's frontier from the file, and what it was made from for the log; empty: the map has none.
        Shape ShapeOf(int32_t mapId, std::string& source)
        {
            source.clear();
            const std::string path = BoundaryPath();
            std::FILE* file = std::fopen(path.c_str(), "rb");
            if (!file) {
                static bool s_told = false;
                if (!s_told) {
                    s_told = true;
                    wxl::Log::Info("fog wall: no boundary file ({}): no map has a frontier, no wall", path);
                }
                return {};
            }
            std::string text;
            char buffer[4096];
            for (size_t n; (n = std::fread(buffer, 1, sizeof buffer, file)) > 0;)
                text.append(buffer, n);
            std::fclose(file);
            std::vector<MapFrontier> maps;
            std::string error;
            if (!ParseBoundary(text, maps, error)) {
                wxl::Log::Warn("fog wall: the boundary file {} is refused ({}): no wall", path, error);
                return {};
            }
            for (const MapFrontier& m : maps) {
                if (m.mapId != mapId)
                    continue;
                source = path + ":";
                char line[200];
                for (const MapFrontier::Note& n : m.notes) {
                    std::snprintf(line, sizeof line, " shape %d (light %u, fade radius %.1f indicative, teleport margin %.1f)", n.id, n.sourceLight,
                                  n.fadeRadius, n.teleportMargin);
                    source += line;
                }
                for (const Circle& c : m.shape.circles) {
                    std::snprintf(line, sizeof line, "; a circle at (%.1f, %.1f) of radius %.1f", c.x, c.y, c.radius);
                    source += line;
                }
                for (const Polygon& p : m.shape.polygons) {
                    std::snprintf(line, sizeof line, "; a polygon of %zu points", p.points.size());
                    source += line;
                }
                return m.shape;
            }
            return {};
        }

        void MakeFrontier(int32_t mapId)
        {
            g_map = mapId;
            g_shape = ShapeOf(mapId, g_source);
            g_field = Bake(g_shape, g_params.inside + g_params.reach + 64.0f, 8.0f, 1024);
            g_texels.resize(g_field.values.size());
            for (size_t i = 0; i < g_texels.size(); ++i)
                g_texels[i] = Encode(g_field.values[i]);
            ++g_version;
            g_probeDue = true;
            g_probeFirst = true;
            g_lastValid = false;
            g_veilStart = 0;
            if (g_field.Empty()) {
                if (!g_source.empty())
                    wxl::Log::Info("fog wall: map {}: {}; no frontier made: no wall", mapId, g_source);
                return;
            }
            wxl::Log::Info("fog wall: map {}: frontier {}; {} circles, {} polygons; field {} x {} samples of {:.1f} yards from ({:.0f}, {:.0f}); the "
                           "fog from {:.0f} yards inside to whole {:.0f} yards past it, {:.3f} a yard, whole up to {:.0f} yards above the sea's "
                           "level {:.0f} and gone {:.0f} higher, marched {:.0f} yards at most in {} steps; drawn after the world (the water and the "
                           "transparent things fogged as the scene behind them); every number is a chosen value",
                           mapId, g_source, g_shape.circles.size(), g_shape.polygons.size(), g_field.width, g_field.height, g_field.step,
                           g_field.x0, g_field.y0, g_params.inside, g_params.outside, g_params.density, g_params.fullHeight,
                           g_params.seaLevel, g_params.fadeHeight, g_params.reach, kMaxSteps);
        }

        /// The minute's tally.
        struct Tally
        {
            uint32_t frames = 0, drawn = 0, deep = 0, underwater = 0, failed = 0, held = 0;
            float nearest = 3.4e38f, farthest = -3.4e38f;
            double cpu = 0.0, cpuWorst = 0.0;
            uint32_t timed = 0;
            double gpu = 0.0, gpuWorst = 0.0;
            uint64_t since = 0;
            const char* error = "";
        };
        Tally g_tally;

        double Now()
        {
            LARGE_INTEGER c, f;
            QueryPerformanceCounter(&c);
            QueryPerformanceFrequency(&f);
            return static_cast<double>(c.QuadPart) * 1000.0 / static_cast<double>(f.QuadPart);
        }

        /// What the wall leaves of the scene looking from the camera straight out, level, toward the frontier's nearest point.
        std::string LookOut(const float (&camera)[3])
        {
            const float e = g_field.step;
            const float gx = g_field.At(camera[0] + e, camera[1]) - g_field.At(camera[0] - e, camera[1]);
            const float gy = g_field.At(camera[0], camera[1] + e) - g_field.At(camera[0], camera[1] - e);
            const float len = std::sqrt(gx * gx + gy * gy);
            if (!(len > 1.0e-6f))
                return "no direction out";
            const float dir[3] = {-gx / len, -gy / len, 0.0f};
            std::string out;
            char text[64];
            for (float at : {50.0f, 200.0f, 1000.0f}) {
                const March m = MarchRay(g_field, g_params, camera, dir, at, 0.5f);
                std::snprintf(text, sizeof text, "%s%.0f%% at %.0f yd", out.empty() ? "" : ", ", 100.0 * std::exp(-m.depth), at);
                out += text;
            }
            return out;
        }

        void TellMinute(const float (&camera)[3])
        {
            const uint64_t now = GetTickCount64();
            if (!g_tally.since)
                g_tally.since = now;
            if (now - g_tally.since < 60000)
                return;
            const Tally& t = g_tally;
            if (t.frames && !g_field.Empty()) {
                const float here = g_field.At(camera[0], camera[1]);
                wxl::Log::Info("fog wall: the last minute: map {}: {} frames, {} drawn, {} with the camera too deep inside to see it (more than {:.0f} "
                               "yards), {} under a liquid, {} failed ({}); the camera {:.0f} to {:.0f} yards inside the frontier (negative: past "
                               "it); the pass's processor time {:.3f} ms a frame drawn on average (at most {:.3f}); its GPU time {:.3f} ms on "
                               "average over {} timed frames (at most {:.3f}); the height fog held the last light state in {} frames; now {:.0f} "
                               "yards inside, looking straight out the wall leaves {}; {} veils after a jump out of the wall",
                               g_map, t.frames, t.drawn, t.deep, g_params.inside + g_params.reach, t.underwater, t.failed, t.error,
                               t.nearest < 3.0e38f ? t.nearest : 0.0f, t.farthest > -3.0e38f ? t.farthest : 0.0f, t.drawn ? t.cpu / t.drawn : 0.0,
                               t.cpuWorst, t.timed ? t.gpu / t.timed : 0.0, t.timed, t.gpuWorst, t.held, here, LookOut(camera), g_veils);
            }
            g_tally = Tally{};
            g_tally.since = now;
            g_probeDue = true;
        }
    }

    void Configure(bool on, int inside, int debug, int veilMs)
    {
        veilMs = std::clamp(veilMs, 0, 10000);
        if (veilMs != g_veilMs)
            wxl::Log::Info("fog wall: RetailFogWallVeil {} ms (the screen held in the fog's colour {} ms after a jump out of the wall, then "
                           "cleared over this; 0: no veil)", veilMs, kVeilHold);
        g_veilMs = veilMs;
        if (debug != g_debug)
            wxl::Log::Info("fog wall: RetailFogWallDebug {} ({})", debug, debug ? "the pass's whole cover in magenta" : "the wall as drawn");
        g_debug = debug;
        g_probeDue = true;
        const float want = static_cast<float>(std::clamp(inside, 25, 1000));
        if (on != g_on || want != g_params.inside)
            wxl::Log::Info("fog wall: RetailFogWall {}, the fog from {:.0f} yards inside the frontier (RetailFogWallInside)", on ? "on" : "off", want);
        g_on = on;
        if (want != g_params.inside) {
            g_params.inside = want;
            g_map = -1;   // the field's margin follows: made again at the next frame
        }
    }

    void Draw(const Frame& f)
    {
        if (!draw::programs::kBuilt || !g_on || !f.device || !f.depth || f.mapId < 0)
            return;
        if (f.mapId != g_map)
            MakeFrontier(f.mapId);
        if (g_field.Empty())
            return;
        Tally& t = g_tally;
        ++t.frames;
        t.held += f.held ? 1u : 0u;
        const float here = g_field.At(f.camera[0], f.camera[1]);
        t.nearest = std::min(t.nearest, here);
        t.farthest = std::max(t.farthest, here);
        // A jump of the camera out of the wall's thick part (a quarter of its band inside the frontier, or past it): the veil.
        const uint64_t now = GetTickCount64();
        if (g_lastValid) {
            const float dx = f.camera[0] - g_last[0], dy = f.camera[1] - g_last[1], dz = f.camera[2] - g_last[2];
            const float jump = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (jump > kJumpYards && g_lastInside < g_params.inside * 0.25f && g_veilMs > 0) {
                g_veilStart = now;
                ++g_veils;
                wxl::Log::Info("fog wall: the camera jumped {:.0f} yards, from {:.0f} to {:.0f} yards inside the frontier (the server's send "
                               "back): the veil, the fog's colour over the whole screen for {} ms, then cleared over {} ms (RetailFogWallVeil; chosen values)",
                               jump, g_lastInside, here, kVeilHold, g_veilMs);
            }
        }
        g_lastValid = true;
        std::memcpy(g_last, f.camera, sizeof g_last);
        g_lastInside = here;
        const float veil = VeilNow(now);
        if (!Reaches(g_params, here) && veil <= 0.0f) {
            ++t.deep;
            TellMinute(f.camera);
            return;
        }
        if (f.underwater && veil <= 0.0f) {
            ++t.underwater;
            TellMinute(f.camera);
            return;
        }

        device::WallPass pass;
        auto row = [&](int r, float a, float b, float c, float d) {
            pass.rows[r][0] = a, pass.rows[r][1] = b, pass.rows[r][2] = c, pass.rows[r][3] = d;
        };
        if (f.record)
            std::memcpy(&pass.rows[0][0], f.record->f, sizeof f.record->f);
        std::memcpy(pass.rows[14], f.depthRange, sizeof f.depthRange);
        std::memcpy(pass.rows[15], f.lens, sizeof f.lens);
        std::memcpy(pass.rows[16], f.window, sizeof f.window);
        std::memcpy(pass.rows[17], f.toWorld, sizeof f.toWorld);
        row(20, f.camera[0], f.camera[1], f.camera[2], g_params.seaLevel);
        row(21, g_field.x0, g_field.y0, 1.0f / g_field.step, 1.0f / g_field.step);
        row(22, 1.0f / static_cast<float>(g_field.width), 1.0f / static_cast<float>(g_field.height), 2.0f * kSpan, -kSpan);
        row(23, g_params.inside, g_params.outside, g_params.density, g_params.reach);
        row(24, g_params.fullHeight, g_params.fadeHeight, LeastStep(g_params), f.record ? 1.0f : 0.0f);
        row(25, f.plain[0], f.plain[1], f.plain[2], 1.0f);
        row(26, 0.0f, g_debug ? 1.0f : 0.0f, 0.0f, 0.0f);
        row(27, veil, 0.0f, 0.0f, 0.0f);

        double gpu = 0.0;
        if (g_gpu.GpuTime(gpu)) {
            ++t.timed;
            t.gpu += gpu;
            t.gpuWorst = std::max(t.gpuWorst, gpu);
        }
        // The trace: the centre pixel of the bound target before and after the pass (the GPU waited for twice, once a minute).
        const bool probe = g_probeDue && f.width && f.height && (g_probeFirst || here < g_params.inside);
        float before[3] = {}, after[3] = {};
        bool backBefore = false, backAfter = false, readBefore = false, readAfter = false;
        const UINT px = f.width / 2, py = f.height / 2;
        if (probe)
            readBefore = g_gpu.Probe(f.device, px, py, before, backBefore);
        const double start = Now();
        const char* error = "";
        const bool ok = g_gpu.Draw(f.device, f.depth, pass, g_texels, g_field.width, g_field.height, g_version, (t.frames % 16) == 0, &error);
        const double spent = Now() - start;
        if (probe) {
            g_probeDue = false;
            g_probeFirst = false;
            readAfter = g_gpu.Probe(f.device, px, py, after, backAfter);
            float numbers[3] = {};
            const bool marched = ok && g_gpu.ProbeMarch(f.device, f.depth, pass, px, py, numbers);
            if (marched)
                wxl::Log::Info("fog wall: probe of the march at the pixel ({}, {}) on the GPU: the scene's view depth {} yards, the ray's end {:.0f} yards, "
                               "the wall's opacity {:.3f} (8 bits each); the rows to world it marched with ({:.3f} {:.3f} {:.3f}) ({:.3f} {:.3f} {:.3f}) "
                               "({:.3f} {:.3f} {:.3f}); the camera ({:.1f}, {:.1f}, {:.1f})",
                               px, py, numbers[0] >= 0.999f ? std::string("the sky (or 1000 and more)") : std::to_string(static_cast<int>(numbers[0] * 1000.0f)),
                               numbers[1] * 1200.0f, numbers[2], f.toWorld[0][0], f.toWorld[0][1], f.toWorld[0][2], f.toWorld[1][0],
                               f.toWorld[1][1], f.toWorld[1][2], f.toWorld[2][0], f.toWorld[2][1], f.toWorld[2][2], f.camera[0], f.camera[1], f.camera[2]);
            wxl::Log::Info("fog wall: probe of the bound target's pixel ({}, {}) of {}x{} ({}the swap chain's back buffer): before the pass {} "
                           "({:.3f} {:.3f} {:.3f}), after it {} ({:.3f} {:.3f} {:.3f}); drawn {}; the camera {:.0f} yards inside; colour {} ({:.3f} "
                           "{:.3f} {:.3f}); debug view {}; the device's viewport before the pass {},{} {}x{} (depth {:.2f}..{:.2f}), the pass draws the whole target; "
                           "the veil {:.2f}",
                           px, py, f.width, f.height, backBefore ? "" : "not ", readBefore ? "read" : "not read", before[0], before[1], before[2],
                           readAfter ? "read" : "not read", after[0], after[1], after[2], ok ? "yes" : error, here,
                           f.record ? "the height fog's record" : "the client's fog colour", f.plain[0], f.plain[1], f.plain[2], g_debug,
                           g_gpu.LastViewport().X, g_gpu.LastViewport().Y, g_gpu.LastViewport().Width, g_gpu.LastViewport().Height,
                           g_gpu.LastViewport().MinZ, g_gpu.LastViewport().MaxZ, veil);
        }
        if (ok) {
            ++t.drawn;
            t.cpu += spent;
            t.cpuWorst = std::max(t.cpuWorst, spent);
        } else {
            ++t.failed;
            t.error = error;
        }
        TellMinute(f.camera);
    }

    // --- The native wall ---

    namespace
    {
        int g_nativeMode = 1;
        /// The frame before's camera and world-to-view rows (the volume's history), and whether they are this map's.
        bool g_beforeValid = false;
        float g_beforeCamera[3] = {};
        float g_beforeToView[3][4] = {};
        int g_beforeMode = -1;
        uint32_t g_nativeFrames = 0;
        uint64_t g_clockStart = 0;
        /// A camera that moved this far since the frame before starts the volume's history again (a teleport); a chosen value.
        constexpr float kHistoryJump = 30.0f;
        /// How much of the frame before each froxel keeps; a chosen value.
        constexpr float kHistory = 0.9f;

        struct NativeTally
        {
            uint32_t frames = 0, written = 0, deep = 0, underwater = 0, refused = 0, history = 0;
            float nearest = 3.4e38f, farthest = -3.4e38f;
            /// The other sources: frames that had some, written, their sums and most, left out, most rows.
            uint32_t sourceFrames = 0, sourceWritten = 0, vfogSum = 0, liquidSum = 0, vfogMost = 0, liquidMost = 0, sourcesLeft = 0, rowsMost = 0;
            uint64_t since = 0;
            std::string why;
        };
        NativeTally g_nativeTally;
        bool g_nativeTold = false;
        int32_t g_sourcesToldMap = -1;
        uint32_t g_lastRefusal = 0;

        /// The volumetric fog's passes written now through `gx` (fog/VolumetricFog.hpp Describe): each one's result in `results` and the first refusal's reason in
        /// `why`; a pass not written leaves the ones after it out (they read what it writes). True when all were written.
        bool WritePasses(const GxNative& gx, const volumetric::Params& params, const volumetric::Grid& grid, bool odd, uint32_t (&results)[4],
                         std::string& why)
        {
            volumetric::Pass passes[4];
            const uint32_t count = volumetric::Describe(grid, odd, passes);
            for (uint32_t& r : results)
                r = WXL_GXNATIVE_INVALID;
            why.clear();
            volumetric::Params integrateParams;  // vfog_integrate's block with nearest _lgt.wdt lamps packed at rows 43..
            for (uint32_t i = 0; i < count; ++i) {
                const void* bytes = passes[i].params ? static_cast<const void*>(params.rows) : nullptr;
                uint32_t size = passes[i].params ? params.Bytes() : 0u;
                WXL_GxNativeInput inputs[4];
                std::memcpy(inputs, passes[i].inputs, sizeof inputs);
                uint32_t inputCount = passes[i].inputCount;
                const bool integrate = std::strcmp(passes[i].name, volumetric::kPrograms[2]) == 0;
                uint32_t passFlags = passes[i].flags;
                if (integrate) {
                    const bool sharedLights = (gx.ApiVersion() >= 4) && maplight::SharedLightsActive(gx);
                    if (sharedLights) {
                        // Version 4: read shared per-frame lights from NativeFrame::lights BDA; send only the 43 fixed rows (688 B).
                        std::memcpy(integrateParams.rows, params.rows, volumetric::kFixedRows * sizeof(params.rows[0]));
                        integrateParams.rows[40][3] = -1.0f;
                        integrateParams.count = volumetric::kFixedRows;
                        bytes = integrateParams.rows;
                        size = integrateParams.Bytes();
                        passFlags |= WXL_GXNATIVE_READS_LIGHTS;
                    } else {
                        // Legacy v2/v3 fallback: pack up to 52 nearest active _lgt.wdt map lights (points + spots) into params.
                        constexpr uint32_t kMaxFroxelLamps = (volumetric::kMaxRows - volumetric::kFixedRows) / 4u;
                        maplight::WorldLampRows lamps[kMaxFroxelLamps];
                        const uint32_t lampCount = maplight::NearestWorldLamps(params.rows[20], 210.0f, lamps, kMaxFroxelLamps);
                        if (lampCount > 0u) {
                            std::memcpy(integrateParams.rows, params.rows, volumetric::kFixedRows * sizeof(params.rows[0]));
                            integrateParams.rows[40][3] = static_cast<float>(lampCount);
                            for (uint32_t k = 0; k < lampCount; ++k) {
                                std::memcpy(integrateParams.rows[volumetric::kFixedRows + k * 4u], lamps[k].rows, sizeof(lamps[k].rows));
                            }
                            integrateParams.count = volumetric::kFixedRows + lampCount * 4u;
                            bytes = integrateParams.rows;
                            size = integrateParams.Bytes();
                        }
                    }
                }
                WXL_GxNativePass pass = GxNative::Make(passes[i].name, bytes, size);
                pass.flags = passFlags;
                std::memcpy(pass.rect, passes[i].rect, sizeof pass.rect);
                pass.inputCount = inputCount;
                pass.inputs = inputs;
                results[i] = gx.Pass(pass);
                if (results[i] != WXL_GXNATIVE_OK) {
                    const char* e = gx.LastError();
                    why = std::string(passes[i].name) + ": " + (e && *e ? e : "no reason given");
                    return false;
                }
            }
            return true;
        }

        void TellNativeMinute(float here, int32_t mapId)
        {
            const uint64_t now = GetTickCount64();
            if (!g_nativeTally.since)
                g_nativeTally.since = now;
            if (now - g_nativeTally.since < 60000)
                return;
            const NativeTally& t = g_nativeTally;
            if (t.frames)
                wxl::Log::Info("fog wall (native): the last minute: map {}: {} frames, {} written as the volumetric fog's four passes ({}), {} "
                               "with the camera too deep inside to see it, {} under a liquid, {} refused{}; the camera {:.0f} to {:.0f} yards "
                               "inside the frontier, now {:.0f}; {} frames with the frame before kept; style {}; the passes' GPU time in the "
                               "renderer's log (\"by program: wxl-modern-adt/vfog_...\")",
                               g_map, t.frames, t.written, g_nativeMode == 2 ? "plain and unlit" : "volumetric", t.deep, t.underwater, t.refused,
                               t.why.empty() ? std::string() : " (" + t.why + ")", t.nearest < 3.0e38f ? t.nearest : 0.0f,
                               t.farthest > -3.0e38f ? t.farthest : 0.0f, here, t.history, styles::Current());
            if (t.sourceFrames)
                wxl::Log::Info("volumetric fog (native): the last minute: map {}: {} frames with VFOG or liquid fog volumes near the camera, {} "
                               "written; {:.2f} VFOG and {:.2f} liquid fogs a frame (at most {} and {}), {} left out (no room), at most {} rows of "
                               "parameters; {} frames with the frame before kept (the wall's and theirs); the passes' GPU time in the renderer's log",
                               mapId, t.sourceFrames, t.sourceWritten, t.sourceWritten ? static_cast<double>(t.vfogSum) / t.sourceWritten : 0.0,
                               t.sourceWritten ? static_cast<double>(t.liquidSum) / t.sourceWritten : 0.0, t.vfogMost, t.liquidMost, t.sourcesLeft,
                               t.rowsMost, t.history);
            g_nativeTally = NativeTally{};
            g_nativeTally.since = now;
        }
    }

    void ConfigureNative(int mode)
    {
        mode = std::clamp(mode, 0, 2);
        if (mode != g_nativeMode)
            wxl::Log::Info("fog wall: RetailFogWallNative {} ({} under a renderer of the GX stream)", mode,
                           mode == 0 ? "no wall" : mode == 1 ? "the volumetric wall" : "the volumetric wall plain and unlit (the Direct3D 9 look)");
        g_nativeMode = mode;
    }

    int NativeMode() { return g_nativeMode; }

    void DrawNative(const NativeFrame& f, const volumetric::Sources* sources)
    {
        if (!f.gx || f.mapId < 0)
            return;
        // The other sources: the map's VFOG and liquid fog volumes near the camera, whatever the wall does.
        const bool others = sources && sources->mode > 0 && sources->Count() > 0;
        const bool wallOn = g_on && g_nativeMode;
        if (wallOn && f.mapId != g_map) {
            MakeFrontier(f.mapId);
            g_beforeValid = false;
        }
        const bool frontier = wallOn && !g_field.Empty();
        NativeTally& t = g_nativeTally;
        const uint64_t now = GetTickCount64();
        float jump = 0.0f, here = 0.0f, veil = 0.0f;
        if (g_lastValid) {
            const float dx = f.camera[0] - g_last[0], dy = f.camera[1] - g_last[1], dz = f.camera[2] - g_last[2];
            jump = std::sqrt(dx * dx + dy * dy + dz * dz);
        }
        bool wallNow = false;
        if (frontier) {
            ++t.frames;
            here = g_field.At(f.camera[0], f.camera[1]);
            t.nearest = std::min(t.nearest, here);
            t.farthest = std::max(t.farthest, here);
            // The veil after a jump out of the wall's thick part, as the Direct3D 9 wall.
            if (g_lastValid && jump > kJumpYards && g_lastInside < g_params.inside * 0.25f && g_veilMs > 0) {
                g_veilStart = now;
                ++g_veils;
                wxl::Log::Info("fog wall (native): the camera jumped {:.0f} yards, from {:.0f} to {:.0f} yards inside the frontier (the server's "
                               "send back): the veil, {} ms then cleared over {} ms (RetailFogWallVeil; chosen values)",
                               jump, g_lastInside, here, kVeilHold, g_veilMs);
            }
            g_lastInside = here;
            veil = VeilNow(now);
            if (!Reaches(g_params, here) && veil <= 0.0f)
                ++t.deep;
            else if (f.underwater && veil <= 0.0f)
                ++t.underwater;
            else
                wallNow = true;
        }
        g_lastValid = true;
        std::memcpy(g_last, f.camera, sizeof g_last);
        if (others)
            ++t.sourceFrames;
        if (!wallNow && !others) {
            g_beforeValid = false;
            TellNativeMinute(here, f.mapId);
            return;
        }

        // The look: the wall's numbers, the style's wall members over them; mode 2 plain and unlit; no wall this frame: its
        // density 0 and no frontier (the other sources alone).
        const styles::Style& style = styles::Shown();
        volumetric::Look look;
        look.inside = g_params.inside;
        look.outside = g_params.outside;
        look.density = wallNow ? g_params.density * style.wallDensity : 0.0f;
        look.seaLevel = g_params.seaLevel;
        look.fullHeight = g_params.fullHeight * style.wallHeight;
        look.fadeHeight = g_params.fadeHeight * style.wallFadeHeight;
        look.heightWave = g_nativeMode == 2 ? 0.0f : style.wallHeightWave;
        look.noise = g_nativeMode == 2 ? 0.0f : style.wallNoise;
        look.noiseScale = style.wallNoiseScale;
        look.detail = style.wallDetail;
        std::memcpy(look.wind, style.wallWind, sizeof look.wind);
        look.light = g_nativeMode == 2 ? 0.0f : style.wallLight;
        look.anisotropy = style.wallAnisotropy;
        std::memcpy(look.colour, style.wallColour, sizeof look.colour);
        look.colourMix = style.wallColourMix;
        std::memcpy(look.topColour, style.wallTopColour, sizeof look.topColour);
        look.topColourMix = style.wallTopColourMix;
        look.scatter = g_nativeMode == 2 ? 0.0f : style.wallScatter;

        volumetric::View v;
        std::memcpy(v.depthRange, f.depthRange, sizeof v.depthRange);
        v.lens[0] = f.lens[0], v.lens[1] = f.lens[1];
        v.targetSize[0] = static_cast<float>(f.width), v.targetSize[1] = static_cast<float>(f.height);
        std::memcpy(v.window, f.window, sizeof v.window);
        std::memcpy(v.toWorld, f.toWorld, sizeof v.toWorld);
        std::memcpy(v.camera, f.camera, sizeof v.camera);
        if (!g_clockStart)
            g_clockStart = now;
        // Continuous clock without a 3600 s wrap: avoids an hourly jump in the wall's multi-octave noise.
        v.seconds = static_cast<float>(now - g_clockStart) / 1000.0f;
        // The slices' jitter: a Halton (base 2) sequence over 8 frames (a chosen sequence).
        static constexpr float kJitter[8] = {0.5f, 0.25f, 0.75f, 0.125f, 0.625f, 0.375f, 0.875f, 0.0625f};
        v.jitter = kJitter[g_nativeFrames % 8];
        v.record = f.record;
        std::memcpy(v.plain, f.plain, sizeof v.plain);
        std::memcpy(v.sunColour, f.sunColour, sizeof v.sunColour);
        v.veil = wallNow ? veil : 0.0f;
        v.debug = g_debug;
        // The history is kept while the frame is made of the same sources in the same modes.
        const int key = (wallNow ? g_nativeMode : 0) * 64 + (others ? sources->mode : 0) * 8;
        const bool history = g_beforeValid && jump < kHistoryJump && g_beforeMode == key;
        if (history) {
            std::memcpy(v.beforeCamera, g_beforeCamera, sizeof v.beforeCamera);
            std::memcpy(v.beforeToView, g_beforeToView, sizeof v.beforeToView);
            v.history = kHistory;
            ++t.history;
        }
        const uint32_t vw = static_cast<uint32_t>(std::max(1.0f, f.width * f.viewportWidth));
        const uint32_t vh = static_cast<uint32_t>(std::max(1.0f, f.height * f.viewportHeight));
        const volumetric::Grid grid = volumetric::GridFor(vw, vh);
        uint32_t left = 0, sourcesLeft = 0;
        static const Shape kNoFrontier;
        const volumetric::Params params =
            volumetric::Make(v, look, wallNow ? g_shape : kNoFrontier, grid, left, others ? sources : nullptr, &sourcesLeft);
        uint32_t results[4];
        std::string why;
        const bool ok = WritePasses(*f.gx, params, grid, (g_nativeFrames & 1u) != 0, results, why);
        ++g_nativeFrames;
        g_beforeValid = ok;
        g_beforeMode = key;
        std::memcpy(g_beforeCamera, f.camera, sizeof g_beforeCamera);
        std::memcpy(g_beforeToView, f.toView, sizeof g_beforeToView);
        if (!ok) {
            ++t.refused;
            t.why = why;
            uint32_t code = 0;
            for (uint32_t r : results)
                code = code ? code : (r != WXL_GXNATIVE_OK ? r : 0u);
            if (code != g_lastRefusal) {
                g_lastRefusal = code;
                wxl::Log::Warn("fog wall (native): the volumetric fog not written ({}: {}): no wall nor other source this frame", code, why);
            }
            TellNativeMinute(here, f.mapId);
            return;
        }
        g_lastRefusal = 0;
        if (wallNow)
            ++t.written;
        if (others) {
            const uint32_t vfogs = static_cast<uint32_t>(params.rows[34][0]), liquids = static_cast<uint32_t>(params.rows[34][1]);
            ++t.sourceWritten;
            t.vfogSum += vfogs, t.liquidSum += liquids, t.sourcesLeft += sourcesLeft;
            t.vfogMost = std::max(t.vfogMost, vfogs), t.liquidMost = std::max(t.liquidMost, liquids);
            t.rowsMost = std::max(t.rowsMost, params.count);
            if (g_sourcesToldMap != f.mapId) {
                g_sourcesToldMap = f.mapId;
                wxl::Log::Info("volumetric fog (native): map {}: the other sources in the froxels (RetailFogVolumesNative {}): {} VFOG and {} liquid "
                               "fog volumes this frame{}, their densities added to the wall's ({}) in vfog_inject, {} rows of parameters; the VFOG "
                               "noise {:.2f} over {:.0f} yards, the sun's strength {:.2f}, g {:.2f}; the liquid fogs' noise {:.2f}; style {}",
                               f.mapId, sources->mode, vfogs, liquids,
                               sourcesLeft ? " (" + std::to_string(sourcesLeft) + " left out: no room)" : std::string(),
                               wallNow ? "there" : "none here", params.count, sources->vfogNoise,
                               sources->vfogTiles[0] > 0.0f ? 1.0f / sources->vfogTiles[0] : 0.0f, sources->sunStrength, sources->anisotropy,
                               sources->liquidNoise, styles::Current());
            }
        }
        if (!g_nativeTold && wallNow) {
            g_nativeTold = true;
            wxl::Log::Info("fog wall (native): map {}: the wall as the volumetric fog of wxl.gxnative v{} ({}): froxels {} x {} x {} ({} pixels a "
                           "cell, {} slices from {:.1f} to {:.0f} yards), the noise {}^3; {} circles and {} polygons of the frontier in {} rows of "
                           "parameters{}; density {:.4f} a yard, from {:.0f} yards inside, whole up to {:.0f} yards above the sea, noise {:.2f} "
                           "over {:.0f} yd, wind ({:.1f}, {:.1f}, {:.1f}) yd/s, light {:.2f}, anisotropy {:.2f} (style {}); written at {} on the "
                           "{}x{} back buffer; every number is a chosen value",
                           g_map, f.gx->ApiVersion(), g_nativeMode == 2 ? "plain and unlit, RetailFogWallNative 2" : "RetailFogWallNative 1",
                           grid.x, grid.y, grid.z, volumetric::kTilePixels, grid.z, volumetric::kNear, volumetric::kFar, volumetric::kNoiseSize,
                           static_cast<uint32_t>(params.rows[33][2]), static_cast<uint32_t>(params.rows[33][3]), params.count,
                           left ? " (" + std::to_string(left) + " parts left out: no room)" : std::string(), look.density, look.inside,
                           look.fullHeight, look.noise, look.noiseScale, look.wind[0], look.wind[1], look.wind[2], look.light, look.anisotropy,
                           styles::Current(), f.where, f.width, f.height);
        }
        TellNativeMinute(here, f.mapId);
    }

    void DeviceLost() { g_gpu.ReleaseDefault(); }

    void DeviceChanged() { g_gpu.Release(); }

    void AliveDefault(std::string& out)
    {
        if (!g_gpu.HasDefault())
            return;
        if (!out.empty())
            out += ", ";
        out += "the fog wall's field, state block or timers";
    }
}
