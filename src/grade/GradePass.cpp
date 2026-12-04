// SPDX-License-Identifier: GPL-3.0-or-later
// The colour grading pass (see GradePass.hpp). One full-screen triangle strip with the extension's own vs_3_0 / ps_3_0
// programs (none is built in this version: the pass is off, OwnPrograms.hpp), after a StretchRect of the render target into a texture of its size: nothing is allocated per frame, the
// copy and the tables are made once and again after a device Reset, and no pass runs while no table is asked for.
// Every device state the pass touches is read first and put back, so the client's own caching of its states stays true.
//
// When a renderer draws the client's GX stream itself (wxl.gxnative Available()), there is no IDirect3DDevice9:
// the pass is asked of that renderer instead, by the name of its program ("wxl-modern-adt/grade", shaders/native/grade.hlsl
// compiled to grade.spv beside the DLL), with the scene's colour (WXL_GX_NATIVE_READS_SCENE), the tables as textures the
// client makes (GxTexCreate 0x00681CB0, their texels handed over by our callback from the same file) and the same weights.
// It runs where it is asked: after the world, before the interface.

#include "grade/GradePass.hpp"

#include "bind/FileNames.hpp"
#include "draw/OwnPrograms.hpp"
#include "grade/ColorGrade.hpp"

#include "wxl/GxNative.hpp"
#include "wxl/Light.hpp"
#include "wxl/Log.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/S.hpp"

#include <d3d9.h>
#include <windows.h>

#include <cstring>
#include <format>
#include <string>
#include <vector>

namespace wxl_modern_adt::grade
{
    namespace
    {
        namespace off = ::wxl::offsets;

        struct Vertex
        {
            float x, y, u, v;
        };

        /// One lookup table: the file kept (a Reset makes the texture again from it), the texture once made.
        struct Lut
        {
            uint32_t fdid = 0;
            bool failed = false;
            std::vector<uint8_t> file;
            Blp blp;
            IDirect3DTexture9* texture = nullptr;
            std::string name;       ///< the file's name, for the log
            void* gx = nullptr;     ///< CGxTex* of the native pass (GxTexCreate), whose texels are this file's level 0
            bool gxFailed = false;  ///< GxTexCreate refused it: not tried again
            uint32_t stamp = 0;
        };

        // The client's GX textures (cdecl).
        /// GxTexCreate(width, height, EGxTexFormat, CGxTexFlags by value, userArg, userFunc, CGxTex*& out): a 2D texture of
        /// sides powers of two, 8 or more (0 and SErrSetLastError(0x57) otherwise).
        constexpr uintptr_t kGxTexCreate = off::GxTexCreate;
        /// GxTexDestroy(CGxTex*): g_theGxDevicePtr->TexDestroy.
        constexpr uintptr_t kGxTexDestroy = off::GxTexDestroy;
        /// g_theGxDevicePtr (GxDevCreate 0x00681290 writes it, GxDevDestroy 0x00682B80 clears it).
        constexpr uintptr_t kGxDevicePtr = off::g_theGxDevicePtr;
        /// EGxTexFormat: GxTex_Argb8888 = D3DFMT_A8R8G8B8 (B,G,R,A bytes), GxTex_Dxt1.
        constexpr uint32_t kGxTexArgb8888 = 2, kGxTexDxt1 = 6;
        /// CGxTexFlags as CGxTexFlags(GxTex_Linear, 0, 0, 0, 0, 0, 1) writes it: m_filter
        /// (bits 0-2) GxTex_Linear 1, no wrap, no mips, m_maxAnisotropy (bits 9-13) 1. The renderer samples the tables with
        /// the pass's own sampler (linear clamp) anyway.
        constexpr uint32_t kGxTexFlagsLinear = 0x1u | (1u << 9);
        /// EGxTexCommand GxTex_Latch: the callback hands over a level's texels.
        constexpr uint32_t kGxTexLatch = 1;

