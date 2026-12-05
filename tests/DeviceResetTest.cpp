// SPDX-License-Identifier: GPL-3.0-or-later
// A device Reset on a real hardware device (skipped, code 77, without one), as the client makes one after an alt+tab or a
// resize: with the extension's default-pool objects alive (the volumetric fog's target, noise, lamps' grid and state block, the retail
// water's copy) it fails with D3DERR_INVALIDCALL and the device stays not reset (the endless loop seen in the game once the
// extension was disabled and its OnDeviceLost no longer ran); once they are released it succeeds. And the device texture
// guard: a CGxTex waiting to be made again after a release (+0x5B) gives no Direct3D texture, its +0x38 (the device's
// default CGxTex then) never bound.

#include "Check.hpp"
#include "FogRecords.hpp"
#include "draw/ClientTexture.hpp"
#include "draw/ProgramLibrary.hpp"
#include "fog/VolumeFogData.hpp"
#include "fog/VolumeFogDevice.hpp"
#include "water/WaterDevice.hpp"

#include <d3d9.h>
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace
{
    using namespace test;
    using namespace wxl_modern_adt;

    void Marker() {}

    constexpr UINT kW = 64, kH = 32;

    IDirect3DTexture9* Depth(IDirect3DDevice9* dev)
    {
        IDirect3DTexture9* t = nullptr;
        dev->CreateTexture(kW, kH, 1, 0, D3DFMT_R32F, D3DPOOL_DEFAULT, &t, nullptr);
        return t;
    }

    fog::device::VolumeFogFrame Frame()
    {
        fog::device::VolumeFogFrame f{};
        const fog::FogRecord record = test::ClearRecord();
        std::memcpy(f.march[0], record.f, sizeof record.f);
        f.march[20][0] = 4.0f, f.march[20][1] = 0.25f, f.march[20][2] = 100.0f;
        f.fullWidth = kW, f.fullHeight = kH;
        f.depthRange[1] = 1.0f, f.depthRange[2] = -2.0f, f.depthRange[3] = 1.002f;
        return f;
    }
}

