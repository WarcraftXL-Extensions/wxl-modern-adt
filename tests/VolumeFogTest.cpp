// SPDX-License-Identifier: GPL-3.0-or-later
// The volumetric fogs' data: _fogs.wdt (VFOG, VFEX joined by VFOG_ID) read from a made-up file and,
// with WXL_FOGS_DIR (a world/maps/2706 folder), from map 2706's own; the box a volume becomes, the ray through it, its fade,
// the noise's scroll and the noise itself, the lights near the camera.

#include "Check.hpp"
#include <windows.h>

#include "fog/RetailFogModel.hpp"
#include "fog/VolumeFogData.hpp"
#include "fog/VolumeLightGrid.hpp"
#include "maplight/MapLights.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <span>
#include <string>
#include <vector>

namespace
{
    using namespace test;
    using namespace wxl_modern_adt::fog;

    bool Near(float a, float b, float tolerance = 1.0e-4f) { return std::fabs(a - b) <= tolerance; }

    void Chunk(std::vector<uint8_t>& out, const char (&tag)[5], const std::vector<uint8_t>& body)
    {
        for (int i = 3; i >= 0; --i)
            out.push_back(static_cast<uint8_t>(tag[i]));
        const uint32_t size = static_cast<uint32_t>(body.size());
        out.insert(out.end(), reinterpret_cast<const uint8_t*>(&size), reinterpret_cast<const uint8_t*>(&size) + 4);
        out.insert(out.end(), body.begin(), body.end());
    }

    template <class T>
    void Put(std::vector<uint8_t>& b, size_t at, T v)
    {
        if (b.size() < at + sizeof v)
            b.resize(at + sizeof v);
        std::memcpy(b.data() + at, &v, sizeof v);
    }

    std::vector<uint8_t> MadeFogs()
    {
        std::vector<uint8_t> file, version, vfog(0x68 * 2), vfex(0x60);
        Put<uint32_t>(version, 0, 2);
        // Volume 7: green, density 0.01, at (100, 200, -10), turned 90 degrees about z, fade 1000 / 100, edge 1, level 1.
        Put<float>(vfog, 0x00, 0.5f), Put<float>(vfog, 0x04, 1.0f), Put<float>(vfog, 0x08, 0.25f);
        Put<float>(vfog, 0x0C, 0.01f), Put<float>(vfog, 0x10, 0.75f), Put<float>(vfog, 0x14, 150.0f);
        Put<float>(vfog, 0x1C, 100.0f), Put<float>(vfog, 0x20, 200.0f), Put<float>(vfog, 0x24, -10.0f);
        Put<float>(vfog, 0x2C, 0.0f), Put<float>(vfog, 0x30, 0.0f), Put<float>(vfog, 0x34, std::sqrt(0.5f)), Put<float>(vfog, 0x38, std::sqrt(0.5f));
        Put<float>(vfog, 0x3C, 1000.0f), Put<float>(vfog, 0x40, 100.0f), Put<float>(vfog, 0x44, 1.0f);
        Put<int32_t>(vfog, 0x48, 10000), Put<int32_t>(vfog, 0x4C, 20000), Put<int32_t>(vfog, 0x50, 50000), Put<int32_t>(vfog, 0x54, 60000);
        Put<uint32_t>(vfog, 0x58, 3), Put<uint32_t>(vfog, 0x5C, 1728354), Put<uint32_t>(vfog, 0x60, 1), Put<uint32_t>(vfog, 0x64, 7);
        // Volume 9: no VFEX, level 2.
        Put<float>(vfog, 0x68 + 0x0C, 0.02f), Put<float>(vfog, 0x68 + 0x38, 1.0f), Put<uint32_t>(vfog, 0x68 + 0x60, 2),
            Put<uint32_t>(vfog, 0x68 + 0x64, 9);
        // VFEX of volume 7: sizes 200, 100, 50.
        Put<uint32_t>(vfex, 0, 1), Put<float>(vfex, 4, 200.0f), Put<float>(vfex, 8, 100.0f), Put<float>(vfex, 12, 50.0f);
        Put<uint32_t>(vfex, 0x44, 7);
        Chunk(file, "MVER", version);
        Chunk(file, "VFOG", vfog);
        Chunk(file, "VFEX", vfex);
        return file;
    }

