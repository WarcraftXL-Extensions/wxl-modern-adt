// SPDX-License-Identifier: GPL-3.0-or-later
// The volumetric fog's own Direct3D 9 calls (see VolumeFogDevice.hpp).

#include "fog/VolumeFogDevice.hpp"

#include "draw/ProgramLibrary.hpp"

#include <algorithm>
#include <cstring>
#include <span>

namespace wxl_modern_adt::fog::device
{
    namespace
    {
        template <class T>
        void SafeRelease(T*& p)
        {
            if (p)
                p->Release();
            p = nullptr;
        }

        /// A program's bytes at DWORD alignment, as the device reads them: the code compiled at start
        /// (draw/ProgramLibrary.hpp), empty when it was not compiled.
        std::vector<DWORD> Aligned(std::span<const uint8_t> code)
        {
            std::vector<DWORD> words((code.size() + 3) / 4);
            if (!code.empty())
                std::memcpy(words.data(), code.data(), code.size());
            return words;
        }

        struct QuadVertex
        {
            float x, y;
        };
        constexpr QuadVertex kQuad[4] = {{-1.0f, 1.0f}, {1.0f, 1.0f}, {-1.0f, -1.0f}, {1.0f, -1.0f}};

        void PassStates(IDirect3DDevice9* d)
        {
            d->SetRenderState(D3DRS_ZENABLE, FALSE);
            d->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
            d->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
            d->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
            d->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
            d->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
            d->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
            d->SetRenderState(D3DRS_STENCILENABLE, FALSE);
            d->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
            d->SetRenderState(D3DRS_FOGENABLE, FALSE);
            d->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
            d->SetRenderState(D3DRS_CLIPPLANEENABLE, 0);
        }

        void Sampler(IDirect3DDevice9* d, DWORD slot, IDirect3DBaseTexture9* texture, bool linear, bool wrap)
        {
            const DWORD filter = linear ? D3DTEXF_LINEAR : D3DTEXF_POINT;
            const DWORD address = wrap ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP;
            d->SetTexture(slot, texture);
            d->SetSamplerState(slot, D3DSAMP_ADDRESSU, address);
            d->SetSamplerState(slot, D3DSAMP_ADDRESSV, address);
            d->SetSamplerState(slot, D3DSAMP_ADDRESSW, address);
            d->SetSamplerState(slot, D3DSAMP_MINFILTER, filter);
            d->SetSamplerState(slot, D3DSAMP_MAGFILTER, filter);
            d->SetSamplerState(slot, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
            d->SetSamplerState(slot, D3DSAMP_SRGBTEXTURE, FALSE);
        }
    }

    bool VolumeFogDevice::Make(IDirect3DDevice9* device, const std::vector<uint8_t>& noiseBytes, uint32_t noiseSize, const char** error)
    {
        if (device != m_device) {
            Release();
            m_device = device;
        }
        if (m_broken) {
            *error = "the volumetric fog's programs or noise were refused on this device";
            return false;
        }
        // Nothing made in the default pool while the device is lost and not reset: it would outlive the release before the
        // Reset and make it fail.
        if ((!m_noise || !m_block) && device->TestCooperativeLevel() != D3D_OK) {
            *error = "the device is lost: nothing made until it is reset";
            return false;
        }
        if (!m_vs || !m_march || !m_composite || !m_decl) {
            const D3DVERTEXELEMENT9 quad[] = {{0, 0, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0}, D3DDECL_END()};
            const auto vs = Aligned(draw::programs::Code(draw::programs::Id::VolumeFogVertex));
            const auto march = Aligned(draw::programs::Code(draw::programs::Id::VolumeFogMarch));
            const auto composite = Aligned(draw::programs::Code(draw::programs::Id::VolumeFogComposite));
            const bool ok = (m_vs || (!vs.empty() && SUCCEEDED(device->CreateVertexShader(vs.data(), &m_vs)))) &&
                            (m_march || (!march.empty() && SUCCEEDED(device->CreatePixelShader(march.data(), &m_march)))) &&
                            (m_composite || (!composite.empty() && SUCCEEDED(device->CreatePixelShader(composite.data(), &m_composite)))) &&
                            (m_decl || SUCCEEDED(device->CreateVertexDeclaration(quad, &m_decl)));
            if (!ok) {
                m_broken = true;
                *error = "the volumetric fog's programs were refused on this device (ps_3_0 with 1900 instruction slots)";
                return false;
            }
        }
        if (!m_noise) {
            // The noise through a system-memory copy, then UpdateTexture into the default pool.
            IDirect3DVolumeTexture9* staging = nullptr;
            bool ok = noiseBytes.size() >= static_cast<size_t>(noiseSize) * noiseSize * noiseSize &&
                      SUCCEEDED(device->CreateVolumeTexture(noiseSize, noiseSize, noiseSize, 1, 0, D3DFMT_L8, D3DPOOL_SYSTEMMEM, &staging, nullptr));
            if (ok) {
                D3DLOCKED_BOX box{};
                ok = SUCCEEDED(staging->LockBox(0, &box, nullptr, 0));
                if (ok) {
                    for (uint32_t z = 0; z < noiseSize; ++z)
                        for (uint32_t y = 0; y < noiseSize; ++y)
                            std::memcpy(static_cast<uint8_t*>(box.pBits) + z * box.SlicePitch + y * box.RowPitch,
                                        noiseBytes.data() + (static_cast<size_t>(z) * noiseSize + y) * noiseSize, noiseSize);
                    staging->UnlockBox(0);
                }
            }
            ok = ok && SUCCEEDED(device->CreateVolumeTexture(noiseSize, noiseSize, noiseSize, 1, 0, D3DFMT_L8, D3DPOOL_DEFAULT, &m_noise, nullptr)) &&
                 SUCCEEDED(device->UpdateTexture(staging, m_noise));
            SafeRelease(staging);
            if (!ok) {
                SafeRelease(m_noise);
                m_broken = true;
                *error = "the volumetric fog's noise (an L8 volume texture) was refused on this device";
                return false;
            }
        }
        if (!m_block && FAILED(device->CreateStateBlock(D3DSBT_ALL, &m_block))) {
            m_block = nullptr;
            *error = "CreateStateBlock refused";
            return false;
        }
        return true;
    }

