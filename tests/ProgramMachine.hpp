// SPDX-License-Identifier: GPL-3.0-or-later
// A ps_3_0 / vs_3_0 interpreter: one invocation of a Direct3D 9 program on given inputs, constants and textures.

#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace programs
{
    using Vec = std::array<float, 4>;

    /// D3DDECLUSAGE values the terrain programs declare.
    enum Usage : uint32_t
    {
        kPosition = 0,
        kNormal = 3,
        kTexcoord = 5,
        kColor = 10,
        kFog = 11,
    };

    /// A sampler's declared texture type (D3DSAMPLER_TEXTURE_TYPE >> 27).
    enum TextureType : uint32_t
    {
        kTexture2d = 2,
        kTextureCube = 3,
        kTextureVolume = 4,
    };

    class Machine
    {
    public:
        /// What a texture read answers: sampler, coordinates (texld: as given; texldl: w the level).
        std::function<Vec(uint32_t sampler, const Vec& at)> sample;
        Vec c[256]{};
        Vec v[16]{};
        Vec o[16]{};
        Vec oc[4]{};
        Vec misc[2]{};   // vPos (0) and vFace (1)
        bool killed = false;   // a texkill (clip) ended the last run
        std::string error;

        explicit Machine(std::vector<uint32_t> words) : m_code(std::move(words)) { Scan(); }

        bool Pixel() const { return !m_code.empty() && (m_code[0] & 0xFFFF0000u) == 0xFFFF0000u; }
        bool Valid() const { return error.empty(); }

        /// The register of an input or output of (usage, index), or -1 when the program does not declare it.
        int Input(uint32_t usage, uint32_t index) const { return Find(m_inputs, usage, index); }
        int Output(uint32_t usage, uint32_t index) const { return Find(m_outputs, usage, index); }

        /// The samplers the program declares, by index: their texture type.
        const std::map<uint32_t, uint32_t>& Samplers() const { return m_samplers; }
        /// The constants the program defines itself (def), which no row it is given overrides.
        bool Defined(uint32_t row) const { return m_defined[row]; }

        /// One invocation: the defined constants over the given rows, then the code.
        bool Run()
        {
            for (uint32_t k = 0; k < 256; ++k)
                if (m_defined[k])
                    c[k] = m_defs[k];
            for (Vec& r : m_r)
                r = {};
            for (Vec& x : o)
                x = {};
            for (Vec& x : oc)
                x = {};
            m_loops.clear();
            killed = false;
            for (size_t pc = 0; pc < m_ops.size() && error.empty();)
                pc = Step(pc);
            return error.empty();
        }

    private:
        struct Op
        {
            uint32_t opcode = 0, control = 0;
            size_t at = 0, length = 0;
            size_t jump = 0;   // if/ifc/else: past the matching else or endif; rep/loop: past endrep; endrep: its rep
        };

        std::vector<uint32_t> m_code;
        std::vector<Op> m_ops;
        std::map<std::pair<uint32_t, uint32_t>, uint32_t> m_inputs, m_outputs;
        std::map<uint32_t, uint32_t> m_samplers;
        Vec m_defs[256]{};
        bool m_defined[256]{};
        int32_t m_defi[16][4]{};
        bool m_defb[16]{};
        Vec m_r[32]{};
        int32_t m_a0[4]{};
        int32_t m_aL = 0;
        struct Loop
        {
            size_t start;
            int32_t left;
            int32_t step;
        };
        std::vector<Loop> m_loops;

        static int Find(const std::map<std::pair<uint32_t, uint32_t>, uint32_t>& m, uint32_t usage, uint32_t index)
        {
            const auto it = m.find({usage, index});
            return it == m.end() ? -1 : static_cast<int>(it->second);
        }

        static uint32_t Type(uint32_t t) { return ((t >> 28) & 7) | ((t >> 8) & 0x18); }
        static uint32_t Number(uint32_t t) { return t & 0x7FF; }
        static float Float(uint32_t u)
        {
            float f;
            std::memcpy(&f, &u, 4);
            return f;
        }

        /// The ops in order, the declarations and definitions read, flow control matched.
        void Scan()
        {
            if (m_code.empty()) {
                error = "empty";
                return;
            }
            std::vector<size_t> open;
            for (size_t i = 1; i < m_code.size();) {
                const uint32_t t = m_code[i];
                const uint32_t opcode = t & 0xFFFF;
                if (opcode == 0xFFFF)
                    break;
                if (opcode == 0xFFFE) {
                    i += 1 + ((t >> 16) & 0x7FFF);
                    continue;
                }
                const size_t length = (t >> 24) & 0xF;
                Op op{opcode, (t >> 16) & 0xFF, i + 1, length, 0};
                if (opcode == 31)
                    Declare(m_code[i + 1], m_code[i + 2]);
                else if (opcode == 81) {
                    const uint32_t row = Number(m_code[i + 1]);
                    m_defined[row] = true;
                    m_defs[row] = {Float(m_code[i + 2]), Float(m_code[i + 3]), Float(m_code[i + 4]), Float(m_code[i + 5])};
                } else if (opcode == 48) {
                    for (int k = 0; k < 4; ++k)
                        m_defi[Number(m_code[i + 1]) & 15][k] = static_cast<int32_t>(m_code[i + 2 + k]);
                } else if (opcode == 47)
                    m_defb[Number(m_code[i + 1]) & 15] = m_code[i + 2] != 0;
                else {
                    const size_t index = m_ops.size();
                    if (opcode == 40 || opcode == 41 || opcode == 38 || opcode == 27)
                        open.push_back(index);
                    else if (opcode == 42) {
                        if (open.empty()) {
                            error = "else without if";
                            return;
                        }
                        m_ops[open.back()].jump = index + 1;
                        open.back() = index;
                    } else if (opcode == 44 || opcode == 45) {   // break / breakc: the innermost open rep or loop
                        size_t loop = SIZE_MAX;
                        for (size_t k = open.size(); k-- > 0;)
                            if (m_ops[open[k]].opcode == 38 || m_ops[open[k]].opcode == 27) {
                                loop = open[k];
                                break;
                            }
                        if (loop == SIZE_MAX) {
                            error = "break outside a loop";
                            return;
                        }
                        op.jump = loop;
                    } else if (opcode == 43 || opcode == 39 || opcode == 29) {
                        if (open.empty()) {
                            error = "unmatched end";
                            return;
                        }
                        const size_t start = open.back();
                        open.pop_back();
                        m_ops[start].jump = index + 1;
                        op.jump = start;
                    }
                    m_ops.push_back(op);
                }
                i += 1 + length;
            }
            if (!open.empty())
                error = "unclosed flow control";
        }

        void Declare(uint32_t dcl, uint32_t reg)
        {
            const uint32_t type = Type(reg), number = Number(reg);
            const std::pair<uint32_t, uint32_t> key{dcl & 0x1F, (dcl >> 16) & 0xF};
            if (type == 10)
                m_samplers[number] = (dcl >> 27) & 0xF;
            else if (type == 1)
                m_inputs[key] = number;
            else if (type == 6)
                m_outputs[key] = number;
        }

        /// A source operand: its register's value through relative addressing, swizzle and modifier.
        Vec Source(size_t& at)
        {
            const uint32_t t = m_code[at++];
            const uint32_t type = Type(t);
            int32_t number = static_cast<int32_t>(Number(t));
            if (t & 0x2000) {
                const uint32_t rel = m_code[at++];
                const uint32_t component = (rel >> 16) & 3;
                number += Type(rel) == 15 ? m_aL : m_a0[component];
            }
            Vec value{};
            switch (type) {
            case 0: value = m_r[number & 31]; break;
            case 1: value = v[number & 15]; break;
            case 2: value = number >= 0 && number < 256 ? c[number] : Vec{}; break;
            case 3: value = {static_cast<float>(m_a0[0]), static_cast<float>(m_a0[1]), static_cast<float>(m_a0[2]),
                             static_cast<float>(m_a0[3])}; break;
            case 7: for (int k = 0; k < 4; ++k) value[k] = static_cast<float>(m_defi[number & 15][k]); break;
            case 14: value = {m_defb[number & 15] ? 1.0f : 0.0f, 0, 0, 0}; break;
            case 15: value = {static_cast<float>(m_aL), 0, 0, 0}; break;
            case 10: value = {static_cast<float>(number), 0, 0, 0}; break;
            case 17: value = misc[number & 1]; break;
            default: error = "source register type " + std::to_string(type); break;
            }
            Vec s;
            for (int k = 0; k < 4; ++k)
                s[k] = value[(t >> (16 + 2 * k)) & 3];
            switch ((t >> 24) & 0xF) {
            case 0: break;
            case 1: for (float& x : s) x = -x; break;
            case 11: for (float& x : s) x = std::fabs(x); break;
            case 12: for (float& x : s) x = -std::fabs(x); break;
            case 6: for (float& x : s) x = 1.0f - x; break;
            case 7: for (float& x : s) x = 2.0f * x; break;
            case 8: for (float& x : s) x = -2.0f * x; break;
            default: error = "source modifier " + std::to_string((t >> 24) & 0xF); break;
            }
            return s;
        }

        /// A result written through the destination's mask and saturation.
        void Write(uint32_t t, Vec value)
        {
            const uint32_t type = Type(t), number = Number(t), mask = (t >> 16) & 0xF;
            if ((t >> 20) & 1)
                for (float& x : value)
                    x = x != x ? 0.0f : std::fmin(std::fmax(x, 0.0f), 1.0f);
            Vec* target = nullptr;
            switch (type) {
            case 0: target = &m_r[number & 31]; break;
            case 6: target = &o[number & 15]; break;
            case 8: target = &oc[number & 3]; break;
            case 3:
                for (int k = 0; k < 4; ++k)
                    if (mask & (1u << k))
                        m_a0[k] = static_cast<int32_t>(std::floor(value[k] + 0.5f));
                return;
            default: error = "destination register type " + std::to_string(type); return;
            }
            for (int k = 0; k < 4; ++k)
                if (mask & (1u << k))
                    (*target)[k] = value[k];
        }

        static Vec All(float x) { return {x, x, x, x}; }
        static float Dot(const Vec& a, const Vec& b, int n)
        {
            float s = 0.0f;
            for (int k = 0; k < n; ++k)
                s += a[k] * b[k];
            return s;
        }

        bool Compare(uint32_t control, float a, float b) const
        {
            switch (control & 7) {
            case 1: return a > b;
            case 2: return a == b;
            case 3: return a >= b;
            case 4: return a < b;
            case 5: return a != b;
            case 6: return a <= b;
            default: return false;
            }
        }

        size_t Step(size_t pc)
        {
            const Op& op = m_ops[pc];
            size_t at = op.at;
            switch (op.opcode) {
            case 0: return pc + 1;
            case 65: {   // texkill: a temp whose masked components are below 0 ends the pixel (clip)
                const uint32_t t = m_code[at];
                const Vec& r = m_r[t & 31];
                const uint32_t mask = (t >> 16) & 0xF;
                for (int k = 0; k < 4; ++k)
                    if ((mask & (1u << k)) && r[k] < 0.0f)
                        killed = true;
                return killed ? m_ops.size() : pc + 1;
            }
            case 40: {   // if b
                const Vec s = Source(at);
                return s[0] != 0.0f ? pc + 1 : op.jump;
            }
            case 41: {   // if_comp
                const Vec a = Source(at), b = Source(at);
                return Compare(op.control, a[0], b[0]) ? pc + 1 : op.jump;
            }
            case 42: return op.jump;   // else reached from its if: past endif
            case 43: return pc + 1;
            case 38: {   // rep i#
                const Vec n = Source(at);
                const int32_t count = static_cast<int32_t>(n[0]);
                if (count <= 0)
                    return op.jump;
                m_loops.push_back({pc + 1, count, 0});
                return pc + 1;
            }
            case 27: {   // loop aL, i#
                at++;
                const Vec n = Source(at);
                const int32_t count = static_cast<int32_t>(n[0]);
                if (count <= 0)
                    return op.jump;
                m_aL = static_cast<int32_t>(n[1]);
                m_loops.push_back({pc + 1, count, static_cast<int32_t>(n[2])});
                return pc + 1;
            }
            case 44:     // break: out of the innermost loop, past its end
            case 45: {   // breakc: when its comparison holds
                if (op.opcode == 45) {
                    const Vec a = Source(at), b = Source(at);
                    if (!Compare(op.control, a[0], b[0]))
                        return pc + 1;
                }
                if (!m_loops.empty())
                    m_loops.pop_back();
                return m_ops[op.jump].jump;
            }
            case 39:
            case 29: {   // endrep / endloop
                if (m_loops.empty()) {
                    error = "loop end without a loop";
                    return pc + 1;
                }
                Loop& loop = m_loops.back();
                m_aL += loop.step;
                if (--loop.left > 0)
                    return loop.start;
                m_loops.pop_back();
                return pc + 1;
            }
            default: break;
            }

            const uint32_t dst = m_code[at++];
            Vec r{};
            switch (op.opcode) {
            case 1: r = Source(at); break;
            case 2: { const Vec a = Source(at), b = Source(at); for (int k = 0; k < 4; ++k) r[k] = a[k] + b[k]; break; }
            case 3: { const Vec a = Source(at), b = Source(at); for (int k = 0; k < 4; ++k) r[k] = a[k] - b[k]; break; }
            case 4: {
                const Vec a = Source(at), b = Source(at), d = Source(at);
                for (int k = 0; k < 4; ++k) r[k] = a[k] * b[k] + d[k];
                break;
            }
            case 5: { const Vec a = Source(at), b = Source(at); for (int k = 0; k < 4; ++k) r[k] = a[k] * b[k]; break; }
            case 6: { const Vec a = Source(at); r = All(1.0f / a[0]); break; }
            case 7: { const Vec a = Source(at); r = All(1.0f / std::sqrt(std::fabs(a[0]))); break; }
            case 8: { const Vec a = Source(at), b = Source(at); r = All(Dot(a, b, 3)); break; }
            case 9: { const Vec a = Source(at), b = Source(at); r = All(Dot(a, b, 4)); break; }
            case 10: { const Vec a = Source(at), b = Source(at); for (int k = 0; k < 4; ++k) r[k] = std::fmin(a[k], b[k]); break; }
            case 11: { const Vec a = Source(at), b = Source(at); for (int k = 0; k < 4; ++k) r[k] = std::fmax(a[k], b[k]); break; }
            case 12: { const Vec a = Source(at), b = Source(at); for (int k = 0; k < 4; ++k) r[k] = a[k] < b[k] ? 1.0f : 0.0f; break; }
            case 13: { const Vec a = Source(at), b = Source(at); for (int k = 0; k < 4; ++k) r[k] = a[k] >= b[k] ? 1.0f : 0.0f; break; }
            case 14: { const Vec a = Source(at); r = All(std::exp2(a[0])); break; }
            case 15: { const Vec a = Source(at); r = All(a[0] == 0.0f ? -INFINITY : std::log2(std::fabs(a[0]))); break; }
            case 18: {
                const Vec a = Source(at), b = Source(at), d = Source(at);
                for (int k = 0; k < 4; ++k) r[k] = a[k] * (b[k] - d[k]) + d[k];
                break;
            }
            case 19: { const Vec a = Source(at); for (int k = 0; k < 4; ++k) r[k] = a[k] - std::floor(a[k]); break; }
            case 32: { const Vec a = Source(at), b = Source(at); r = All(std::pow(std::fabs(a[0]), b[0])); break; }
            case 34: { const Vec a = Source(at); for (int k = 0; k < 4; ++k) r[k] = a[k] > 0 ? 1.0f : a[k] < 0 ? -1.0f : 0.0f; break; }
            case 35: { const Vec a = Source(at); for (int k = 0; k < 4; ++k) r[k] = std::fabs(a[k]); break; }
            case 36: {
                const Vec a = Source(at);
                const float n = 1.0f / std::sqrt(Dot(a, a, 3));
                r = {a[0] * n, a[1] * n, a[2] * n, a[3] * n};
                break;
            }
            case 46: r = Source(at); break;
            case 66:
            case 95: {
                const Vec coords = Source(at);
                const uint32_t s = m_code[at];
                const Vec texel = sample ? sample(Number(s), coords) : Vec{};
                for (int k = 0; k < 4; ++k)
                    r[k] = texel[(s >> (16 + 2 * k)) & 3];
                break;
            }
            case 88: {
                const Vec a = Source(at), b = Source(at), d = Source(at);
                for (int k = 0; k < 4; ++k) r[k] = a[k] >= 0.0f ? b[k] : d[k];
                break;
            }
            case 90: {
                const Vec a = Source(at), b = Source(at), d = Source(at);
                r = All(a[0] * b[0] + a[1] * b[1] + d[0]);
                break;
            }
            case 91:
            case 92: r = {}; break;
            default: error = "opcode " + std::to_string(op.opcode); return pc + 1;
            }
            Write(dst, r);
            return pc + 1;
        }
    };

    /// The programs of a client container (.bls, "GXSH" 1.3): each permutation's header and code.
    struct Container
    {
        struct Program
        {
            uint32_t inputs = 0, outputs = 0;
            uint16_t samplers = 0, unused = 0;
            std::vector<uint32_t> code;
        };
        std::vector<Program> programs;
        std::string error;
    };

    inline Container ReadContainer(const std::vector<uint8_t>& bytes)
    {
        Container out;
        auto u32 = [&](size_t at) {
            uint32_t v = 0;
            std::memcpy(&v, bytes.data() + at, 4);
            return v;
        };
        if (bytes.size() < 12 || u32(0) != 0x47585348u || u32(4) != 0x10003u) {
            out.error = "not a GXSH 1.3 container";
            return out;
        }
        const uint32_t count = u32(8);
        size_t at = 12;
        for (uint32_t k = 0; k < count; ++k) {
            if (at + 16 > bytes.size()) {
                out.error = "cut short";
                return out;
            }
            Container::Program p;
            p.inputs = u32(at);
            p.outputs = u32(at + 4);
            std::memcpy(&p.samplers, bytes.data() + at + 8, 2);
            std::memcpy(&p.unused, bytes.data() + at + 10, 2);
            const uint32_t size = u32(at + 12);
            at += 16;
            if (at + size > bytes.size() || size % 4) {
                out.error = "code past the end";
                return out;
            }
            p.code.resize(size / 4);
            std::memcpy(p.code.data(), bytes.data() + at, size);
            at += (size + 3) & ~3u;
            out.programs.push_back(std::move(p));
        }
        return out;
    }
}