        using GxTexCreateFn = int32_t(__cdecl*)(uint32_t width, uint32_t height, uint32_t format, uint32_t flags, void* userArg,
                                                void* userFunc, void** out);
        using GxTexDestroyFn = void(__cdecl*)(void* texture);

        /// The table's GxTexUserFunc (the shape of EmblemTextureUpdate 0x00599160): level 0 of the file, its rows as they lie
        /// (B,G,R,A bytes, or DXT1 blocks: 8 bytes a block of 4x4, as CCharacterComponent::UpdateBaseTexture 0x004EFDF0 gives
        /// the stride of one).
        void __cdecl LutTexels(uint32_t command, uint32_t width, uint32_t, uint32_t, uint32_t, void* userArg, uint32_t& stride,
                               const void*& texels);

        constexpr size_t kMaxLuts = 4;

        bool g_on = false;
        /// How far the grading moves the image: 1, the table's full change (the value installed; formerly
        /// ColorGradingIntensity).
        constexpr float g_intensity = 1.0f;
        uint32_t g_force = 0;

        IDirect3DDevice9* g_device = nullptr;
        IDirect3DVertexShader9* g_vs = nullptr;
        IDirect3DPixelShader9* g_ps = nullptr;
        IDirect3DVertexDeclaration9* g_decl = nullptr;
        IDirect3DTexture9* g_scene = nullptr;
        uint32_t g_sceneW = 0, g_sceneH = 0;
        D3DFORMAT g_sceneFormat = D3DFMT_UNKNOWN;
        bool g_broken = false;  // the pass failed on this device: off until the device changes
        bool g_loggedPass = false;

        Fader g_fader;
        Lut g_luts[kMaxLuts];
        uint32_t g_frame = 0;
        LARGE_INTEGER g_last{};

        template <class T>
        void Release(T*& p)
        {
            if (p)
                p->Release();
            p = nullptr;
        }

        void DropDevice()
        {
            Release(g_scene);
            g_sceneW = g_sceneH = 0;
            for (Lut& lut : g_luts)
                Release(lut.texture);
        }

        void ForgetDevice()
        {
            DropDevice();
            Release(g_vs);
            Release(g_ps);
            Release(g_decl);
            g_device = nullptr;
            g_broken = false;
        }

        bool ReadFile(uint32_t fdid, std::vector<uint8_t>& out, char (&name)[bind::kNameSize])
        {
            bind::NameOf(fdid, "blp", name);
            void* file = nullptr;
            if (!reinterpret_cast<int32_t(__stdcall*)(const char*, void**)>(off::SFileOpenFile)(name, &file) || !file)
                return false;
            const uint32_t size = reinterpret_cast<uint32_t(__stdcall*)(void*, uint32_t*)>(off::SFileGetFileSize)(file, nullptr);
            bool ok = size >= 148 && size <= (4u << 20);
            if (ok) {
                out.resize(size);
                uint32_t read = 0;
                ok = reinterpret_cast<off::SFileReadFileFn>(off::SFileReadFile)(file, out.data(), size, &read, nullptr, 0) && read == size;
            }
            reinterpret_cast<int32_t(__stdcall*)(void*)>(off::SFileCloseFile)(file);
            return ok;
        }

        /// The texture of a table's level 0: a system copy filled, then updated into a default-pool texture.
        bool MakeTexture(Lut& lut)
        {
            const D3DFORMAT format = lut.blp.dxt1 ? D3DFMT_DXT1 : D3DFMT_A8R8G8B8;
            IDirect3DTexture9* staging = nullptr;
            IDirect3DTexture9* texture = nullptr;
            bool ok = SUCCEEDED(g_device->CreateTexture(lut.blp.width, lut.blp.height, 1, 0, format, D3DPOOL_SYSTEMMEM, &staging, nullptr));
            if (ok) {
                D3DLOCKED_RECT locked{};
                ok = SUCCEEDED(staging->LockRect(0, &locked, nullptr, 0));
                if (ok) {
                    const uint32_t rows = lut.blp.dxt1 ? lut.blp.height / 4 : lut.blp.height;
                    const size_t rowBytes = lut.blp.bytes / rows;
                    for (uint32_t y = 0; y < rows; ++y)
                        std::memcpy(static_cast<uint8_t*>(locked.pBits) + static_cast<size_t>(y) * locked.Pitch, lut.blp.data + y * rowBytes, rowBytes);
                    staging->UnlockRect(0);
                }
            }
            ok = ok && SUCCEEDED(g_device->CreateTexture(lut.blp.width, lut.blp.height, 1, 0, format, D3DPOOL_DEFAULT, &texture, nullptr));
            ok = ok && SUCCEEDED(g_device->UpdateTexture(staging, texture));
            Release(staging);
            if (!ok)
                Release(texture);
            lut.texture = texture;
            return ok;
        }