    void Reading()
    {
        const std::vector<uint8_t> file = MadeFogs();
        std::vector<FogVolumeDef> fogs;
        std::string why;
        Check(ReadFogVolumes(file.data(), file.size(), fogs, why) && fogs.size() == 2, "ReadFogVolumes: two VFOG entries");
        Check(fogs[0].id == 7 && fogs[0].hasExtra && fogs[0].extra[0] == 200.0f && !fogs[1].hasExtra && fogs[1].level == 2,
              "ReadFogVolumes: VFEX joined to its VFOG by VFOG_ID, none for the other");
        Check(fogs[0].model == 1728354 && fogs[0].periods[3] == 60000 && fogs[0].flags == 3 && Near(fogs[0].intensity[2], 150.0f),
              "ReadFogVolumes: the record's fields where the format puts them");
        std::vector<uint8_t> cut(file.begin(), file.end() - 5);
        Check(!ReadFogVolumes(cut.data(), cut.size(), fogs, why), "ReadFogVolumes: a chunk past the end is refused");
    }

    PointLightDef Lamp(float x, float y, float z, float start, float end, float intensity)
    {
        PointLightDef l;
        l.position[0] = x, l.position[1] = y, l.position[2] = z;
        l.colour[0] = l.colour[1] = l.colour[2] = 1.0f;
        l.attenuationStart = start, l.attenuationEnd = end, l.intensity = intensity;
        return l;
    }

    uint32_t At(const LightGrid& g, float x, float y, float z)
    {
        const int ix = static_cast<int>(std::floor((x - g.origin[0]) / LightGrid::kCell));
        const int iy = static_cast<int>(std::floor((y - g.origin[1]) / LightGrid::kCell));
        const int iz = static_cast<int>(std::floor((z - g.origin[2]) / LightGrid::kCell));
        return g.texels[(static_cast<size_t>(iz) * LightGrid::kY + iy) * LightGrid::kX + ix] & 0xFFu;
    }

    /// A walk of the camera, each step built shifted (RetailVolumeFogGridShift) and whole: the same texels, sums, peak and lamps
    /// to the bit; the whole and shifted builds' processor time summed into `wholeMs` and `shiftedMs`.
    bool SameWalk(const std::vector<PointLightDef>& lights, const std::vector<std::array<float, 3>>& walk, float softness, double& wholeMs,
                  double& shiftedMs, uint32_t& shiftedBuilds)
    {
        LARGE_INTEGER hz, t0, t1;
        QueryPerformanceFrequency(&hz);
        const auto ms = [&] { return 1000.0 * static_cast<double>(t1.QuadPart - t0.QuadPart) / static_cast<double>(hz.QuadPart); };
        LightGrid shifted;
        bool same = true;
        for (const std::array<float, 3>& at : walk) {
            const float camera[3] = {at[0], at[1], at[2]};
            QueryPerformanceCounter(&t0);
            const bool built = BuildLightGrid(lights, 1, camera, softness, shifted, true);
            QueryPerformanceCounter(&t1);
            if (!built)
                continue;
            shiftedMs += shifted.shifted ? ms() : 0.0;
            shiftedBuilds += shifted.shifted ? 1 : 0;
            LightGrid whole;
            QueryPerformanceCounter(&t0);
            BuildLightGrid(lights, 1, camera, softness, whole, false);
            QueryPerformanceCounter(&t1);
            wholeMs += shifted.shifted ? ms() : 0.0;
            same = same && whole.texels == shifted.texels && whole.peak == shifted.peak && whole.lights == shifted.lights &&
                   std::memcmp(whole.sums.data(), shifted.sums.data(), whole.sums.size() * sizeof(float)) == 0 &&
                   std::memcmp(whole.origin, shifted.origin, sizeof whole.origin) == 0;
        }
        return same;
    }

