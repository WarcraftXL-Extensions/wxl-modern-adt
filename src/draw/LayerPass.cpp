// SPDX-License-Identifier: GPL-3.0-or-later
// The extra layers' pass textures, the first pass's rescale, the counters of what the pass holds.

#include "draw/LayerPass.hpp"

#include "bind/ChunkLayers.hpp"
#include "bind/TextureParams.hpp"
#include "draw/Gx.hpp"
#include "draw/Heights.hpp"

#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapArea.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/CWorld.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/H.hpp"
#include "wxl/offsets/free/S.hpp"

namespace wxl_modern_adt::draw
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace off = ::wxl::offsets;

        auto& Header() { return *reinterpret_cast<SMMapHeader*>(off::CMap::header); }
        bool BigAlpha() { return (Header().m_flags & 0x4) != 0; }
        float GeoToTex() { return *reinterpret_cast<float*>(off::CMapChunk::s_geoToTex); }

        PassCounters g_counters;
        // One pass texture's texels while the client latches it, and the planes they are made from.
        uint32_t g_texels[kSide * kSide];
        ExtraPlanes g_planes;

        /// The end of the MCNK whose MCAL a chunk points into: _tex0's for a split tile, the root's otherwise.
        const uint8_t* McnkEnd(const CMapChunk* chunk, const uint8_t* mcal)
        {
            const uint8_t* start = nullptr;
            const uint8_t* fileEnd = nullptr;
            if (const bind::SplitArea* split = bind::SplitOfChunk(chunk)) {
                const uint32_t at = split->chunks->tex0[bind::ChunkIndex(chunk)];
                const bind::SplitFile& file = split->files[bind::kTex0];
                if (at == bind::kNone || !file.buffer)
                    return nullptr;
                start = static_cast<const uint8_t*>(file.buffer) + at;
                fileEnd = static_cast<const uint8_t*>(file.buffer) + file.size;
            } else {
                const auto* area = static_cast<const CMapArea*>(bind::AreaOf(chunk));
                start = chunk->m_chunkInfoBeginPtr;
                if (!area || !start)
                    return nullptr;
                fileEnd = static_cast<const uint8_t*>(area->m_fileBuffer) + area->m_fileSize;
            }
            if (start + 8 > fileEnd)
                return nullptr;
            const uint8_t* end = start + 8 + *reinterpret_cast<const uint32_t*>(start + 4);
            if (end > fileEnd || end < start)
                end = fileEnd;
            return mcal >= start && mcal < end ? end : nullptr;
        }

        CTexture* AreaTexture(const CMapChunk* chunk, uint32_t textureId, bool load)
        {
            auto* area = const_cast<CMapArea*>(static_cast<const CMapArea*>(bind::AreaOf(chunk)));
            if (!area || textureId >= area->m_textures.m_count)
                return nullptr;
            CMapAreaTexture* texture = &area->m_textures.m_data[textureId];
            if (!texture->m_texture && load)
                reinterpret_cast<void(__fastcall*)(CMapArea*, void*, CMapAreaTexture*, int32_t)>(off::CMapArea::LoadTerrainTexture)(
                    area, nullptr, texture, static_cast<int32_t>(textureId));
            return texture->m_texture;
        }

        /// Decodes a render chunk's extra layers into the planes; false when it has none the pass draws.
        bool Planes(const CMapRenderChunk* renderChunk, ExtraPlanes& planes)
        {
            LayerAlpha layers[kExtra];
            const uint32_t count = PassLayers(renderChunk, layers, nullptr);
            ChunkAlpha alpha;
            if (!count || !ChunkAlphaOf(renderChunk->m_mapChunks[0], alpha))
                return false;
            DecodeExtra(alpha, layers, count, planes);
            return true;
        }
    }

    float LayerScale(const CMapRenderChunk* renderChunk, uint32_t textureId)
    {
        if (!g_draw.textureScale || !renderChunk->m_mapChunks[0])
            return 1.0f;
        const auto* area = static_cast<const CMapArea*>(bind::AreaOf(renderChunk->m_mapChunks[0]));
        return bind::ScaleFactor(bind::ScaleShift(bind::TextureFlagsOf(area, textureId)));
    }

    bool ChunkAlphaOf(const CMapChunk* chunk, ChunkAlpha& out)
    {
        if (!chunk || !chunk->m_header)
            return false;
        out.mcal = chunk->m_additionalShadowmap;
        out.end = out.mcal ? McnkEnd(chunk, out.mcal) : nullptr;
        if (!out.end)
            out.end = out.mcal;   // no bound found: nothing is read
        const uint32_t flags = chunk->m_header->m_flags;
        const uint32_t enables = *reinterpret_cast<uint32_t*>(off::CWorld::enables);
        out.shadow = (flags & 0x1) && (enables & Enable_Shadow) ? chunk->m_shadowMap : nullptr;
        out.form = BigAlpha() ? AlphaForm::Big : (flags & 0x8000) ? AlphaForm::Nibble : AlphaForm::NibbleFixed;
        out.side = kSide >> bind::MampValue(chunk);
        return out.side >= 8;
    }

    uint32_t PassLayers(const CMapRenderChunk* renderChunk, LayerAlpha* layers, const SMLayer** entries)
    {
        const bind::ExtraLayers* extra = bind::FindExtraLayers(renderChunk);
        if (!extra || renderChunk->m_mapChunks[1])
            return 0;
        uint32_t count = 0;
        for (uint32_t k = 0; k < extra->count && count < kExtra; ++k) {
            if (extra->mapChunk[k] != 0)
                continue;
            const auto* layer = static_cast<const SMLayer*>(extra->layer[k]);
            if (layers)
                layers[count] = {layer->m_flags, layer->m_offsetInMCAL};
            if (entries)
                entries[count] = layer;
            ++count;
        }
        return count;
    }

    void ReleasePassTextures(bind::ExtraLayers& slot)
    {
        for (void*& texture : slot.passTexture) {
            if (!texture)
                continue;
            reinterpret_cast<void(__cdecl*)(HOBJECT__*)>(off::HandleClose)(static_cast<HOBJECT__*>(texture));
            texture = nullptr;
            --g_counters.textures;
        }
        g_counters.bytes -= slot.passBytes;
        slot.passBytes = 0;
        slot.rawAlphas = false;
    }

    void AllocPassTextures(CMapRenderChunk* renderChunk)
    {
        bind::ExtraLayers* slot = bind::FindSlot(renderChunk);
        if (!slot)
            return;
        ReleasePassTextures(*slot);
        const SMLayer* entries[kExtra];
        const uint32_t count = g_draw.layerPass ? PassLayers(renderChunk, nullptr, entries) : 0;
        if (renderChunk->m_mapChunks[1] && slot->count)
            ++g_counters.skippedPairs;
        if (!count)
            return;
        CMapChunk* chunk = renderChunk->m_mapChunks[0];
        for (uint32_t k = 0; k < count; ++k)
            AreaTexture(chunk, entries[k]->m_textureId, true);
        const bool big = BigAlpha(), mip = (renderChunk->m_renderFlags & 0x8) != 0;
        // The height blend's form (its maps are big alpha): one texture of the file's alphas, latched with user tag 2.
        slot->rawAlphas = big && HeightMap();
        // The GPU's texel: 32 bits on big-alpha maps unless the client's terrain alpha depth asks for 16 (as AllocTexture).
        const uint32_t gpuTexel = big && *reinterpret_cast<int32_t*>(off::CWorld::terrainAlphaBitDepth) == 8 ? 4u : 2u;
        const uint32_t side = TextureSide(kSide >> bind::MampValue(chunk), mip);
        const EGxTexFormat format = big ? GxTex_Argb8888 : GxTex_Argb4444;
        const auto alloc = reinterpret_cast<CTexture*(__cdecl*)(uint32_t, uint32_t, void*, void*, EGxTexFormat, EGxTexFormat)>(
            off::CMapRenderChunk::AllocTexture);
        const auto update = reinterpret_cast<void(__cdecl*)(CGxTex*, int32_t, int32_t, int32_t, int32_t, int32_t)>(off::GxTexUpdate_681F20);
        for (uint32_t t = 0; t < (slot->rawAlphas ? 1u : PassTextures(count)); ++t) {
            // The texture's user value: the render chunk, and which of its pass textures (low bits: 0, 1, or 2 raw).
            void* user = reinterpret_cast<uint8_t*>(renderChunk) + (slot->rawAlphas ? 2u : t);
            CTexture* texture = alloc(side, side, user, reinterpret_cast<void*>(&PassTextureLatch), format, format);
            if (!texture)
                continue;
            slot->passTexture[t] = texture;
            slot->passBytes += side * side * gpuTexel;
            ++g_counters.textures;
            update(gx::GxTex(texture, 1), 0, 0, static_cast<int32_t>(side), static_cast<int32_t>(side), 1);
        }
        g_counters.bytes += slot->passBytes;
        if (g_counters.bytes > g_counters.peakBytes)
            g_counters.peakBytes = g_counters.bytes;
    }

    void __cdecl PassTextureLatch(int32_t command, uint32_t width, uint32_t, uint32_t, uint32_t, void* user, uint32_t& stride,
                                  const void*& texels)
    {
        constexpr int32_t kLatch = 1;
        if (command != kLatch)
            return;
        const uintptr_t value = reinterpret_cast<uintptr_t>(user);
        const auto* renderChunk = reinterpret_cast<const CMapRenderChunk*>(value & ~uintptr_t{3});
        const bool big = BigAlpha();
        stride = width * (big ? 4u : 2u);
        texels = g_texels;
        if (!Planes(renderChunk, g_planes)) {
            for (uint32_t& t : g_texels)
                t = 0;
            return;
        }
        g_counters.cut += g_planes.cut;
        if ((value & 3) == 2)
            BuildRawTexels(g_planes, width * 2 == g_planes.side, g_texels);
        else
            BuildPassTexels(g_planes, big, width * 2 == g_planes.side, static_cast<uint32_t>(value & 1), g_texels);
    }

    void RescaleFirstPass(CMapRenderChunk* renderChunk, uint32_t* texels, int32_t pitch)
    {
        // The height blend reads the file's own alphas: left as they are.
        if (!g_draw.layerPass || !BigAlpha() || HeightMap() || !Planes(renderChunk, g_planes))
            return;
        draw::RescaleFirstPass(g_planes, (renderChunk->m_renderFlags & 0x8) != 0, texels, static_cast<uint32_t>(pitch));
    }

    void PassDrawn(uint32_t draws)
    {
        g_counters.draws += draws;
        g_counters.chunksDrawn += draws ? 1 : 0;
    }

    PassCounters PassNow() { return g_counters; }
    void ResetPassCounters() { g_counters = {}; }
}