        void DestroyGx(Lut& lut)
        {
            // The client frees every texture itself when its device goes (g_theGxDevicePtr cleared then): nothing to give back.
            if (lut.gx && *reinterpret_cast<void* const*>(kGxDevicePtr))
                reinterpret_cast<GxTexDestroyFn>(kGxTexDestroy)(lut.gx);
            lut.gx = nullptr;
        }

        /// The slot of `fdid` with its file read and checked, else null (a file that is absent or not a strip is told once and
        /// not tried again). The least recently used slot is given up for a new table, with its textures.
        Lut* Load(uint32_t fdid)
        {
            if (!fdid)
                return nullptr;
            Lut* slot = nullptr;
            for (Lut& lut : g_luts)
                if (lut.fdid == fdid)
                    slot = &lut;
            if (!slot) {
                slot = &g_luts[0];
                for (Lut& lut : g_luts)
                    if (lut.stamp < slot->stamp)
                        slot = &lut;
                Release(slot->texture);
                DestroyGx(*slot);
                *slot = Lut{};
                slot->fdid = fdid;
                char name[bind::kNameSize];
                if (!ReadFile(fdid, slot->file, name)) {
                    slot->failed = true;
                    wxl::Log::Warn("color grading: lookup table {} not found ({})", fdid, name);
                } else if (!ParseBlp(slot->file.data(), slot->file.size(), slot->blp)) {
                    slot->failed = true;
                    wxl::Log::Warn("color grading: {} ({}) is not a lookup strip (BLP2, N*N x N, uncompressed or DXT1)", name, fdid);
                } else {
                    slot->name = name;
                    wxl::Log::Info("color grading: lookup table {} = {} ({}x{}, {}) read", fdid, name, slot->blp.width,
                                   slot->blp.height, slot->blp.dxt1 ? "DXT1" : "BGRA");
                }
            }
            slot->stamp = ++g_frame;
            return slot->failed ? nullptr : slot;
        }

        /// The table of `fdid` ready to draw on the Direct3D 9 device, else null.
        Lut* Acquire(uint32_t fdid)
        {
            Lut* slot = Load(fdid);
            if (!slot)
                return nullptr;
            if (!slot->texture && !MakeTexture(*slot)) {
                slot->failed = true;
                wxl::Log::Warn("color grading: lookup table {} could not be made as a texture", fdid);
                return nullptr;
            }
            return slot;
        }

        void __cdecl LutTexels(uint32_t command, uint32_t width, uint32_t, uint32_t, uint32_t, void* userArg, uint32_t& stride,
                               const void*& texels)
        {
            if (command != kGxTexLatch || !userArg)
                return;
            const Lut& lut = *static_cast<const Lut*>(userArg);
            stride = lut.blp.dxt1 ? (width / 4) * 8 : width * 4;
            texels = lut.blp.data;
        }

