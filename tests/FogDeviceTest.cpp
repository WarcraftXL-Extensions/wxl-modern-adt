// SPDX-License-Identifier: GPL-3.0-or-later
// The retail fog's own Direct3D 9 calls on a real hardware device (skipped, code 77, without one): the height fog pass and a
// fog volume drawn over a cleared target from a made-up depth, the pixels they leave, every state they set put back by the
// state block (made by CreateStateBlock, never BeginStateBlock: the device's Reset (16) and Present (17) vtable entries,
// where the core writes its detours, are left as they were), and a Reset that succeeds once the block is released.

#include "Check.hpp"
#include "FogRecords.hpp"
#include "draw/ProgramLibrary.hpp"
#include "fog/FogDevice.hpp"
#include "fog/RetailFogPixel.hpp"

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
    constexpr float kA = -2.0f, kB = 1.002f;   // projA, projB: z = a / (d - b)

    /// A depth texture holding the raw depth of `z` everywhere (R32F, sampled as .r like INTZ).
    IDirect3DTexture9* DepthOf(IDirect3DDevice9* dev, float z)
    {
        IDirect3DTexture9* t = nullptr;
        if (FAILED(dev->CreateTexture(kW, kH, 1, 0, D3DFMT_R32F, D3DPOOL_MANAGED, &t, nullptr)))
            return nullptr;
        D3DLOCKED_RECT r{};
        t->LockRect(0, &r, nullptr, 0);
        const float raw = kB + kA / z;
        for (UINT y = 0; y < kH; ++y)
            for (UINT x = 0; x < kW; ++x)
                reinterpret_cast<float*>(static_cast<uint8_t*>(r.pBits) + y * r.Pitch)[x] = raw;
        t->UnlockRect(0);
        return t;
    }

    /// The target's pixel (x, y) as 0..1 rgb.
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
            rgb[0] = ((p >> 16) & 0xFF) / 255.0f;
            rgb[1] = ((p >> 8) & 0xFF) / 255.0f;
            rgb[2] = (p & 0xFF) / 255.0f;
        }
        if (copy)
            copy->Release();
        if (target)
            target->Release();
        return ok;
    }

    /// The record wxl.scene.fog publishes for a red fog (FogDensity and FogHeightDensity 5, 0.005 a yard; FogHeightScaler
    /// 0.001; the near colours only, every one red) from a camera at the height plane.
    FogRecord RedFog()
    {
        test::Registers r;
        r.density = 5.0f * 0.001f;
        r.heightDensity = 5.0f * 0.001f;
        r.heightScaler = 0.001f;
        r.sky[0] = r.farColour[0] = r.height[0] = r.farHeight[0] = 1.0f;
        return test::RecordOf(r);
    }
}

