// SPDX-License-Identifier: GPL-3.0-or-later
// The chunks of the light map file (_lgt.wdt), version 20: layouts held over the whole corpus.

#include "format/Tables.hpp"

#include "wxl/formats/Chunks.hpp"

namespace wxl_modern_adt::format::extra
{
    using wxl::formats::Tag;

    const Handler kWdtLgtV20[] = {
        {FileKind::WdtLgt, Scope::Top, Tag("MVER"), 20, 0, 4, Destination::Extension, "Version"},
        {FileKind::WdtLgt, Scope::Top, Tag("MPL3"), 20, 56, 0, Destination::Extension, "PointLights"},
        {FileKind::WdtLgt, Scope::Top, Tag("MSLT"), 20, 64, 0, Destination::Extension, "SpotLights"},
        {FileKind::WdtLgt, Scope::Top, Tag("MTEX"), 20, 4, 0, Destination::Extension, "LightTextures"},
        {FileKind::WdtLgt, Scope::Top, Tag("MLTA"), 20, 12, 0, Destination::Extension, "LightAnimations"},
    };

    std::span<const Handler> WdtLgtV20Handlers() { return kWdtLgtV20; }
}
