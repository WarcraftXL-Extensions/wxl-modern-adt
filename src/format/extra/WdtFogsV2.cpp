// SPDX-License-Identifier: GPL-3.0-or-later
// The chunks of the fog volume file (_fogs.wdt), version 2: layouts held over the whole corpus.

#include "format/Tables.hpp"

#include "wxl/formats/Chunks.hpp"

namespace wxl_modern_adt::format::extra
{
    using wxl::formats::Tag;

    const Handler kWdtFogsV2[] = {
        {FileKind::WdtFogs, Scope::Top, Tag("MVER"), 2, 0, 4, Destination::Extension, "Version"},
        {FileKind::WdtFogs, Scope::Top, Tag("VFOG"), 2, 104, 0, Destination::Extension, "FogVolumes"},
        {FileKind::WdtFogs, Scope::Top, Tag("VFEX"), 2, 0, 96, Destination::Extension, "FogVolumeExtras"},
        {FileKind::WdtFogs, Scope::Top, Tag("VFE2"), 2, 0, 176, Destination::Extension, "FogVolumeExtras2"},
    };

    std::span<const Handler> WdtFogsV2Handlers() { return kWdtFogsV2; }
}
