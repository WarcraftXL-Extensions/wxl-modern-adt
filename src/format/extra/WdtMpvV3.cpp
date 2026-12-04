// SPDX-License-Identifier: GPL-3.0-or-later
// The chunks of the particulate volume file (_mpv.wdt), version 3: layouts held over the whole corpus.

#include "format/Tables.hpp"

#include "wxl/formats/Chunks.hpp"

namespace wxl_modern_adt::format::extra
{
    using wxl::formats::Tag;

    const Handler kWdtMpvV3[] = {
        {FileKind::WdtMpv, Scope::Top, Tag("MVER"), 3, 0, 4, Destination::Extension, "Version"},
        {FileKind::WdtMpv, Scope::Top, Tag("PVMI"), 3, 0, 4312, Destination::Extension, "ParticleVolume"},
        {FileKind::WdtMpv, Scope::Top, Tag("PVPD"), 3, 16, 0, Destination::Extension, "ParticleVolumePlanes"},
        {FileKind::WdtMpv, Scope::Top, Tag("PVBD"), 3, 64, 0, Destination::Extension, "ParticleVolumeBounds"},
    };

    std::span<const Handler> WdtMpvV3Handlers() { return kWdtMpvV3; }
}
