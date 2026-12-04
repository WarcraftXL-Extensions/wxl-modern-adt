// SPDX-License-Identifier: GPL-3.0-or-later
// The chunks of the texture file (_tex0), version 18: layouts held over the whole corpus.

#include "format/Tables.hpp"

#include "wxl/formats/Chunks.hpp"

namespace wxl_modern_adt::format::v18
{
    using wxl::formats::Tag;

    const Handler kTex0[] = {
        {FileKind::Tex0, Scope::Top, Tag("MVER"), 18, 0, 4, Destination::Client, "Version"},
        {FileKind::Tex0, Scope::Top, Tag("MAMP"), 18, 0, 4, Destination::Client, "AlphaMapScale"},
        {FileKind::Tex0, Scope::Top, Tag("MCNK"), 18, 0, 0, Destination::Client, "MapChunk"},
        {FileKind::Tex0, Scope::Top, Tag("MDID"), 18, 4, 0, Destination::Client, "DiffuseTextureIds"},
        {FileKind::Tex0, Scope::Top, Tag("MHID"), 18, 4, 0, Destination::Extension, "HeightTextureIds"},
        {FileKind::Tex0, Scope::Top, Tag("MTXP"), 18, 16, 0, Destination::Client, "TextureParams"},
        {FileKind::Tex0, Scope::Top, Tag("MTEX"), 18, 0, 0, Destination::Client, "TextureNames"},
        {FileKind::Tex0, Scope::Top, Tag("MTCG"), 18, 16, 0, Destination::Extension, "TextureColorGrading"},
        {FileKind::Tex0, Scope::Mcnk, Tag("MCLY"), 18, 16, 0, Destination::Client, "Layers"},
        {FileKind::Tex0, Scope::Mcnk, Tag("MCAL"), 18, 0, 0, Destination::Client, "AlphaMaps"},
        {FileKind::Tex0, Scope::Mcnk, Tag("MCSH"), 18, 0, 512, Destination::Client, "ShadowMap"},
        {FileKind::Tex0, Scope::Mcnk, Tag("MCMT"), 18, 0, 4, Destination::Extension, "TerrainMaterials"},
    };

    std::span<const Handler> Tex0Handlers() { return kTex0; }
}
