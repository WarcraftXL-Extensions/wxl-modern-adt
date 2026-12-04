// SPDX-License-Identifier: GPL-3.0-or-later
// The newer client's BC5 textures (BLP2, compression 2 "DXT", pixel format 11): the retail water's normal maps (210 deployed,
// xtextures\...\normals\*.blp), which the 3.3.5 client cannot make (TextureGetTextureFormats 0x004B5FE0 leaves its outputs
// empty: such textures are refused and a plain texture put in their place). Read here from the file's own bytes, each mip
// level's blocks as they are (16 bytes a 4 x 4 block: two BC4 blocks, X then Y), and decoded to 8 bits a channel when the
// GPU has no ATI2.

#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace wxl_modern_adt::water
{
    /// BLP2's pixel format byte (+0x0A) for BC5.
    inline constexpr uint8_t kBlpPixelBc5 = 11;

    struct Bc5Image
    {
        uint32_t width = 0, height = 0;
        std::vector<std::vector<uint8_t>> levels;   ///< each level's blocks, (ceil(w / 4) * ceil(h / 4)) * 16 bytes
    };

    /// Whether `bytes` is a BLP2 BC5 file (header only).
    bool IsBc5Blp(std::span<const uint8_t> bytes);

    /// The file's levels; false with `why` when it is not a BC5 BLP2 or a level lies past its end. Levels stop at the first
    /// one whose offset or size is 0 or whose size is not its blocks'.
    bool ReadBc5Blp(std::span<const uint8_t> bytes, Bc5Image& out, std::string& why);

    /// One BC4 block (8 bytes) to its 16 values, row by row.
    void DecodeBc4(const uint8_t* block, uint8_t (&out)[16]);

    /// One level to A8R8G8B8 texels (red X, green Y, blue the z of a unit normal from them, alpha 255), row by row.
    std::vector<uint32_t> DecodeBc5(const std::vector<uint8_t>& blocks, uint32_t width, uint32_t height);
}
