// SPDX-License-Identifier: GPL-3.0-or-later
// A chunk drawn with retail's height blend: our program beside the client's, its heights and rows; past four layers,
// in parts (the first opaque, the others added), every part weighing all the chunk's layers.

#include "draw/Heights.hpp"

#include "bind/ChunkLayers.hpp"
#include "draw/Gx.hpp"
#include "draw/LayerPass.hpp"
#include "draw/ProgramSlots.hpp"
#include "draw/Programs.hpp"

#include "wxl/Log.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"

namespace wxl_modern_adt::draw
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace off = ::wxl::offsets;

        bool g_loggedClient = false, g_loggedForm = false;

        /// A layer of the chunk as the height blend draws it.
        struct Layer
        {
            CTexture* texture = nullptr;
            uint32_t flags = 0;
            uint32_t textureId = 0;
        };

        CTexture* AreaTexture(const CMapChunk* chunk, uint32_t textureId)
        {
            const auto* area = static_cast<const CMapArea*>(bind::AreaOf(chunk));
            return area && textureId < area->m_textures.m_count ? area->m_textures.m_data[textureId].m_texture : nullptr;
        }

        /// A vertex program row as uploaded (SVertexShaderConstants from c0).
        const float* VertexRow(uint32_t row)
        {
            return reinterpret_cast<const float*>(off::CMapRenderChunk::s_vertexShaderConsts) + 4 * row;
        }

        /// Layer k's coordinates from the alpha texture's, as the pixel program sees both (u from the vertex rows' y,
        /// v from their x): (u scale, v scale, u offset, v offset), for a layer with scale row s and offset row o.
        void FromAlpha(uint32_t layers, const float s[2], const float o[2], float out[4])
        {
            const float* sa = VertexRow(18 + layers);
            const float* oa = VertexRow(13 + layers);
            const float su = s[1] / sa[1], sv = s[0] / sa[0];
            out[0] = su, out[1] = sv, out[2] = o[1] - oa[1] * su, out[3] = o[0] - oa[0] * sv;
        }

        void BindAt(int8_t slot, CGxTex* texture, bool wrap)
        {
            if (slot < 0)
                return;
            gx::Bind(static_cast<EGxRenderState>(GxRs_Texture0 + slot), texture);
            if (texture && wrap)
                gx::Wrap(texture);
        }
    }

    bool DrawHeightBlend(CMapRenderChunk* renderChunk)
    {
        if (!HeightMap() || !renderChunk->m_mapChunks[0])
            return false;
        auto* client = static_cast<CGxShader*>(gx::State(GxRs_PixelShader));
        programs::ClientProgram cp;
        if (!programs::Identify(client, cp)) {
            if (!g_loggedClient)
                g_loggedClient = true, wxl::Log::Warn("height blend: a terrain program it has no counterpart for: drawn as the client draws it");
            return false;
        }
        if (!cp.big) {
            if (!g_loggedForm)
                g_loggedForm = true, wxl::Log::Warn("height blend: a chunk without big alpha on a height-textured map: drawn as the client draws it");
            return false;
        }

        // The chunk's layers: the client's four, then those the layer pass keeps (the first map chunk's).
        CMapChunk* chunk = renderChunk->m_mapChunks[0];
        Layer layers[slots::kMaxLayers];
        const uint32_t own = static_cast<uint32_t>(renderChunk->m_layersCount);
        for (uint32_t k = 0; k < own && k < 4; ++k)
            layers[k] = {renderChunk->m_layers[k].m_texture, static_cast<uint32_t>(static_cast<uint16_t>(renderChunk->m_layers[k].m_flags)),
                         static_cast<uint32_t>(renderChunk->m_layers[k].m_textureId)};
        uint32_t total = own;
        const bind::ExtraLayers* slot = bind::FindExtraLayers(renderChunk);
        CTexture* extraTexture = nullptr;
        if (g_draw.layerPass && own == 4 && slot && slot->rawAlphas && slot->passTexture[0]) {
            const SMLayer* extra[kExtra];
            const uint32_t count = PassLayers(renderChunk, nullptr, extra);
            for (uint32_t k = 0; k < count; ++k)
                layers[total++] = {AreaTexture(chunk, extra[k]->m_textureId), extra[k]->m_flags, extra[k]->m_textureId};
            extraTexture = static_cast<CTexture*>(slot->passTexture[0]);
        }

        // Rows: the height blend on, each layer's numbers (a cube-mapped layer 0 has no height), lit masks.
        float rows[slots::kRowsEnd - slots::kHeightOnRow][4] = {};
        rows[0][0] = 1.0f;
        CGxTex* heights[slots::kMaxLayers] = {};
        for (uint32_t k = 0; k < total; ++k) {
            const TextureHeight h = HeightOf(chunk, layers[k].textureId);
            const bool cube = k == 0 && cp.env;
            heights[k] = h.texture && !cube ? gx::GxTex(h.texture, 0) : nullptr;
            rows[slots::kHeightScaleRow - slots::kHeightOnRow + k / 4][k % 4] = heights[k] ? h.scale : 0.0f;
            rows[slots::kHeightOffsetRow - slots::kHeightOnRow + k / 4][k % 4] = h.offset;
            rows[slots::kLitMaskRow - slots::kHeightOnRow + k / 4][k % 4] = (layers[k].flags & 0x80) ? 0.0f : 1.0f;
        }
        CGxTex* blend = renderChunk->m_terrainBlendTexture ? gx::GxTex(renderChunk->m_terrainBlendTexture, 1) : nullptr;
        // A layer without a height texture still has a sampler: the alpha texture there, its height scale 0.
        for (CGxTex*& h : heights)
            h = h ? h : blend;

        void* const blending = gx::State(GxRs_BlendingMode);
        bool drewParts = false;
        uint32_t draws = 0;
        if (total <= 4) {
            CGxShader* program = programs::Beside(cp);
            if (!program)
                return false;
            const bool readsBlend = cp.layers > 1 || cp.big || !(cp.shadow >= slots::kTerrain3 && cp.mode >= 2);
            const slots::Map map = slots::MapOf(cp.shadow, 0, cp.layers, readsBlend, false, cp.layers > 1 ? cp.layers : 0);
            gx::Rows(GxSh_Pixel, slots::kHeightOnRow, &rows[0][0], slots::kLitMaskRow - slots::kHeightOnRow);
            for (uint32_t k = 0; k < slots::kMaxLayers; ++k)
                BindAt(map.height[k], heights[k], true);
            gx::Bind(GxRs_PixelShader, program);
            gx::Draw(&renderChunk->m_batch);
            draws = 1;
            for (uint32_t k = 0; k < slots::kMaxLayers; ++k)
                BindAt(map.height[k], nullptr, false);
        } else {
            // Past four layers: their coordinates from the alpha texture's (the vertex program carries four).
            const float geoToTex = *reinterpret_cast<float*>(off::CMapChunk::s_geoToTex);
            for (uint32_t k = 4; k < total; ++k) {
                const float f = LayerScale(renderChunk, layers[k].textureId);
                const float s[2] = {-geoToTex * f, -geoToTex * f};
                float o[2] = {};
                if (layers[k].flags & 0x40) {
                    const C4Vector move = Animation(layers[k].flags);
                    o[0] = -(move.x * 0.125f) * f;
                    o[1] = -(move.y * 0.125f) * f;
                }
                FromAlpha(4, s, o, rows[slots::kFromAlphaRow - slots::kHeightOnRow + k]);
            }
            CGxTex* layerTex[slots::kMaxLayers] = {};
            for (uint32_t k = 0; k < total; ++k)
                if (!(layerTex[k] = layers[k].texture ? gx::GxTex(layers[k].texture, 0) : nullptr))
                    return false;   // a layer not loaded yet: the client's draw until it is
            CGxTex* extra = gx::GxTex(extraTexture, 1);
            if (!blend || !extra)
                return false;
            const uint32_t per = slots::PartLayers(cp.shadow, total), parts = slots::Parts(cp.shadow, total);
            CGxShader* first = programs::Part(cp, total, 0);
            if (!first)
                return false;
            gx::Rows(GxSh_Pixel, slots::kHeightOnRow, &rows[0][0], slots::kRowsEnd - slots::kHeightOnRow);
            for (uint32_t part = 0; part < parts; ++part) {
                CGxShader* program = part ? programs::Part(cp, total, part) : first;
                if (!program)
                    break;
                const uint32_t from = part * per, count = total - from < per ? total - from : per;
                const slots::Map map = slots::MapOf(cp.shadow, from, count, true, true, total);
                for (uint32_t s = 0; s < slots::kSamplers; ++s)
                    if (!slots::ShadowSlot(cp.shadow, s))
                        gx::Bind(static_cast<EGxRenderState>(GxRs_Texture0 + s), nullptr);
                for (uint32_t k = from; k < from + count; ++k)
                    BindAt(map.layer[k], layerTex[k], true);
                BindAt(map.blend, blend, false);
                BindAt(map.extra, extra, false);
                for (uint32_t k = 0; k < total; ++k)
                    BindAt(map.height[k], heights[k], true);
                if (part == 1) {
                    gx::Set(GxRs_BlendingMode, GxBlend_NoAlphaAdd);
                    gx::UpdateAlphaRef();
                }
                gx::Bind(GxRs_PixelShader, program);
                gx::Draw(&renderChunk->m_batch);
                ++draws;
            }
            drewParts = true;
            for (uint32_t s = 0; s < slots::kSamplers; ++s)
                if (!slots::ShadowSlot(cp.shadow, s))
                    gx::Bind(static_cast<EGxRenderState>(GxRs_Texture0 + s), nullptr);
        }

        gx::Bind(GxRs_PixelShader, client);
        if (drewParts) {
            gx::Set(GxRs_BlendingMode, blending);
            gx::UpdateAlphaRef();
        }
        HeightDrawn(draws);
        return true;
    }
}