        /// The table of `fdid` as a texture the client made (for the native pass), else null. GxTexCreate takes sides that are
        /// powers of two only: a strip of N = 16, 32 or 64 (every retail one is 32).
        Lut* AcquireGx(uint32_t fdid)
        {
            Lut* slot = Load(fdid);
            if (!slot || slot->gxFailed)
                return nullptr;
            if (!slot->gx) {
                void* texture = nullptr;
                const uint32_t format = slot->blp.dxt1 ? kGxTexDxt1 : kGxTexArgb8888;
                const int32_t made = reinterpret_cast<GxTexCreateFn>(kGxTexCreate)(slot->blp.width, slot->blp.height, format, kGxTexFlagsLinear,
                                                                                  slot, reinterpret_cast<void*>(&LutTexels), &texture);
                if (!made || !texture) {
                    slot->gxFailed = true;
                    wxl::Log::Warn("color grading: lookup table {} ({}x{}) could not be made as a GX texture (GxTexCreate refused it)", fdid,
                                   slot->blp.width, slot->blp.height);
                    return nullptr;
                }
                slot->gx = texture;
            }
            return slot;
        }

        bool MakePrograms()
        {
            if (g_vs && g_ps && g_decl)
                return true;
            const D3DVERTEXELEMENT9 elements[] = {{0, 0, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0},
                                                  {0, 8, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0},
                                                  D3DDECL_END()};
            // No compiled bytecode in this build (draw/OwnPrograms.hpp): Configure keeps the pass off, so none is asked for.
            const draw::programs::Bytecode& vsCode = draw::programs::kNoBytecode;
            const draw::programs::Bytecode& psCode = draw::programs::kNoBytecode;
            if (!vsCode.size || !psCode.size)
                return false;
            // The bytes copied to DWORD alignment, as the device reads them.
            std::vector<DWORD> vs((vsCode.size + 3) / 4), ps((psCode.size + 3) / 4);
            std::memcpy(vs.data(), vsCode.data, vsCode.size);
            std::memcpy(ps.data(), psCode.data, psCode.size);
            return SUCCEEDED(g_device->CreateVertexShader(vs.data(), &g_vs)) && SUCCEEDED(g_device->CreatePixelShader(ps.data(), &g_ps)) &&
                   SUCCEEDED(g_device->CreateVertexDeclaration(elements, &g_decl));
        }

        /// The copy of the target, made again when its size or format changes (a Reset, a resize).
        bool EnsureScene(const D3DSURFACE_DESC& desc)
        {
            if (g_scene && g_sceneW == desc.Width && g_sceneH == desc.Height && g_sceneFormat == desc.Format)
                return true;
            Release(g_scene);
            if (FAILED(g_device->CreateTexture(desc.Width, desc.Height, 1, D3DUSAGE_RENDERTARGET, desc.Format, D3DPOOL_DEFAULT, &g_scene, nullptr)))
                return false;
            g_sceneW = desc.Width;
            g_sceneH = desc.Height;
            g_sceneFormat = desc.Format;
            return true;
        }

        /// The device states the pass changes, read to be put back.
        struct Saved
        {
            IDirect3DVertexShader9* vs = nullptr;
            IDirect3DPixelShader9* ps = nullptr;
            IDirect3DVertexDeclaration9* decl = nullptr;
            IDirect3DBaseTexture9* tex[3] = {};
            IDirect3DVertexBuffer9* stream = nullptr;
            UINT streamOffset = 0, streamStride = 0;
            D3DVIEWPORT9 viewport{};
            float psConst[4] = {}, vsConst[4] = {};
            DWORD rs[11] = {};
            DWORD ss[3][5] = {};
        };

        constexpr D3DRENDERSTATETYPE kStates[11] = {D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_ALPHABLENDENABLE, D3DRS_ALPHATESTENABLE,
                                                    D3DRS_CULLMODE, D3DRS_STENCILENABLE, D3DRS_SCISSORTESTENABLE, D3DRS_COLORWRITEENABLE,
                                                    D3DRS_FOGENABLE, D3DRS_SRGBWRITEENABLE, D3DRS_CLIPPLANEENABLE};
        constexpr D3DSAMPLERSTATETYPE kSamplerStates[5] = {D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV, D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER,
                                                           D3DSAMP_MIPFILTER};

