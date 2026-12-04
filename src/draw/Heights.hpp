// SPDX-License-Identifier: GPL-3.0-or-later
// Retail's height blend: on maps flagged for height texturing (MPHD 0x80), each tile texture's _h texture and its
// MTXP numbers (heightScale, heightOffset) decide where layers meet.

#pragma once

#include "bind/SplitArea.hpp"
#include "client/Types.hpp"

#include <cstdint>

namespace wxl_modern_adt::draw
{
    /// The height blend's setting (off: every map drawn by the client's own programs).
    struct HeightSettings
    {
        bool on = false;
    };
    inline HeightSettings g_height{};

    /// The map flag of height texturing (MPHD 0x80): the map blends its layers by height.
    inline constexpr uint32_t kHeightTexturing = 0x80;

    /// Whether the map now loaded blends by height (the setting on and its flag set).
    bool HeightMap();

    /// A tile texture as the height blend reads it: its _h texture (null: none, its height read as 0) and retail's
    /// numbers (MTXP; a texture without them, a cube map or one without _h: scale 0, offset as given, 1 by default).
    struct TextureHeight
    {
        client::CTexture* texture = nullptr;
        float scale = 0.0f;
        float offset = 1.0f;
    };

    /// After a split tile's textures are loaded on a map that blends by height: each texture's height (MHID by
    /// FileDataID, else the diffuse texture's _h name), the _h textures through the client's texture loader.
    void LoadHeights(client::CMapArea* area, bind::SplitArea& split);

    /// The tile's _h textures closed (it goes).
    void ReleaseHeights(bind::SplitArea& split);

    /// A texture of a chunk's tile as the height blend reads it.
    TextureHeight HeightOf(const client::CMapChunk* chunk, uint32_t textureId);

    /// A chunk drawn with the height blend in place of the client's draw (our program beside its bound one; past four
    /// layers, in parts weighing all of them), every state put back; false when it is the client's to draw.
    bool DrawHeightBlend(client::CMapRenderChunk* renderChunk);

    /// What the height blend holds and met: _h textures open, textures with heights, those whose _h is not named
    /// or not in any archive (each kind logged once with its first name).
    struct HeightCounters
    {
        uint64_t open = 0, loaded = 0, unnamed = 0, missing = 0, chunks = 0, parts = 0;
    };
    HeightCounters HeightNow();
    void HeightDrawn(uint32_t draws);
    void ResetHeightCounters();
}
