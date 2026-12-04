// SPDX-License-Identifier: GPL-3.0-or-later
// The chunks of the distance terrain file (_lod), version 18: layouts held over the whole corpus.

#include "format/Tables.hpp"

#include "wxl/formats/Chunks.hpp"

namespace wxl_modern_adt::format::v18
{
    using wxl::formats::Tag;

    const Handler kLod[] = {
        {FileKind::Lod, Scope::Top, Tag("MVER"), 18, 0, 4, Destination::Extension, "Version"},
        {FileKind::Lod, Scope::Top, Tag("MLHD"), 18, 0, 28, Destination::Extension, "LodHeader"},
        {FileKind::Lod, Scope::Top, Tag("MLVH"), 18, 4, 0, Destination::Extension, "LodHeights"},
        {FileKind::Lod, Scope::Top, Tag("MLLL"), 18, 20, 0, Destination::Extension, "LodLevels"},
        {FileKind::Lod, Scope::Top, Tag("MLND"), 18, 24, 0, Destination::Extension, "LodQuadTree"},
        {FileKind::Lod, Scope::Top, Tag("MLVI"), 18, 2, 0, Destination::Extension, "LodIndices"},
        {FileKind::Lod, Scope::Top, Tag("MLSI"), 18, 2, 0, Destination::Extension, "LodSkirtIndices"},
        {FileKind::Lod, Scope::Top, Tag("MLLD"), 18, 0, 0, Destination::Extension, "LodLiquidMaps"},
        {FileKind::Lod, Scope::Top, Tag("MLLN"), 18, 0, 24, Destination::Extension, "LodLiquidHeader"},
        {FileKind::Lod, Scope::Top, Tag("MLLI"), 18, 2, 0, Destination::Extension, "LodLiquidIndices"},
        {FileKind::Lod, Scope::Top, Tag("MLLV"), 18, 12, 0, Destination::Extension, "LodLiquidVertices"},
        {FileKind::Lod, Scope::Top, Tag("MBMH"), 18, 28, 0, Destination::Extension, "BlendMeshHeaders"},
        {FileKind::Lod, Scope::Top, Tag("MBBB"), 18, 28, 0, Destination::Extension, "BlendMeshBounds"},
        {FileKind::Lod, Scope::Top, Tag("MBMI"), 18, 2, 0, Destination::Extension, "BlendMeshIndices"},
        {FileKind::Lod, Scope::Top, Tag("MBNV"), 18, 44, 0, Destination::Extension, "BlendMeshVertices"},
        {FileKind::Lod, Scope::Top, Tag("MBMB"), 18, 20, 0, Destination::Extension, "BlendMeshBatches"},
    };

    std::span<const Handler> LodHandlers() { return kLod; }
}