int main()
{
    // The programs compiled as the module compiles them at start (no cache on disk, no progress window); the fog's
    // device code draws with nothing else.
    wxl_modern_adt::draw::programs::Options options;
    options.cache = false;
    options.progress = false;
    wxl_modern_adt::draw::programs::Keep(wxl_modern_adt::draw::programs::Build(options));
    if (!wxl_modern_adt::draw::programs::Ready(wxl_modern_adt::draw::programs::Feature::RetailFog)) {
        std::printf("skip: the fog's programs did not compile (no d3dcompiler_47.dll)\n");
        return 77;
    }

    IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    if (!d3d) {
        std::printf("skip: no Direct3D 9\n");
        return 77;
    }
    HWND window = CreateWindowExA(0, "STATIC", "fog-device-test", WS_OVERLAPPEDWINDOW, 0, 0, 320, 200, nullptr, nullptr, nullptr, nullptr);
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
    // Not a pure device here: the test reads the states back.
    if (!window || FAILED(d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_FPU_PRESERVE,
                                            &pp, &dev))) {
        std::printf("skip: no hardware device\n");
        return 77;
    }

    // The core's detours stand in as markers written into the device's own vtable, as the core writes them.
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
    dev->SetTexture(0, clientTexture);
    dev->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    dev->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
    dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
    dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    const float clientRow[4] = {7, 8, 9, 10};
    dev->SetPixelShaderConstantF(0, clientRow, 1);

    const float z = 200.0f;
    IDirect3DTexture9* depth = DepthOf(dev, z);
    const FogRecord record = RedFog();
    device::FogPass fog{};
    std::memcpy(fog.record, record.f, sizeof fog.record);
    const float depthRange[4] = {0.0f, 1.0f, kA, kB};
    std::memcpy(fog.depthRange, depthRange, sizeof depthRange);
    fog.lens[0] = 1.0f, fog.lens[1] = 1.0f, fog.lens[2] = 1.0f / kW, fog.lens[3] = 1.0f / kH;
    fog.window[0] = 0.0f, fog.window[1] = 0.0f, fog.window[2] = 1.0f, fog.window[3] = 1.0f;
    fog.toWorld[0][0] = fog.toWorld[1][1] = fog.toWorld[2][2] = 1.0f;

    device::FogDevice gpu;
    const char* error = "";
    dev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xFF000000, 1.0f, 0);
    dev->BeginScene();
    const bool drawn = depth && gpu.Draw(dev, depth, &fog, nullptr, nullptr, 0, &error);
    dev->EndScene();
    if (!drawn)
        std::printf("     %s\n", error);
    Check(drawn, "the height fog pass draws over the target");

    // The centre pixel: black scene, red fog, T at the view ray through it (rel = view, the identity rows).
    float rgb[3] = {};
    const float u = (kW / 2 + 0.5f) / kW, v = (kH / 2 + 0.5f) / kH;
    const float rel[3] = {(u * 2 - 1) * z, (1 - v * 2) * z, z};
    const float t = Evaluate(record, rel).t;
    const bool read = ReadPixel(dev, kW / 2, kH / 2, rgb);
    std::printf("     height fog: pixel (%.3f %.3f %.3f), expected (%.3f 0.000 0.000)\n", rgb[0], rgb[1], rgb[2], 1.0f - t);
    Check(read && std::fabs(rgb[0] - (1.0f - t)) < 0.02f && rgb[1] < 0.02f,
          "the pixel is the fog colour times 1 - T over a black scene");

    // A fog volume seen from above: the camera looks down (world -z is the view's z), a quad 100 yards below it and the scene 100
    // yards under that, drawn depth tested.
    dev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xFF000000, 1.0f, 0);
    device::VolumePass shared{};
    std::memcpy(shared.record, record.f, sizeof shared.record);
    std::memcpy(shared.depthRange, depthRange, sizeof depthRange);
    shared.size[0] = 1.0f / kW, shared.size[1] = 1.0f / kH;
    shared.toView[0][0] = shared.toView[1][1] = 1.0f;
    shared.toView[2][2] = -1.0f;
    const float projection[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, kB, 1, 0, 0, kA, 0};
    std::memcpy(shared.projection, projection, sizeof projection);
    const device::VolumeVertex quad[6] = {{-500, -500, -100, 0, 0}, {500, -500, -100, 1, 0}, {-500, 500, -100, 0, 1},
                                          {500, -500, -100, 1, 0}, {500, 500, -100, 1, 1}, {-500, 500, -100, 0, 1}};
    IDirect3DTexture9* noise = nullptr;
    dev->CreateTexture(4, 4, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &noise, nullptr);
    D3DLOCKED_RECT nr{};
    noise->LockRect(0, &nr, nullptr, 0);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x)
            reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(nr.pBits) + y * nr.Pitch)[x] = 0x80FFFFFFu;   // alpha 0.5
    noise->UnlockRect(0);
    device::VolumeDraw draw{};
    draw.vertices = quad;
    draw.count = 6;
    draw.noise = noise;
    draw.colour[0] = 0.0f, draw.colour[1] = 0.0f, draw.colour[2] = 1.0f, draw.colour[3] = 1.0f;
    draw.volume[0] = 0.05f, draw.volume[1] = 1.0f;
    draw.layerA[0] = draw.layerA[3] = 1.0f;
    draw.layerB[0] = draw.layerB[3] = 1.0f;
    dev->BeginScene();
    const bool volume = gpu.Draw(dev, depth, nullptr, &shared, &draw, 1, &error);
    dev->EndScene();
    // The noise 0.5 in both layers: n = sat(0.25 + 0.5) = 0.75, x = 100 yards along the view axis: alpha 1 - exp(-100 0.75 0.05).
    const float alpha = 1.0f - std::exp(-100.0f * 0.75f * 0.05f);
    float colour[3];
    const float surface[3] = {0.0f, 0.0f, 1.0f};
    const float relQuad[3] = {(u * 2 - 1) * 100.0f, (1 - v * 2) * 100.0f, -100.0f};
    Apply(record, Evaluate(record, relQuad), surface, colour);
    Check(volume && ReadPixel(dev, kW / 2, kH / 2, rgb) && std::fabs(rgb[2] - colour[2] * alpha) < 0.03f && std::fabs(rgb[0] - colour[0] * alpha) < 0.03f,
          "the fog volume's pixel: its fogged colour times its opacity over a black scene");
    std::printf("     volume: drawn %d (%s), pixel (%.3f %.3f %.3f), expected (%.3f %.3f %.3f)\n", volume, error, rgb[0], rgb[1], rgb[2],
                colour[0] * alpha, colour[1] * alpha, colour[2] * alpha);

    DWORD z0 = 0, zw = 0, blend = 0, write = 0, cull = 0, mag = 0;
    dev->GetRenderState(D3DRS_ZENABLE, &z0);
    dev->GetRenderState(D3DRS_ZWRITEENABLE, &zw);
    dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &blend);
    dev->GetRenderState(D3DRS_COLORWRITEENABLE, &write);
    dev->GetRenderState(D3DRS_CULLMODE, &cull);
    dev->GetSamplerState(0, D3DSAMP_MAGFILTER, &mag);
    IDirect3DBaseTexture9* on0 = nullptr;
    dev->GetTexture(0, &on0);
    float row[4] = {};
    dev->GetPixelShaderConstantF(0, row, 1);
    IDirect3DPixelShader9* ps = nullptr;
    dev->GetPixelShader(&ps);
    Check(z0 == D3DZB_TRUE && zw == TRUE && blend == FALSE && write == 0xF && cull == D3DCULL_CCW && mag == D3DTEXF_LINEAR && on0 == clientTexture &&
              row[0] == 7.0f && row[3] == 10.0f && ps == nullptr,
          "afterwards every state, texture, shader and row is the client's again (the state block applied)");
    if (on0)
        on0->Release();
    if (ps)
        ps->Release();

    vtable = *reinterpret_cast<void***>(dev);
    Check(vtable[16] == reinterpret_cast<void*>(&Marker) && vtable[17] == reinterpret_cast<void*>(&Marker),
          "the device's Reset and Present entries (the core's detours) are left as they were: no BeginStateBlock");
    vtable[16] = reset;
    vtable[17] = present;
    VirtualProtect(&vtable[16], 2 * sizeof(void*), old, &old);

    gpu.ReleaseBlock();
    dev->SetTexture(0, nullptr);
    Check(!gpu.HasBlock() && SUCCEEDED(dev->Reset(&pp)), "the device resets once the state block is released");
    dev->BeginScene();
    Check(gpu.Draw(dev, depth, &fog, nullptr, nullptr, 0, &error), "after the Reset the pass makes its block again and draws");
    dev->EndScene();

    gpu.Release();
    noise->Release();
    if (depth)
        depth->Release();
    clientTexture->Release();
    dev->Release();
    d3d->Release();
    DestroyWindow(window);
    return Result();
}
