// SPDX-License-Identifier: GPL-3.0-or-later
// Every handler table, one per file kind and version; a new version is a new table in a new folder.

#pragma once

#include "format/Chunk.hpp"

namespace wxl_modern_adt::format
{
    namespace v18
    {
        std::span<const Handler> RootHandlers();
        std::span<const Handler> Tex0Handlers();
        std::span<const Handler> Obj0Handlers();
        std::span<const Handler> Obj1Handlers();
        std::span<const Handler> LodHandlers();
        std::span<const Handler> WdtHandlers();
        std::span<const Handler> WdlHandlers();
    }

    namespace extra
    {
        std::span<const Handler> WdtOccV18Handlers();
        std::span<const Handler> WdtLgtV18Handlers();
        std::span<const Handler> WdtLgtV20Handlers();
        std::span<const Handler> WdtFogsV2Handlers();
        std::span<const Handler> WdtMpvV3Handlers();
        std::span<const Handler> WdtPreloadV1Handlers();
        std::span<const Handler> TexV0Handlers();
        std::span<const Handler> TexV1Handlers();
        std::span<const Handler> DatV26Handlers();
    }

    /// The handler of a chunk id in a file kind, scope and version, or null (the chunk has none).
    const Handler* Find(FileKind kind, Scope scope, uint32_t tag, uint32_t version);

    /// Calls fn(const Handler&) for every handler of every table.
    template <class Fn>
    void EachHandler(Fn&& fn);

    /// The kind of a file by its name (map_x_y_tex0.adt, map.wdt...), false for another file.
    bool KindOf(const char* name, FileKind& kind);

    /// The kind a file's chunks say it is: a "root" whose second chunk is a distance terrain header is a
    /// _lod file under a root's name (one in the survey corpus). Otherwise the named kind.
    FileKind Sniff(FileKind named, std::span<const uint8_t> bytes);
}

#include "format/TablesEach.inl"