    /// The shifted grid against the whole one: made-up lamps and spots, a camera walking one cell, several, diagonally,
    /// up and down, and jumping past the grid.
    void Shifted()
    {
        uint32_t seed = 12345u;
        const auto next = [&] {
            seed = seed * 1664525u + 1013904223u;
            return static_cast<float>(seed >> 8) / 16777216.0f;
        };
        std::vector<PointLightDef> lights;
        for (int i = 0; i < 600; ++i) {
            PointLightDef l = Lamp(-300 + 600 * next(), -300 + 600 * next(), -40 + 80 * next(), 2 * next(), 5 + 40 * next(), 0.5f + next());
            l.colour[0] = next(), l.colour[1] = next(), l.colour[2] = next();
            if (i % 5 == 0) {
                l.spot = true;
                const float z = -1.0f + 2.0f * next(), t = 6.2831853f * next(), q = std::sqrt(std::max(0.0f, 1.0f - z * z));
                l.direction[0] = q * std::cos(t), l.direction[1] = q * std::sin(t), l.direction[2] = z;
                l.cosOuter = 0.5f * next(), l.cosInner = l.cosOuter + 0.4f * next() + 0.01f;
            }
            lights.push_back(l);
        }
        std::vector<std::array<float, 3>> walk;
        float p[3] = {0.3f, -2.7f, 5.1f};
        for (int i = 0; i < 400; ++i) {
            const int kind = i % 7;
            const float step = kind == 6 ? 500.0f : (kind == 5 ? 40.0f : 3.0f + 6.0f * next());
            p[0] += step * (next() - 0.5f) * 2.0f, p[1] += step * (next() - 0.5f) * 2.0f;
            p[2] += (kind == 4 ? 20.0f : 2.0f) * (next() - 0.5f) * 2.0f;
            walk.push_back({p[0], p[1], p[2]});
        }
        double wholeMs = 0, shiftedMs = 0;
        uint32_t builds = 0;
        const bool same = SameWalk(lights, walk, 0.5f, wholeMs, shiftedMs, builds);
        std::printf("     shifted grid: %u shifted builds, %.3f ms each against %.3f whole\n", builds, builds ? shiftedMs / builds : 0.0,
                    builds ? wholeMs / builds : 0.0);
        Check(same && builds > 100, "BuildLightGrid shifted: the same texels, sums, peak and lamps as a whole build, to the bit");
        LightGrid g;
        const float c0[3] = {0, 0, 0}, c1[3] = {9, 0, 0};
        BuildLightGrid(lights, 1, c0, 0.5f, g, true);
        Check(!g.shifted && BuildLightGrid(lights, 1, c1, 0.5f, g, true) && g.shifted, "BuildLightGrid shifted: one cell's move shifts");
        Check(BuildLightGrid(lights, 2, c1, 0.5f, g, true) && !g.shifted, "BuildLightGrid shifted: the lights changed, built whole");
        Check(BuildLightGrid(lights, 2, c0, 0.4f, g, true) && !g.shifted, "BuildLightGrid shifted: the softness changed, built whole");
    }

