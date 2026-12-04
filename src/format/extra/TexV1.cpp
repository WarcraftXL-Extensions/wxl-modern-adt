// SPDX-License-Identifier: GPL-3.0-or-later
// The chunks of the map texture LOD file (.tex), version 1: layouts held over the whole corpus.

#include "format/Tables.hpp"

#include "wxl/formats/Chunks.hpp"

namespace wxl_modern_adt::format::extra
{
    using wxl::formats::Tag;

    const Handler kTexV1[] = {
        {FileKind::Tex, Scope::Top, Tag("TXVR"), 1, 0, 4, Destination::Extension, "Version"},
        {FileKind::Tex, Scope::Top, Tag("TXBT"), 1, 12, 0, Destination::Extension, "LowTextureDirectory"},
        {FileKind::Tex, Scope::Top, Tag("TXMD"), 1, 0, 0, Destination::Extension, "LowTextureData"},
    };

    std::span<const Handler> TexV1Handlers() { return kTexV1; }
}
