// SPDX-License-Identifier: GPL-3.0-or-later
// Walk: the version read first (MVER, or TXVR for .tex), then the chunks, cells and layers in file order.

#pragma once

#include "format/Tables.hpp"

namespace wxl_modern_adt::format
{
    namespace detail
    {
        /// The cell chunk of a kind and its fixed header; tag 0 when the kind has no cells.
        inline void CellOf(FileKind kind, uint32_t& tag, size_t& header)
        {
            using wxl::formats::Tag;
            tag = 0, header = 0;
            if (kind == FileKind::Root || kind == FileKind::Tex0 || kind == FileKind::Obj0 || kind == FileKind::Obj1)
                tag = Tag("MCNK"), header = kind == FileKind::Root ? kRootChunkHeader : 0;
            else if (kind == FileKind::Dat)
                tag = Tag("ACNK"), header = kEditorChunkHeader;
        }

        /// The chunks inside one chunk after its fixed header; false when the header does not fit.
        template <class Fn>
        bool Inside(const wxl::formats::Chunk& outer, size_t header, Fn&& fn, const char*& error)
        {
            if (outer.Size() < header)
                return error = "a chunk is shorter than its header", false;
            const wxl::formats::Chunks inside = wxl::formats::Inside(outer, header);
            for (const wxl::formats::Chunk& sub : inside)
                fn(sub);
            if (inside.Error() != wxl::formats::ChunkError::None)
                error = "a sub-chunk runs past its chunk";
            return true;
        }
    }

    template <class Fn>
    WalkResult Walk(FileKind kind, std::span<const uint8_t> bytes, Fn&& fn)
    {
        using wxl::formats::Chunk;
        using wxl::formats::Tag;
        WalkResult result;
        const wxl::formats::Chunks top(bytes);
        Chunk version;
        if (top.Find(Tag(kind == FileKind::Tex ? "TXVR" : "MVER"), version) && version.As<uint32_t>())
            result.version = *version.As<uint32_t>();
        uint32_t cellTag = 0, cell = 0;
        size_t cellHeader = 0;
        detail::CellOf(kind, cellTag, cellHeader);
        auto visit = [&](Scope scope, const Chunk& chunk) {
            const Handler* h = Find(kind, scope, chunk.tag, result.version);
            fn(Visit{scope, cell, chunk, h, h ? LayoutProblem(*h, chunk.Size()) : nullptr});
            ++result.chunks;
        };
        for (const Chunk& chunk : top)
        {
            visit(Scope::Top, chunk);
            if (!cellTag || chunk.tag != cellTag)
                continue;
            const bool fits = detail::Inside(chunk, cellHeader, [&](const Chunk& sub) {
                visit(Scope::Mcnk, sub);
                if (kind == FileKind::Dat && sub.tag == Tag("ALYR"))
                    detail::Inside(sub, kEditorLayerHeader, [&](const Chunk& layer) { visit(Scope::Layer, layer); },
                                   result.error);
            }, result.error);
            if (!fits)
                return result;
            ++cell;
        }
        if (top.Error() != wxl::formats::ChunkError::None)
            result.error = "a chunk runs past the end of the file";
        return result;
    }
}
