// SPDX-License-Identifier: GPL-3.0-or-later
// The retail map lights, the _lgt.wdt reader: made-up files, then (WXL_MAP_LIGHTS) each real file read whole and its tiles
// checked against its positions.

#include "MapLightsFixture.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

namespace maplight_test
{
    namespace
    {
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

}
