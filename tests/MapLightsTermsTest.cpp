// SPDX-License-Identifier: GPL-3.0-or-later
// The retail map lights: the client's point light terms, the rules, the flicker and the day, the choice by what a light gives a
// draw, and the native light packing.

#include "MapLightsFixture.hpp"

#include "fog/Half.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>

namespace maplight_test
{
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
