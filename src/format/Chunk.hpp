// SPDX-License-Identifier: GPL-3.0-or-later
// A terrain file chunk's handler: which file and scope it lives in, its layout, and what takes its data.

#pragma once

#include <cstdint>
#include <span>

namespace wxl_modern_adt::format
{
    /// The files of a map and of a tile.
    enum class FileKind : uint8_t
    {
        Wdt,
        Wdl,
        Root,
        Tex0,
        Obj0,
        Obj1,
        Lod,
        WdtOcc,     ///< _occ.wdt: terrain occluders per tile
        WdtLgt,     ///< _lgt.wdt: point and spot lights
        WdtFogs,    ///< _fogs.wdt: fog volumes
        WdtMpv,     ///< _mpv.wdt: particulate volumes
        WdtPreload, ///< _preload.wdt: files to load with the map
        Tex,        ///< .tex: the map's low-resolution textures
        Dat,        ///< area .dat: a tile as the world editor keeps it
        Count,
    };

    /// A chunk at the top of its file, inside one of the file's 256 cells (MCNK, a .dat's ACNK), or inside a
    /// .dat cell's layer (ALYR).
    enum class Scope : uint8_t
    {
        Top,
        Mcnk,
        Layer,
    };

    /// What the chunk's data goes to.
    enum class Destination : uint8_t
    {
        Client,    ///< the client's own structures (its loaders, replaced natively)
        Extension, ///< a system this extension adds (blend meshes, distance terrain and models...)
    };

    /// One chunk id of one file kind and version: its layout and its destination.
    struct Handler
    {
        FileKind kind;
        Scope scope;
        uint32_t tag;
        uint32_t version;
        uint32_t recordSize; ///< a chunk is whole records of this size (0: no records)
        uint32_t fixedSize;  ///< a chunk is exactly this size (0: any)
        Destination destination;
        const char* name;    ///< the handler's name, as the coverage report and /wxl show it
    };

    /// Why a chunk does not match its handler's layout, or null.
    inline const char* LayoutProblem(const Handler& h, size_t size)
    {
        if (h.fixedSize && size != h.fixedSize)
            return "size is not the fixed size";
        if (h.recordSize && size % h.recordSize != 0)
            return "size is not whole records";
        return nullptr;
    }

    const char* KindName(FileKind kind);
}
