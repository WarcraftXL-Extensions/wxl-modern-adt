// SPDX-License-Identifier: GPL-3.0-or-later
// The chunks of the root file, version 18: layouts held over the whole corpus.

#include "format/Tables.hpp"

#include "wxl/formats/Chunks.hpp"

namespace wxl_modern_adt::format::v18
{
    using wxl::formats::Tag;

    const Handler kRoot[] = {
        {FileKind::Root, Scope::Top, Tag("MVER"), 18, 0, 4, Destination::Client, "Version"},
        {FileKind::Root, Scope::Top, Tag("MHDR"), 18, 0, 64, Destination::Client, "AreaHeader"},
        {FileKind::Root, Scope::Top, Tag("MCNK"), 18, 0, 0, Destination::Client, "MapChunk"},
        {FileKind::Root, Scope::Top, Tag("MFBO"), 18, 0, 36, Destination::Client, "FlightBounds"},
        {FileKind::Root, Scope::Top, Tag("MH2O"), 18, 0, 0, Destination::Client, "Liquids"},
        {FileKind::Root, Scope::Top, Tag("MBMH"), 18, 28, 0, Destination::Extension, "BlendMeshHeaders"},
        {FileKind::Root, Scope::Top, Tag("MBBB"), 18, 28, 0, Destination::Extension, "BlendMeshBounds"},
        {FileKind::Root, Scope::Top, Tag("MBMI"), 18, 2, 0, Destination::Extension, "BlendMeshIndices"},
        {FileKind::Root, Scope::Top, Tag("MBNV"), 18, 44, 0, Destination::Extension, "BlendMeshVertices"},
        {FileKind::Root, Scope::Mcnk, Tag("MCVT"), 18, 0, 580, Destination::Client, "Heights"},
        {FileKind::Root, Scope::Mcnk, Tag("MCNR"), 18, 0, 448, Destination::Client, "Normals"},
        {FileKind::Root, Scope::Mcnk, Tag("MCSE"), 18, 28, 0, Destination::Client, "SoundEmitters"},
        {FileKind::Root, Scope::Mcnk, Tag("MCCV"), 18, 0, 580, Destination::Client, "VertexColors"},
        {FileKind::Root, Scope::Mcnk, Tag("MCLV"), 18, 0, 580, Destination::Extension, "VertexLighting"},
        {FileKind::Root, Scope::Mcnk, Tag("MPTX"), 18, 16, 0, Destination::Extension, "PredominantLayerHighBits"},
        {FileKind::Root, Scope::Mcnk, Tag("MCBB"), 18, 20, 0, Destination::Extension, "BlendBatches"},
    };

    std::span<const Handler> RootHandlers() { return kRoot; }
}
