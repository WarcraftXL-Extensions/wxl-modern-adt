// SPDX-License-Identifier: GPL-3.0-or-later
// The retail water's own Direct3D 9 calls (see WaterDevice.hpp).

#include "water/WaterDevice.hpp"

#include <cstring>

namespace wxl_modern_adt::water::device
{
    bool CopyTarget(IDirect3DDevice9* device, IDirect3DTexture9*& copy, UINT& width, UINT& height, D3DFORMAT& format)
    {
        IDirect3DSurface9* target = nullptr;
        if (FAILED(device->GetRenderTarget(0, &target)) || !target)
            return false;
        D3DSURFACE_DESC desc{};
        target->GetDesc(&desc);
        bool ok = desc.MultiSampleType == D3DMULTISAMPLE_NONE;
        if (ok && (!copy || width != desc.Width || height != desc.Height || format != desc.Format)) {
            if (copy)
                copy->Release();
            copy = nullptr;
            ok = SUCCEEDED(device->CreateTexture(desc.Width, desc.Height, 1, D3DUSAGE_RENDERTARGET, desc.Format, D3DPOOL_DEFAULT, &copy, nullptr));
            width = ok ? desc.Width : 0;
            height = ok ? desc.Height : 0;
            format = desc.Format;
        }
        IDirect3DSurface9* surface = nullptr;
        ok = ok && SUCCEEDED(copy->GetSurfaceLevel(0, &surface)) && SUCCEEDED(device->StretchRect(target, nullptr, surface, nullptr, D3DTEXF_NONE));
        if (surface)
            surface->Release();
        target->Release();
        return ok;
    }

    void BindScene(IDirect3DDevice9* device, IDirect3DTexture9* colour, IDirect3DBaseTexture9* depth)
    {
        const DWORD slots[2] = {kColourSlot, kDepthSlot};
        IDirect3DBaseTexture9* textures[2] = {colour, depth};
        for (int k = 0; k < 2; ++k) {
            const DWORD filter = k == 0 ? D3DTEXF_LINEAR : D3DTEXF_POINT;
            device->SetTexture(slots[k], textures[k]);
            device->SetSamplerState(slots[k], D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
            device->SetSamplerState(slots[k], D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
            device->SetSamplerState(slots[k], D3DSAMP_MINFILTER, filter);
            device->SetSamplerState(slots[k], D3DSAMP_MAGFILTER, filter);
            device->SetSamplerState(slots[k], D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        }
    }

    void RestoreSlots(IDirect3DDevice9* device, IDirect3DBaseTexture9* const (&restore)[2], uint32_t* samplerCache)
    {
        const DWORD slots[2] = {kColourSlot, kDepthSlot};
        for (int k = 0; k < 2; ++k) {
            device->SetTexture(slots[k], restore[k]);
            if (samplerCache)
                for (uint32_t entry : kSamplerEntries)
                    samplerCache[slots[k] + entry] = kUnknown;
        }
    }

    bool Ati2Supported(IDirect3DDevice9* device)
    {
        IDirect3D9* d3d = nullptr;
        D3DDEVICE_CREATION_PARAMETERS params{};
        D3DDISPLAYMODE mode{};
        if (!device || FAILED(device->GetDirect3D(&d3d)) || !d3d)
            return false;
        bool ok = SUCCEEDED(device->GetCreationParameters(&params)) && SUCCEEDED(device->GetDisplayMode(0, &mode));
        ok = ok && SUCCEEDED(d3d->CheckDeviceFormat(params.AdapterOrdinal, params.DeviceType, mode.Format, 0, D3DRTYPE_TEXTURE, kAti2));
        d3d->Release();
        return ok;
    }

    IDirect3DTexture9* MakeNormalTexture(IDirect3DDevice9* device, const Bc5Image& image, bool ati2, const char** why)
    {
        static const char* none = "";
        if (!why)
            why = &none;
        IDirect3DTexture9* texture = nullptr;
        const UINT levels = static_cast<UINT>(image.levels.size());
        if (!device || !levels || FAILED(device->CreateTexture(image.width, image.height, levels, 0, ati2 ? kAti2 : D3DFMT_A8R8G8B8,
                                                               D3DPOOL_MANAGED, &texture, nullptr))) {
            *why = ati2 ? "the device refused an ATI2 texture" : "the device refused an A8R8G8B8 texture";
            return nullptr;
        }
        uint32_t w = image.width, h = image.height;
        for (UINT level = 0; level < levels; ++level) {
            D3DLOCKED_RECT rect{};
            if (FAILED(texture->LockRect(level, &rect, nullptr, 0))) {
                texture->Release();
                *why = "a level could not be locked";
                return nullptr;
            }
            const std::vector<uint8_t>& blocks = image.levels[level];
            if (ati2) {
                const uint32_t rowBytes = ((w + 3) / 4) * 16, rows = (h + 3) / 4;
                for (uint32_t r = 0; r < rows; ++r)
                    std::memcpy(static_cast<uint8_t*>(rect.pBits) + r * rect.Pitch, blocks.data() + static_cast<size_t>(r) * rowBytes, rowBytes);
            } else {
                const std::vector<uint32_t> texels = DecodeBc5(blocks, w, h);
                for (uint32_t r = 0; r < h; ++r)
                    std::memcpy(static_cast<uint8_t*>(rect.pBits) + r * rect.Pitch, texels.data() + static_cast<size_t>(r) * w, w * 4);
            }
            texture->UnlockRect(level);
            w = w > 1 ? w / 2 : 1, h = h > 1 ? h / 2 : 1;
        }
        return texture;
    }

    void BindNormal(IDirect3DDevice9* device, IDirect3DBaseTexture9* texture)
    {
        device->SetTexture(kNormalSlot, texture);
        device->SetSamplerState(kNormalSlot, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
        device->SetSamplerState(kNormalSlot, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
        device->SetSamplerState(kNormalSlot, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
        device->SetSamplerState(kNormalSlot, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
        device->SetSamplerState(kNormalSlot, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
    }

    void RestoreNormal(IDirect3DDevice9* device, IDirect3DBaseTexture9* restore, uint32_t* samplerCache)
    {
        device->SetTexture(kNormalSlot, restore);
        if (samplerCache)
            for (uint32_t entry : kSamplerEntries)
                samplerCache[kNormalSlot + entry] = kUnknown;
    }
}
