// SPDX-License-Identifier: GPL-3.0-or-later
// The chunks of the map file (.wdt), version 18: layouts held over the whole corpus.

#include "format/Tables.hpp"

#include "wxl/formats/Chunks.hpp"

namespace wxl_modern_adt::format::v18
{
    using wxl::formats::Tag;

    const Handler kWdt[] = {
        {FileKind::Wdt, Scope::Top, Tag("MVER"), 18, 0, 4, Destination::Client, "Version"},
        {FileKind::Wdt, Scope::Top, Tag("MPHD"), 18, 0, 32, Destination::Client, "MapHeader"},
        {FileKind::Wdt, Scope::Top, Tag("MAIN"), 18, 0, 32768, Destination::Client, "TileFlags"},
        {FileKind::Wdt, Scope::Top, Tag("MAID"), 18, 0, 131072, Destination::Client, "TileFileIds"},
        {FileKind::Wdt, Scope::Top, Tag("MAI2"), 18, 0, 131072, Destination::Extension, "TileFileIdsMore"},
        {FileKind::Wdt, Scope::Top, Tag("MWMO"), 18, 0, 0, Destination::Client, "MapObjectNames"},
        {FileKind::Wdt, Scope::Top, Tag("MODF"), 18, 0, 64, Destination::Client, "MapObjectPlacements"},
        {FileKind::Wdt, Scope::Top, Tag("MANM"), 18, 0, 0, Destination::Extension, "NavigationMeshes"},
    };

    std::span<const Handler> WdtHandlers() { return kWdt; }
}
