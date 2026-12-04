// SPDX-License-Identifier: GPL-3.0-or-later
// The extra layers' alphas: MCAL read with bounds, the client's sampling, the two passes' alphas.

#include "draw/ExtraAlpha.hpp"

#include <cstring>

namespace wxl_modern_adt::draw
{
    namespace
    {
        constexpr uint32_t kHasAlpha = 0x100;
        constexpr uint32_t kCompressed = 0x200;

        /// Reads `count` bytes at `at` into out (zeros past `end`); false when cut.
        bool Copy(const uint8_t*& at, const uint8_t* end, uint8_t* out, uint32_t count)
        {
            const size_t room = at < end ? static_cast<size_t>(end - at) : 0;
            const size_t n = room < count ? room : count;
            std::memcpy(out, at, n);
            std::memset(out + n, 0, count - n);
            at += n;
            return n == count;
        }

        /// One row of the client's RLE: a header byte, bit 7 a run of the next byte, else that many bytes as they are.
        /// A run past the row is cut there, its source still consumed, as the client's decoder leaves the cursor.
        bool Rle(const uint8_t*& at, const uint8_t* end, uint8_t* out, uint32_t count)
        {
            uint32_t done = 0;
            while (done < count) {
                if (at >= end) {
                    std::memset(out + done, 0, count - done);
                    return false;
                }
                const uint8_t header = *at++;
                const uint32_t run = header & 0x7F;
                const uint32_t take = run < count - done ? run : count - done;
                if (header & 0x80) {
                    if (at >= end) {
                        std::memset(out + done, 0, count - done);
                        return false;
                    }
                    std::memset(out + done, *at++, take);
                } else {
                    if (!Copy(at, end, out + done, take)) {
                        std::memset(out + done, 0, count - done);
                        return false;
                    }
                    at += run - take;
                }
                done += take;
            }
            return true;
        }

        uint8_t Ratio(uint32_t a, uint32_t room)
        {
            if (!a) {
                return 0;
            }
            if (room == 0 || a >= room) {
                return 255;
            }
            const uint32_t v = (a * 255 + room / 2) / room;
            return static_cast<uint8_t>(v > 255 ? 255 : v);
        }
    }

    bool DecodeLayer(const ChunkAlpha& chunk, const LayerAlpha& layer, uint8_t* out)
    {
        const uint32_t side = chunk.side;
        if (!(layer.flags & kHasAlpha) || !chunk.mcal) {
            std::memset(out, 0, side * side);
            return true;
        }
        const uint8_t* at = chunk.mcal + layer.offset;
        bool whole = at >= chunk.mcal;
        if (chunk.form == AlphaForm::Big) {
            for (uint32_t y = 0; y < side; ++y) {
                whole = ((layer.flags & kCompressed) ? Rle(at, chunk.end, out + y * side, side)
                                                     : Copy(at, chunk.end, out + y * side, side)) && whole;
            }
            return whole;
        }
        uint8_t row[kSide / 2];
        for (uint32_t y = 0; y < side; ++y) {
            whole = Copy(at, chunk.end, row, side / 2) && whole;
            for (uint32_t x = 0; x < side; ++x) {
                const uint8_t b = row[x >> 1];
                out[y * side + x] = static_cast<uint8_t>((x & 1) ? (b & 0xF0) : ((b & 0x0F) << 4));
            }
        }
        return whole;
    }

    uint32_t SourceOf(AlphaForm form, bool mip, uint32_t side, uint32_t n)
    {
        const uint32_t texture = TextureSide(side, mip);
        if (form == AlphaForm::NibbleFixed) {
            if (mip) {
                return 2 * n;
            }
            return n < side - 1 ? n : side - 2;
        }
        if (mip) {
            return n < texture - 1 ? 2 * n : side - 1;
        }
        return n;
    }

    void DecodeExtra(const ChunkAlpha& chunk, const LayerAlpha* layers, uint32_t count, ExtraPlanes& out)
    {
        const uint32_t side = chunk.side;
        out.count = count < kExtra ? count : kExtra;
        out.side = side;
        out.form = chunk.form;
        out.cut = 0;
        for (uint32_t k = 0; k < out.count; ++k) {
            out.cut += DecodeLayer(chunk, layers[k], out.alpha[k]) ? 0 : 1;
        }
        // The shadow as the client's alpha texture carries it: 0 where MCSH's bit is set, else 0xFF.
        const uint32_t rowBytes = side >> 3;
        for (uint32_t y = 0; y < side; ++y) {
            for (uint32_t x = 0; x < side; ++x) {
                const uint8_t* row = chunk.shadow ? chunk.shadow + y * rowBytes : nullptr;
                const bool shadowed = row && ((row[x >> 3] >> (x & 7)) & 1);
                out.shadow[y * side + x] = shadowed ? 0x00 : 0xFF;
            }
        }
    }

