// SPDX-License-Identifier: GPL-3.0-or-later
// The chunks of the object file (_obj0), version 18: layouts held over the whole corpus.

#include "format/Tables.hpp"

#include "wxl/formats/Chunks.hpp"

namespace wxl_modern_adt::format::v18
{
    using wxl::formats::Tag;

    const Handler kObj0[] = {
        {FileKind::Obj0, Scope::Top, Tag("MVER"), 18, 0, 4, Destination::Client, "Version"},
        {FileKind::Obj0, Scope::Top, Tag("MMDX"), 18, 0, 0, Destination::Client, "ModelNames"},
        {FileKind::Obj0, Scope::Top, Tag("MMID"), 18, 4, 0, Destination::Client, "ModelNameOffsets"},
        {FileKind::Obj0, Scope::Top, Tag("MWMO"), 18, 0, 0, Destination::Client, "MapObjectNames"},
        {FileKind::Obj0, Scope::Top, Tag("MWID"), 18, 4, 0, Destination::Client, "MapObjectNameOffsets"},
        {FileKind::Obj0, Scope::Top, Tag("MWDR"), 18, 8, 0, Destination::Extension, "DoodadSetRanges"},
        {FileKind::Obj0, Scope::Top, Tag("MWDS"), 18, 2, 0, Destination::Extension, "DoodadSetIds"},
        {FileKind::Obj0, Scope::Top, Tag("MLMB"), 18, 1, 0, Destination::Extension, "MapObjectLodBits"},
        {FileKind::Obj0, Scope::Top, Tag("MDDF"), 18, 36, 0, Destination::Client, "DoodadPlacements"},
        {FileKind::Obj0, Scope::Top, Tag("MODF"), 18, 64, 0, Destination::Client, "MapObjectPlacements"},
        {FileKind::Obj0, Scope::Top, Tag("MCNK"), 18, 0, 0, Destination::Client, "MapChunk"},
        {FileKind::Obj0, Scope::Mcnk, Tag("MCRD"), 18, 4, 0, Destination::Client, "DoodadRefs"},
        {FileKind::Obj0, Scope::Mcnk, Tag("MCRW"), 18, 4, 0, Destination::Client, "MapObjectRefs"},
    };

    std::span<const Handler> Obj0Handlers() { return kObj0; }
}
