// SPDX-License-Identifier: GPL-3.0-or-later
// The terrain's vertex program with every map light, beside the client's.

#include "ProgramsFixture.hpp"

namespace programs_test
{
    /// The terrain's vertex program with every map light (TerrainLightsVertex, programs/TerrainVertex.hlsl) against the
    /// client's (Vertex/vs_3_0/Terrain.bls, 128): with no light the client's permutation without point lights, with three the
    /// client's with them (its rows c28-c36 as ours c50-c58, the end's window off), every output it declares the same; then
    /// a light faded to 0 over the last quarter of its reach, and 32 lights summed.
    void TerrainLightsVertex(const std::string& ours, const std::string& stock)
    {
        const Container client = ReadContainer(ReadFile(stock + "/Vertex/vs_3_0/Terrain.bls"));
        const Container mine = ReadContainer(ReadFile(ours + "/Vertex/vs_3_0/TerrainLightsVertex.bls"));
        Check(client.error.empty() && client.programs.size() == 128, "Terrain.bls: the client's 128 vertex programs");
        Check(mine.error.empty() && mine.programs.size() == 64, "TerrainLightsVertex: 64 programs (" + mine.error + ")");
        if (client.programs.size() != 128 || mine.programs.size() != 64)
            return;
        // The outputs the client's programs declare (usage, index).
        const std::pair<uint32_t, uint32_t> outputs[] = {{kPosition, 0}, {kColor, 0}, {kColor, 1}, {kTexcoord, 0}, {kTexcoord, 1},
                                                         {kTexcoord, 2}, {kTexcoord, 3}, {kTexcoord, 4}, {kTexcoord, 5},
                                                         {kTexcoord, 6}, {kFog, 0}};
        uint32_t right = 0, declared = 0;
        float worst = 0.0f;
        std::string first;
        for (uint32_t p = 0; p < 64; ++p) {
            for (uint32_t lights = 0; lights <= 3; lights += 3) {
                Machine theirs(client.programs[(lights ? 64 : 0) + p].code), mineM(mine.programs[p].code);
                bool same = theirs.Valid() && mineM.Valid() && !mineM.Pixel();
                for (const auto& key : outputs)
                    same = same && (theirs.Output(key.first, key.second) >= 0) == (mineM.Output(key.first, key.second) >= 0);
                declared += same ? 1 : 0;
                Random r{0x7E5u + p * 7919u + lights * 104729u};
                bool ok = same;
                for (int s = 0; s < 200 && ok; ++s) {
                    Vec rows[49]{};
                    for (Vec& row : rows)
                        for (float& x : row)
                            x = r.Range(-1.0f, 1.0f);
                    rows[3] = {r.Range(-50.0f, 50.0f), r.Range(-50.0f, 50.0f), r.Range(-50.0f, 50.0f), 1.0f};
                    rows[12] = {r.Range(0.001f, 0.01f), r.Range(0.0f, 0.5f), r.Range(0.5f, 2.0f), 0};
                    rows[27][3] = r.Range(1.0f, 16.0f);
                    for (uint32_t k = 0; k < 3; ++k) {
                        rows[28 + 3 * k] = {r.Range(-30.0f, 30.0f), r.Range(-30.0f, 30.0f), r.Range(-30.0f, 30.0f), 1.0f};
                        rows[29 + 3 * k] = {r.Unit(), r.Unit(), r.Unit(), 0.0f};
                        rows[30 + 3 * k] = {r.Range(0.2f, 1.0f), r.Range(0.0f, 0.3f), r.Range(0.001f, 0.05f), 0.0f};
                    }
                    Vec position{r.Range(-40.0f, 40.0f), r.Range(-40.0f, 40.0f), r.Range(-40.0f, 40.0f), 1.0f};
                    Vec normal{r.Range(-1.0f, 1.0f), r.Range(-1.0f, 1.0f), r.Range(0.2f, 1.0f), 0.0f};
                    const float len = std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
                    for (int k = 0; k < 3; ++k)
                        normal[k] /= len;
                    const Vec color{r.Unit(), r.Unit(), r.Unit(), r.Unit()};
                    for (Machine* m : {&theirs, &mineM}) {
                        for (uint32_t k = 0; k < 256; ++k)
                            m->c[k] = {};
                        for (uint32_t k = 0; k < 49; ++k)
                            m->c[k] = rows[k];
                        auto put = [&](uint32_t usage, const Vec& value) {
                            const int reg = m->Input(usage, 0);
                            if (reg >= 0)
                                m->v[reg] = value;
                        };
                        put(kPosition, position);
                        put(kNormal, normal);
                        put(kColor, color);
                    }
                    // Ours: the count, then each light's three rows (w 0: the end's window off, as the client has none).
                    mineM.c[49] = {static_cast<float>(lights), 0, 0, 0};
                    for (uint32_t k = 0; k < lights; ++k) {
                        mineM.c[50 + 4 * k] = {rows[28 + 3 * k][0], rows[28 + 3 * k][1], rows[28 + 3 * k][2], 0.0f};
                        mineM.c[51 + 4 * k] = rows[29 + 3 * k];
                        mineM.c[52 + 4 * k] = rows[30 + 3 * k];
                        mineM.c[53 + 4 * k] = {0.0f, 0.0f, 0.0f, 0.0f};
                    }
                    ok = theirs.Run() && mineM.Run();
                    for (const auto& key : outputs) {
                        const int a = theirs.Output(key.first, key.second), b = mineM.Output(key.first, key.second);
                        if (a < 0 || b < 0)
                            continue;
                        for (int ch = 0; ch < 4; ++ch) {
                            const float want = theirs.o[a][ch];
                            const float d = std::fabs(mineM.o[b][ch] - want) / std::fmax(1.0f, std::fabs(want));
                            worst = std::fmax(worst, d != d ? INFINITY : d);
                            ok = ok && d <= 1.0e-4f;
                        }
                    }
                }
                right += ok ? 1 : 0;
                if (!ok && first.empty())
                    first = "permutation " + std::to_string(p) + " with " + std::to_string(lights) + " lights" +
                            (mineM.error.empty() ? "" : " (" + mineM.error + ")") + (theirs.error.empty() ? "" : " (client: " + theirs.error + ")");
            }
        }
        Check(declared == 128, "TerrainLightsVertex: " + std::to_string(declared) + " of 128 runs declare the client's outputs (usage, index)");
        Check(right == 128, "TerrainLightsVertex: " + std::to_string(right) + " of 128 (64 permutations, 0 and 3 lights) give every "
                                "output the client's program gives on 200 sampled vertices (worst " + std::to_string(worst) + ")" +
                                (first.empty() ? "" : ", first: " + first));

        // The end's window and many lights: one light straight above the vertex (N.L 1), view = world (identity rows).
        Machine m(mine.programs[4].code); // 1 layer, vertex colour, nothing else
        auto level = [&](float distance, float end, uint32_t count, Vec spot = Vec{0, 0, 0, 0}, float cosInner = 0.0f) {
            for (uint32_t k = 0; k < 256; ++k)
                m.c[k] = {};
            m.c[0] = {1, 0, 0, 0}, m.c[1] = {0, 1, 0, 0}, m.c[2] = {0, 0, 1, 0}, m.c[3] = {0, 0, 0, 1};
            m.c[12] = {0, 1, 1, 0};
            m.c[49] = {static_cast<float>(count), 0, 0, 0};
            for (uint32_t k = 0; k < count && 53 + 4 * k < 256; ++k) {
                m.c[50 + 4 * k] = {0, 0, distance, end > 0 ? 4.0f / end : 0.0f};
                m.c[51 + 4 * k] = {0.01f, 0.01f, 0.01f, cosInner};
                m.c[52 + 4 * k] = {1, 0, 0, 0};
                m.c[53 + 4 * k] = spot;
            }
            m.v[m.Input(kPosition, 0)] = {0, 0, 0, 1};
            m.v[m.Input(kNormal, 0)] = {0, 0, 1, 0};
            m.v[m.Input(kColor, 0)] = {1, 1, 1, 1};
            m.Run();
            return m.o[m.Output(kColor, 0)][0];
        };
        Check(std::fabs(level(5.0f, 20.0f, 1) - 0.01f) < 1e-6f, "TerrainLightsVertex: a light within 3/4 of its reach is whole");
        Check(std::fabs(level(17.5f, 20.0f, 1) - 0.005f) < 1e-6f, "TerrainLightsVertex: halfway through the last quarter, half (smoothstep)");
        Check(level(20.0f, 20.0f, 1) == 0.0f && level(30.0f, 20.0f, 1) == 0.0f, "TerrainLightsVertex: at and past its reach, nothing");
        Check(std::fabs(level(5.0f, 20.0f, 48) - 0.48f) < 1e-5f, "TerrainLightsVertex: 48 lights summed");
        Check(std::fabs(level(5.0f, 20.0f, 50) - 0.48f) < 1e-5f, "TerrainLightsVertex: past 48 the program stops (MAX_LIGHTS)");
        // A spot above the vertex: shining down it lights it whole, shining sideways (90 degrees, past an outer half angle
        // of 60) not at all, at 45 degrees between its inner (30) and outer (60) half angles partly.
        const float cos30 = 0.8660254f, cos60 = 0.5f;
        Check(std::fabs(level(5.0f, 20.0f, 1, Vec{0, 0, -1, cos60}, cos30) - 0.01f) < 1e-6f, "TerrainLightsVertex: a spot shining at the vertex, whole");
        Check(level(5.0f, 20.0f, 1, Vec{1, 0, 0, cos60}, cos30) == 0.0f, "TerrainLightsVertex: a spot shining away, nothing");
        const float half = level(5.0f, 20.0f, 1, Vec{0.7071068f, 0, -0.7071068f, cos60}, cos30);
        Check(half > 0.0f && half < 0.01f, "TerrainLightsVertex: a spot at 45 degrees, between its angles, partly");
    }
}
