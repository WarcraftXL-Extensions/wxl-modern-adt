// SPDX-License-Identifier: GPL-3.0-or-later
// A chunk's alphas past four layers: read from MCAL, sampled as the client's texture, made the two passes' alphas.

#pragma once

#include <cstddef>
#include <cstdint>

namespace wxl_modern_adt::draw
{
    /// The most alpha texels a side (64 >> MAMP), and the layers a map chunk draws past the client's four.
    inline constexpr uint32_t kSide = 64;
    inline constexpr uint32_t kExtra = 4;

    /// How a chunk's alpha maps lie in MCAL and are sampled into the client's alpha texture.
    enum class AlphaForm : uint8_t
    {
        Big,           ///< big alpha (MPHD 0x4): 8 bits a texel, rows or RLE (MCLY 0x200), all 64 texels
        Nibble,        ///< 4 bits a texel, the chunk flagged 0x8000: all 64 texels
        NibbleFixed,   ///< 4 bits a texel, the 63rd texel repeated into the 64th (the client's fix)
    };

    /// One layer's alpha map: its MCLY flags and offset in MCAL.
    struct LayerAlpha
    {
        uint32_t flags = 0;
        uint32_t offset = 0;
    };

    /// A map chunk's alpha and shadow sources.
    struct ChunkAlpha
    {
        const uint8_t* mcal = nullptr;     ///< MCAL's data (the chunk's m_additionalShadowmap)
        const uint8_t* end = nullptr;      ///< the end of the MCNK holding it: no read goes past
        const uint8_t* shadow = nullptr;   ///< MCSH, one bit a texel, or null
        AlphaForm form = AlphaForm::Big;
        uint32_t side = kSide;             ///< 64 >> MAMP
    };

    /// A layer's alpha map, side x side bytes row by row (0 where the layer has no map); false when its data runs
    /// past the MCNK (the rest read as 0).
    bool DecodeLayer(const ChunkAlpha& chunk, const LayerAlpha& layer, uint8_t* out);

    /// The alpha texture's side: the tile's, halved for the client's lower mip (render flag 0x8).
    inline uint32_t TextureSide(uint32_t side, bool mip) { return mip ? side / 2 : side; }

    /// The source texel (row or column) of texel n of the alpha texture, as the client's unpackers sample it.
    uint32_t SourceOf(AlphaForm form, bool mip, uint32_t side, uint32_t n);

    /// A chunk's extra layers decoded: count planes of side x side, and the shadow alpha (0xFF lit, 0 shadowed).
    struct ExtraPlanes
    {
        uint32_t count = 0;
        uint32_t side = kSide;
        AlphaForm form = AlphaForm::Big;
        uint8_t alpha[kExtra][kSide * kSide];
        uint8_t shadow[kSide * kSide];
        uint32_t cut = 0;   ///< layers whose data ran past the MCNK
    };

    /// Decodes up to kExtra layers and the shadow; layers past kExtra are ignored.
    void DecodeExtra(const ChunkAlpha& chunk, const LayerAlpha* layers, uint32_t count, ExtraPlanes& out);

    /// The second pass's alpha of each extra layer at one texel, from the layers' own alphas a[0..count). Big alpha
    /// (weights summing to one): b_k = a_k / (1 - a_k+1 - ... - a_last), so laying them one over the other gives
    /// each its own weight; else (each layer over the ones below) b_k = a_k.
    void PassAlphas(const uint8_t* a, uint32_t count, bool big, uint8_t* b);

    /// The first pass's alpha of one of the client's layers once the extra layers (summing to `extra`) are laid
    /// over it: a / (1 - extra), so the first pass's weights end as the file's.
    uint8_t FirstPassAlpha(uint8_t a, uint32_t extra);

    /// The extra layers' texels: texture 0 holds layers 4..6 (red, green, blue), texture 1 layer 7; alpha the shadow
    /// as the client's own texture has it. 32-bit ARGB on big-alpha maps, else 16-bit ARGB 4444. `mip` halves.
    void BuildPassTexels(const ExtraPlanes& planes, bool big, bool mip, uint32_t texture, void* out);

    /// The height blend's alpha texture of the extra layers: the file's alphas of layers 4 to 7 in red, green, blue and
    /// alpha (32-bit ARGB), sampled as the client samples its own. `mip` halves.
    void BuildRawTexels(const ExtraPlanes& planes, bool mip, uint32_t* out);

    /// The client's alpha texture (32-bit, big alpha) of a chunk with extra layers: its three alphas rescaled so its
    /// layers keep their weights under the second pass. `pitch` in texels.
    void RescaleFirstPass(const ExtraPlanes& planes, bool mip, uint32_t* texels, uint32_t pitch);

    /// Bytes of one pass texture (the GPU copy: side x side texels).
    inline uint32_t PassTextureBytes(uint32_t side, bool big, bool mip)
    {
        const uint32_t s = TextureSide(side, mip);
        return s * s * (big ? 4u : 2u);
    }

    /// How many pass textures a chunk's extra layers need.
    inline uint32_t PassTextures(uint32_t count) { return count == 0 ? 0 : count <= 3 ? 1 : 2; }
}