    /// The lamps' curve is the surfaces' (maplight::Attenuate) seen from a least distance; the grid sums every lamp of its
    /// reach, world-aligned, and spreads a lamp smoothly from cell to cell.
    void Lamps()
    {
        const PointLightDef l = Lamp(0, 0, 0, 3.66f, 27.69f, 1.0f);   // 2706's median lamp
        const wxl_modern_adt::maplight::Attenuation a = wxl_modern_adt::maplight::Attenuate(l.attenuationStart, l.attenuationEnd);
        const float r0 = LampMinRadius(l.attenuationEnd, 0.0f);
        Check(Near(LampLevel(l, 10.0f, 0.0f), 1.0f / (a.constant + a.quadratic * (100.0f + r0 * r0))),
              "LampLevel: softness 0, the surfaces' 1 / (c + q d^2) seen from 1.5 yards at least");
        Check(LampLevel(l, 0.0f, 0.5f) < LampLevel(l, 0.0f, 0.0f) && LampLevel(l, 0.0f, 0.5f) < 0.6f,
              "LampLevel: softness 0.5 holds the lamp's own place under 0.6 (no glare up close)");
        Check(LampLevel(l, 27.69f, 0.5f) == 0.0f && LampLevel(l, 20.0f, 0.5f) > LampLevel(l, 24.0f, 0.5f) && LampLevel(l, 24.0f, 0.5f) > 0.0f,
              "LampLevel: falls to 0 at attenuationEnd");

        std::vector<PointLightDef> lights = {Lamp(12, 4, 2, 3.66f, 27.69f, 1.0f), Lamp(900, 0, 0, 3.66f, 27.69f, 1.0f)};
        LightGrid grid;
        float camera[3] = {1.0f, 1.0f, 1.0f};
        Check(BuildLightGrid(lights, 1, camera, 0.5f, grid) && grid.lights == 1, "BuildLightGrid: the lamp near, not the one 900 yards away");
        camera[0] = 3.0f;   // the same 8-yard cell
        Check(!BuildLightGrid(lights, 1, camera, 0.5f, grid), "BuildLightGrid: not built again inside the same cell");
        const uint32_t here = At(grid, 12, 4, 2);
        // Along the line through the lamp, within 16 yards of it: the largest step from one cell to the next (the
        // filtering blends between them).
        float worst = 1.0f;
        for (int k = -2; k < 2; ++k) {
            const float a0 = static_cast<float>(At(grid, 12.0f + 8.0f * k, 4, 2)), a1 = static_cast<float>(At(grid, 12.0f + 8.0f * (k + 1), 4, 2));
            if (a0 > 0 && a1 > 0)
                worst = std::max(worst, std::max(a0, a1) / std::min(a0, a1));
        }
        std::printf("     grid: the lamp's cell %u / 255 (peak %.3f), the largest step between cells x%.2f\n", here, grid.peak, worst);
        Check(here > 0 && At(grid, -150, -150, 2) == 0 && worst < 2.5f, "BuildLightGrid: the lamp spread over the cells around it, none far");
        camera[0] = 9.0f;   // the next cell: built again, the lamp's texel the same (world-aligned)
        LightGrid moved = grid;
        Check(BuildLightGrid(lights, 1, camera, 0.5f, moved) && At(moved, 12, 4, 2) == here,
              "BuildLightGrid: world-aligned, a lamp's cell the same as the camera moves");
        Check(BuildLightGrid(lights, 2, camera, 0.5f, moved), "BuildLightGrid: built again when the lights change");
    }

