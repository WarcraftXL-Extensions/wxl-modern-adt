// SPDX-License-Identifier: GPL-3.0-or-later
// The retail water's own Direct3D 9 calls, apart from the client's device so a test runs them on a real one: the copy of the
// scene's colour, the scene's two textures bound on samplers 12 and 13, and those samplers given back as the client's cache
// holds them. No state block: the runtime writes the device's whole vtable back on BeginStateBlock, which takes out the
// core's detours on Reset (16) and Present (17), and with them OnDeviceLost (the client then retries its Reset forever).

#pragma once

#include "water/Bc5Blp.hpp"

#include <d3d9.h>

#include <cstdint>

namespace wxl_modern_adt::water::device
{
    inline constexpr DWORD kColourSlot = 12, kDepthSlot = 13;

    /// The client's cache of sampler states (CGxDeviceD3d::DsSet 0x006A3C40: an array of DWORDs at +0x3BC4, checked before
    /// each SetSamplerState), from its device; and the entries of a sampler that its texture binding sets
    /// (CGxDeviceD3d::ISetTexture 0x006A4900: slot + 0x02, 0x12, 0x22, 0x32, 0x42, 0x5A).
    inline constexpr uintptr_t kSamplerCacheOffset = 0x3BC4;
    inline constexpr uint32_t kSamplerEntries[6] = {0x02, 0x12, 0x22, 0x32, 0x42, 0x5A};
    inline constexpr uint32_t kUnknown = 0xFFFFFFFFu;

    /// The render target copied into `copy` (made again when its size or format changes); false when it cannot be.
    bool CopyTarget(IDirect3DDevice9* device, IDirect3DTexture9*& copy, UINT& width, UINT& height, D3DFORMAT& format);

    /// The scene's colour (linear, clamped) and depth (point, clamped) on samplers 12 and 13.
    void BindScene(IDirect3DDevice9* device, IDirect3DTexture9* colour, IDirect3DBaseTexture9* depth);

    /// Samplers 12 and 13 given back: each the texture the client's cache says is bound (`restore`, its device texture),
    /// and the client's cached sampler states of both marked unknown (`samplerCache`, the DsSet array), so its next binding
    /// sends them again whatever ours left.
    void RestoreSlots(IDirect3DDevice9* device, IDirect3DBaseTexture9* const (&restore)[2], uint32_t* samplerCache);

    /// The sampler our normal maps go on (one the client's water does not bind): RetailWater.hlsl reads it when its row says so.
    inline constexpr DWORD kNormalSlot = 11;
    /// ATI2 (BC5 in Direct3D 9's FOURCC).
    inline constexpr D3DFORMAT kAti2 = static_cast<D3DFORMAT>(MAKEFOURCC('A', 'T', 'I', '2'));

    /// Whether the device's adapter makes ATI2 textures (IDirect3D9::CheckDeviceFormat against the display mode's format).
    bool Ati2Supported(IDirect3DDevice9* device);

    /// A BC5 image as a texture in the managed pool (kept across a Reset): its blocks as they are on ATI2 (`ati2`), else
    /// decoded to A8R8G8B8 (Bc5Blp.hpp DecodeBc5). Null, with `why`, when the device refuses it.
    IDirect3DTexture9* MakeNormalTexture(IDirect3DDevice9* device, const Bc5Image& image, bool ati2, const char** why);

    /// A normal map on kNormalSlot (wrapped, linear, mipmapped), and the slot given back (`restore` the client's, its cached
    /// sampler states marked unknown).
    void BindNormal(IDirect3DDevice9* device, IDirect3DBaseTexture9* texture);
    void RestoreNormal(IDirect3DDevice9* device, IDirect3DBaseTexture9* restore, uint32_t* samplerCache);
}
