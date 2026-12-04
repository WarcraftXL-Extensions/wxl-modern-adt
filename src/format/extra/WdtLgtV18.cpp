// SPDX-License-Identifier: GPL-3.0-or-later
// The chunks of the light map file (_lgt.wdt), version 18: layouts held over the whole corpus.

#include "format/Tables.hpp"

#include "wxl/formats/Chunks.hpp"

namespace wxl_modern_adt::format::extra
{
    using wxl::formats::Tag;

    const Handler kWdtLgtV18[] = {
        {FileKind::WdtLgt, Scope::Top, Tag("MVER"), 18, 0, 4, Destination::Extension, "Version"},
    };

    std::span<const Handler> WdtLgtV18Handlers() { return kWdtLgtV18; }
}