    bool VolumeFogDevice::Upload(const LightGrid& grid)
    {
        if (m_lamps && m_lampsVersion == grid.version)
            return true;
        if (grid.texels.size() != static_cast<size_t>(LightGrid::kX) * LightGrid::kY * LightGrid::kZ)
            return false;
        if (!m_lamps) {
            if (m_device->TestCooperativeLevel() != D3D_OK ||
                FAILED(m_device->CreateVolumeTexture(LightGrid::kX, LightGrid::kY, LightGrid::kZ, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT,
                                                     &m_lamps, nullptr))) {
                m_lamps = nullptr;
                return false;
            }
        }
        LARGE_INTEGER t0, t1, hz;
        QueryPerformanceCounter(&t0);
        // The system-memory copy is kept between builds (made again only after a release; it is no default-pool object).
        bool ok = m_lampsStaging != nullptr ||
                  SUCCEEDED(m_device->CreateVolumeTexture(LightGrid::kX, LightGrid::kY, LightGrid::kZ, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM,
                                                          &m_lampsStaging, nullptr));
        if (!ok)
            m_lampsStaging = nullptr;
        if (ok) {
            D3DLOCKED_BOX box{};
            ok = SUCCEEDED(m_lampsStaging->LockBox(0, &box, nullptr, 0));
            if (ok) {
                for (uint32_t z = 0; z < LightGrid::kZ; ++z)
                    for (uint32_t y = 0; y < LightGrid::kY; ++y)
                        std::memcpy(static_cast<uint8_t*>(box.pBits) + z * box.SlicePitch + y * box.RowPitch,
                                    grid.texels.data() + (static_cast<size_t>(z) * LightGrid::kY + y) * LightGrid::kX, LightGrid::kX * 4);
                m_lampsStaging->UnlockBox(0);
            }
        }
        ok = ok && SUCCEEDED(m_device->UpdateTexture(m_lampsStaging, m_lamps));
        QueryPerformanceCounter(&t1);
        QueryPerformanceFrequency(&hz);
        const double ms = 1000.0 * static_cast<double>(t1.QuadPart - t0.QuadPart) / static_cast<double>(hz.QuadPart);
        ++m_uploads.count;
        m_uploads.ms += ms;
        m_uploads.worst = (std::max)(m_uploads.worst, ms);
        m_lampsVersion = ok ? grid.version : 0;
        return ok;
    }

    bool VolumeFogDevice::EnsureTarget(UINT width, UINT height)
    {
        if (m_target && m_width == width && m_height == height)
            return true;
        if (m_device->TestCooperativeLevel() != D3D_OK)
            return false;
        SafeRelease(m_target);
        // Light in 16-bit floats (it adds up past 1 near the lamps), else 8 bits a channel.
        for (D3DFORMAT format : {D3DFMT_A16B16G16R16F, D3DFMT_A8R8G8B8}) {
            if (SUCCEEDED(m_device->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET, format, D3DPOOL_DEFAULT, &m_target, nullptr))) {
                m_width = width, m_height = height, m_format = format;
                return true;
            }
            m_target = nullptr;
        }
        return false;
    }

