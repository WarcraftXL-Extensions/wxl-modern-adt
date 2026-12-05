// SPDX-License-Identifier: GPL-3.0-or-later
// The retail fog's own Direct3D 9 calls (see FogDevice.hpp).

#include "fog/FogDevice.hpp"

#include "draw/ProgramLibrary.hpp"

#include <cstring>
#include <span>
#include <vector>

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

        using draw::programs::Id;

        /// A program from the code compiled at start (draw/ProgramLibrary.hpp); empty code (not compiled) is refused.
        bool MakeVs(IDirect3DDevice9* device, std::span<const uint8_t> code, IDirect3DVertexShader9*& out)
        {
            if (code.empty())
                return false;
            std::vector<DWORD> aligned((code.size() + 3) / 4);
            std::memcpy(aligned.data(), code.data(), code.size());
            return SUCCEEDED(device->CreateVertexShader(aligned.data(), &out));
        }

        bool MakePs(IDirect3DDevice9* device, std::span<const uint8_t> code, IDirect3DPixelShader9*& out)
        {
            if (code.empty())
                return false;
            std::vector<DWORD> aligned((code.size() + 3) / 4);
            std::memcpy(aligned.data(), code.data(), code.size());
            return SUCCEEDED(device->CreatePixelShader(aligned.data(), &out));
        }

        /// The states both passes share: blended over what is drawn, rgb only (the target's alpha is the client's), nothing
        /// else of the fixed pipeline.
        void SetCommon(IDirect3DDevice9* d)
        {
            d->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
            d->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
            d->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
            d->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
            d->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
            d->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
            d->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
            d->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
            d->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
            d->SetRenderState(D3DRS_STENCILENABLE, FALSE);
            d->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
            d->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE);
            d->SetRenderState(D3DRS_FOGENABLE, FALSE);
            d->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
            d->SetRenderState(D3DRS_CLIPPLANEENABLE, 0);
        }

        void Sampler(IDirect3DDevice9* d, DWORD slot, IDirect3DBaseTexture9* texture, bool point, bool wrap)
        {
            const DWORD filter = point ? D3DTEXF_POINT : D3DTEXF_LINEAR;
            const DWORD address = wrap ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP;
            d->SetTexture(slot, texture);
            d->SetSamplerState(slot, D3DSAMP_ADDRESSU, address);
            d->SetSamplerState(slot, D3DSAMP_ADDRESSV, address);
            d->SetSamplerState(slot, D3DSAMP_MINFILTER, filter);
            d->SetSamplerState(slot, D3DSAMP_MAGFILTER, filter);
            d->SetSamplerState(slot, D3DSAMP_MIPFILTER, point ? D3DTEXF_NONE : D3DTEXF_LINEAR);
            d->SetSamplerState(slot, D3DSAMP_SRGBTEXTURE, FALSE);
        }

        struct QuadVertex
        {
            float x, y;
        };
        constexpr QuadVertex kQuad[4] = {{-1.0f, 1.0f}, {1.0f, 1.0f}, {-1.0f, -1.0f}, {1.0f, -1.0f}};
    }

    bool FogDevice::Make(IDirect3DDevice9* device, const char** error)
    {
        if (device != m_device) {
            Release();
            m_device = device;
        }
        if (m_broken) {
            *error = "the fog's programs or state block were refused on this device";
            return false;
        }
        if (m_fogVs && m_fogPs && m_fogDecl && m_volumeVs && m_volumePs && m_volumeDecl && m_block)
            return true;
        const D3DVERTEXELEMENT9 quad[] = {{0, 0, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0}, D3DDECL_END()};
        const D3DVERTEXELEMENT9 volume[] = {{0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0},
                                            {0, 12, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0},
                                            D3DDECL_END()};
        bool ok = (m_fogVs || MakeVs(device, draw::programs::Code(Id::RetailFogVertex), m_fogVs)) &&
                  (m_fogPs || MakePs(device, draw::programs::Code(Id::RetailFog), m_fogPs)) &&
                  (m_fogDecl || SUCCEEDED(device->CreateVertexDeclaration(quad, &m_fogDecl))) &&
                  (m_volumeVs || MakeVs(device, draw::programs::Code(Id::FogVolumeVertex), m_volumeVs)) &&
                  (m_volumePs || MakePs(device, draw::programs::Code(Id::FogVolume), m_volumePs)) &&
                  (m_volumeDecl || SUCCEEDED(device->CreateVertexDeclaration(volume, &m_volumeDecl)));
        if (!ok) {
            m_broken = true;
            *error = "the fog's programs were refused on this device";
            return false;
        }
        // The device's whole state, captured before each pass and applied after it: a pure device reads nothing back.
        if (!m_block && FAILED(device->CreateStateBlock(D3DSBT_ALL, &m_block))) {
            m_block = nullptr;
            *error = "CreateStateBlock refused";
            return false;
        }
        return true;
    }

    bool FogDevice::Draw(IDirect3DDevice9* device, IDirect3DBaseTexture9* depth, const FogPass* fog, const VolumePass* volumes,
                         const VolumeDraw* draws, uint32_t drawCount, const char** error)
    {
        static const char* none = "";
        if (!error)
            error = &none;
        if (!device || !depth) {
            *error = "no device or no depth";
            return false;
        }
        if (!Make(device, error))
            return false;
        if (FAILED(m_block->Capture())) {
            *error = "the state block could not capture the device";
            return false;
        }

        bool drawn = false;
        SetCommon(device);
        if (fog) {
            device->SetRenderState(D3DRS_ZENABLE, FALSE);
            device->SetVertexDeclaration(m_fogDecl);
            device->SetVertexShader(m_fogVs);
            device->SetPixelShader(m_fogPs);
            device->SetPixelShaderConstantF(0, &fog->record[0][0], 14);
            device->SetPixelShaderConstantF(14, fog->depthRange, 1);
            device->SetPixelShaderConstantF(15, fog->lens, 1);
            device->SetPixelShaderConstantF(16, fog->window, 1);
            device->SetPixelShaderConstantF(17, &fog->toWorld[0][0], 3);
        device->SetPixelShaderConstantF(20, fog->sky, 1);
            Sampler(device, 0, depth, true, false);
            drawn = SUCCEEDED(device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, kQuad, sizeof(QuadVertex))) || drawn;
            // The count: the same program keeping only the pixels covered at full opacity, nothing written, in a query.
            if (fog->count && !m_counting) {
                if (!m_query && FAILED(device->CreateQuery(D3DQUERYTYPE_OCCLUSION, &m_query)))
                    m_query = nullptr;
                if (!m_skyQuery && FAILED(device->CreateQuery(D3DQUERYTYPE_OCCLUSION, &m_skyQuery)))
                    m_skyQuery = nullptr;
                if (m_query && m_skyQuery) {
                    device->SetRenderState(D3DRS_COLORWRITEENABLE, 0);
                    float row[4] = {fog->countSky, 1.0f, fog->sky[2], fog->sky[3]};
                    device->SetPixelShaderConstantF(20, row, 1);
                    m_query->Issue(D3DISSUE_BEGIN);
                    device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, kQuad, sizeof(QuadVertex));
                    m_query->Issue(D3DISSUE_END);
                    row[1] = 2.0f;
                    device->SetPixelShaderConstantF(20, row, 1);
                    m_skyQuery->Issue(D3DISSUE_BEGIN);
                    device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, kQuad, sizeof(QuadVertex));
                    m_skyQuery->Issue(D3DISSUE_END);
                    m_counting = true;
                }
            }
        }
        if (volumes && draws && drawCount) {
            // Depth tested against the world's (wxl.scene's INTZ, the bound depth buffer while the world is drawn), not written.
            device->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
            device->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
            device->SetVertexDeclaration(m_volumeDecl);
            device->SetVertexShader(m_volumeVs);
            device->SetPixelShader(m_volumePs);
            device->SetVertexShaderConstantF(0, &volumes->toView[0][0], 3);
            device->SetVertexShaderConstantF(3, volumes->projection, 4);
            device->SetPixelShaderConstantF(0, &volumes->record[0][0], 14);
            device->SetPixelShaderConstantF(14, volumes->depthRange, 1);
            device->SetPixelShaderConstantF(15, volumes->size, 1);
            Sampler(device, 1, depth, true, false);
            for (uint32_t i = 0; i < drawCount; ++i) {
                const VolumeDraw& v = draws[i];
                if (!v.vertices || v.count < 3 || !v.noise)
                    continue;
                Sampler(device, 0, v.noise, false, true);
                device->SetVertexShaderConstantF(7, v.layerA, 1);
                device->SetVertexShaderConstantF(8, v.layerB, 1);
                device->SetVertexShaderConstantF(9, v.offsets, 1);
                device->SetPixelShaderConstantF(16, v.colour, 1);
                device->SetPixelShaderConstantF(17, v.volume, 1);
                drawn = SUCCEEDED(device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, v.count / 3, v.vertices, sizeof(VolumeVertex))) || drawn;
            }
        }
        device->SetTexture(0, nullptr);
        device->SetTexture(1, nullptr);
        m_block->Apply();
        if (!drawn)
            *error = "the draws were refused";
        return drawn;
    }

    void FogDevice::ReleaseBlock()
    {
        SafeRelease(m_block);
        SafeRelease(m_query);
        SafeRelease(m_skyQuery);
        m_counting = false;
    }

    bool FogDevice::Counted(uint32_t& pixels, uint32_t& skyPixels)
    {
        if (!m_counting || !m_query || !m_skyQuery)
            return false;
        DWORD value = 0, sky = 0;
        if (m_query->GetData(&value, sizeof value, 0) != S_OK || m_skyQuery->GetData(&sky, sizeof sky, 0) != S_OK)
            return false;
        m_counting = false;
        pixels = value;
        skyPixels = sky;
        return true;
    }

    void FogDevice::Release()
    {
        ReleaseBlock();
        SafeRelease(m_fogVs);
        SafeRelease(m_fogPs);
        SafeRelease(m_fogDecl);
        SafeRelease(m_volumeVs);
        SafeRelease(m_volumePs);
        SafeRelease(m_volumeDecl);
        m_device = nullptr;
        m_broken = false;
    }
}
