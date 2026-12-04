// SPDX-License-Identifier: GPL-3.0-or-later
// The volumetric fog's own Direct3D 9 calls, apart from the client so a test runs them on a real device: the march into a
// target of half the screen's size (shaders/VolumeFogMarch.hlsl), then its composite over the bound render target
// (shaders/VolumeFogComposite.hlsl), between a Capture and an Apply of one CreateStateBlock(D3DSBT_ALL) block (never
// BeginStateBlock, which writes the device's vtable back and takes the core's Reset and Present detours out). The render
// target and depth-stencil surface, which a state block does not hold, are read before and set back after. The half-size
// target, the noise (a 32^3 volume texture, made through a system-memory copy: no managed pool, which a D3D9Ex device
// refuses), the lamps' grid (fog/VolumeLightGrid.hpp, uploaded the same way when it is built again) and the state block live
// in the default pool: ReleaseDefault() before a Reset (OnDeviceLost, the client's own release of its device resources).
// None is made while the device is lost and not yet reset (TestCooperativeLevel), so none made after the release outlives
// it into the Reset.

#pragma once

#include "fog/VolumeLightGrid.hpp"

#include <d3d9.h>

#include <cstdint>
#include <vector>

namespace wxl_modern_adt::fog::device
{
    /// The march's and the composite's rows (see the shaders' headers).
    struct VolumeFogFrame
    {
        float march[77][4];       ///< pixel rows c0..c76 of VolumeFogMarch
        uint32_t fullWidth = 0, fullHeight = 0;
        float depthRange[4];      ///< zMin, 1 / (zMax - zMin), projA, projB
    };

    class VolumeFogDevice
    {
    public:
        /// Marches and lays the fogs over the bound render target, sampling `depth` (wxl.scene's INTZ); `noise` is made once
        /// from `noiseBytes` (size^3 bytes); `lamps` (null: none) uploaded when its version changed. False, with `error`, when
        /// nothing was drawn; the device's state is as it was.
        bool Draw(IDirect3DDevice9* device, IDirect3DBaseTexture9* depth, const VolumeFogFrame& frame, const std::vector<uint8_t>& noiseBytes,
                  uint32_t noiseSize, const LightGrid* lamps, const char** error);

        /// The default-pool objects: the half-size target, the noise, the lamps' grid, the state block (before a Reset).
        void ReleaseDefault();
        /// Everything, when the device changes.
        void Release();

bool HasDefault() const { return m_target || m_noise || m_lamps || m_block; }
        bool HasTarget() const { return m_target != nullptr; }
        bool HasNoise() const { return m_noise != nullptr; }
        bool HasLamps() const { return m_lamps != nullptr; }
        bool HasBlock() const { return m_block != nullptr; }
        D3DFORMAT TargetFormat() const { return m_format; }

        /// The lamps' grid's uploads (lock, copy, UpdateTexture: processor time), since the last TakeUploads.
        struct Uploads
        {
            uint32_t count = 0;
            double ms = 0.0, worst = 0.0;
        };
        Uploads TakeUploads()
        {
            const Uploads u = m_uploads;
            m_uploads = {};
            return u;
        }

    private:
        bool Make(IDirect3DDevice9* device, const std::vector<uint8_t>& noiseBytes, uint32_t noiseSize, const char** error);
        bool EnsureTarget(UINT width, UINT height);
        bool Upload(const LightGrid& grid);

        IDirect3DDevice9* m_device = nullptr;
        IDirect3DStateBlock9* m_block = nullptr;
        IDirect3DVertexShader9* m_vs = nullptr;
        IDirect3DPixelShader9* m_march = nullptr;
        IDirect3DPixelShader9* m_composite = nullptr;
        IDirect3DVertexDeclaration9* m_decl = nullptr;
        IDirect3DTexture9* m_target = nullptr;
        IDirect3DVolumeTexture9* m_noise = nullptr;
        IDirect3DVolumeTexture9* m_lamps = nullptr;
        IDirect3DVolumeTexture9* m_lampsStaging = nullptr;   ///< system memory, kept between the grid's builds
        Uploads m_uploads;
        uint32_t m_lampsVersion = 0;
        UINT m_width = 0, m_height = 0;
        D3DFORMAT m_format = D3DFMT_UNKNOWN;
        bool m_broken = false;
    };
}
