// SPDX-License-Identifier: GPL-3.0-or-later
// The retail map lights: the _lgt.wdt reader, the client's point light terms, the rules, the flicker and the day on made-up
// records; the window against the client's light grid; with real files (WXL_MAP_LIGHTS: _lgt.wdt paths, ';' between) each
// file read whole, its tiles against its positions (game coordinates) and every light given terms the programs can use; the
// answers kept from one frame to the next (maplight/Kept.hpp) against the same answers worked out again, on made-up lights
// and on the real files'.

#include "Check.hpp"
#include "fog/Half.hpp"
#include "maplight/Kept.hpp"
#include "maplight/MapLights.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

namespace
{
    using namespace wxl_modern_adt::maplight;
    using test::Check;

    bool Near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) <= eps * std::max(1.0f, std::fabs(b)); }

    /// The client's programs: colour / (c + l d + q d^2) (Shaders\Vertex\arbvp1: ADD c25 after MAD c27, MUL c26, then RCP).
    float Falloff(const Attenuation& a, float d) { return 1.0f / (a.constant + a.linear * d + a.quadratic * d * d); }

    void Put(std::vector<uint8_t>& out, const void* p, size_t n)
    {
        const auto* b = static_cast<const uint8_t*>(p);
        out.insert(out.end(), b, b + n);
    }
    template <class T>
    void Put(std::vector<uint8_t>& out, T v) { Put(out, &v, sizeof(v)); }

    void Chunk(std::vector<uint8_t>& out, const char (&tag)[5], const std::vector<uint8_t>& data)
    {
        const char reversed[4] = {tag[3], tag[2], tag[1], tag[0]};
        Put(out, reversed, 4);
        Put(out, static_cast<uint32_t>(data.size()));
        Put(out, data.data(), data.size());
    }

    std::vector<uint8_t> Light(uint32_t id, uint8_t b, uint8_t g, uint8_t r, float x, float y, float z, float start, float end,
                               float intensity, int16_t mlta, bool spot)
    {
        std::vector<uint8_t> e;
        Put(e, id);
        Put(e, b), Put(e, g), Put(e, r), Put(e, uint8_t(0));
        Put(e, x), Put(e, y), Put(e, z), Put(e, start), Put(e, end), Put(e, intensity);
        Put(e, 0.0f), Put(e, 0.0f), Put(e, 0.0f); // rotation
        if (spot)
        {
            Put(e, 8.0f), Put(e, 0.5f), Put(e, 1.1f); // radius, inner, outer
            Put(e, uint16_t(31)), Put(e, uint16_t(32)), Put(e, mlta), Put(e, int16_t(-1));
        }
        else
        {
            Put(e, uint16_t(30)), Put(e, uint16_t(33)), Put(e, mlta), Put(e, int16_t(-1)), Put(e, uint16_t(0));
            Put(e, uint16_t(0x3800)); // half 0.5
        }
        return e;
    }

    void ParseMadeUp()
    {
        std::vector<uint8_t> file, version, points, spots, anims, tex;
        Put(version, uint32_t(20));
        for (uint8_t v : Light(896906, 69, 232, 253, -542.09f, 625.93f, -12.99f, 2.56f, 10.62f, 0.8f, 0, false))
            points.push_back(v);
        for (uint8_t v : Light(896914, 154, 254, 203, -538.78f, 623.75f, -16.11f, 3.66f, 11.72f, 0.7f, -1, false))
            points.push_back(v);
        spots = Light(19154, 87, 255, 255, -209.37f, 452.49f, 11.49f, 36.63f, 100.0f, 1.0f, 18, true);
        Put(anims, 22.0f), Put(anims, 50.0f), Put(anims, int32_t(2));
        Put(tex, uint32_t(12345)), Put(tex, uint32_t(67890));
        Chunk(file, "MVER", version);
        Chunk(file, "MPL3", points);
        Chunk(file, "MSLT", spots);
        Chunk(file, "MTEX", tex);
        Chunk(file, "MLTA", anims);
        const File f = Parse(file);
        Check(f.ok && f.version == 20 && f.pointStride == 0x38, "a made-up _lgt.wdt v20 read whole (MPL3 stride 0x38)");
        Check(f.points.size() == 2 && f.spots.size() == 1 && f.animations.size() == 1 && f.otherChunks == 1,
              "its 2 point lights, 1 spot, 1 animation; MTEX counted as not read");
        const Record& p = f.points[0];
        Check(p.id == 896906 && p.b == 69 && p.g == 232 && p.r == 253 && Near(p.position.x, -542.09f) && Near(p.position.y, 625.93f) &&
                  Near(p.position.z, -12.99f) && Near(p.attenuationStart, 2.56f) && Near(p.attenuationEnd, 10.62f) &&
                  Near(p.intensity, 0.8f) && p.tileX == 30 && p.tileY == 33 && p.animation == 0 && !p.spot,
              "MPL3: id, BGRA, position, start, end, intensity, tiles, MLTA index at their offsets");
        Check(f.points[1].animation == -1, "MPL3: no animation is -1");
        const Record& s = f.spots[0];
        Check(s.spot && s.id == 19154 && Near(s.attenuationEnd, 100.0f) && s.tileX == 31 && s.tileY == 32 && s.animation == 18,
              "MSLT: the shared fields, its tiles at 0x38 and MLTA index at 0x3C");
        Check(Near(f.animations[0].amplitude, 22.0f) && Near(f.animations[0].frequency, 50.0f) && f.animations[0].function == 2,
              "MLTA: amplitude, frequency, function");

        // MPL2 (Legion, 0x34): the same fields without flags and scale.
        std::vector<uint8_t> legion, mpl2;
        std::vector<uint8_t> one = Light(7, 1, 2, 3, 10.0f, 20.0f, 30.0f, 0.0f, 5.0f, 1.0f, -1, false);
        one.resize(0x34);
        mpl2 = one;
        Chunk(legion, "MVER", version);
        Chunk(legion, "MPL2", mpl2);
        const File l = Parse(legion);
        Check(l.ok && l.pointStride == 0x34 && l.points.size() == 1 && l.points[0].id == 7 && Near(l.points[0].position.z, 30.0f),
              "MPL2 (0x34) read as the same point lights");

        std::vector<uint8_t> cut(file.begin(), file.end() - 5);
        const File c = Parse(cut);
        Check(!c.ok && c.points.size() == 2, "a cut file: not ok, its whole chunks before the cut still read");
        std::vector<uint8_t> old;
        std::vector<uint8_t> v18;
        Put(v18, uint32_t(18));
        Chunk(old, "MVER", v18);
        const File o = Parse(old);
        Check(o.ok && o.version == 18 && o.points.empty(), "a version 18 file: MVER alone, no lights");
    }

    void Terms()
    {
        const Attenuation a = Attenuate(1.83f, 19.41f);
        Check(Near(Falloff(a, 1.83f), 1.0f) && Near(Falloff(a, 19.41f), kEndLevel), "1 at attenuationStart, kEndLevel at attenuationEnd");
        const Attenuation near = Attenuate(2.56f, 10.62f);
        Check(Near(near.constant, kMinConstant) && Near(Falloff(near, 10.62f), kEndLevel) && Falloff(near, 2.56f) < 1.0f,
              "a start past a quarter of its end: c held at kMinConstant, the end kept, under 1 at the start");
        Check(a.linear == 0.0f && a.constant <= 1.0f && a.constant >= kMinConstant && a.quadratic > 0.0f, "no linear term, c in [0.25, 1]");
        bool falling = true;
        for (float d = 0.0f; d < 40.0f; d += 0.5f)
            falling &= Falloff(a, d + 0.5f) <= Falloff(a, d);
        Check(falling, "the falloff never rises with distance");
        const Attenuation z = Attenuate(0.0f, 30.0f);
        Check(Near(z.constant, 1.0f) && Near(Falloff(z, 0.0f), 1.0f) && Near(Falloff(z, 30.0f), kEndLevel), "start 0: 1 at the light");
        const Attenuation big = Attenuate(56.85f, 87.91f);
        Check(Near(big.constant, kMinConstant) && Near(Falloff(big, 87.91f), kEndLevel) && Near(Falloff(big, 0.0f), 4.0f),
              "a start far into its end: 4 times at the centre (clamped to 1 by the programs), kEndLevel at the end");
        const Attenuation bad = Attenuate(20.0f, 10.0f);
        Check(Near(bad.constant, 1.0f) && Near(Falloff(bad, 10.0f), kEndLevel), "a start past its end read as 0");
        const Attenuation none = Attenuate(0.0f, 0.0f);
        Check(std::isfinite(none.quadratic) && Near(Falloff(none, 1.0f), kEndLevel), "no end: a light of one yard, finite terms");

        Record r;
        r.b = 69, r.g = 232, r.r = 253, r.intensity = 0.8f;
        const Vec3 c = Colour(r, 1.5f);
        Check(Near(c.x, 253.0f / 255.0f * 1.2f) && Near(c.y, 232.0f / 255.0f * 1.2f) && Near(c.z, 69.0f / 255.0f * 1.2f),
              "colour: the file's BGRA as red, green, blue / 255 * intensity * scale");
    }

    void Rules()
    {
        Record r;
        r.r = 255, r.intensity = 1.0f, r.attenuationEnd = 10.0f;
        Check(Rule(r, false) == Skip::None, "a lit point light is made");
        Record dark = r;
        dark.r = 0;
        Check(Rule(dark, false) == Skip::Dark, "a black light is left out");
        Record dim = r;
        dim.intensity = 0.0f;
        Check(Rule(dim, false) == Skip::Dark, "a light of no intensity is left out");
        Record rangeless = r;
        rangeless.attenuationEnd = 0.0f;
        Check(Rule(rangeless, false) == Skip::Range, "a light without an end is left out");
        Record lost = r;
        lost.position.x = std::nanf("");
        Check(Rule(lost, false) == Skip::Position, "a light at no position is left out");
        Record spot = r;
        spot.spot = true;
        Check(Rule(spot, false) == Skip::Spot && Rule(spot, true) == Skip::None, "a spot made only with spots on");
    }

    void Animations()
    {
        Check(Flicker({0.0f, 50.0f, 2}, 1.0f, 1) == 1.0f && Flicker({22.0f, 50.0f, 0}, 1.0f, 1) == 1.0f &&
                  Flicker({22.0f, 0.0f, 2}, 1.0f, 1) == 1.0f && Flicker({22.0f, 50.0f, 7}, 1.0f, 1) == 1.0f,
              "no amplitude, function 0, no frequency or an unknown function: steady");
        bool bounded = true, moves = false, apart = false;
        for (int function = 1; function <= 3; ++function)
        {
            float first = Flicker({22.0f, 50.0f, function}, 0.0f, 896906);
            for (float t = 0.0f; t < 10.0f; t += 0.013f)
            {
                const float f = Flicker({22.0f, 50.0f, function}, t, 896906);
                bounded &= f >= 1.0f - 0.22f - 1e-5f && f <= 1.0f + 1e-5f;
                moves |= std::fabs(f - first) > 0.05f;
                apart |= std::fabs(f - Flicker({22.0f, 50.0f, function}, t, 896910)) > 0.02f;
            }
        }
        Check(bounded, "sine, noise and step stay within [1 - amplitude / 100, 1]");
        Check(moves && apart, "they move, and two lights of one animation apart");
        const float a = Flicker({22.0f, 50.0f, 2}, 3.0f, 5), b = Flicker({22.0f, 50.0f, 2}, 3.002f, 5);
        Check(std::fabs(a - b) < 0.01f, "noise (2) is smooth: 2 ms apart within 1%");
        Check(Flicker({100.0f, 50.0f, 1}, 0.3f, 5) >= 0.0f && Flicker({400.0f, 50.0f, 2}, 0.3f, 5) >= 0.0f, "amplitude held to 100%");

        Check(Daylight(0.0f) == 0.0f && Daylight(0.5f) == 1.0f && Daylight(0.25f) > 0.0f && Daylight(0.25f) < 1.0f &&
                  Daylight(1.0f) == 0.0f,
              "daylight: 0 at midnight, 1 at noon, between at 6h");
    }

    uint32_t g_seed = 12345;
    float Random(float lo, float hi)
    {
        g_seed = g_seed * 1664525u + 1013904223u;
        return lo + (hi - lo) * static_cast<float>(g_seed >> 8) / static_cast<float>(1u << 24);
    }

    void Grid()
    {
        Check(GridCell(0.0f, 0.0f) == 0 && GridCell(19.9f, 0.0f) == 0 && GridCell(20.0f, 0.0f) == 1 && GridCell(0.0f, 20.0f) == 64 &&
                  GridCell(-0.1f, 0.0f) == 63 && GridCell(1280.0f, 0.0f) == 0 && GridCell(0.0f, -1279.0f) == 0 && GridCell(0.0f, -20.5f) == 62 * 64,
              "the client's grid: 20-yard cells, y * 64 + x, wrapped every 1280 yards");
        const CellRange point = ClientRange(105.0f, -33.0f, 0.0f);
        Check(point.minX == 4 && point.maxX == 5 && point.minY == -3 && point.maxY == -2,
              "a model's sphere (radius 0): its cell and the nearer neighbour on each axis, as SelectLights reads them");
        const CellRange big = ClientRange(0.0f, 0.0f, 100.0f);
        Check(big.minX == -6 && big.maxX == 5 && big.minY == -6 && big.maxY == 5, "a group's sphere: every cell it covers, widened by half a cell");
        Check(ClientRange(NAN, 0.0f, 1.0f).maxX < ClientRange(NAN, 0.0f, 1.0f).minX, "no sphere, no cells");

        // Every light of the cells SelectLights reads, once, and none of another cell; a light 1280 yards away (the same
        // cell for the client's wrapped grid) never.
        std::vector<Vec3> lights;
        for (int i = 0; i < 3000; ++i)
            lights.push_back({Random(-1600.0f, 1500.0f), Random(-1100.0f, 1500.0f), 0.0f});
        lights.push_back({200.0f, 200.0f, 0.0f});
        lights.push_back({200.0f + kGridWrap, 200.0f, 0.0f});
        LightGrid grid;
        grid.Build(lights);
        bool exact = true, once = true;
        for (int q = 0; q < 400; ++q)
        {
            const float cx = Random(-1700.0f, 1600.0f), cy = Random(-1200.0f, 1600.0f), r = q % 4 ? Random(0.0f, 30.0f) : Random(0.0f, 600.0f);
            const CellRange range = ClientRange(cx, cy, r);
            std::vector<int> seen(lights.size(), 0);
            grid.Query(range, [&](uint32_t i) { ++seen[i]; });
            for (size_t i = 0; i < lights.size(); ++i)
            {
                const int64_t x = Cell20(lights[i].x), y = Cell20(lights[i].y);
                const bool in = x >= range.minX && x <= range.maxX && y >= range.minY && y <= range.maxY;
                exact &= (seen[i] != 0) == in;
                once &= seen[i] <= 1;
            }
        }
        Check(grid.Shift() == 0 && exact && once, "the grid gives exactly the lights of the cells SelectLights reads, once each");
        std::vector<int> seen(lights.size(), 0);
        grid.Query(ClientRange(205.0f, 205.0f, 0.0f), [&](uint32_t i) { ++seen[i]; });
        Check(seen[lights.size() - 2] == 1 && seen[lights.size() - 1] == 0, "not wrapped: a light 1280 yards away is not given");

        // A map's lights spanning more than kGridMaxSide cells: coarser cells, a superset (AddLight keeps the nearest).
        std::vector<Vec3> wide = {{-17000.0f, -17000.0f, 0.0f}, {17000.0f, 17000.0f, 0.0f}, {10.0f, 10.0f, 0.0f}, {70.0f, 10.0f, 0.0f}};
        LightGrid coarse;
        coarse.Build(wide);
        std::vector<int> got(wide.size(), 0);
        coarse.Query(ClientRange(5.0f, 5.0f, 0.0f), [&](uint32_t i) { ++got[i]; });
        Check(coarse.Shift() >= 1 && got[2] == 1 && got[0] == 0 && got[1] == 0, "a wide map: coarser cells, the near light still given, the far ones not");
        int world = 0, frame = 0;
        Check(ForWorld(&world, &world) && !ForWorld(&frame, &world) && !ForWorld(nullptr, &world) && !ForWorld(&world, nullptr),
              "only the world's scene is added to: a model frame's scene, or none, is passed through");
        int a = 1, b = 0, c = 2, d = 0;
        int* kept[4] = {&a, &b, &c, &d};
        float dist[4] = {1.0f, 2.0f, 3.0f, 4.0f};
        const uint32_t left = Without(kept, dist, 4u, [](const int* l) { return *l == 0; });
        Check(left == 2 && kept[0] == &a && kept[1] == &c && dist[0] == 1.0f && dist[1] == 3.0f,
              "the client's black lights given up, the others kept nearest first with their distances");
        LightGrid none;
        none.Build({});
        int calls = 0;
        none.Query(ClientRange(0.0f, 0.0f, 10.0f), [&](uint32_t) { ++calls; });
        Check(none.Empty() && calls == 0, "no lights, nothing given");
    }

    std::vector<std::string> Split(const char* list)
    {
        std::vector<std::string> out;
        std::string s = list ? list : "";
        size_t at = 0;
        while (at <= s.size())
        {
            const size_t end = s.find(';', at);
            const std::string part = s.substr(at, end == std::string::npos ? std::string::npos : end - at);
            if (!part.empty())
                out.push_back(part);
            if (end == std::string::npos)
                break;
            at = end + 1;
        }
        return out;
    }

    void RealFiles()
    {
        const std::vector<std::string> files = Split(std::getenv("WXL_MAP_LIGHTS"));
        if (files.empty())
        {
            std::printf("skip real files: WXL_MAP_LIGHTS not set\n");
            return;
        }
        for (const std::string& path : files)
        {
            std::ifstream in(path, std::ios::binary);
            if (!in)
            {
                Check(false, ("read " + path).c_str());
                continue;
            }
            const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            const File f = Parse(bytes);
            const std::string name = path.substr(path.find_last_of("/\\") + 1);
            std::printf("%s: v%u, %zu point (stride 0x%X), %zu spot, %zu animations, %u other chunks\n", name.c_str(), f.version,
                        f.points.size(), f.pointStride, f.spots.size(), f.animations.size(), f.otherChunks);
            Check(f.ok && f.version == 20 && !f.points.empty(), (name + ": read whole, version 20, point lights").c_str());
            std::set<uint32_t> ids;
            uint32_t tiled = 0, all = 0, animIndex = 0, made = 0, finite = 0;
            for (const auto* list : {&f.points, &f.spots})
                for (const Record& r : *list)
                {
                    ++all;
                    ids.insert(r.id + (r.spot ? 0x80000000u : 0u));
                    // ADT tile names: X from y, Y from x (game coordinates).
                    const int tx = static_cast<int>(std::floor(32.0f - r.position.y / 533.33333f));
                    const int ty = static_cast<int>(std::floor(32.0f - r.position.x / 533.33333f));
                    tiled += (tx == r.tileX && ty == r.tileY) ? 1 : 0;
                    animIndex += (r.animation >= -1 && r.animation < static_cast<int>(f.animations.size())) ? 1 : 0;
                    if (Rule(r, true) == Skip::None)
                    {
                        ++made;
                        const Attenuation a = Attenuate(r.attenuationStart, r.attenuationEnd);
                        const Vec3 c = Colour(r, 1.0f);
                        finite += (std::isfinite(a.constant) && std::isfinite(a.quadratic) && a.constant >= kMinConstant &&
                                   a.quadratic > 0.0f && std::isfinite(c.x) && Near(Falloff(a, r.attenuationEnd), kEndLevel, 1e-3f))
                                      ? 1
                                      : 0;
                    }
                }
            std::printf("%s: %u of %u on their own tile, %u made\n", name.c_str(), tiled, all, made);
            Check(ids.size() == all, (name + ": every light id once").c_str());
            Check(tiled == all, (name + ": every light on the tile it names (positions in game coordinates)").c_str());
            Check(animIndex == all, (name + ": every MLTA index -1 or into MLTA").c_str());
            Check(finite == made && made > 0, (name + ": every made light has finite terms, kEndLevel at its end").c_str());
        }
    }

    /// The choice by what a light gives a draw (MapLightSelect): the level, the score, the reach, the grid by reach, the order.
    void Choice()
    {
        const Attenuation a = Attenuate(4.0f, 20.0f);
        Check(Near(Level(a, 20.0f), kEndLevel, 1e-3f), "choice: Level is the client's falloff, kEndLevel at the end");
        Check(Near(Level({1.0f, 0.5f, 0.25f}, 2.0f), 1.0f / (1.0f + 1.0f + 1.0f)), "choice: Level keeps the linear term");

        // A light at the draw's centre gives it more than the same light 15 yards off; twice as bright gives twice as much.
        const Vec3 centre{100.0f, 200.0f, 10.0f};
        const Offer here{centre, a, 1.0f};
        const Offer off{{115.0f, 200.0f, 10.0f}, a, 1.0f};
        Check(Score(here, centre, 20.0f) > Score(off, centre, 20.0f), "choice: a nearer light scores more");
        Check(Near(Score({centre, a, 2.0f}, centre, 20.0f), 2.0f * Score(here, centre, 20.0f)), "choice: the score follows the brightness");
        // A point radius: every point is the centre.
        Check(Near(Score(off, centre, 0.0f), Level(a, 15.0f)), "choice: radius 0 scores at the centre");

        Check(Reaches({130.0f, 200.0f, 10.0f}, 20.0f, centre, 15.0f), "choice: reach 20 + radius 15 touches 30 yards off");
        Check(!Reaches({140.0f, 200.0f, 10.0f}, 20.0f, centre, 15.0f), "choice: 40 yards off does not");

        // The grid by reach: a light 70 yards off of reach 80 is offered to a small draw, once; one of reach 10 is not.
        const std::vector<Vec3> at{{170.0f, 200.0f, 10.0f}, {170.0f, 210.0f, 10.0f}, {100.0f, 200.0f, 10.0f}, {-900.0f, 5000.0f, 0.0f}};
        const std::vector<float> ends{80.0f, 10.0f, 5.0f, 30.0f};
        ReachGrid grid;
        grid.Build(at, ends);
        std::vector<uint32_t> got;
        grid.Query(centre, 2.0f, [&](uint32_t i) { got.push_back(i); });
        std::set<uint32_t> once(got.begin(), got.end());
        Check(once.size() == got.size(), "choice: the reach grid gives a light once");
        Check(once.count(0) == 1 && once.count(2) == 1, "choice: the far light of long reach and the near one are offered");
        Check(once.count(1) == 0 && once.count(3) == 0, "choice: lights whose reach misses the draw's cells are not");
        got.clear();
        grid.Query({-900.0f, 5000.0f, 0.0f}, 1.0f, [&](uint32_t i) { got.push_back(i); });
        Check(got.size() == 1 && got[0] == 3, "choice: a light thousands of yards away has its own cells");
        got.clear();
        grid.Query({1.0e9f, 0.0f, 0.0f}, 1.0f, [&](uint32_t i) { got.push_back(i); });
        Check(got.empty(), "choice: a draw off the grid is offered nothing");

        // The best first, ties by distance then in the order offered; a 5th dropped.
        int tag[6];
        std::vector<Pick> picks{{&tag[0], 1.0f, 9.0f}, {&tag[1], 3.0f, 1.0f}, {&tag[2], 2.0f, 4.0f}, {&tag[3], 2.0f, 1.0f},
                                {&tag[4], 0.5f, 0.0f}, {&tag[5], 2.0f, 1.0f}};
        const uint32_t kept = KeepBest(picks, 4);
        Check(kept == 4, "choice: 4 kept of 6");
        Check(picks[0].light == &tag[1] && picks[1].light == &tag[3] && picks[2].light == &tag[5] && picks[3].light == &tag[2],
              "choice: highest score first, then nearest, then the order offered");
        std::vector<Pick> two{{&tag[0], 1.0f, 0.0f}, {&tag[1], 2.0f, 0.0f}};
        Check(KeepBest(two, 4) == 2 && two[0].light == &tag[1], "choice: fewer than 4 all kept, best first");
    }

    /// The terrain's lights (MapLightTerrainVS): a light reaching a vertex on the edge of two chunks is given to both.
    void TerrainEdges()
    {
        uint32_t seed = 12345u;
        auto unit = [&]() { seed = seed * 1664525u + 1013904223u; return static_cast<float>(seed >> 8) / 16777216.0f; };
        std::vector<Vec3> at;
        std::vector<float> ends;
        for (int i = 0; i < 400; ++i) {
            at.push_back({unit() * 400.0f, unit() * 400.0f, unit() * 40.0f});
            ends.push_back(3.0f + unit() * 85.0f);
        }
        ReachGrid grid;
        grid.Build(at, ends);
        const float side = 100.0f / 3.0f;
        uint32_t points = 0, missed = 0, reached = 0;
        for (int c = 0; c < 200; ++c) {
            // Two chunks side by side on x, each its ground box (heights from z - 4 to z + 4, the second up to 60 yards
            // higher: a slope), the lights offered by the grid over the box's square, kept when they reach the box.
            const float x0 = 50.0f + unit() * 300.0f, y0 = 50.0f + unit() * 300.0f, z = 10.0f + unit() * 20.0f;
            const Box a{{x0, y0, z - 4.0f}, {x0 + side, y0 + side, z + 4.0f}};
            const Box b{{x0 + side, y0, z - 4.0f}, {x0 + 2 * side, y0 + side, z + 4.0f + unit() * 60.0f}};
            auto gather = [&](const Box& box) {
                const Vec3 centre{(box.b.x + box.t.x) * 0.5f, (box.b.y + box.t.y) * 0.5f, (box.b.z + box.t.z) * 0.5f};
                std::set<uint32_t> out;
                grid.Query(centre, std::max(box.t.x - box.b.x, box.t.y - box.b.y) * 0.5f, [&](uint32_t i) {
                    if (ReachesBox(at[i], ends[i], box))
                        out.insert(i);
                });
                return out;
            };
            const std::set<uint32_t> ga = gather(a), gb = gather(b);
            for (int k = 0; k <= 16; ++k) {
                const Vec3 v{x0 + side, y0 + side * k / 16.0f, z + (unit() - 0.5f) * 8.0f};
                ++points;
                for (uint32_t i = 0; i < at.size(); ++i) {
                    const float dx = at[i].x - v.x, dy = at[i].y - v.y, dz = at[i].z - v.z;
                    if (dx * dx + dy * dy + dz * dz >= ends[i] * ends[i])
                        continue;
                    ++reached;
                    missed += (ga.count(i) && gb.count(i)) ? 0 : 1;
                }
            }
        }
        std::printf("terrain edges: %u shared vertices, %u (light, vertex) pairs within reach, %u missing on a side\n", points, reached, missed);
        Check(reached > 0 && missed == 0, "terrain: a light reaching a shared vertex is given to both chunks");

        float rows[12];
        TerrainLightRows(rows, {110.0f, 220.0f, 30.0f}, {100.0f, 200.0f, 10.0f}, 20.0f, {0.5f, 0.25f, 0.125f}, {0.25f, 0.0f, 0.05f});
        Check(rows[0] == 10.0f && rows[1] == 20.0f && rows[2] == 20.0f && rows[3] == 0.2f,
              "terrain rows: position less the camera's, 4 / end");
        Check(rows[4] == 0.5f && rows[6] == 0.125f && rows[8] == 0.25f && rows[10] == 0.05f, "terrain rows: colour, terms");

        // wxl.maplight's four rows: the same three, then a point's zero cone or a spot's.
        float four[16];
        LightRows(four, {110.0f, 220.0f, 30.0f}, {100.0f, 200.0f, 10.0f}, 20.0f, {0.5f, 0.25f, 0.125f}, {0.25f, 0.0f, 0.05f}, nullptr);
        Check(four[0] == 10.0f && four[3] == 0.2f && four[4] == 0.5f && four[7] == 0.0f && four[8] == 0.25f && four[12] == 0.0f &&
                  four[15] == 0.0f,
              "service rows: a point's three rows, its cone zero");
        const Cone cone{{0.0f, 0.0f, -1.0f}, 0.9f, 0.5f};
        LightRows(four, {110.0f, 220.0f, 30.0f}, {100.0f, 200.0f, 10.0f}, 20.0f, {0.5f, 0.25f, 0.125f}, {0.25f, 0.0f, 0.05f}, &cone);
        Check(four[7] == 0.9f && four[14] == -1.0f && four[15] == 0.5f, "service rows: a spot's inner cosine, direction, outer cosine");

        // Spots: +Z turned by Rz Ry Rx; 2706's usual (pi, 0, pi) points at the ground; the angles whole openings.
        Record spot;
        spot.spot = true;
        spot.rotation = {3.14159265f, 0.0f, 3.14159265f};
        spot.innerAngle = 1.0471976f; // 60 degrees: 30 a side
        spot.outerAngle = 2.0943951f; // 120 degrees: 60 a side
        const Cone down = SpotCone(spot);
        Check(std::fabs(down.direction.z + 1.0f) < 1e-5f && std::fabs(down.direction.x) < 1e-5f && std::fabs(down.direction.y) < 1e-5f,
              "spots: rotation (pi, 0, pi) shines down");
        Check(std::fabs(down.cosInner - 0.8660254f) < 1e-5f && std::fabs(down.cosOuter - 0.5f) < 1e-5f, "spots: the half angles' cosines");
        spot.rotation = {0.0f, 0.0f, 0.0f};
        Check(std::fabs(SpotCone(spot).direction.z - 1.0f) < 1e-6f, "spots: no rotation shines up (+Z)");
        spot.rotation = {0.0f, 1.5707963f, 0.0f};
        Check(std::fabs(SpotCone(spot).direction.x - 1.0f) < 1e-5f, "spots: y a quarter turn tilts +Z to +X");
        Check(ConeFactor(down, {0, 0, -10}) == 1.0f && ConeFactor(down, {10, 0, 0}) == 0.0f, "spots: whole within, nothing past");
        const float mid = ConeFactor(down, {7.0710678f, 0, -7.0710678f});
        Check(mid > 0.0f && mid < 1.0f, "spots: between the angles, partly");
        spot.innerAngle = 2.0f, spot.outerAngle = 1.0f;
        const Cone odd = SpotCone(spot);
        Check(odd.cosInner > odd.cosOuter, "spots: an inner angle past the outer one held under it");
    }

    // --- The answers kept (MapLightChoiceKeep, MapLightTerrainKeep) ---------------------------------------------------

    /// A map's lights as the scene makes them (play/MapLightScene.cpp, Build): places, reaches, terms, made brightness.
    struct Lights
    {
        std::vector<Vec3> at;
        std::vector<float> ends, brightness;
        std::vector<Attenuation> terms;
        std::vector<uint8_t> spot;
        ReachGrid reach;
    };

    Lights Make(const File& f)
    {
        Lights out;
        for (const auto* list : {&f.points, &f.spots})
            for (const Record& r : *list) {
                if (Rule(r, true) != Skip::None)
                    continue;
                out.at.push_back(r.position);
                out.ends.push_back(r.attenuationEnd);
                out.terms.push_back(Attenuate(r.attenuationStart, r.attenuationEnd));
                out.brightness.push_back(Brightness(Colour(r, 1.0f)));
                out.spot.push_back(r.spot ? 1 : 0);
            }
        out.reach.Build(out.at, out.ends);
        return out;
    }

    Lights MadeUp()
    {
        uint32_t seed = 777u;
        auto unit = [&]() { seed = seed * 1664525u + 1013904223u; return static_cast<float>(seed >> 8) / 16777216.0f; };
        File f;
        for (uint32_t i = 0; i < 600; ++i) {
            Record r;
            r.id = i;
            r.r = static_cast<uint8_t>(40 + unit() * 200), r.g = static_cast<uint8_t>(40 + unit() * 200), r.b = static_cast<uint8_t>(40 + unit() * 200);
            r.position = {unit() * 600.0f - 300.0f, unit() * 600.0f - 300.0f, unit() * 40.0f};
            r.attenuationEnd = 3.0f + unit() * 60.0f;
            r.attenuationStart = r.attenuationEnd * unit() * 0.5f;
            r.intensity = 0.5f + unit() * 3.0f;
            r.spot = i % 5 == 0;
            (r.spot ? f.spots : f.points).push_back(r);
        }
        return Make(f);
    }

    float Distance2(const Vec3& a, const Vec3& b)
    {
        const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
        return dx * dx + dy * dy + dz * dz;
    }

    /// The scene's choice for a draw with no client light left (play/MapLightScene.cpp, Choose): every point light whose
    /// reach touches the sphere, scored by its made brightness times the scale, the 4 best.
    KeptChoice ChooseAlone(const Lights& l, const Vec3& c, float r, float scale)
    {
        static std::vector<Pick> picks;
        picks.clear();
        uint32_t offered = 0;
        l.reach.Query(c, r, [&](uint32_t i) {
            if (l.spot[i] || !Reaches(l.at[i], l.ends[i], c, r))
                return;
            ++offered;
            picks.push_back({&l.at[i], Score({l.at[i], l.terms[i], l.brightness[i] * scale}, c, r), Distance2(l.at[i], c)});
        });
        const uint32_t keep = KeepBest(picks, 4);
        KeptChoice out;
        out.count = static_cast<uint8_t>(keep);
        out.offered = static_cast<uint16_t>(offered);
        for (uint32_t i = 0; i < keep; ++i) {
            out.light[i] = static_cast<uint16_t>(static_cast<const Vec3*>(picks[i].light) - l.at.data());
            out.distance2[i] = picks[i].distance2;
        }
        return out;
    }

    /// The scene's lights of a chunk's ground box (play/MapLightScene.cpp, InBox with no more than the program reads): in
    /// the order the grid gives them; false when more reach it (never kept).
    bool GroundOf(const Lights& l, const Box& box, KeptGround& out)
    {
        const Vec3 c{(box.b.x + box.t.x) * 0.5f, (box.b.y + box.t.y) * 0.5f, (box.b.z + box.t.z) * 0.5f};
        std::vector<uint16_t> got;
        l.reach.Query(c, std::max(box.t.x - box.b.x, box.t.y - box.b.y) * 0.5f, [&](uint32_t i) {
            if (ReachesBox(l.at[i], l.ends[i], box))
                got.push_back(static_cast<uint16_t>(i));
        });
        if (got.size() > kKeptGroundLights)
            return false;
        out = KeptGround{};
        out.low = box.b.z, out.high = box.t.z;
        out.count = static_cast<uint16_t>(got.size());
        std::copy(got.begin(), got.end(), out.light);
        return true;
    }

    /// The kept answers on one map's lights: every sphere and square asked again, in another order and between other
    /// askings, is given the answer worked out afresh then.
    void KeptOn(const std::string& name, const Lights& l)
    {
        uint32_t seed = 4242u;
        auto unit = [&]() { seed = seed * 1664525u + 1013904223u; return static_cast<float>(seed >> 8) / 16777216.0f; };
        struct Sphere
        {
            float v[4];
        };
        // Draws around the lights: models (a few yards), groups (tens to hundreds), some far off.
        std::vector<Sphere> spheres;
        for (uint32_t k = 0; k < 3000; ++k) {
            const Vec3& by = l.at[static_cast<size_t>(unit() * static_cast<float>(l.at.size() - 1))];
            const float radius = k % 3 == 0 ? 1.0f + unit() * 8.0f : k % 3 == 1 ? 10.0f + unit() * 50.0f : 40.0f + unit() * 160.0f;
            const float spread = k % 11 == 0 ? 900.0f : 60.0f;
            spheres.push_back({{by.x + (unit() - 0.5f) * spread, by.y + (unit() - 0.5f) * spread, by.z + (unit() - 0.5f) * 30.0f, radius}});
        }
        ChoiceTable table;
        const float scale = 0.73f;
        uint32_t frame = 1, lit = 0, most = 0;
        for (const Sphere& s : spheres) {
            const KeptChoice now = ChooseAlone(l, {s.v[0], s.v[1], s.v[2]}, s.v[3], scale);
            lit += now.count ? 1 : 0;
            most = std::max<uint32_t>(most, now.offered);
            table.Store(s.v, 7, frame) = now;
        }
        // Asked again backwards, every third first, a frame later: the kept answer against the one worked out now.
        uint32_t found = 0, same = 0, stale = 0;
        ++frame;
        for (int pass = 0; pass < 3; ++pass)
            for (size_t k = spheres.size(); k-- > 0;) {
                if (static_cast<int>(k % 3) != pass)
                    continue;
                const Sphere& s = spheres[k];
                const KeptChoice* kept = table.Find(s.v, 7, frame);
                const KeptChoice now = ChooseAlone(l, {s.v[0], s.v[1], s.v[2]}, s.v[3], scale);
                found += kept ? 1 : 0;
                same += kept && *kept == now ? 1 : 0;
                stale += table.Find(s.v, 8, frame) ? 1 : 0;
            }
        const uint64_t replaced = table.TakeReplaced();
        std::printf("%s: kept choices: %zu spheres (%u lit, %u lights offered at most), %u found again, %u the same, %llu pushed out\n",
                    name.c_str(), spheres.size(), lit, most, found, same, static_cast<unsigned long long>(replaced));
        Check(found == same && found > 0, (name + ": a kept choice is the choice worked out again (lights, order, distances, count)").c_str());
        Check(found + replaced >= spheres.size() && replaced * 100 < spheres.size(),
              (name + ": every sphere kept is found again, under 1% pushed out of 16384 places").c_str());
        Check(stale == 0 && lit > 0, (name + ": no choice is given under another stamp (other lights, another scale)").c_str());
        // Another scale is another choice for some spheres only through ties' rounding: the stamp alone makes them stale,
        // whatever the answer. What the test holds is that the same scale gives the same answer.

        // Chunks: 33.33-yard squares around the lights, heights some yards about the light's.
        GroundTable grounds;
        struct Chunk
        {
            Box box;
            float square[4];
        };
        std::vector<Chunk> chunks;
        const float side = 100.0f / 3.0f;
        std::set<std::pair<int, int>> seen;
        for (uint32_t k = 0; k < 4000 && chunks.size() < 1200; ++k) {
            const Vec3& by = l.at[static_cast<size_t>(unit() * static_cast<float>(l.at.size() - 1))];
            const int cx = static_cast<int>(std::floor((by.x + (unit() - 0.5f) * 120.0f) / side));
            const int cy = static_cast<int>(std::floor((by.y + (unit() - 0.5f) * 120.0f) / side));
            if (!seen.insert({cx, cy}).second)
                continue;
            const float low = by.z - 4.0f - unit() * 20.0f;
            Chunk c;
            c.box = {{cx * side, cy * side, low}, {(cx + 1) * side, (cy + 1) * side, low + 2.0f + unit() * 40.0f}};
            c.square[0] = c.box.b.x, c.square[1] = c.box.b.y, c.square[2] = c.box.t.x, c.square[3] = c.box.t.y;
            chunks.push_back(c);
        }
        uint32_t keptChunks = 0, past = 0;
        for (const Chunk& c : chunks) {
            KeptGround now;
            if (GroundOf(l, c.box, now)) {
                grounds.Store(c.square, 3, frame) = now;
                ++keptChunks;
            } else
                ++past;
        }
        uint32_t groundFound = 0, groundSame = 0, pastFound = 0;
        ++frame;
        for (size_t k = chunks.size(); k-- > 0;) {
            const Chunk& c = chunks[k];
            const KeptGround* kept = grounds.Find(c.square, 3, frame);
            KeptGround now;
            const bool keepable = GroundOf(l, c.box, now);
            groundFound += kept ? 1 : 0;
            groundSame += kept && keepable && *kept == now ? 1 : 0;
            pastFound += kept && !keepable ? 1 : 0;
        }
        const uint64_t groundReplaced = grounds.TakeReplaced();
        std::printf("%s: kept grounds: %zu chunks, %u kept (%u reached by more than %u lights, never kept), %u found again, %u the "
                    "same, %llu pushed out\n",
                    name.c_str(), chunks.size(), keptChunks, past, kKeptGroundLights, groundFound, groundSame,
                    static_cast<unsigned long long>(groundReplaced));
        Check(groundFound == groundSame && groundFound > 0 && pastFound == 0,
              (name + ": a kept ground is the box and lights worked out again, in the same order").c_str());
        Check(groundFound + groundReplaced >= keptChunks, (name + ": every chunk kept is found again or was pushed out").c_str());

        // What a choice costs on this machine, worked out and found (told, not checked).
        using Clock = std::chrono::steady_clock;
        const auto t0 = Clock::now();
        uint32_t sink = 0;
        for (int round = 0; round < 20; ++round)
            for (const Sphere& s : spheres)
                sink += ChooseAlone(l, {s.v[0], s.v[1], s.v[2]}, s.v[3], scale).count;
        const auto t1 = Clock::now();
        for (int round = 0; round < 20; ++round)
            for (const Sphere& s : spheres) {
                const KeptChoice* kept = table.Find(s.v, 7, frame);
                sink += kept ? kept->count : 0;
            }
        const auto t2 = Clock::now();
        const double calls = 20.0 * static_cast<double>(spheres.size());
        std::printf("%s: a choice worked out %.3f us, found kept %.3f us (this machine, %u)\n", name.c_str(),
                    std::chrono::duration<double, std::micro>(t1 - t0).count() / calls,
                    std::chrono::duration<double, std::micro>(t2 - t1).count() / calls, sink);
    }

    /// The table itself: found by the four floats' bits under a stamp, the place of a new answer.
    void Kept()
    {
        KeptTable<int, 0> one; // a single bucket of four
        const float a[4] = {1.0f, 2.0f, 3.0f, 4.0f}, b[4] = {1.0f, 2.0f, 3.0f, 4.5f}, c[4] = {9.0f, 2.0f, 3.0f, 4.0f};
        const float d[4] = {1.0f, 8.0f, 3.0f, 4.0f}, e[4] = {1.0f, 2.0f, 7.0f, 4.0f};
        const float zero[4] = {0.0f, 2.0f, 3.0f, 4.0f}, minusZero[4] = {-0.0f, 2.0f, 3.0f, 4.0f};
        Check(one.Find(a, 1, 1) == nullptr, "kept: nothing found in an empty table");
        one.Store(a, 1, 1) = 10;
        Check(one.Find(a, 1, 2) && *one.Find(a, 1, 2) == 10, "kept: an answer is found by its four floats under its stamp");
        Check(one.Find(a, 2, 2) == nullptr, "kept: not under another stamp");
        Check(one.Find(b, 1, 2) == nullptr, "kept: not for another fourth float");
        one.Store(zero, 1, 2) = 5;
        Check(one.Find(minusZero, 1, 2) == nullptr && one.Find(zero, 1, 2), "kept: the floats are compared bit for bit (0 is not -0)");
        one.Store(a, 1, 3) = 11;
        Check(*one.Find(a, 1, 3) == 11 && one.TakeReplaced() == 0, "kept: the same key's answer written over, nothing pushed out");
        // The bucket filled (a, zero, b, c), a and b used last: d takes the place of the one used longest ago (zero).
        one.Store(b, 1, 4) = 20;
        one.Store(c, 1, 5) = 30;
        one.Find(a, 1, 6);
        one.Store(d, 1, 7) = 40;
        Check(one.Find(zero, 1, 7) == nullptr && one.Find(a, 1, 7) && one.Find(b, 1, 7) && one.Find(c, 1, 7) && one.Find(d, 1, 7) &&
                  one.TakeReplaced() == 1,
              "kept: a full bucket gives up the answer used longest ago");
        // An answer of another stamp goes first, whatever its age.
        one.Store(e, 2, 8) = 50;
        Check(one.TakeReplaced() == 0 && one.Find(e, 2, 8) && *one.Find(e, 2, 8) == 50,
              "kept: a new stamp's answer takes the place of an old stamp's, nothing live pushed out");
        one.Store(a, 2, 9) = 60;
        Check(one.TakeReplaced() == 0 && *one.Find(a, 2, 9) == 60 && one.Find(e, 2, 9),
              "kept: the old stamp's answers give their places first, none of the new stamp pushed out");
        one.Clear();
        Check(one.Find(a, 2, 9) == nullptr && one.Find(e, 2, 9) == nullptr, "kept: cleared");

        KeptChoice x, y;
        x.count = y.count = 2, x.offered = y.offered = 7;
        x.light[0] = y.light[0] = 3, x.light[1] = y.light[1] = 9, x.distance2[0] = y.distance2[0] = 1.5f, x.distance2[1] = y.distance2[1] = 2.5f;
        x.light[2] = 100; // past the count: not part of the choice
        Check(x == y, "kept: two choices are the same by their count, offered, lights and distances");
        y.light[1] = 8;
        Check(!(x == y), "kept: another light is another choice");
        y.light[1] = 9, y.distance2[1] = 2.5000002f;
        Check(!(x == y), "kept: another distance is another choice");

        KeptOn("made-up lights", MadeUp());
        for (const std::string& path : Split(std::getenv("WXL_MAP_LIGHTS"))) {
            std::ifstream in(path, std::ios::binary);
            if (!in)
                continue; // RealFiles tells it
            const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            KeptOn(path.substr(path.find_last_of("/\\") + 1), Make(Parse(bytes)));
        }
    }

    /// wxl.gxnative v4: 48-byte WXL_GxNativeLight packing for point and spot lights.
    void NativeLightsV4()
    {
        static_assert(sizeof(WXL_GxNativeLight) == 48, "WXL_GxNativeLight must be 48 bytes");
        const Attenuation att = Attenuate(4.0f, 32.0f);
        const WXL_GxNativeLight pt = PackNativeLight({10.5f, -20.25f, 3.0f}, 32.0f, {1.2f, 0.8f, 0.4f}, att, nullptr);
        Check(Near(pt.position[0], 10.5f) && Near(pt.position[1], -20.25f) && Near(pt.position[2], 3.0f) && Near(pt.radius, 32.0f),
              "native light v4: point position and radius preserved");
        Check(Near(pt.color[0], 1.2f) && Near(pt.color[1], 0.8f) && Near(pt.color[2], 0.4f) && Near(pt.intensity, 1.0f),
              "native light v4: point colour and intensity preserved");
        Check((pt.flags & kNativeLightFlagSpot) == 0u && (pt.flags & kNativeLightFlagAtten) != 0u,
              "native light v4: point flags mark attenuation and not spot");
        const float ptC = wxl_modern_adt::fog::half::Float(pt.flags >> 16);
        float ptQ = 0.0f;
        std::memcpy(&ptQ, &pt.pad[0], sizeof ptQ);
        Check(Near(ptC, att.constant, 2e-3f) && Near(ptQ, att.quadratic, 1e-6f),
              "native light v4: point constant (fp16) and quadratic (fp32) round-trip cleanly");

        const Cone spot{{0.6f, -0.48f, -0.64f}, 0.90f, 0.72f};
        const WXL_GxNativeLight sp = PackNativeLight({1.0f, 2.0f, 12.0f}, 24.0f, {0.9f, 0.7f, 0.5f}, att, &spot);
        Check((sp.flags & kNativeLightFlagSpot) != 0u && (sp.flags & kNativeLightFlagDirNeg) != 0u,
              "native light v4: spot flags mark spot and negative dir.z");
        const float dx = wxl_modern_adt::fog::half::Float(sp.pad[1] & 0xFFFFu);
        const float dy = wxl_modern_adt::fog::half::Float(sp.pad[1] >> 16);
        const float dz = -std::sqrt(std::max(1.0f - dx * dx - dy * dy, 0.0f));
        const float cosIn = wxl_modern_adt::fog::half::Float(sp.pad[2] & 0xFFFFu);
        const float cosOut = wxl_modern_adt::fog::half::Float(sp.pad[2] >> 16);
        Check(Near(dx, 0.6f, 2e-3f) && Near(dy, -0.48f, 2e-3f) && Near(dz, -0.64f, 3e-3f),
              "native light v4: spot direction round-trips cleanly");
        Check(Near(cosIn, 0.90f, 2e-3f) && Near(cosOut, 0.72f, 2e-3f),
              "native light v4: spot cone cosines round-trip cleanly");
    }
}

int main()
{
    ParseMadeUp();
    Terms();
    Rules();
    Animations();
    Grid();
    Choice();
    TerrainEdges();
    RealFiles();
    Kept();
    NativeLightsV4();
    return test::Result();
}
