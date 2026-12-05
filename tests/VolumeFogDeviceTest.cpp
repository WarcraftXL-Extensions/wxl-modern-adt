// SPDX-License-Identifier: GPL-3.0-or-later
// The volumetric fog's own Direct3D 9 calls on a real hardware device (skipped, code 77, without one): a box in front of a
// made-up depth marched and laid over a cleared target (the pixel through it lit and dimmed, one beside it untouched), the
// render target, depth surface, states, textures and rows the client had all back after it (the state block applied), the
// device's Reset (16) and Present (17) vtable entries left in place (no BeginStateBlock), and a Reset once the default-pool
// objects are released, the pass drawing again after it.

#include "Check.hpp"
#include "FogRecords.hpp"
#include "draw/ProgramLibrary.hpp"
#include "fog/VolumeFogData.hpp"
#include "fog/VolumeFogDevice.hpp"

#include <d3d9.h>
#include <windows.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace
{
    using namespace test;
    using namespace wxl_modern_adt::fog;

    void Marker() {}

    constexpr UINT kW = 64, kH = 32;
    constexpr float kA = -2.0f, kB = 1.002f;

    IDirect3DTexture9* DepthOf(IDirect3DDevice9* dev, float z)
    {
        IDirect3DTexture9* t = nullptr;
        if (FAILED(dev->CreateTexture(kW, kH, 1, 0, D3DFMT_R32F, D3DPOOL_SYSTEMMEM, &t, nullptr)))
            return nullptr;
        D3DLOCKED_RECT r{};
        t->LockRect(0, &r, nullptr, 0);
        for (UINT y = 0; y < kH; ++y)
            for (UINT x = 0; x < kW; ++x)
                reinterpret_cast<float*>(static_cast<uint8_t*>(r.pBits) + y * r.Pitch)[x] = kB + kA / z;
        t->UnlockRect(0);
        IDirect3DTexture9* gpu = nullptr;
        dev->CreateTexture(kW, kH, 1, 0, D3DFMT_R32F, D3DPOOL_DEFAULT, &gpu, nullptr);
        if (gpu)
            dev->UpdateTexture(t, gpu);
        t->Release();
        return gpu;
    }

    bool ReadPixel(IDirect3DDevice9* dev, UINT x, UINT y, float (&rgb)[3])
    {
        IDirect3DSurface9* target = nullptr;
        IDirect3DSurface9* copy = nullptr;
        bool ok = SUCCEEDED(dev->GetRenderTarget(0, &target)) &&
                  SUCCEEDED(dev->CreateOffscreenPlainSurface(kW, kH, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &copy, nullptr)) &&
                  SUCCEEDED(dev->GetRenderTargetData(target, copy));
        if (ok) {
            D3DLOCKED_RECT r{};
            copy->LockRect(&r, nullptr, D3DLOCK_READONLY);
            const uint32_t p = reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(r.pBits) + y * r.Pitch)[x];
            copy->UnlockRect();
            rgb[0] = ((p >> 16) & 0xFF) / 255.0f, rgb[1] = ((p >> 8) & 0xFF) / 255.0f, rgb[2] = (p & 0xFF) / 255.0f;
        }
        if (copy)
            copy->Release();
        if (target)
            target->Release();
        return ok;
    }

    /// A frame with no height fog, one white ellipsoid 80 yards wide straight ahead from 50 to 150 yards, lit by an ambient of 1.
    device::VolumeFogFrame Frame()
    {
        device::VolumeFogFrame f{};
        const FogRecord record = test::ClearRecord();   // densities 0: T = 1 everywhere
        std::memcpy(f.march[0], record.f, sizeof record.f);
        const float rows[][4] = {
            {0.0f, 1.0f, kA, kB},                                // c14 depth range
            {1.0f, 1.0f, 1.0f / kW, 1.0f / kH},                  // c15 lens
            {0.0f, 0.0f, 1.0f, 1.0f},                            // c16 window
            {1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0},            // c17-c19 view axes are world axes
            {16.0f, 1.0f / 16.0f, 2000.0f, 0.0f},                // c20 steps
            {1.0f, 1.0f, 1.0f, 0.0f},                            // c21 ambient, g 0
            {0.0f, 0.0f, 0.0f, 0.0f},                            // c22 direct
            {0.0f, 0.0f, 1.0f, 0.0f},                            // c23 sun
        };
        std::memcpy(f.march[14], rows, sizeof rows);
        // The ellipsoid: centre 100 yards ahead (world z is ahead here), radii 40, 40, 50 along x, y, z; density 0.02.
        const float box[6][4] = {
            {0.0f, 0.0f, 100.0f, 0.02f},
            {1.0f / 40.0f, 0.0f, 0.0f, 0.0f},     // no noise
            {0.0f, 1.0f / 40.0f, 0.0f, 0.0f},     // no falloff
            {0.0f, 0.0f, 1.0f / 50.0f, 0.001f},   // a hard surface
            {1.0f, 1.0f, 1.0f, 50.0f},
            {0.0f, 0.0f, 0.0f, 0.02f},
        };
        std::memcpy(f.march[24], box, sizeof box);
        const float counts[4] = {0.0f, 1.0f, 1.0f, 0.0f};
        std::memcpy(f.march[76], counts, sizeof counts);   // no top fade
        f.fullWidth = kW, f.fullHeight = kH;
        f.depthRange[0] = 0.0f, f.depthRange[1] = 1.0f, f.depthRange[2] = kA, f.depthRange[3] = kB;
        return f;
    }
}

