// SPDX-License-Identifier: GPL-3.0-or-later
// The chunks of the preload list file (_preload.wdt), version 1: layouts held over the whole corpus.

#include "format/Tables.hpp"

#include "wxl/formats/Chunks.hpp"

namespace wxl_modern_adt::format::extra
{
    using wxl::formats::Tag;

    const Handler kWdtPreloadV1[] = {
        {FileKind::WdtPreload, Scope::Top, Tag("MVER"), 1, 0, 4, Destination::Extension, "Version"},
        {FileKind::WdtPreload, Scope::Top, Tag("MHDR"), 1, 0, 4, Destination::Extension, "PreloadHeader"},
        {FileKind::WdtPreload, Scope::Top, Tag("MMFE"), 1, 4, 0, Destination::Extension, "PreloadFileIds"},
    };

    std::span<const Handler> WdtPreloadV1Handlers() { return kWdtPreloadV1; }
}
