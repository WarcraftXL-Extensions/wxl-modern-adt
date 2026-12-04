// SPDX-License-Identifier: GPL-3.0-or-later
// The chunks of the low-detail map file (.wdl), version 18: layouts held over the whole corpus.

#include "format/Tables.hpp"

#include "wxl/formats/Chunks.hpp"

namespace wxl_modern_adt::format::v18
{
    using wxl::formats::Tag;

    const Handler kWdl[] = {
        {FileKind::Wdl, Scope::Top, Tag("MVER"), 18, 0, 4, Destination::Client, "Version"},
        {FileKind::Wdl, Scope::Top, Tag("MAOF"), 18, 0, 16384, Destination::Client, "LowAreaOffsets"},
        {FileKind::Wdl, Scope::Top, Tag("MARE"), 18, 0, 1090, Destination::Client, "LowAreaHeights"},
        {FileKind::Wdl, Scope::Top, Tag("MAHO"), 18, 0, 32, Destination::Client, "LowAreaHoles"},
        {FileKind::Wdl, Scope::Top, Tag("MAOE"), 18, 0, 32, Destination::Client, "LowAreaOcean"},
        {FileKind::Wdl, Scope::Top, Tag("MLDD"), 18, 36, 0, Destination::Extension, "FarDoodadPlacements"},
        {FileKind::Wdl, Scope::Top, Tag("MLDX"), 18, 28, 0, Destination::Extension, "FarDoodadBounds"},
        {FileKind::Wdl, Scope::Top, Tag("MLMD"), 18, 40, 0, Destination::Extension, "FarMapObjectPlacements"},
        {FileKind::Wdl, Scope::Top, Tag("MLMX"), 18, 28, 0, Destination::Extension, "FarMapObjectBounds"},
        {FileKind::Wdl, Scope::Top, Tag("MLDF"), 18, 8, 0, Destination::Extension, "LowDoodadLods"},
        {FileKind::Wdl, Scope::Top, Tag("MLMB"), 18, 1, 0, Destination::Extension, "MapObjectLodBits"},
        {FileKind::Wdl, Scope::Top, Tag("MLDL"), 18, 4, 0, Destination::Extension, "FarDoodadDistances"},
        {FileKind::Wdl, Scope::Top, Tag("MLDB"), 18, 1, 0, Destination::Extension, "FarDoodadLodBits"},
        {FileKind::Wdl, Scope::Top, Tag("MWMO"), 18, 0, 0, Destination::Extension, "MapObjectNames"},
        {FileKind::Wdl, Scope::Top, Tag("MWID"), 18, 4, 0, Destination::Extension, "MapObjectNameOffsets"},
        {FileKind::Wdl, Scope::Top, Tag("MODF"), 18, 64, 0, Destination::Extension, "MapObjectPlacements"},
        {FileKind::Wdl, Scope::Top, Tag("MSSN"), 18, 32, 0, Destination::Extension, "SkyScenes"},
        {FileKind::Wdl, Scope::Top, Tag("MSSC"), 18, 28, 0, Destination::Extension, "SkySceneColors"},
        {FileKind::Wdl, Scope::Top, Tag("MSSO"), 18, 48, 0, Destination::Extension, "SkySceneObjects"},
        {FileKind::Wdl, Scope::Top, Tag("MSSF"), 18, 8, 0, Destination::Extension, "SkySceneFlags"},
        {FileKind::Wdl, Scope::Top, Tag("MSLD"), 18, 32, 0, Destination::Extension, "SkyLightData"},
        {FileKind::Wdl, Scope::Top, Tag("MSLI"), 18, 4, 0, Destination::Extension, "SkyLightIds"},
    };

    std::span<const Handler> WdlHandlers() { return kWdl; }
}