int main()
{
    // The guard, on a made-up CGxTex: +0x38 the Direct3D texture while +0x5B is 0; nothing while it is 1.
    alignas(8) uint8_t tex[0x80] = {};
    uint8_t notD3d[0x80] = {};
    auto* gxTex = reinterpret_cast<client::CGxTex*>(tex);
    void* const real = reinterpret_cast<void*>(0x1234);
    std::memcpy(tex + 0x38, &real, sizeof real);
    Check(!draw::NeedsCreation(gxTex) && draw::D3dTexture(gxTex) == real, "a made device texture: its +0x38 is the Direct3D texture");
    void* const fallback = notD3d;
    std::memcpy(tex + 0x38, &fallback, sizeof fallback);
    tex[0x5B] = 1;
    Check(draw::NeedsCreation(gxTex) && draw::D3dTexture(gxTex) == nullptr,
          "a device texture released before a Reset (+0x5B set, +0x38 the device's default CGxTex): no Direct3D texture");
    Check(draw::D3dTexture(nullptr) == nullptr, "no device texture: nothing");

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
    HWND window = CreateWindowExA(0, "STATIC", "device-reset-test", WS_OVERLAPPEDWINDOW, 0, 0, 320, 200, nullptr, nullptr, nullptr, nullptr);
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

    // The extension's objects, made as in a frame: the volumetric fog's pass and the water's copy of the scene.
    IDirect3DTexture9* depth = Depth(dev);
    const std::vector<uint8_t> noise = fog::MakeNoise(32, 1);
    fog::device::VolumeFogDevice volume;
    fog::LightGrid lamps;
    lamps.texels.assign(static_cast<size_t>(fog::LightGrid::kX) * fog::LightGrid::kY * fog::LightGrid::kZ, 0xFF404040u);
    lamps.version = 1;
    const char* error = "";
    dev->BeginScene();
    const bool drawn = depth && volume.Draw(dev, depth, Frame(), noise, 32, &lamps, &error);
    IDirect3DTexture9* copy = nullptr;
    UINT copyW = 0, copyH = 0;
    D3DFORMAT copyFormat = D3DFMT_UNKNOWN;
    const bool copied = water::device::CopyTarget(dev, copy, copyW, copyH, copyFormat);
    dev->EndScene();
    if (!drawn)
        std::printf("     %s\n", error);
    Check(drawn && volume.HasTarget() && volume.HasNoise() && volume.HasLamps() && volume.HasBlock() && copied && copy,
          "the volumetric fog's target, noise, lamps' grid and state block and the water's copy are made");
    depth->Release();
    depth = nullptr;

    // The Reset with them alive, through the runtime's own entry while the vtable holds a marker in its place (as the core's
    // detour): it fails, and the device then waits for a Reset.
    void** vtable = *reinterpret_cast<void***>(dev);
    using ResetFn = HRESULT(__stdcall*)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*);
    const auto runtimeReset = reinterpret_cast<ResetFn>(vtable[16]);
    DWORD old = 0;
    VirtualProtect(&vtable[16], sizeof(void*), PAGE_EXECUTE_READWRITE, &old);
    vtable[16] = reinterpret_cast<void*>(&Marker);
    const HRESULT failed = runtimeReset(dev, &pp);
    const HRESULT level = dev->TestCooperativeLevel();
    std::printf("     Reset with them alive 0x%08lX, TestCooperativeLevel 0x%08lX\n", static_cast<unsigned long>(failed),
                static_cast<unsigned long>(level));
    Check(failed == D3DERR_INVALIDCALL, "a Reset with default-pool objects alive fails with D3DERR_INVALIDCALL (0x8876086C), as in the game");
    Check(level == D3DERR_DEVICENOTRESET, "the device then waits for a Reset (D3DERR_DEVICENOTRESET, 0x88760869)");
    vtable = *reinterpret_cast<void***>(dev);
    // Told, not checked: the runtime's handling of its table on a failed Reset belongs to the runtime.
    std::printf("     after the failed Reset the vtable's Reset entry %s\n",
                vtable[16] == reinterpret_cast<void*>(&Marker) ? "still holds the marker" : "was written back by the runtime");
    vtable[16] = reinterpret_cast<void*>(runtimeReset);
    VirtualProtect(&vtable[16], sizeof(void*), old, &old);

    // The release (what OnDeviceLost and the client's release do), and a frame drawn before the Reset makes nothing again
    // (TestCooperativeLevel says the device is not reset): then the same Reset succeeds.
    volume.ReleaseDefault();
    depth = Depth(dev);
    const bool drawnLost = depth && volume.Draw(dev, depth, Frame(), noise, 32, &lamps, &error);
    Check(!drawnLost && !volume.HasDefault(), "released, a frame before the Reset makes no default-pool object again");
    if (depth)
        depth->Release();
    depth = nullptr;
    copy->Release();
    copy = nullptr;
    const HRESULT reset = dev->Reset(&pp);
    std::printf("     Reset once released 0x%08lX, TestCooperativeLevel 0x%08lX\n", static_cast<unsigned long>(reset),
                static_cast<unsigned long>(dev->TestCooperativeLevel()));
    Check(!volume.HasDefault() && SUCCEEDED(reset) && dev->TestCooperativeLevel() == D3D_OK,
          "once they are released the device resets (the Reset after a failed one too)");

    depth = Depth(dev);
    dev->BeginScene();
    Check(depth && volume.Draw(dev, depth, Frame(), noise, 32, &lamps, &error) && water::device::CopyTarget(dev, copy, copyW, copyH, copyFormat),
          "after the Reset the pass and the copy make their objects again");
    dev->EndScene();

    volume.Release();
    if (copy)
        copy->Release();
    if (depth)
        depth->Release();
    dev->Release();
    d3d->Release();
    DestroyWindow(window);
    return Result();
}