    void PassAlphas(const uint8_t* a, uint32_t count, bool big, uint8_t* b)
    {
        uint32_t above = 0;
        for (uint32_t k = count; k-- > 0;) {
            b[k] = big ? Ratio(a[k], above >= 255 ? 0 : 255 - above) : a[k];
            above += a[k];
        }
    }

    uint8_t FirstPassAlpha(uint8_t a, uint32_t extra)
    {
        if (!extra) {
            return a;
        }
        if (extra >= 255) {
            return 0;
        }
        return Ratio(a, 255 - extra);
    }

    void BuildPassTexels(const ExtraPlanes& planes, bool big, bool mip, uint32_t texture, void* out)
    {
        const uint32_t side = planes.side, texels = TextureSide(side, mip);
        for (uint32_t row = 0; row < texels; ++row) {
            const uint32_t sy = SourceOf(planes.form, mip, side, row);
            for (uint32_t n = 0; n < texels; ++n) {
                const uint32_t at = sy * side + SourceOf(planes.form, mip, side, n);
                uint8_t a[kExtra] = {}, b[kExtra] = {};
                for (uint32_t k = 0; k < planes.count; ++k) {
                    a[k] = planes.alpha[k][at];
                }
                PassAlphas(a, planes.count, big, b);
                const uint8_t r = texture == 0 ? b[0] : b[3];
                const uint8_t g = texture == 0 ? b[1] : 0;
                const uint8_t bl = texture == 0 ? b[2] : 0;
                const uint8_t s = planes.shadow[at];
                if (big) {
                    static_cast<uint32_t*>(out)[row * texels + n] =
                        (static_cast<uint32_t>(s) << 24) | (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | bl;
                } else {
                    static_cast<uint16_t*>(out)[row * texels + n] =
                        static_cast<uint16_t>(((s & 0xF0) << 8) | ((r & 0xF0) << 4) | (g & 0xF0) | (bl >> 4));
                }
            }
        }
    }

    void BuildRawTexels(const ExtraPlanes& planes, bool mip, uint32_t* out)
    {
        const uint32_t side = planes.side, texels = TextureSide(side, mip);
        for (uint32_t row = 0; row < texels; ++row) {
            const uint32_t sy = SourceOf(planes.form, mip, side, row);
            for (uint32_t n = 0; n < texels; ++n) {
                const uint32_t at = sy * side + SourceOf(planes.form, mip, side, n);
                uint32_t a[kExtra] = {};
                for (uint32_t k = 0; k < planes.count; ++k) {
                    a[k] = planes.alpha[k][at];
                }
                out[row * texels + n] = (a[3] << 24) | (a[0] << 16) | (a[1] << 8) | a[2];
            }
        }
    }

    void RescaleFirstPass(const ExtraPlanes& planes, bool mip, uint32_t* texels, uint32_t pitch)
    {
        const uint32_t side = planes.side, count = TextureSide(side, mip);
        for (uint32_t row = 0; row < count; ++row) {
            const uint32_t sy = SourceOf(planes.form, mip, side, row);
            for (uint32_t n = 0; n < count; ++n) {
                const uint32_t at = sy * side + SourceOf(planes.form, mip, side, n);
                uint32_t extra = 0;
                for (uint32_t k = 0; k < planes.count; ++k) {
                    extra += planes.alpha[k][at];
                }
                if (!extra) {
                    continue;
                }
                uint32_t& t = texels[row * pitch + n];
                const uint32_t r = FirstPassAlpha(static_cast<uint8_t>(t >> 16), extra);
                const uint32_t g = FirstPassAlpha(static_cast<uint8_t>(t >> 8), extra);
                const uint32_t b = FirstPassAlpha(static_cast<uint8_t>(t), extra);
                t = (t & 0xFF000000u) | (r << 16) | (g << 8) | b;
            }
        }
    }
}
