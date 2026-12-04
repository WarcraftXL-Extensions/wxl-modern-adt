// SPDX-License-Identifier: GPL-3.0-or-later
// The chunks of the map texture LOD file (.tex), version 0: layouts held over the whole corpus.

#include "format/Tables.hpp"

#include "wxl/formats/Chunks.hpp"

namespace wxl_modern_adt::format::extra
{
    using wxl::formats::Tag;

    const Handler kTexV0[] = {
        {FileKind::Tex, Scope::Top, Tag("TXVR"), 0, 0, 4, Destination::Extension, "Version"},
        {FileKind::Tex, Scope::Top, Tag("TXBT"), 0, 12, 0, Destination::Extension, "LowTextureDirectory"},
        {FileKind::Tex, Scope::Top, Tag("TXMD"), 0, 0, 0, Destination::Extension, "LowTextureData"},
        {FileKind::Tex, Scope::Top, Tag("TXFN"), 0, 0, 0, Destination::Extension, "LowTextureNames"},
    };

    std::span<const Handler> TexV0Handlers() { return kTexV0; }
}
