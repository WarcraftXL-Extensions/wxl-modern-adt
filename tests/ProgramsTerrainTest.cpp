// SPDX-License-Identifier: GPL-3.0-or-later
// The terrain pixel programs of every family beside the client's: the client's colour with the height blend off, retail's
// shares with it on, and a chunk of five to eight layers drawn in parts adding up to one blend of all its layers.

#include "ProgramsFixture.hpp"

#include <algorithm>
#include <map>

namespace programs_test
{
    void TerrainFamilies(const std::string& ours, const std::string& stock)
    {
        constexpr int kSamples = 400, kHeightSamples = 100;
        for (const Family& f : kFamilies) {
            const Container mine = ReadContainer(ReadFile(ours + "/Pixel/ps_3_0/" + f.ours + ".bls"));
            const Container client = ReadContainer(ReadFile(stock + "/Pixel/ps_3_0/" + f.client + ".bls"));
            Check(mine.error.empty() && mine.programs.size() == f.count && client.programs.size() == f.count,
                  std::string(f.ours) + ": " + std::to_string(mine.programs.size()) + " programs beside " + f.client + "'s " +
                      std::to_string(client.programs.size()) + (mine.error.empty() ? "" : " (" + mine.error + ")"));
            if (mine.programs.size() != f.count || client.programs.size() != f.count)
                continue;

            uint32_t same = 0, mapped = 0, heightRight = 0, heightRuns = 0;
            float worst = 0.0f, worstHeight = 0.0f;
            std::string first;
            for (uint32_t index = 0; index < f.count; ++index) {
                const Permutation p = Decode(f, index);
                Machine ourMachine(mine.programs[index].code), theirMachine(client.programs[index].code);
                const bool readsBlend = p.layers > 1 || p.big || !Cascades(f, p.mode);
                const slots::Map map = slots::MapOf(f.shadow, 0, p.layers, readsBlend, false, p.layers > 1 ? p.layers : 0);
                Texels tx;
                tx.pcf = Pcf(f);
                tx.cube = p.env != 0;
                // The client's program binds its layers on s0.., its alphas on s(layers): our map gives the same.
                const Binding bound(tx, f.shadow, map);
                Random r{0x51u + index * 7919u + static_cast<uint64_t>(f.shadow) * 104729u};

                // Identity: the height blend off, the client's colour.
                bool ok = ourMachine.Valid() && theirMachine.Valid();
                for (int s = 0; s < kSamples && ok; ++s) {
                    Binding b = bound;
                    b.texels.seed = static_cast<uint32_t>(s + 1);
                    const Inputs in = MakeInputs(r, f.shadow != slots::kNone);
                    const float d = Distance(Run(ourMachine, in, b), Run(theirMachine, in, b));
                    worst = std::fmax(worst, d);
                    if (!(d <= 2.0e-5f)) {
                        ok = false;
                        if (first.empty())
                            first = std::to_string(index) + " sample " + std::to_string(s) + " off by " + std::to_string(d) +
                                    ourMachine.error + theirMachine.error;
                    }
                }
                same += ok ? 1 : 0;

                // Its samplers where the runtime binds them (the client's own for its layers, alphas and shadow maps).
                std::map<uint32_t, uint32_t> want;
                for (uint32_t k = 0; k < p.layers; ++k)
                    want[static_cast<uint32_t>(map.layer[k])] = k == 0 && p.env ? kTextureCube : kTexture2d;
                if (map.blend >= 0)
                    want[static_cast<uint32_t>(map.blend)] = kTexture2d;
                for (uint32_t k = 0; k < slots::kMaxLayers; ++k)
                    if (map.height[k] >= 0)
                        want[static_cast<uint32_t>(map.height[k])] = kTexture2d;
                for (const auto& [slot, type] : theirMachine.Samplers())
                    if (slots::ShadowSlot(f.shadow, slot))
                        want[slot] = type;
                mapped += ourMachine.Samplers() == want ? 1 : 0;

                // The height blend on: retail's shares, against the reference (A read back from the client's program).
                if (p.layers > 1) {
                    ++heightRuns;
                    const Chunk chunk{p.layers, p.layers, p.env != 0, f.shadow != slots::kNone, !p.big};
                    bool hok = true;
                    for (int s = 0; s < kHeightSamples && hok; ++s) {
                        Binding b = bound;
                        b.texels.seed = static_cast<uint32_t>(1000 + s);
                        Inputs in = MakeInputs(r, f.shadow != slots::kNone);
                        in.rows[slots::kHeightOnRow] = {1, 0, 0, 0};
                        if (p.env)
                            in.rows[slots::kHeightScaleRow][0] = 0.0f;   // a cube-mapped layer has no height
                        bool lit[8];
                        for (uint32_t k = 0; k < 8; ++k)
                            lit[k] = !p.unlit || (k < 4 && in.rows[1][k] != 0.0f);
                        const float shadow = ClientShadow(client, f, p.mode, in, chunk, b.texels);
                        // Cascades of the client's one-layer programs leave the chunk's own shadow out, as its others do.
                        const float d = Distance(Run(ourMachine, in, b), Reference(in, chunk, b.texels, true, lit, shadow));
                        worstHeight = std::fmax(worstHeight, d);
                        hok = d <= 2.0e-4f;
                    }
                    heightRight += hok ? 1 : 0;
                }
            }
            Check(same == f.count, std::string(f.ours) + ", height blend off: " + std::to_string(same) + " of " + std::to_string(f.count) +
                                       " permutations the client's colour on " + std::to_string(kSamples) + " samples (worst " +
                                       std::to_string(worst) + ")" + (first.empty() ? "" : ", first: " + first));
            Check(mapped == f.count, std::string(f.ours) + ": " + std::to_string(mapped) + " of " + std::to_string(f.count) +
                                         " read their textures where the runtime binds them");
            Check(heightRight == heightRuns, std::string(f.ours) + ", height blend on: " + std::to_string(heightRight) + " of " +
                                                 std::to_string(heightRuns) + " permutations of two layers or more give retail's shares (worst " +
                                                 std::to_string(worstHeight) + ")");

            // A chunk of five to eight layers in parts: the opaque first part and the added others give one blend of all.
            const Container parts = ReadContainer(ReadFile(ours + "/Pixel/ps_3_0/" + f.pass + ".bls"));
            const uint32_t modes = f.shadow >= slots::kTerrain3 ? 3 : 1;
            Check(parts.error.empty() && parts.programs.size() == slots::kPartSlots * slots::kTotals * modes,
                  std::string(f.pass) + ": " + std::to_string(parts.programs.size()) + " programs");
            if (parts.programs.size() != slots::kPartSlots * slots::kTotals * modes)
                continue;
            for (const bool height : {false, true}) {
                uint32_t right = 0, runs = 0, draws = 0;
                float worstParts = 0.0f;
                for (uint32_t mode = 1; mode <= modes; ++mode)
                    for (uint32_t total = 5; total <= 8; ++total)
                        for (const bool env : {false, true}) {
                            ++runs;
                            const Chunk chunk{4, total, env, f.shadow != slots::kNone, false};
                            const uint32_t per = slots::PartLayers(f.shadow, total), count = slots::Parts(f.shadow, total);
                            Random r{0x9Du + total * 31u + mode * 977u + (env ? 7u : 0u) + (height ? 3u : 0u)};
                            Texels tx;
                            tx.pcf = Pcf(f);
                            tx.cube = env;
                            bool ok = true;
                            for (int s = 0; s < kHeightSamples && ok; ++s) {
                                tx.seed = static_cast<uint32_t>(5000 + s);
                                Inputs in = MakeInputs(r, f.shadow != slots::kNone);
                                in.rows[slots::kHeightOnRow] = {height ? 1.0f : 0.0f, 0, 0, 0};
                                if (env)
                                    in.rows[slots::kHeightScaleRow][0] = 0.0f;
                                bool lit[8];
                                for (uint32_t k = 0; k < 8; ++k)
                                    lit[k] = in.rows[slots::kLitMaskRow + k / 4][k % 4] != 0.0f;
                                Vec sum{};
                                for (uint32_t part = 0; part < count; ++part) {
                                    const uint32_t firstLayer = part * per;
                                    const slots::Map map = slots::MapOf(f.shadow, firstLayer, std::min(per, total - firstLayer), true, true, total);
                                    Machine m(parts.programs[slots::PartIndex(mode, total, part, env)].code);
                                    const Vec out = Run(m, in, Binding(tx, f.shadow, map));
                                    for (int ch = 0; ch < 3; ++ch)
                                        sum[ch] += out[ch];
                                    sum[3] = out[3];
                                    draws += s == 0 ? 1 : 0;
                                    ok = ok && m.Valid() && m.Samplers().size() <= slots::kSamplers;
                                }
                                const float shadow = ClientShadow(client, f, mode, in, chunk, tx);
                                const float d = Distance(sum, Reference(in, chunk, tx, height, lit, shadow));
                                worstParts = std::fmax(worstParts, d);
                                ok = ok && d <= 2.0e-4f;
                            }
                            right += ok ? 1 : 0;
                        }
                Check(right == runs, std::string(f.pass) + ", height blend " + Name(height) + ": " + std::to_string(right) + " of " +
                                         std::to_string(runs) + " chunks of 5 to 8 layers (" + std::to_string(draws) +
                                         " draws) one blend of all their layers (worst " + std::to_string(worstParts) + ")");
            }
        }
    }
}
