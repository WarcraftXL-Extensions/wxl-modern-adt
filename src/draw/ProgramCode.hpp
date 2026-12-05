// SPDX-License-Identifier: GPL-3.0-or-later
// A program's code as the client's shader container holds it: the compiler's output with its comments (the constant
// table) dropped, its projected texture reads made explicit level-0 reads, and the mask of the samplers it declares.
// Device-free.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace wxl_modern_adt::draw::programs
{
    struct Blob
    {
        std::vector<uint8_t> code;   ///< the shader model 3.0 tokens, little-endian words
        uint16_t samplers = 0;       ///< bit k: sampler k is declared
    };

    /// The container's form of the compiler's output (`words`: the DWORD tokens); false when the tokens are not a
    /// vs_3_0 or ps_3_0 program that ends where it should.
    bool Finish(const uint32_t* words, size_t count, Blob& out);

    /// Whether the code is a whole vs_3_0 or ps_3_0 program (version token, an end token last, size a multiple of 4).
    bool Valid(const Blob& blob);

    /// A 64-bit hash of a text (FNV-1a), continuing from `seed`.
    constexpr uint64_t kHashSeed = 14695981039346656037ull;
    uint64_t Hash(std::string_view text, uint64_t seed = kHashSeed);
    uint64_t Hash(const uint8_t* bytes, size_t size, uint64_t seed = kHashSeed);
}
