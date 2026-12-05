// SPDX-License-Identifier: GPL-3.0-or-later
// CMapRenderChunk::CreateLayers replaced whole: a render chunk's texture layers from the MCLY entries of its map chunk
// (or of both chunks of a big-alpha pair). The client's four go into the render chunk through its own CreateLayer; the
// layers past them, up to eight a map chunk, are kept in the extra layer table (bind/LayerSide.hpp) for the pass that
// draws layers 4 to 7. A split tile's count is its _tex0's (bind::LayerCount).

#include "bind/ChunkLayers.hpp"
#include "bind/LayerSide.hpp"
#include "native/Natives.hpp"

#include "wxl/Log.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"

#include <cstdint>

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace off = ::wxl::offsets;

        // The client's CreateLayer (thiscall, callee pops): the area, the MCLY entry, 1 for a pair's second chunk
        // (a texture the render chunk already holds is then skipped). It adds the layer at m_layersCount.
        inline const auto CreateLayer =
            reinterpret_cast<void(__fastcall*)(CMapRenderChunk*, void*, CMapArea*, SMLayer*, int32_t)>(off::CMapRenderChunk::CreateLayer);

        constexpr uint32_t kBigAlpha = 0x4;          // SMMapHeader::m_flags: both chunks of a pair in one texture
        constexpr int16_t kLayerTexturesDirty = 0x20;  // m_renderFlags: the layer textures are to be made again

        /// The one warning of the session for every layer that cannot be drawn.
        void WarnDropped(const char* what)
        {
            if (bind::FirstDrop())
                wxl::Log::Warn("CMapRenderChunk::CreateLayers: {}; further losses are counted, not logged", what);
        }

        /// Whether a kept layer of the slot already names this texture.
        bool AlreadyKept(const bind::ExtraLayers* slot, uint32_t textureId)
        {
            if (!slot)
                return false;
            for (uint32_t i = 0; i < slot->count; ++i)
                if (static_cast<const SMLayer*>(slot->layer[i])->m_textureId == textureId)
                    return true;
            return false;
        }

        /// Whether one of the render chunk's own layers names this texture.
        bool InRenderChunk(const CMapRenderChunk* self, uint32_t textureId)
        {
            const uint32_t held = self->m_layersCount < bind::kClientLayers ? self->m_layersCount : bind::kClientLayers;
            for (uint32_t i = 0; i < held; ++i)
                if (static_cast<uint32_t>(self->m_layers[i].m_textureId) == textureId)
                    return true;
            return false;
        }

        /// A layer past the client's four, appended to the slot, or counted as lost when there is no room.
        void Keep(bind::ExtraLayers* slot, uint8_t mapChunk, const SMLayer* layer)
        {
            if (slot && slot->count < bind::kExtraLayers)
            {
                slot->mapChunk[slot->count] = mapChunk;
                slot->layer[slot->count] = layer;
                ++slot->count;
                return;
            }
            bind::DropLayer();
            WarnDropped("a render chunk holds more layers than can be kept: the extra ones are not drawn");
        }
    }

    void __fastcall CMapRenderChunk_CreateLayers(CMapRenderChunk* self, void* /*edx*/)
    {
        const auto* mapHeader = reinterpret_cast<const SMMapHeader*>(off::CMap::header);
        const uint32_t chunkCount = (mapHeader->m_flags & kBigAlpha) ? 2 : 1;

        bind::ExtraLayers* slot = nullptr;
        for (uint32_t m = 0; m < chunkCount; ++m)
        {
            CMapChunk* chunk = self->m_mapChunks[m];
            if (!chunk)
                continue;
            // The chunk's area: the first parent link, as the client reads it (a precondition that it is there).
            auto* area = static_cast<CMapArea*>(const_cast<void*>(bind::AreaOf(chunk)));
            const bool second = m == 1;

            // The render chunk's slot in the extra layer table, taken at the first chunk (tried again at the
            // second when the table was full).
            if (!slot)
            {
                slot = bind::BeginExtraLayers(self, area);
                if (!slot)
                    WarnDropped("the extra layer table is full: layers past the fourth are not kept");
            }

            const uint32_t count = bind::LayerCount(chunk);
            for (uint32_t k = 0; k < count; ++k)
            {
                if (k >= bind::kLayers)
                {
                    bind::DropLayer();
                    WarnDropped("a map chunk holds more than eight layers: the extra ones are not drawn");
                    continue;
                }
                SMLayer* layer = &chunk->m_layers[k];
                // A pair's second chunk adds nothing for a texture already kept beside the render chunk.
                if (second && AlreadyKept(slot, layer->m_textureId))
                    continue;
                // The render chunk is full: kept beside it, unless the second chunk shares one of its textures (the
                // client's CreateLayer then skips it, writing nothing).
                if (self->m_layersCount >= bind::kClientLayers && !(second && InRenderChunk(self, layer->m_textureId)))
                {
                    Keep(slot, static_cast<uint8_t>(m), layer);
                    continue;
                }
                CreateLayer(self, nullptr, area, layer, second ? 1 : 0);
            }
        }

        self->m_renderFlags = static_cast<int16_t>(self->m_renderFlags | kLayerTexturesDirty);
    }
}