    void Boxes()
    {
        const std::vector<uint8_t> file = MadeFogs();
        std::vector<FogVolumeDef> fogs;
        std::string why;
        ReadFogVolumes(file.data(), file.size(), fogs, why);
        const VolumeBox b = BoxOf(fogs[0]);
        // Turned 90 degrees about z: its x axis is the world's y.
        Check(Near(b.axis[0][0], 0.0f) && Near(b.axis[0][1], 1.0f) && Near(b.axis[1][0], -1.0f) && Near(b.axis[2][2], 1.0f),
              "BoxOf: the quaternion's axes");
        Check(b.half[0] == 100.0f && b.half[1] == 50.0f && b.half[2] == 25.0f && Near(b.soft, 0.5f) && b.fadeEnd == 1000.0f && b.fadeStart == 900.0f,
              "BoxOf: half the VFEX sizes, the soft share half radius[2], the fade from radius[0] - radius[1]");
        Check(BoxOf(fogs[1]).half[0] == 20.0f, "BoxOf: 40 yards a side without a VFEX");
        // The camera 300 yards along the world's y from the centre: 200 past the box's x half (which lies along y).
        const float camera[3] = {100.0f, 500.0f, -10.0f};
        Check(Near(DistanceToBox(b, camera), 200.0f, 1.0e-2f), "DistanceToBox: along the turned axis");
        const float inside[3] = {100.0f, 200.0f, -10.0f};
        Check(DistanceToBox(b, inside) == 0.0f && DistanceFade(b, 0.0f) == 1.0f && DistanceFade(b, 950.0f) > 0.0f &&
                  DistanceFade(b, 950.0f) < 1.0f && DistanceFade(b, 1000.0f) == 0.0f,
              "DistanceFade: whole near, fading between 900 and 1000, gone past");
        // A ray down the world's y toward the box: enters 200 yards on, leaves 400 on (its 200 yards along y).
        const float dir[3] = {0.0f, -1.0f, 0.0f};
        float enter = 0, leave = 0;
        Check(RayBox(b, camera, dir, enter, leave) && Near(enter, 200.0f, 1.0e-2f) && Near(leave, 400.0f, 1.0e-2f), "RayBox: enter and leave");
        const float away[3] = {0.0f, 1.0f, 0.0f};
        Check(!RayBox(b, camera, away, enter, leave), "RayBox: a ray going away misses");
        float scroll[3];
        NoiseOffset(fogs[0], 25000, scroll);
        Check(Near(scroll[0], 0.5f) && Near(scroll[1], 0.25f) && Near(scroll[2], 0.5f), "NoiseOffset: each axis wraps over its period");
    }

    void NoiseMade()
    {
        const std::vector<uint8_t> a = MakeNoise(32, 1), b = MakeNoise(32, 1), c = MakeNoise(32, 2);
        uint32_t lo = 255, hi = 0;
        for (uint8_t v : a)
            lo = std::min<uint32_t>(lo, v), hi = std::max<uint32_t>(hi, v);
        Check(a.size() == 32 * 32 * 32 && a == b && a != c && hi - lo > 100, "MakeNoise: 32^3, the same for a seed, varied");
        // Tileable: the lattice wraps, so the last slice runs into the first as the inner ones run into each other.
        int jumpEdge = 0, jumpInner = 0;
        for (uint32_t y = 0; y < 32; ++y)
            for (uint32_t x = 0; x < 32; ++x) {
                jumpEdge += std::abs(int(a[(31 * 32 + y) * 32 + x]) - int(a[(0 * 32 + y) * 32 + x]));
                jumpInner += std::abs(int(a[(15 * 32 + y) * 32 + x]) - int(a[(16 * 32 + y) * 32 + x]));
            }
        Check(jumpEdge < 3 * jumpInner + 1024, "MakeNoise: no seam where it wraps");
    }

