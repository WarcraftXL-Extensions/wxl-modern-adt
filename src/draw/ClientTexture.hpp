// SPDX-License-Identifier: GPL-3.0-or-later
// A texture by name through the client's own texture cache, made once and asked again every draw until the device holds
// it: the retail water's normal maps and foams, the fog volumes' noise.

#pragma once

#include "client/Types.hpp"

#include "wxl/offsets/CGxTex.hpp"

namespace wxl_modern_adt::draw
{
    /// The texture's handle made at the first ask (`tried`), as the client's own callers make one (TextureCreate with the
    /// default flags and a status object), told once in the log under `tag`. Null when `name` is empty or the client
    /// refused it.
    void* MakeClientTexture(const char* name, void*& handle, bool& tried, const char* tag);

    /// The device texture of a handle once it is loaded, wrapped; else null. Every ask queues its streaming read
    /// (TextureGetGxTex 0x004B6CB0 answers null without waiting until the device texture is there).
    client::CGxTex* LoadedTexture(void* handle, bool& loaded);

    /// Whether a device texture waits to be made again (CGxTex +0x5B, m_needsCreation). CGxDeviceD3d::ITexForceRecreation
    /// (0x006A2AA0), at each release of the device's resources before a Reset (CGxDeviceD3d::IReleaseD3dResources 0x00690150),
    /// releases the Direct3D texture, sets +0x5B and stores in +0x38 the device's default texture: a CGxTex* (CGxDeviceD3d
    /// +0x3B58, made by GxTexCreate in ICreateD3dDevice 0x0068F607), not an IDirect3DBaseTexture9. The client's own binding
    /// makes the texture again first (CGxDeviceD3d::ISetTexture 0x006A4900 calls the device's first virtual,
    /// CGxDeviceD3d::ITexMarkAsUpdated 0x006A3070: ITexCreate, then ITexUpload). Bound as a Direct3D texture, +0x38 then
    /// faulted in d3d9.dll (CResourceManager::TimeStamp), which disabled the extension in OnLiquidRender.
    inline bool NeedsCreation(const client::CGxTex* texture)
    {
        return texture && reinterpret_cast<const uint8_t*>(texture)[0x5B] != 0;
    }

    /// The Direct3D 9 texture a loaded device texture holds (CGxTex::m_apiSpecificData, as CGxDeviceD3d::ISetTexture binds
    /// it); null while it waits to be made again (NeedsCreation: m_apiSpecificData is no Direct3D texture then).
    inline void* D3dTexture(const client::CGxTex* texture)
    {
        if (!texture || NeedsCreation(texture))
            return nullptr;
        return *reinterpret_cast<void* const*>(reinterpret_cast<const uint8_t*>(texture) + ::wxl::offsets::CGxTex::fields::m_apiSpecificData);
    }

    /// D3dTexture, a texture waiting to be made again made first as the client's binding makes it (the device's
    /// ITexMarkAsUpdated, see NeedsCreation); null while it still waits (this frame without it). Told in the log.
    void* D3dTextureMade(client::CGxTex* texture, const char* tag);
}
