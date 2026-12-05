// SPDX-License-Identifier: GPL-3.0-or-later
// The container's form of a compiled program, and the hash the cache keys by.

#include "draw/ProgramCode.hpp"

#include <cstring>

namespace wxl_modern_adt::draw::programs
{
    namespace
    {
        constexpr uint32_t kOpEnd = 0xFFFF, kOpComment = 0xFFFE, kOpDcl = 31, kOpTexld = 66, kOpTexldl = 95;
        constexpr uint32_t kRegisterSampler = 10;

        uint32_t Le32(const uint8_t* at)
        {
            uint32_t v;
            std::memcpy(&v, at, 4);
            return v;
        }
    }

    bool Finish(const uint32_t* words, size_t count, Blob& out)
    {
        out = {};
        if (count < 2 || (words[0] & 0xFFFFu) != 0x0300u || ((words[0] >> 16) != 0xFFFEu && (words[0] >> 16) != 0xFFFFu))
            return false;
        std::vector<uint32_t> kept{words[0]};
        uint32_t mask = 0;
        size_t n = 1;
        bool ended = false;
        while (n < count) {
            const uint32_t token = words[n], op = token & 0xFFFFu;
            if (op == kOpEnd) {
                kept.push_back(token);
                ended = true;
                break;
            }
            if (op == kOpComment) {
                n += 1 + ((token >> 16) & 0x7FFFu);
                continue;
            }
            const size_t length = (token >> 24) & 0xFu;
            if (n + 1 + length > count)
                return false;
            std::vector<uint32_t> instruction(words + n, words + n + 1 + length);
            if (op == kOpDcl && length >= 2) {
                const uint32_t reg = instruction[2];
                const uint32_t type = ((reg >> 28) & 7u) + ((reg >> 11) & 3u) * 8u;
                if (type == kRegisterSampler)
                    mask |= 1u << (reg & 0x7FFu);
            } else if (op == kOpTexld && ((token >> 16) & 0xFFu) == 1) {
                // texldp: a projected read as an explicit level-0 read (texldl, same operands: w is 0, the level).
                instruction[0] = token - kOpTexld - 0x10000u + kOpTexldl;
            }
            kept.insert(kept.end(), instruction.begin(), instruction.end());
            n += 1 + length;
        }
        if (!ended)
            return false;
        out.code.resize(kept.size() * 4);
        std::memcpy(out.code.data(), kept.data(), out.code.size());
        out.samplers = static_cast<uint16_t>(mask);
        return true;
    }

    bool Valid(const Blob& blob)
    {
        const size_t size = blob.code.size();
        if (size < 8 || size % 4 != 0)
            return false;
        const uint32_t version = Le32(blob.code.data());
        return (version == 0xFFFE0300u || version == 0xFFFF0300u) && Le32(blob.code.data() + size - 4) == 0x0000FFFFu;
    }

    uint64_t Hash(const uint8_t* bytes, size_t size, uint64_t seed)
    {
        for (size_t i = 0; i < size; ++i) {
            seed ^= bytes[i];
            seed *= 1099511628211ull;
        }
        return seed;
    }

    uint64_t Hash(std::string_view text, uint64_t seed)
    {
        return Hash(reinterpret_cast<const uint8_t*>(text.data()), text.size(), seed);
    }
}
