// SPDX-License-Identifier: GPL-3.0-or-later
// A terrain file walked chunk by chunk, MCNK sub-chunks included, each matched to its handler.

#pragma once

#include "format/Chunk.hpp"

#include "wxl/formats/Chunks.hpp"

namespace wxl_modern_adt::format
{
    /// The fixed header of a root file's MCNK, before its sub-chunks.
    inline constexpr size_t kRootChunkHeader = 0x80;
    /// The fixed headers of an editor tile's cell (ACNK) and of a cell's layer (ALYR).
    inline constexpr size_t kEditorChunkHeader = 0x40;
    inline constexpr size_t kEditorLayerHeader = 0x20;

    /// What a walk met: each chunk with its handler (null when it has none) and its layout problem (null).
    struct Visit
    {
        Scope scope;
        uint32_t chunkIndex; ///< the cell a sub-chunk is in
        const wxl::formats::Chunk& chunk;
        const Handler* handler;
        const char* problem;
    };

    /// Why a walk stopped early, or null.
    struct WalkResult
    {
        uint32_t version = 0;
        uint32_t chunks = 0;
        const char* error = nullptr;
    };

    /// Walks a file of a kind: fn(const Visit&) for every top chunk, every cell sub-chunk, every layer sub-chunk.
    template <class Fn>
    WalkResult Walk(FileKind kind, std::span<const uint8_t> bytes, Fn&& fn);
}

#include "format/Walk.inl"