    void Map2706()
    {
        const char* dir = std::getenv("WXL_FOGS_DIR");
        if (!dir || !dir[0])
            return;
        std::ifstream in(std::string(dir) + "/2706_fogs.wdt", std::ios::binary);
        const std::vector<uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        if (file.empty())
        {
            // the folder is gone or holds no map 2706 (the map left the export): nothing to compare
            std::printf("skipped: no 2706_fogs.wdt in WXL_FOGS_DIR\n");
            return;
        }
        std::vector<FogVolumeDef> fogs;
        std::string why;
        const bool read = !file.empty() && ReadFogVolumes(file.data(), file.size(), fogs, why);
        uint32_t extras = 0;
        for (const FogVolumeDef& v : fogs)
            extras += v.hasExtra;
        Check(read && fogs.size() == 12 && extras == 12 && fogs[0].id == 1763 && Near(fogs[0].extra[0], 420.0f) && fogs[0].model == 1728354,
              "2706_fogs.wdt: 12 volumes, each with its VFEX (1763: 420 yards, fogvolume_test03)");

        std::ifstream lgt(std::string(dir) + "/2706_lgt.wdt", std::ios::binary);
        const std::vector<uint8_t> lgtBytes((std::istreambuf_iterator<char>(lgt)), std::istreambuf_iterator<char>());
        const wxl_modern_adt::maplight::File lf = wxl_modern_adt::maplight::Parse(std::span<const uint8_t>(lgtBytes.data(), lgtBytes.size()));
        std::vector<PointLightDef> points;
        for (const wxl_modern_adt::maplight::Record& r : lf.points) {
            if (wxl_modern_adt::maplight::Rule(r, false) != wxl_modern_adt::maplight::Skip::None)
                continue;
            PointLightDef l;
            l.position[0] = r.position.x, l.position[1] = r.position.y, l.position[2] = r.position.z;
            l.colour[0] = r.r / 255.0f, l.colour[1] = r.g / 255.0f, l.colour[2] = r.b / 255.0f;
            l.attenuationStart = r.attenuationStart, l.attenuationEnd = r.attenuationEnd, l.intensity = r.intensity;
            points.push_back(l);
        }
        // Around a few lamps: the lamps summed and the largest sum, at softness 0 and 0.5.
        float peak0 = 0, peak5 = 0;
        uint32_t most = 0;
        for (size_t i = 0; i < points.size(); i += 97) {
            const float camera[3] = {points[i].position[0], points[i].position[1], points[i].position[2]};
            LightGrid g0, g5;
            BuildLightGrid(points, 1, camera, 0.0f, g0);
            BuildLightGrid(points, 1, camera, 0.5f, g5);
            peak0 = std::max(peak0, g0.peak), peak5 = std::max(peak5, g5.peak), most = std::max(most, g5.lights);
        }
        std::printf("     2706 grid: up to %u lamps summed, largest sum %.2f at softness 0, %.2f at 0.5\n", most, peak0, peak5);
        Check(!points.empty() && most > 8 && peak5 < peak0, "2706_lgt.wdt: more than eight lamps in the grid, softness lowers the peaks");

        // A walk through the city from lamp to lamp, its spots in by their cones as in the game: shifted and whole the same,
        // and their costs.
        for (const wxl_modern_adt::maplight::Record& r : lf.spots) {
            if (wxl_modern_adt::maplight::Rule(r, true) != wxl_modern_adt::maplight::Skip::None)
                continue;
            PointLightDef l;
            l.position[0] = r.position.x, l.position[1] = r.position.y, l.position[2] = r.position.z;
            l.colour[0] = r.r / 255.0f, l.colour[1] = r.g / 255.0f, l.colour[2] = r.b / 255.0f;
            l.attenuationStart = r.attenuationStart, l.attenuationEnd = r.attenuationEnd, l.intensity = r.intensity;
            const wxl_modern_adt::maplight::Cone cone = wxl_modern_adt::maplight::SpotCone(r);
            l.spot = true;
            l.direction[0] = cone.direction.x, l.direction[1] = cone.direction.y, l.direction[2] = cone.direction.z;
            l.cosInner = cone.cosInner, l.cosOuter = cone.cosOuter;
            points.push_back(l);
        }
        std::vector<std::array<float, 3>> walk;
        for (size_t i = 0; i + 13 < points.size() && walk.size() < 2000; i += 13) {
            const float* a = points[i].position;
            const float* b = points[i + 13].position;
            for (int k = 0; k < 40; ++k) {
                const float t = static_cast<float>(k) / 40.0f;
                walk.push_back({a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t + 2.0f});
            }
        }
        double wholeMs = 0, shiftedMs = 0;
        uint32_t builds = 0;
        const bool same = SameWalk(points, walk, 0.5f, wholeMs, shiftedMs, builds);
        std::printf("     2706 walk: %zu lamps and spots, %u shifted builds, %.3f ms each against %.3f whole\n", points.size(), builds,
                    builds ? shiftedMs / builds : 0.0, builds ? wholeMs / builds : 0.0);
        Check(same && builds > 0, "2706_lgt.wdt: the shifted grid the same as the whole one along a walk through the city");
    }
}

int main()
{
    Reading();
    Lamps();
    Shifted();
    Boxes();
    NoiseMade();
    Map2706();
    return Result();
}
