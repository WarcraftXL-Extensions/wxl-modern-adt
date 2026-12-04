// SPDX-License-Identifier: GPL-3.0-or-later
// CMapRenderChunk::CreateLayers with eight layers a map chunk: four in the client's render chunk, the rest kept beside it.

// baseline: gen/CMapRenderChunk_CreateLayers.gen.cpp 0xf52c699f8cacafd4

#include "gen/Types.gen.hpp"
#include "bind/ChunkLayers.hpp"
#include "bind/LayerSide.hpp"

#include "wxl/Log.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace stock
        {
            inline const auto CMapRenderChunk_CreateLayer = reinterpret_cast<void(__fastcall*)(CMapRenderChunk*, void*, CMapArea *, SMLayer *, int32_t)>(::wxl::offsets::CMapRenderChunk::CreateLayer);
            inline auto& CMap_header = *reinterpret_cast<SMMapHeader*>(::wxl::offsets::CMap::header);
        }
    }

    // TSLink<CMapBaseObjLink>::Next, inlined in Wow.exe: a function of its own here.
    static CMapBaseObjLink * __cdecl TSLink_CMapBaseObjLink_Next(TSLink_CMapBaseObjLink* self)
    {
        using T [[maybe_unused]] = CMapBaseObjLink;
        return (reinterpret_cast<uintptr_t>(self->m_next) & 1) ? nullptr : self->m_next;
    }

    // TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink>>::Head, inlined in Wow.exe: a function of its own here.
    static CMapBaseObjLink * __cdecl TSList_CMapBaseObjLink_TSGetExplicitLink_Head(TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink* self)
    {
        using T [[maybe_unused]] = CMapBaseObjLink;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CMapBaseObjLink;
        return TSLink_CMapBaseObjLink_Next(&(self->m_terminator));
    }

    // CMapRenderChunk::CreateLayers, Wow.exe 0x007B9770 (thiscall).
    /// Whether the client's four already hold this layer's texture: its CreateLayer leaves the pair's copy out.
    static bool SharedLayer(const CMapRenderChunk* self, const SMLayer* layer, bool second)
    {
        for (int32_t k = 0; second && k < self->m_layersCount; k++)
            if (self->m_layers[k].m_textureId == static_cast<int32_t>(layer->m_textureId))
                return true;
        return false;
    }

    /// Whether a layer of the same texture is already kept beside the client's four.
    static bool KeptAlready(const bind::ExtraLayers* extra, const SMLayer* layer)
    {
        for (uint32_t k = 0; extra && k < extra->count; k++)
            if (static_cast<const SMLayer*>(extra->layer[k])->m_textureId == layer->m_textureId)
                return true;
        return false;
    }

    /// A layer past the client's four, kept; one that does not fit is counted and logged once.
    static void Keep(bind::ExtraLayers* extra, const SMLayer* layer, int32_t mapChunk)
    {
        if (extra && extra->count < bind::kExtraLayers) {
            extra->mapChunk[extra->count] = static_cast<uint8_t>(mapChunk);
            extra->layer[extra->count++] = layer;
            return;
        }
        bind::DropLayer();
        if (bind::FirstDrop())
            wxl::Log::Warn("terrain: a render chunk has more layers than kept: the rest is not drawn");
    }

    void __fastcall CMapRenderChunk_CreateLayers(CMapRenderChunk* self, void* /* edx */)
    {
        int32_t chunkCount = 1;
        bind::ExtraLayers* extra = nullptr;

        if (stock::CMap_header.m_flags & 0x4) {
            chunkCount = 2;
        }

        for (int32_t i = 0; i < chunkCount; i++) {
            CMapChunk* chunk = self->m_mapChunks[i];

            if (!chunk) {
                continue;
            }

            CMapArea* area = static_cast<CMapArea*>(TSList_CMapBaseObjLink_TSGetExplicitLink_Head(&(chunk->m_parentLinkList))->m_ref);
            // A split tile's root header counts no layers: its _tex0 MCLY does.
            const uint32_t layerCount = bind::LayerCount(chunk);

            if (!extra && !(extra = bind::BeginExtraLayers(self, area)) && bind::FirstDrop()) {
                wxl::Log::Warn("terrain: the extra layer table is full: layers past four are not kept");
            }

            if (!layerCount) {
                continue;
            }

            SMLayer* layer = chunk->m_layers;

            for (uint32_t j = 0; j < layerCount && j < bind::kLayers; j++, layer++) {
                // The pair's second chunk gives no texture twice: one already kept beside is left out here.
                if (i != 0 && KeptAlready(extra, layer)) {
                    continue;
                }
                // Past the client's four, a layer (not one the pair shares) is kept for the second pass.
                if (self->m_layersCount >= bind::kClientLayers && !SharedLayer(self, layer, i != 0)) {
                    Keep(extra, layer, i);
                    continue;
                }
                stock::CMapRenderChunk_CreateLayer(self, nullptr, area, layer, i != 0);
            }
            for (uint32_t j = bind::kLayers; j < layerCount; j++) {
                Keep(nullptr, layer, i);   // more than a map chunk can hold: counted, not drawn
            }
        }

        self->m_renderFlags |= 0x20;
    }
}
