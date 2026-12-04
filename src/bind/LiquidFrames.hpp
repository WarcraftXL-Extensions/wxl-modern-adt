// SPDX-License-Identifier: GPL-3.0-or-later
// The frames of a liquid's animated textures: the client loops thirty names, a newer type has fewer files.

#pragma once

#include "client/Types.hpp"

#include <cstdint>

namespace wxl_modern_adt::bind
{
    /// The frames the client's settings make of an animated name ("fast_a.%d.blp", frames 1 to 30).
    inline constexpr uint32_t kClientFrames = 30;

    /// The frames of an animated name that exist, counted from 1 while `exists` finds the numbered name; kClientFrames
    /// when the name is not animated or the count is 0 or whole (nothing is trimmed then).
    uint32_t FrameCount(const char* name, bool (*exists)(const char* path));

    /// After the client's InitTexture: each animated slot keeps the frames whose files exist (the others closed), so
    /// the client's cycle runs over the frames there are and not over thirty with the last ones empty. The settings
    /// whose arrays are not the client's (a count past thirty) are left alone.
    void TrimFrames(client::Liquid::CMaterialSettings* settings);
}
