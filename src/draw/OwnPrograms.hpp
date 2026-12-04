// SPDX-License-Identifier: GPL-3.0-or-later
// The extension's own Direct3D 9 programs: the terrain's families, the retail water and surface liquids, the fog passes and
// the colour grading.

#pragma once

#include <cstddef>

namespace wxl_modern_adt::draw::programs
{
    /// Whether those programs exist in this build. They do not: no compiled bytecode is produced, so every feature that
    /// draws with one stays off and the client's own programs draw.
    inline constexpr bool kBuilt = false;

    /// A compiled program's bytes; empty while kBuilt is false.
    struct Bytecode
    {
        const unsigned char* data = nullptr;
        size_t size = 0;
    };
    inline constexpr Bytecode kNoBytecode{};
}
