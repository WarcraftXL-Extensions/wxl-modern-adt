// SPDX-License-Identifier: GPL-3.0-or-later
// The retail fog's own Direct3D 9 calls, apart from the client so a test runs them on a real device: the height fog's
// full-screen pass (shaders/RetailFog.hlsl) and the fog volumes' surfaces (shaders/FogVolume.hlsl), drawn into the bound
// render target between a Capture and an Apply of one state block made by CreateStateBlock(D3DSBT_ALL). Never
// BeginStateBlock: the runtime then writes the device's whole vtable back, which takes out the core's detours on Reset (16)
// and Present (17), and with them OnDeviceLost (the client then retries its Reset forever). The state block is the only
// object of the device that must go before a Reset: Release() is called on OnDeviceLost and before the client releases its
// own device resources.

#pragma once

#include <d3d9.h>

#include <cstdint>

namespace wxl_modern_adt::fog::device
{
    /// The height fog pass's rows (RetailFog.hlsl).
    struct FogPass
    {
        float record[14][4];
        float depthRange[4];   ///< zMin, 1 / (zMax - zMin), projA, projB
        float lens[4];         ///< xScale, yScale, 1 / width, 1 / height
        float window[4];       ///< u0, v0, 1 / (u1 - u0), 1 / (v1 - v0)
        float toWorld[3][4];   ///< view space back to world axes
        float sky[4] = {};     ///< x: the view's end colour over the sky (0: none), z, w: the sines it fades over
        bool count = false;    ///< also count the pixels covered at full opacity (an occlusion query, read later)
        float countSky = 0.0f; ///< the sky cover the count measures (what it would cover, drawn or suspended)
    };

    /// A vertex of a fog volume's surface as the program reads it.
    struct VolumeVertex
    {
        float x, y, z;  ///< minus the camera, world axes
        float gu, gv;   ///< liquid cells
    };

    /// One fog volume's draw (FogVolume.hlsl).
    struct VolumeDraw
    {
        const VolumeVertex* vertices;  ///< a triangle list
        uint32_t count;
        IDirect3DBaseTexture9* noise;  ///< Texture[0] of the type
        float colour[4];
        float volume[4];               ///< density, distance factor
        float layerA[4], layerB[4], offsets[4];
    };

    /// What every volume of a frame shares.
    struct VolumePass
    {
        float record[14][4];
        float depthRange[4];
        float size[4];         ///< 1 / width, 1 / height
        float toView[3][4];    ///< world axes to view space
        float projection[16];  ///< the client's, as handed to Direct3D 9 (row vectors)
    };

    class FogDevice
    {
    public:
        /// Draws the height fog (when `fog`) then each volume (when `draws`), sampling `depth` (wxl.scene's INTZ). False, with
        /// `error` saying why, when nothing could be drawn; the device's state is as it was either way.
        bool Draw(IDirect3DDevice9* device, IDirect3DBaseTexture9* depth, const FogPass* fog, const VolumePass* volumes,
                  const VolumeDraw* draws, uint32_t drawCount, const char** error);

        /// The state block, before a Reset (OnDeviceLost, the client's own release of its device resources).
        void ReleaseBlock();
        /// The last count asked (Draw with fog->count), once the device has it (never waits): true with the pixels covered at
        /// full opacity and the sky's (the cleared depth).
        bool Counted(uint32_t& pixels, uint32_t& skyPixels);
        /// Everything, when the device changes.
        void Release();

        bool HasBlock() const { return m_block != nullptr; }

    private:
        bool Make(IDirect3DDevice9* device, const char** error);

        IDirect3DDevice9* m_device = nullptr;
        IDirect3DStateBlock9* m_block = nullptr;
        IDirect3DQuery9* m_query = nullptr;
        IDirect3DQuery9* m_skyQuery = nullptr;
        bool m_counting = false;
        IDirect3DVertexShader9* m_fogVs = nullptr;
        IDirect3DPixelShader9* m_fogPs = nullptr;
        IDirect3DVertexDeclaration9* m_fogDecl = nullptr;
        IDirect3DVertexShader9* m_volumeVs = nullptr;
        IDirect3DPixelShader9* m_volumePs = nullptr;
        IDirect3DVertexDeclaration9* m_volumeDecl = nullptr;
        bool m_broken = false;
    };
}
