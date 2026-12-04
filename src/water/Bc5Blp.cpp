// SPDX-License-Identifier: GPL-3.0-or-later
// The newer client's BC5 textures (see Bc5Blp.hpp).

#include "water/Bc5Blp.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace wxl_modern_adt::water
{
    namespace
    {
        // BLP2: "BLP2", version, compression, alpha depth, pixel format, mips; width, height; 16 offsets, 16 sizes.
        constexpr size_t kHeader = 0x14 + 16 * 4 * 2;

        uint32_t U32(std::span<const uint8_t> b, size_t at)
        {
            uint32_t v;
            std::memcpy(&v, b.data() + at, 4);
            return v;
        }

        uint32_t BlockBytes(uint32_t w, uint32_t h) { return ((w + 3) / 4) * ((h + 3) / 4) * 16; }
    }

    bool IsBc5Blp(std::span<const uint8_t> bytes)
    {
        return bytes.size() >= kHeader && std::memcmp(bytes.data(), "BLP2", 4) == 0 && bytes[8] == 2 && bytes[10] == kBlpPixelBc5;
    }

    bool ReadBc5Blp(std::span<const uint8_t> bytes, Bc5Image& out, std::string& why)
    {
        out = {};
        if (!IsBc5Blp(bytes)) {
            why = "not a BLP2 with BC5 blocks (compression 2, pixel format 11)";
            return false;
        }
        out.width = U32(bytes, 12);
        out.height = U32(bytes, 16);
        if (!out.width || !out.height || out.width > 8192 || out.height > 8192) {
            why = "its size is not one";
            return false;
        }
        uint32_t w = out.width, h = out.height;
        for (int level = 0; level < 16; ++level) {
            const uint32_t offset = U32(bytes, 0x14 + 4 * level), size = U32(bytes, 0x54 + 4 * level);
            if (!offset || !size || size != BlockBytes(w, h))
                break;
            if (static_cast<size_t>(offset) + size > bytes.size()) {
                why = "a level lies past the file's end";
                return false;
            }
            out.levels.emplace_back(bytes.begin() + offset, bytes.begin() + offset + size);
            if (w == 1 && h == 1)
                break;
            w = std::max(1u, w / 2), h = std::max(1u, h / 2);
        }
        if (out.levels.empty()) {
            why = "no level";
            return false;
        }
        return true;
    }

    void DecodeBc4(const uint8_t* block, uint8_t (&out)[16])
    {
        const uint32_t a = block[0], b = block[1];
        uint32_t palette[8] = {a, b};
        if (a > b)
            for (uint32_t k = 1; k < 7; ++k)
                palette[k + 1] = ((7 - k) * a + k * b) / 7;
        else {
            for (uint32_t k = 1; k < 5; ++k)
                palette[k + 1] = ((5 - k) * a + k * b) / 5;
            palette[6] = 0, palette[7] = 255;
        }
        uint64_t bits = 0;
        for (int k = 0; k < 6; ++k)
            bits |= static_cast<uint64_t>(block[2 + k]) << (8 * k);
        for (int i = 0; i < 16; ++i)
            out[i] = static_cast<uint8_t>(palette[(bits >> (3 * i)) & 7]);
    }

    std::vector<uint32_t> DecodeBc5(const std::vector<uint8_t>& blocks, uint32_t width, uint32_t height)
    {
        std::vector<uint32_t> texels(static_cast<size_t>(width) * height, 0xFF000000u);
        const uint32_t bw = (width + 3) / 4, bh = (height + 3) / 4;
        for (uint32_t by = 0; by < bh; ++by)
            for (uint32_t bx = 0; bx < bw; ++bx) {
                const size_t at = (static_cast<size_t>(by) * bw + bx) * 16;
                if (at + 16 > blocks.size())
                    return texels;
                uint8_t x[16], y[16];
                DecodeBc4(blocks.data() + at, x);
                DecodeBc4(blocks.data() + at + 8, y);
                for (uint32_t i = 0; i < 16; ++i) {
                    const uint32_t px = bx * 4 + (i % 4), py = by * 4 + (i / 4);
                    if (px >= width || py >= height)
                        continue;
                    const float nx = x[i] / 127.5f - 1.0f, ny = y[i] / 127.5f - 1.0f;
                    const float nz = std::sqrt(std::max(0.0f, 1.0f - nx * nx - ny * ny));
                    const auto z = static_cast<uint32_t>(std::lround((nz * 0.5f + 0.5f) * 255.0f));
                    texels[static_cast<size_t>(py) * width + px] = 0xFF000000u | (uint32_t(x[i]) << 16) | (uint32_t(y[i]) << 8) | z;
                }
            }
        return texels;
    }
}