        void Save(Saved& s)
        {
            g_device->GetVertexShader(&s.vs);
            g_device->GetPixelShader(&s.ps);
            g_device->GetVertexDeclaration(&s.decl);
            for (DWORD i = 0; i < 3; ++i) {
                g_device->GetTexture(i, &s.tex[i]);
                for (int k = 0; k < 5; ++k)
                    g_device->GetSamplerState(i, kSamplerStates[k], &s.ss[i][k]);
            }
            g_device->GetStreamSource(0, &s.stream, &s.streamOffset, &s.streamStride);
            g_device->GetViewport(&s.viewport);
            g_device->GetPixelShaderConstantF(0, s.psConst, 1);
            g_device->GetVertexShaderConstantF(0, s.vsConst, 1);
            for (int k = 0; k < 11; ++k)
                g_device->GetRenderState(kStates[k], &s.rs[k]);
        }

        void Restore(Saved& s)
        {
            for (int k = 0; k < 11; ++k)
                g_device->SetRenderState(kStates[k], s.rs[k]);
            for (DWORD i = 0; i < 3; ++i) {
                for (int k = 0; k < 5; ++k)
                    g_device->SetSamplerState(i, kSamplerStates[k], s.ss[i][k]);
                g_device->SetTexture(i, s.tex[i]);
                Release(s.tex[i]);
            }
            g_device->SetVertexShader(s.vs);
            g_device->SetPixelShader(s.ps);
            g_device->SetVertexDeclaration(s.decl);
            g_device->SetStreamSource(0, s.stream, s.streamOffset, s.streamStride);
            g_device->SetViewport(&s.viewport);
            g_device->SetPixelShaderConstantF(0, s.psConst, 1);
            g_device->SetVertexShaderConstantF(0, s.vsConst, 1);
            Release(s.vs);
            Release(s.ps);
            Release(s.decl);
            Release(s.stream);
        }

        float Seconds()
        {
            LARGE_INTEGER now, freq;
            QueryPerformanceCounter(&now);
            QueryPerformanceFrequency(&freq);
            const float dt = g_last.QuadPart ? static_cast<float>(static_cast<double>(now.QuadPart - g_last.QuadPart) / static_cast<double>(freq.QuadPart)) : 0.0f;
            g_last = now;
            return dt > 0.25f ? 0.25f : dt;  // a stall does not skip a fade
        }

        // ---- the native pass (wxl.gxnative) ----

        /// The program's name: shaders/native/grade.hlsl, built to Extensions/wxl-modern-adt/shaders/grade.spv.
        constexpr const char* kNativeProgram = "wxl-modern-adt/grade";

        /// The parameter block of the native program (GradeParams in shaders/native/grade.hlsl): the ps_3_0 pass's c0.
        struct NativeParams
        {
            float n;   ///< the tables' height N
            float wa;  ///< weight of table A, intensity applied
            float wb;  ///< weight of table B, the same; 0: not read
            float unused;
        };
        static_assert(sizeof(NativeParams) == 16, "GradeParams of shaders/native/grade.hlsl: 16 bytes");

        bool g_nativeTold = false;      // the first pass written told
        uint32_t g_nativeAsked = ~0u;   // the table last asked for, told when it changes
        uint32_t g_nativeRefused = 0;   // the last refusal told (WXL_GX_NATIVE_*), 0 none
        uint32_t g_nativeRefusals = 0;

