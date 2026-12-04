// SPDX-License-Identifier: GPL-3.0-or-later
// A render chunk over one map chunk of a one-file area, as the layer draws read it, and the device reset between runs.

#pragma once

#include "DrawFixture.hpp"

#include "bind/LayerSide.hpp"

#include <cstdint>
#include <cstring>
#include <vector>

namespace drawfx
{
    /// An area with eight textures (their flags as MTXF/MTXP give them), one map chunk, its render chunk.
    struct Scene
    {
        SMAreaHeader header{};
        CMapArea area{};
        CMapAreaTexture textures[8]{};
        int32_t textureFlags[8]{};
        SMChunk chunkHeader{};
        CMapChunk chunk{};
        CMapBaseObjLink link{};
        SMLayer layers[8]{};
        std::vector<uint8_t> file;   // MCNK (tag, size, MCAL) the chunk's alpha points into
        CMapRenderChunk render{};
    };

    inline CTexture* FakeTexture(uint32_t k) { return reinterpret_cast<CTexture*>(g_textures[k % 32]); }

    /// A scene of `count` layers (flags each), texture k = layer k, the client's first four in the render chunk.
    inline void MakeScene(Scene& s, uint32_t count, const uint32_t* flags, int16_t renderFlags, uint8_t unkFlags = 0)
    {
        wxl_modern_adt::bind::ReleaseRenderChunk(&s.render);
        s = {};
        s.area.m_header = &s.header;
        s.area.m_textures.m_alloc = s.area.m_textures.m_count = 8;
        s.area.m_textures.m_data = s.textures;
        s.area.m_textureFlags = s.textureFlags;
        for (uint32_t k = 0; k < 8; ++k)
            s.textures[k].m_texture = FakeTexture(k);
        s.link.m_ref = &s.area;
        s.chunk.m_parentLinkList.m_terminator.m_next = &s.link;
        s.chunk.m_header = &s.chunkHeader;
        s.chunk.m_layers = s.layers;
        s.chunkHeader.m_nLayers = count;
        for (uint32_t k = 0; k < count && k < 8; ++k)
            s.layers[k] = {k, flags[k], k ? (k - 1) * 4096u : 0u, 0};
        s.render.m_mapChunks[0] = &s.chunk;
        s.render.m_unkFlags = unkFlags;
        s.render.m_renderFlags = renderFlags;
        s.render.m_vec1 = {64.0f, -128.0f, 3.5f};
        s.render.m_batch = {GxPrim_Triangles, 0, 768, 0, 144};
        s.render.m_terrainBlendTexture = FakeTexture(20);
        s.render.m_shadowTexture = FakeTexture(21);
        for (uint32_t k = 0; k < count && k < 4; ++k) {
            CMapRenderChunkLayer& layer = s.render.m_layers[k];
            layer.m_flags = static_cast<int16_t>(flags[k]);
            layer.m_layerIndex = static_cast<int16_t>(k);
            layer.m_texture = FakeTexture(k);
            layer.m_textureId = static_cast<int32_t>(k);
            layer.m_layerTexture = k ? FakeTexture(24 + k) : nullptr;
            layer.m_owner = &s.render;
        }
        s.render.m_layersCount = static_cast<uint8_t>(count < 4 ? count : 4);
    }

    /// The scene's chunk given an MCAL of its layers' alphas (one MCNK in its file buffer), and the extra layers
    /// kept as the native CreateLayers keeps them.
    inline void GiveAlpha(Scene& s, const std::vector<uint8_t>& mcal)
    {
        s.file.assign(8, 0);
        std::memcpy(s.file.data(), "KNCM", 4);
        const uint32_t size = static_cast<uint32_t>(mcal.size());
        std::memcpy(s.file.data() + 4, &size, 4);
        s.file.insert(s.file.end(), mcal.begin(), mcal.end());
        s.area.m_fileBuffer = s.file.data();
        s.area.m_fileSize = static_cast<int32_t>(s.file.size());
        s.chunk.m_chunkInfoBeginPtr = s.file.data();
        s.chunk.m_additionalShadowmap = s.file.data() + 8;
        wxl_modern_adt::bind::ExtraLayers* extra = wxl_modern_adt::bind::BeginExtraLayers(&s.render, &s.area);
        for (uint32_t k = 4; k < s.chunkHeader.m_nLayers; ++k)
            extra->mapChunk[extra->count] = 0, extra->layer[extra->count++] = &s.layers[k];
    }

    /// The device and the draws' rows as each run starts.
    inline void ResetDevice(int32_t caps0134 = 0)
    {
        for (CGxAppRenderState& state : g_states)
            state = {};
        g_states[GxRs_Culling].m_value.m_data.i[0] = 1;
        g_states[GxRs_Lighting].m_value.m_data.i[0] = 1;
        g_states[GxRs_TexGen0].m_value.m_data.i[0] = GxTexGen_EyeLinear;
        g_states[GxRs_TextureShader0].m_value.m_data.i[0] = 1;
        g_states[GxRs_PixelShader].m_value.m_data.p = &g_shaders[5];
        g_states[GxRs_VertexShader].m_value.m_data.p = &g_shaders[6];
        std::memset(g_rows, 0, sizeof g_rows);
        for (CGxMatrixStack& stack : Device().m_xforms)
            stack.m_level = 0, stack.m_dirty = 0, stack.m_mtx[0] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}, stack.m_flags[0] = F_Identity;
        Device().m_caps.unk_0134 = caps0134;
        auto& consts = Global<CMapRenderChunk_SVertexShaderConstants>(off::CMapRenderChunk::s_vertexShaderConsts);
        std::memset(consts.m_texOffset, 0, sizeof consts.m_texOffset);
        for (C4Vector& row : consts.m_texScale)
            row = {0.5f, 0.25f, 0.0f, 0.0f};
    }
}