    bool VolumeFogDevice::Draw(IDirect3DDevice9* device, IDirect3DBaseTexture9* depth, const VolumeFogFrame& frame,
                               const std::vector<uint8_t>& noiseBytes, uint32_t noiseSize, const LightGrid* lamps, const char** error)
    {
        static const char* none = "";
        if (!error)
            error = &none;
        if (!device || !depth || !frame.fullWidth || !frame.fullHeight) {
            *error = "no device, depth or size";
            return false;
        }
        if (!Make(device, noiseBytes, noiseSize, error))
            return false;
        const UINT halfW = (frame.fullWidth + 1) / 2, halfH = (frame.fullHeight + 1) / 2;
        if (!EnsureTarget(halfW, halfH)) {
            *error = "the half-size target could not be made";
            return false;
        }
        const bool lit = lamps && Upload(*lamps);
        IDirect3DSurface9* half = nullptr;
        if (FAILED(m_target->GetSurfaceLevel(0, &half)) || !half) {
            *error = "the half-size target has no surface";
            return false;
        }
        if (FAILED(m_block->Capture())) {
            SafeRelease(half);
            *error = "the state block could not capture the device";
            return false;
        }
        IDirect3DSurface9* savedTarget = nullptr;
        IDirect3DSurface9* savedDepth = nullptr;
        device->GetRenderTarget(0, &savedTarget);
        device->GetDepthStencilSurface(&savedDepth);

        // The march: into the half-size target, no depth buffer bound (the INTZ one is read as a texture).
        device->SetRenderTarget(0, half);
        device->SetDepthStencilSurface(nullptr);
        PassStates(device);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
        device->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
        device->SetVertexDeclaration(m_decl);
        device->SetVertexShader(m_vs);
        device->SetPixelShader(m_march);
        device->SetPixelShaderConstantF(0, &frame.march[0][0], 77);
        if (!lit) {
            const float none[4] = {0.0f, 0.0f, 0.0f, 0.0f};   // the lamps' scale 0: no lamp
            device->SetPixelShaderConstantF(60, none, 1);
        }
        Sampler(device, 0, depth, false, false);
        Sampler(device, 1, m_noise, true, true);
        Sampler(device, 2, lit ? m_lamps : nullptr, true, false);
        const bool marched = SUCCEEDED(device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, kQuad, sizeof(QuadVertex)));

        // The composite: over the client's target, scene * T + light.
        device->SetRenderTarget(0, savedTarget);
        device->SetDepthStencilSurface(savedDepth);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
        device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_SRCALPHA);
        device->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE);
        device->SetPixelShader(m_composite);
        const float rows[3][4] = {{1.0f / halfW, 1.0f / halfH, static_cast<float>(halfW), static_cast<float>(halfH)},
                                  {frame.depthRange[0], frame.depthRange[1], frame.depthRange[2], frame.depthRange[3]},
                                  {1.0f / frame.fullWidth, 1.0f / frame.fullHeight, 0.0f, 0.0f}};
        device->SetPixelShaderConstantF(0, &rows[0][0], 3);
        Sampler(device, 0, m_target, false, false);
        Sampler(device, 1, depth, false, false);
        const bool composed = marched && SUCCEEDED(device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, kQuad, sizeof(QuadVertex)));

        device->SetTexture(0, nullptr);
        device->SetTexture(1, nullptr);
        device->SetTexture(2, nullptr);
        m_block->Apply();
        SafeRelease(savedTarget);
        SafeRelease(savedDepth);
        SafeRelease(half);
        if (!composed)
            *error = "the draws were refused";
        return composed;
    }

    void VolumeFogDevice::ReleaseDefault()
    {
        SafeRelease(m_target);
        SafeRelease(m_noise);
        SafeRelease(m_lamps);
        SafeRelease(m_lampsStaging);
        SafeRelease(m_block);
        m_width = m_height = 0;
        m_lampsVersion = 0;
    }

    void VolumeFogDevice::Release()
    {
        ReleaseDefault();
        SafeRelease(m_vs);
        SafeRelease(m_march);
        SafeRelease(m_composite);
        SafeRelease(m_decl);
        m_device = nullptr;
        m_broken = false;
    }
}