        /// Once a frame in place of the Direct3D 9 pass: the same table, fade and weights, written as a pass of the renderer.
        void RenderNative(const wxl::GxNative& gx, const wxl::Light& light)
        {
            WXL_LightState state{};
            const bool have = light.Table()->Current(&state) != 0;
            const uint32_t asked = g_force ? g_force : (have ? Select(state) : 0);
            g_fader.Update(asked, Seconds());
            if (asked != g_nativeAsked) {
                g_nativeAsked = asked;
                wxl::Log::Info("color grading (native): {} asks lookup table {}{}",
                               g_force ? std::string("ColorGradingForce") :
                                         (have ? std::format("light {} (LightParams {})", state.lightId, state.paramsId) : std::string("no light state")),
                               asked, asked ? "" : " (none: no pass)");
            }
            Mix mix = g_fader.Current();
            if (!mix.Active())
                return;

            Lut* a = mix.wa > 0.0f ? AcquireGx(mix.a) : nullptr;
            Lut* b = mix.wb > 0.0f ? AcquireGx(mix.b) : nullptr;
            if (!a && !b)
                return;
            if (!a)
                a = b, mix.wa = mix.wb, b = nullptr, mix.wb = 0.0f;
            if (!b || b->blp.height != a->blp.height)  // one table size a draw
                b = a, mix.wb = 0.0f;

            const NativeParams params = {static_cast<float>(a->blp.height), mix.wa * g_intensity, mix.wb * g_intensity, 0.0f};
            const WXL_GxNativeInput inputs[2] = {
                {WXL_GX_NATIVE_INPUT_GX_TEXTURE, WXL_GX_NATIVE_SAMPLER_LINEAR_CLAMP, a->gx, 0},
                {WXL_GX_NATIVE_INPUT_GX_TEXTURE, WXL_GX_NATIVE_SAMPLER_LINEAR_CLAMP, b->gx, 0},
            };
            WXL_GxNativePass pass = wxl::GxNative::Make(kNativeProgram, &params, sizeof params);
            pass.flags = WXL_GX_NATIVE_READS_SCENE;
            pass.inputCount = params.wb > 0.0f ? 2u : 1u;
            pass.inputs = inputs;
            const uint32_t result = gx.Pass(pass);
            if (result != WXL_GX_NATIVE_OK) {
                ++g_nativeRefusals;
                if (result != g_nativeRefused) {
                    g_nativeRefused = result;
                    const char* why = gx.LastError();
                    wxl::Log::Warn("color grading (native): pass {} not written ({}: {}; {} refusal(s) so far)", kNativeProgram, result,
                                   why && *why ? why : "no reason given", g_nativeRefusals);
                }
                return;
            }
            g_nativeRefused = 0;
            if (!g_nativeTold) {
                g_nativeTold = true;
                const WXL_GxNativeFrame frame = gx.Frame();
                wxl::Log::Info("color grading: native pass {} (wxl.gxnative, abi {}) written after the world, before the interface, on the "
                               "{}x{} back buffer (frame {}): N {}, table A {} = {} ({}) at {:.3f}, table B {} at {:.3f}; {}",
                               kNativeProgram, frame.abi, frame.width, frame.height, frame.frame, a->blp.height, a->fdid, a->name,
                               a->blp.dxt1 ? "DXT1" : "BGRA", params.wa, params.wb > 0.0f ? b->fdid : 0u, params.wb,
                               g_force ? std::string("ColorGradingForce") :
                                         (have ? std::format("light {} (LightParams {})", state.lightId, state.paramsId) : std::string("no light state")));
            }
        }
    }

    void Configure(bool on, uint32_t force)
    {
        // Off while the pass has no programs of its own (draw/OwnPrograms.hpp), the native one included.
        g_on = on && draw::programs::kBuilt;
        g_force = force;
    }

    void DeviceLost() { DropDevice(); }

    void AliveDefault(std::string& out)
    {
        uint32_t tables = 0;
        for (const Lut& lut : g_luts)
            tables += lut.texture ? 1u : 0u;
        const auto add = [&](const std::string& name) {
            if (!out.empty())
                out += ", ";
            out += name;
        };
        if (g_scene)
            add("the colour grading's copy of the image");
        if (tables)
            add("the colour grading's " + std::to_string(tables) + " table(s)");
    }

    void DeviceReset() {}

