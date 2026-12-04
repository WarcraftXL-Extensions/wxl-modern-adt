// SPDX-License-Identifier: GPL-3.0-or-later
// The chunks of the far object file (_obj1), version 18: layouts held over the whole corpus.

#include "format/Tables.hpp"

#include "wxl/formats/Chunks.hpp"

namespace wxl_modern_adt::format::v18
{
    using wxl::formats::Tag;

    const Handler kObj1[] = {
        {FileKind::Obj1, Scope::Top, Tag("MVER"), 18, 0, 4, Destination::Extension, "Version"},
        {FileKind::Obj1, Scope::Top, Tag("MMDX"), 18, 0, 0, Destination::Extension, "ModelNames"},
        {FileKind::Obj1, Scope::Top, Tag("MMID"), 18, 4, 0, Destination::Extension, "ModelNameOffsets"},
        {FileKind::Obj1, Scope::Top, Tag("MWMO"), 18, 0, 0, Destination::Extension, "MapObjectNames"},
        {FileKind::Obj1, Scope::Top, Tag("MWID"), 18, 4, 0, Destination::Extension, "MapObjectNameOffsets"},
        {FileKind::Obj1, Scope::Top, Tag("MWDR"), 18, 8, 0, Destination::Extension, "DoodadSetRanges"},
        {FileKind::Obj1, Scope::Top, Tag("MWDS"), 18, 2, 0, Destination::Extension, "DoodadSetIds"},
        {FileKind::Obj1, Scope::Top, Tag("MLMB"), 18, 1, 0, Destination::Extension, "MapObjectLodBits"},
        {FileKind::Obj1, Scope::Top, Tag("MLDD"), 18, 36, 0, Destination::Extension, "FarDoodadPlacements"},
        {FileKind::Obj1, Scope::Top, Tag("MLDX"), 18, 28, 0, Destination::Extension, "FarDoodadBounds"},
        {FileKind::Obj1, Scope::Top, Tag("MLMD"), 18, 40, 0, Destination::Extension, "FarMapObjectPlacements"},
        {FileKind::Obj1, Scope::Top, Tag("MLMX"), 18, 28, 0, Destination::Extension, "FarMapObjectBounds"},
        {FileKind::Obj1, Scope::Top, Tag("MLFD"), 18, 0, 48, Destination::Extension, "FarLodOffsets"},
        {FileKind::Obj1, Scope::Top, Tag("MLDL"), 18, 4, 0, Destination::Extension, "FarDoodadDistances"},
        {FileKind::Obj1, Scope::Top, Tag("MLDB"), 18, 1, 0, Destination::Extension, "FarDoodadLodBits"},
        {FileKind::Obj1, Scope::Top, Tag("MDLI"), 18, 4, 0, Destination::Extension, "DestructibleRefs"},
        {FileKind::Obj1, Scope::Top, Tag("MDLD"), 18, 32, 0, Destination::Extension, "Destructibles"},
    };

    std::span<const Handler> Obj1Handlers() { return kObj1; }
}
