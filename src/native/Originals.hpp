// SPDX-License-Identifier: GPL-3.0-or-later
// The client's own functions behind the wraps of native/Natives.hpp: each wrap calls its client function through here.

#pragma once

#include "client/Types.hpp"

#include <cstdint>

#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapArea.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/CTextureBlob.hpp"
#include "wxl/offsets/CWorldScene.hpp"

namespace wxl_modern_adt::native
{
    using AreaLoadFn = void(__fastcall*)(client::CMapArea*, void*, const char*);
    using AreaCallbackFn = void(__cdecl*)(void*);
    using AreaChunksFn = void(__fastcall*)(client::CMapArea*, void*);
    using ChunkChunksFn = void(__fastcall*)(client::CMapChunk*, void*, bool);
    using CreateMapObjDefFn = client::CMapObjDef*(__cdecl*)(char*, client::SMMapObjDef*, client::C3Vector*, bool);
    using BlobLoadFn = int32_t(__cdecl*)(const char*);
    using RenderChunkFn = void(__fastcall*)(client::CMapRenderChunk*, void*);
    using SceneFn = void(__cdecl*)();

    /// The client function each wrap calls: its entry until Install.cpp attaches the wrap (wxl::AttachLink), then the
    /// next link of the wrap's chain, which the core writes here and rewrites whenever the chain changes. A wrap whose
    /// attach failed or that runs without it (the tests, another native) calls the client's function at its entry.
    struct Originals
    {
        AreaLoadFn areaLoad = reinterpret_cast<AreaLoadFn>(::wxl::offsets::CMapArea::Load);
        AreaCallbackFn areaCallback = reinterpret_cast<AreaCallbackFn>(::wxl::offsets::CMapArea::AsyncCallback);
        AreaChunksFn areaChunks = reinterpret_cast<AreaChunksFn>(::wxl::offsets::CMapArea::ProcessIffChunks);
        ChunkChunksFn chunkChunks = reinterpret_cast<ChunkChunksFn>(::wxl::offsets::CMapChunk::ProcessIffChunks);
        CreateMapObjDefFn createMapObjDef = reinterpret_cast<CreateMapObjDefFn>(::wxl::offsets::CMap::CreateMapObjDef_7BF460);
        BlobLoadFn blobLoad = reinterpret_cast<BlobLoadFn>(::wxl::offsets::CTextureBlob::Load);
        RenderChunkFn allocShadowTexture = reinterpret_cast<RenderChunkFn>(::wxl::offsets::CMapRenderChunk::AllocShadowTexture);
        RenderChunkFn createShadowTex = reinterpret_cast<RenderChunkFn>(::wxl::offsets::CMapRenderChunk::CreateShadowTex);
        RenderChunkFn allocShaderTexture = reinterpret_cast<RenderChunkFn>(::wxl::offsets::CMapRenderChunk::AllocShaderTexture);
        SceneFn renderChunks = reinterpret_cast<SceneFn>(::wxl::offsets::CWorldScene::RenderChunks);
        SceneFn updateViewerLiquid = reinterpret_cast<SceneFn>(::wxl::offsets::CWorldScene::UpdateViewerLiquid);
    };
    inline Originals g_original;
}
