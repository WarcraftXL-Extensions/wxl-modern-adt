// SPDX-License-Identifier: GPL-3.0-or-later
// The chunks of the editor tile file (.dat), version 26: layouts held over the whole corpus.

#include "format/Tables.hpp"

#include "wxl/formats/Chunks.hpp"

namespace wxl_modern_adt::format::extra
{
    using wxl::formats::Tag;

    const Handler kDatV26[] = {
        {FileKind::Dat, Scope::Top, Tag("MVER"), 26, 0, 4, Destination::Extension, "Version"},
        {FileKind::Dat, Scope::Top, Tag("AHDR"), 26, 0, 64, Destination::Extension, "EditorHeader"},
        {FileKind::Dat, Scope::Top, Tag("ALOC"), 26, 0, 20, Destination::Extension, "EditorLocation"},
        {FileKind::Dat, Scope::Top, Tag("AOCH"), 26, 0, 2048, Destination::Extension, "EditorUnknownTable"},
        {FileKind::Dat, Scope::Top, Tag("AVTX"), 26, 0, 132100, Destination::Extension, "EditorHeights"},
        {FileKind::Dat, Scope::Top, Tag("ANRM"), 26, 0, 99075, Destination::Extension, "EditorNormals"},
        {FileKind::Dat, Scope::Top, Tag("ACVT"), 26, 0, 132100, Destination::Extension, "EditorVertexColors"},
        {FileKind::Dat, Scope::Top, Tag("ATEX"), 26, 0, 0, Destination::Extension, "EditorTexturePath"},
        {FileKind::Dat, Scope::Top, Tag("ADOO"), 26, 0, 0, Destination::Extension, "EditorModelPath"},
        {FileKind::Dat, Scope::Top, Tag("ACNK"), 26, 0, 0, Destination::Extension, "EditorChunk"},
        {FileKind::Dat, Scope::Mcnk, Tag("ALYR"), 26, 0, 0, Destination::Extension, "EditorLayer"},
        {FileKind::Dat, Scope::Layer, Tag("AMAP"), 26, 0, 4096, Destination::Extension, "EditorAlphaMap"},
        {FileKind::Dat, Scope::Mcnk, Tag("ACDO"), 26, 0, 0, Destination::Extension, "EditorPlacement"},
        {FileKind::Dat, Scope::Top, Tag("AGRP"), 26, 0, 0, Destination::Extension, "EditorGroup"},
        {FileKind::Dat, Scope::Top, Tag("AFBO"), 26, 0, 72, Destination::Extension, "EditorFlightBounds"},
    };

    std::span<const Handler> DatV26Handlers() { return kDatV26; }
}