    void Render(void* rawDevice)
    {
        if (!g_on)
            return;
        static const wxl::Service<wxl::Light> light;
        const wxl::Light* service = light.Get();
        if (!service)
            return;
        // A renderer that draws the GX stream itself has no IDirect3DDevice9 to give (rawDevice is null): the pass is its.
        static const wxl::Service<wxl::GxNative> native;
        if (const wxl::GxNative* gx = native.Get(); gx && gx->Available()) {
            RenderNative(*gx, *service);
            return;
        }
        if (!rawDevice)
            return;
        auto* device = static_cast<IDirect3DDevice9*>(rawDevice);
        if (device != g_device) {
            ForgetDevice();
            g_device = device;
        }

        WXL_LightState state{};
        const bool have = service->Table()->Current(&state) != 0;
        g_fader.Update(g_force ? g_force : (have ? Select(state) : 0), Seconds());
        Mix mix = g_fader.Current();
        if (!mix.Active() || g_broken)
            return;

        Lut* a = mix.wa > 0.0f ? Acquire(mix.a) : nullptr;
        Lut* b = mix.wb > 0.0f ? Acquire(mix.b) : nullptr;
        if (!a && !b)
            return;
        if (!a)
            a = b, mix.wa = mix.wb, b = nullptr, mix.wb = 0.0f;
        if (!b || b->blp.height != a->blp.height)  // one table size a draw
            b = a, mix.wb = 0.0f;
        if (!MakePrograms()) {
            g_broken = true;
            wxl::Log::Warn("color grading: the programs could not be made: off");
            return;
        }

        IDirect3DSurface9* target = nullptr;
        if (FAILED(device->GetRenderTarget(0, &target)) || !target)
            return;
        D3DSURFACE_DESC desc{};
        target->GetDesc(&desc);
        IDirect3DSurface9* copy = nullptr;
        bool ok = EnsureScene(desc) && SUCCEEDED(g_scene->GetSurfaceLevel(0, &copy)) &&
                  SUCCEEDED(device->StretchRect(target, nullptr, copy, nullptr, D3DTEXF_NONE));
        Release(copy);
        if (!ok) {
            Release(target);
            g_broken = true;
            wxl::Log::Warn("color grading: the render target ({}x{}, format {}) could not be copied: off", desc.Width, desc.Height,
                           static_cast<uint32_t>(desc.Format));
            return;
        }

        Saved saved;
        Save(saved);

        const D3DVIEWPORT9 full = {0, 0, desc.Width, desc.Height, 0.0f, 1.0f};
        device->SetViewport(&full);
        device->SetRenderState(D3DRS_ZENABLE, FALSE);
        device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
        device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
        device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
        device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
        device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
        device->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
        device->SetRenderState(D3DRS_FOGENABLE, FALSE);
        device->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
        device->SetRenderState(D3DRS_CLIPPLANEENABLE, 0);
        IDirect3DBaseTexture9* textures[3] = {g_scene, a->texture, b->texture};
        for (DWORD i = 0; i < 3; ++i) {
            device->SetTexture(i, textures[i]);
            device->SetSamplerState(i, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
            device->SetSamplerState(i, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
            device->SetSamplerState(i, D3DSAMP_MINFILTER, i ? D3DTEXF_LINEAR : D3DTEXF_POINT);
            device->SetSamplerState(i, D3DSAMP_MAGFILTER, i ? D3DTEXF_LINEAR : D3DTEXF_POINT);
            device->SetSamplerState(i, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        }
        const float psConst[4] = {static_cast<float>(a->blp.height), mix.wa * g_intensity, mix.wb * g_intensity, 0.0f};
        const float vsConst[4] = {1.0f / static_cast<float>(desc.Width), 1.0f / static_cast<float>(desc.Height), 0.0f, 0.0f};
        device->SetVertexShader(g_vs);
        device->SetPixelShader(g_ps);
        device->SetVertexDeclaration(g_decl);
        device->SetPixelShaderConstantF(0, psConst, 1);
        device->SetVertexShaderConstantF(0, vsConst, 1);
        static const Vertex quad[4] = {{-1, 1, 0, 0}, {1, 1, 1, 0}, {-1, -1, 0, 1}, {1, -1, 1, 1}};
        device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex));

        Restore(saved);
        Release(target);
        if (!g_loggedPass) {
            g_loggedPass = true;
            wxl::Log::Info("color grading: pass running on {}x{} (format {}), tables {} and {}", desc.Width, desc.Height,
                           static_cast<uint32_t>(desc.Format), mix.a, mix.b);
        }
    }
}
