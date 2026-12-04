// SPDX-License-Identifier: GPL-3.0-or-later
// The chunks of the occlusion map file (_occ.wdt), version 18: layouts held over the whole corpus.

#include "format/Tables.hpp"

#include "wxl/formats/Chunks.hpp"

namespace wxl_modern_adt::format::extra
{
    using wxl::formats::Tag;

    const Handler kWdtOccV18[] = {
        {FileKind::WdtOcc, Scope::Top, Tag("MVER"), 18, 0, 4, Destination::Extension, "Version"},
        {FileKind::WdtOcc, Scope::Top, Tag("MAOI"), 18, 12, 0, Destination::Extension, "OcclusionIndex"},
        {FileKind::WdtOcc, Scope::Top, Tag("MAOH"), 18, 578, 0, Destination::Extension, "OcclusionHeights"},
    };

    std::span<const Handler> WdtOccV18Handlers() { return kWdtOccV18; }
}