int main()
{
    // The programs compiled as the module compiles them at start (no cache on disk, no progress window); the volumetric fog's
    // device code draws with nothing else.
    wxl_modern_adt::draw::programs::Options options;
    options.cache = false;
    options.progress = false;
    wxl_modern_adt::draw::programs::Keep(wxl_modern_adt::draw::programs::Build(options));
    if (!wxl_modern_adt::draw::programs::Ready(wxl_modern_adt::draw::programs::Feature::VolumeFog)) {
        std::printf("skip: the volumetric fog's programs did not compile (no d3dcompiler_47.dll)\n");
        return 77;
    }

    IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    if (!d3d) {
        std::printf("skip: no Direct3D 9\n");
        return 77;
    }
    HWND window = CreateWindowExA(0, "STATIC", "volume-fog-device-test", WS_OVERLAPPEDWINDOW, 0, 0, 320, 200, nullptr, nullptr, nullptr, nullptr);
    D3DPRESENT_PARAMETERS pp{};
    pp.Windowed = TRUE;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.BackBufferWidth = kW;
    pp.BackBufferHeight = kH;
    pp.BackBufferFormat = D3DFMT_A8R8G8B8;
    pp.hDeviceWindow = window;
    pp.EnableAutoDepthStencil = TRUE;
    pp.AutoDepthStencilFormat = D3DFMT_D24S8;
    pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    IDirect3DDevice9* dev = nullptr;
    if (!window || FAILED(d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_FPU_PRESERVE,
                                            &pp, &dev))) {
        std::printf("skip: no hardware device\n");
        return 77;
    }

    void** vtable = *reinterpret_cast<void***>(dev);
    void* const reset = vtable[16];
    void* const present = vtable[17];
    DWORD old = 0;
    VirtualProtect(&vtable[16], 2 * sizeof(void*), PAGE_EXECUTE_READWRITE, &old);
    vtable[16] = reinterpret_cast<void*>(&Marker);
    vtable[17] = reinterpret_cast<void*>(&Marker);

    // The client's states before the pass.
    IDirect3DTexture9* clientTexture = nullptr;
    dev->CreateTexture(8, 8, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &clientTexture, nullptr);
    dev->SetTexture(1, clientTexture);
    dev->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
    dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
    const float clientRow[4] = {7, 8, 9, 10};
    dev->SetPixelShaderConstantF(30, clientRow, 1);
    IDirect3DSurface9* clientTarget = nullptr;
    IDirect3DSurface9* clientDepth = nullptr;
    dev->GetRenderTarget(0, &clientTarget);
    dev->GetDepthStencilSurface(&clientDepth);

    IDirect3DTexture9* depth = DepthOf(dev, 200.0f);
    const std::vector<uint8_t> noise = MakeNoise(32, 1);
    device::VolumeFogDevice gpu;
    const device::VolumeFogFrame frame = Frame();
    const char* error = "";
    dev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xFF000000, 1.0f, 0);
    dev->BeginScene();
    const bool drawn = depth && gpu.Draw(dev, depth, frame, noise, 32, nullptr, &error);
    dev->EndScene();
    if (!drawn)
        std::printf("     %s\n", error);
    Check(drawn, "the march and the composite draw");

    // The centre pixel looks through 100 yards of density 0.02 lit by 1: 1 - exp(-2) of white over black.
    float rgb[3] = {}, side[3] = {};
    const bool read = ReadPixel(dev, kW / 2, kH / 2, rgb) && ReadPixel(dev, 2, 2, side);
    const float want = 1.0f - std::exp(-2.0f);
    std::printf("     centre (%.3f %.3f %.3f), want %.3f; corner (%.3f)\n", rgb[0], rgb[1], rgb[2], want, side[0]);
    Check(read && std::fabs(rgb[0] - want) < 0.06f && std::fabs(rgb[2] - want) < 0.06f, "the pixel through the box: the light the fog scatters");
    Check(read && side[0] < 0.02f, "a pixel beside the box: untouched");

    IDirect3DSurface9* target = nullptr;
    IDirect3DSurface9* depthSurface = nullptr;
    dev->GetRenderTarget(0, &target);
    dev->GetDepthStencilSurface(&depthSurface);
    DWORD z0 = 0, blend = 0, write = 0, cull = 0;
    dev->GetRenderState(D3DRS_ZENABLE, &z0);
    dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &blend);
    dev->GetRenderState(D3DRS_COLORWRITEENABLE, &write);
    dev->GetRenderState(D3DRS_CULLMODE, &cull);
    IDirect3DBaseTexture9* on1 = nullptr;
    dev->GetTexture(1, &on1);
    float row[4] = {};
    dev->GetPixelShaderConstantF(30, row, 1);
    Check(target == clientTarget && depthSurface == clientDepth, "afterwards the client's render target and depth surface are bound again");
    Check(z0 == D3DZB_TRUE && blend == FALSE && write == 0xF && cull == D3DCULL_CCW && on1 == clientTexture && row[0] == 7.0f,
          "afterwards every state, texture and row is the client's (the state block applied)");
    for (IUnknown* u : {static_cast<IUnknown*>(target), static_cast<IUnknown*>(depthSurface), static_cast<IUnknown*>(on1)})
        if (u)
            u->Release();

    vtable = *reinterpret_cast<void***>(dev);
    Check(vtable[16] == reinterpret_cast<void*>(&Marker) && vtable[17] == reinterpret_cast<void*>(&Marker),
          "the device's Reset and Present entries (the core's detours) are left as they were: no BeginStateBlock");
    vtable[16] = reset;
    vtable[17] = present;
    VirtualProtect(&vtable[16], 2 * sizeof(void*), old, &old);

    gpu.ReleaseDefault();
    depth->Release();
    dev->SetTexture(1, nullptr);
    clientTarget->Release();
    clientDepth->Release();
    Check(!gpu.HasDefault() && SUCCEEDED(dev->Reset(&pp)), "the device resets once the target, the noise and the state block are released");
    depth = DepthOf(dev, 200.0f);
    dev->BeginScene();
    Check(depth && gpu.Draw(dev, depth, frame, noise, 32, nullptr, &error), "after the Reset the pass makes its objects again and draws");
    dev->EndScene();

    gpu.Release();
    if (depth)
        depth->Release();
    clientTexture->Release();
    dev->Release();
    d3d->Release();
    DestroyWindow(window);
    return Result();
}
