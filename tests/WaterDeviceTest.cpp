// SPDX-License-Identifier: GPL-3.0-or-later
// The retail water's own Direct3D 9 calls on a real hardware device (skipped, code 77, without one): the copy of the
// render target, the scene's textures on samplers 12 and 13, those samplers given back; and through all of it the device's
// Reset (16) and Present (17) vtable entries, where the core writes its detours, left as they were (no BeginStateBlock,
// which writes the whole vtable back).

#include "Check.hpp"
#include "water/WaterDevice.hpp"

#include "wxl/d3d9/SceneDepth.hpp"

#include <d3d9.h>
#include <windows.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <cstring>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <vector>

namespace
{
    using namespace test;
    namespace device = wxl_modern_adt::water::device;

    void Marker() {}

    namespace water = wxl_modern_adt::water;

    /// What src/water/WaterDraw.cpp holds as kAti2Swapped: proved here on the GPU.
    constexpr bool kAti2SwappedExpected = true;

    /// A BC5 block: X all `x`, Y all `y` (each BC4 half its two endpoints the value, every index 0).
    void Block(uint8_t x, uint8_t y, uint8_t* out)
    {
        std::memset(out, 0, 16);
        out[0] = out[1] = x;
        out[8] = out[9] = y;
    }

    /// A made-up BLP2 BC5 file: 8 x 8, two levels (4 blocks, then 1).
    std::vector<uint8_t> MadeBlp()
    {
        std::vector<uint8_t> f(0x494, 0);
        std::memcpy(f.data(), "BLP2", 4);
        f[4] = 1, f[8] = 2, f[10] = water::kBlpPixelBc5, f[11] = 1;
        const uint32_t w = 8, h = 8, off0 = 0x494, size0 = 64, off1 = off0 + size0, size1 = 16;
        std::memcpy(&f[12], &w, 4), std::memcpy(&f[16], &h, 4);
        std::memcpy(&f[0x14], &off0, 4), std::memcpy(&f[0x18], &off1, 4);
        std::memcpy(&f[0x54], &size0, 4), std::memcpy(&f[0x58], &size1, 4);
        uint8_t b[16];
        for (int k = 0; k < 5; ++k) {
            Block(static_cast<uint8_t>(40 * k), 200, b);
            f.insert(f.end(), b, b + 16);
        }
        return f;
    }

    /// The BC5 files: made up, and the deployed one when WXL_BC5_BLP names it.
    void Files()
    {
        const std::vector<uint8_t> made = MadeBlp();
        water::Bc5Image image;
        std::string why;
        Check(water::ReadBc5Blp(made, image, why) && image.width == 8 && image.levels.size() == 2 && image.levels[1].size() == 16,
              "ReadBc5Blp: a made-up BLP2 BC5, 8 x 8 in two levels");
        const std::vector<uint32_t> texels = water::DecodeBc5(image.levels[0], 8, 8);
        // Block 1 (top right) holds X 40, Y 200: its texels A8R8G8B8 0xFF28C8zz.
        Check((texels[4] & 0xFFFFFF00u) == 0xFF28C800u && (texels[0] & 0xFFFFFF00u) == 0xFF00C800u, "DecodeBc5: X in red, Y in green");
        uint8_t interp[8] = {255, 0, 0, 0, 0, 0, 0, 0};
        interp[2] = 0x02;   // texel 0 index 2: 6/7 * 255 + 1/7 * 0
        uint8_t values[16];
        water::DecodeBc4(interp, values);
        Check(values[0] == (6 * 255) / 7 && values[1] == 255, "DecodeBc4: the eight-value palette");
        std::vector<uint8_t> notBc5 = made;
        notBc5[10] = 7;
        Check(!water::IsBc5Blp(notBc5) && !water::ReadBc5Blp(notBc5, image, why), "a DXT5 BLP is not taken");

        const char* path = std::getenv("WXL_BC5_BLP");
        if (!path || !path[0])
            return;
        std::ifstream in(path, std::ios::binary);
        const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        water::Bc5Image real;
        const bool read = water::ReadBc5Blp(bytes, real, why);
        double length = 0.0;
        uint32_t n = 0;
        if (read) {
            const std::vector<uint32_t> top = water::DecodeBc5(real.levels[0], real.width, real.height);
            for (size_t i = 0; i < top.size(); i += 97, ++n) {
                const float x = ((top[i] >> 16) & 0xFF) / 127.5f - 1.0f, y = ((top[i] >> 8) & 0xFF) / 127.5f - 1.0f;
                length += std::sqrt(x * x + y * y);
            }
        }
        std::printf("     %s: %ux%u, %zu levels, mean |xy| %.3f\n", path, real.width, real.height, real.levels.size(), n ? length / n : 0.0);
        Check(read && real.width == 512 && real.levels.size() == 10 && n && length / n < 0.9,
              "the deployed fxntoxicsludge_1.blp: 512 x 512 in 10 levels, its texels normals' X and Y");
    }

    /// The texel the device draws from `texture` (fixed-function, a full-screen quad), red and green.
    bool DrawnRg(IDirect3DDevice9* dev, IDirect3DTexture9* texture, uint8_t& r, uint8_t& g)
    {
        struct V { float x, y, z, w, u, v; };
        const V quad[4] = {{-0.5f, -0.5f, 0, 1, 0, 0}, {319.5f, -0.5f, 0, 1, 1, 0}, {-0.5f, 179.5f, 0, 1, 0, 1}, {319.5f, 179.5f, 0, 1, 1, 1}};
        dev->BeginScene();
        dev->SetVertexShader(nullptr);
        dev->SetPixelShader(nullptr);
        dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
        dev->SetRenderState(D3DRS_ZENABLE, FALSE);
        dev->SetRenderState(D3DRS_LIGHTING, FALSE);
        dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
        dev->SetTexture(0, texture);
        dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
        dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
        dev->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
        dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
        const bool drawn = SUCCEEDED(dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(V)));
        dev->EndScene();
        dev->SetTexture(0, nullptr);
        IDirect3DSurface9* target = nullptr;
        IDirect3DSurface9* copy = nullptr;
        D3DSURFACE_DESC desc{};
        bool ok = drawn && SUCCEEDED(dev->GetRenderTarget(0, &target)) && SUCCEEDED(target->GetDesc(&desc)) &&
                  SUCCEEDED(dev->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format, D3DPOOL_SYSTEMMEM, &copy, nullptr)) &&
                  SUCCEEDED(dev->GetRenderTargetData(target, copy));
        if (ok) {
            D3DLOCKED_RECT rect{};
            ok = SUCCEEDED(copy->LockRect(&rect, nullptr, D3DLOCK_READONLY));
            if (ok) {
                const uint32_t px = *reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(rect.pBits) + 90 * rect.Pitch + 160 * 4);
                r = static_cast<uint8_t>(px >> 16), g = static_cast<uint8_t>(px >> 8);
                copy->UnlockRect();
            }
        }
        if (copy)
            copy->Release();
        if (target)
            target->Release();
        return ok;
    }
}

int main()
{
    Files();
    IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    if (!d3d) {
        std::printf("skip: no Direct3D 9\n");
        return 77;
    }
    HWND window = CreateWindowExA(0, "STATIC", "water-device-test", WS_OVERLAPPEDWINDOW, 0, 0, 640, 360, nullptr, nullptr, nullptr, nullptr);
    D3DPRESENT_PARAMETERS pp{};
    pp.Windowed = TRUE;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.BackBufferWidth = 320;
    pp.BackBufferHeight = 180;
    pp.hDeviceWindow = window;
    pp.EnableAutoDepthStencil = TRUE;
    pp.AutoDepthStencilFormat = D3DFMT_D24S8;
    pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    IDirect3DDevice9* dev = nullptr;
    // Not a pure device here: the test reads the samplers back.
    if (!window || FAILED(d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window,
                                            D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_FPU_PRESERVE, &pp, &dev))) {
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

    IDirect3DTexture9* clientTexture = nullptr;
    IDirect3DTexture9* depth = nullptr;
    dev->CreateTexture(16, 16, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &clientTexture, nullptr);
    dev->CreateTexture(16, 16, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &depth, nullptr);
    dev->SetTexture(device::kColourSlot, clientTexture);

    IDirect3DTexture9* copy = nullptr;
    UINT w = 0, h = 0;
    D3DFORMAT format = D3DFMT_UNKNOWN;
    uint32_t cache[wxl::d3d9::kSamplerStateCount];
    for (uint32_t& c : cache)
        c = 7;
    bool copied = true, bound = true;
    for (int frame = 0; frame < 3; ++frame) {
        dev->BeginScene();
        copied = copied && device::CopyTarget(dev, copy, w, h, format);
        device::BindScene(dev, copy, depth);
        IDirect3DBaseTexture9* on12 = nullptr;
        dev->GetTexture(device::kColourSlot, &on12);
        bound = bound && on12 == copy;
        if (on12)
            on12->Release();
        IDirect3DBaseTexture9* const restore[2] = {clientTexture, nullptr};
        device::RestoreSlots(dev, restore, cache);
        dev->EndScene();
    }
    Check(copied && copy && w == 320 && h == 180, "the render target is copied into a texture of its size, three frames");
    Check(bound, "the copy is on sampler 12 while the water draws");

    IDirect3DBaseTexture9* on12 = nullptr;
    IDirect3DBaseTexture9* on13 = nullptr;
    dev->GetTexture(device::kColourSlot, &on12);
    dev->GetTexture(wxl::d3d9::kSceneDepthSampler, &on13);
    Check(on12 == clientTexture && on13 == nullptr, "afterwards samplers 12 and 13 hold what the client's cache says");
    if (on12)
        on12->Release();
    if (on13)
        on13->Release();
    bool marked = true;
    const uint32_t slots[2] = {device::kColourSlot, wxl::d3d9::kSceneDepthSampler};
    for (uint32_t slot : slots)
        for (uint32_t entry : wxl::d3d9::kSamplerStateEntries)
            marked = marked && cache[slot + entry] == wxl::d3d9::kSamplerStateUnknown;
    Check(marked && cache[0] == 7 && cache[11 + 0x02] == 7, "the client's cached sampler states of 12 and 13 are marked unknown, and only those");

    vtable = *reinterpret_cast<void***>(dev);
    Check(vtable[16] == reinterpret_cast<void*>(&Marker) && vtable[17] == reinterpret_cast<void*>(&Marker),
          "the device's Reset and Present entries (the core's detours) are left as they were: no BeginStateBlock");
    vtable[16] = reset;
    vtable[17] = present;
    VirtualProtect(&vtable[16], 2 * sizeof(void*), old, &old);

    // The BC5 normal maps: ATI2 asked of the GPU; a 4 x 4 block of X 255, Y 0 made as ATI2 (when it is there) and decoded,
    // each drawn: which channel the GPU gives X in (WaterDraw.cpp kAti2Swapped). Managed: kept across the Reset below.
    const bool ati2 = device::Ati2Supported(dev);
    water::Bc5Image known;
    known.width = known.height = 4;
    known.levels.emplace_back(16);
    Block(255, 0, known.levels[0].data());
    const char* why = "";
    IDirect3DTexture9* decoded = device::MakeNormalTexture(dev, known, false, &why);
    IDirect3DTexture9* native = ati2 ? device::MakeNormalTexture(dev, known, true, &why) : nullptr;
    uint8_t dr = 0, dg = 0, nr = 0, ng = 0;
    const bool drawnDecoded = decoded && DrawnRg(dev, decoded, dr, dg);
    const bool drawnNative = native && DrawnRg(dev, native, nr, ng);
    std::printf("     ATI2 %s; decoded drawn (%u, %u); ATI2 drawn (%u, %u)\n", ati2 ? "made by the GPU" : "not made", dr, dg, nr, ng);
    Check(drawnDecoded && dr == 255 && dg == 0, "a decoded BC5 block draws X in red, Y in green");
    if (ati2)
        Check(drawnNative && ((nr == 255 && ng == 0) || (nr == 0 && ng == 255)) && (nr == 255) == !kAti2SwappedExpected,
              "an ATI2 block draws its X in the channel WaterDraw.cpp expects (kAti2Swapped)");
    device::BindNormal(dev, decoded);
    IDirect3DBaseTexture9* onSlot = nullptr;
    dev->GetTexture(device::kNormalSlot, &onSlot);
    Check(onSlot == decoded, "the normal map on sampler 11");
    if (onSlot)
        onSlot->Release();
    device::RestoreNormal(dev, nullptr, cache);
    bool normalMarked = true;
    for (uint32_t entry : wxl::d3d9::kSamplerStateEntries)
        normalMarked = normalMarked && cache[device::kNormalSlot + entry] == wxl::d3d9::kSamplerStateUnknown;
    Check(normalMarked, "sampler 11's cached states marked unknown once given back");

    if (copy)
        copy->Release();
    clientTexture->Release();
    depth->Release();
    const HRESULT r = dev->Reset(&pp);
    Check(SUCCEEDED(r), "the device resets once the copy is released (nothing of ours left in the default pool; the managed normal maps kept)");
    if (decoded)
        decoded->Release();
    if (native)
        native->Release();
    dev->Release();
    d3d->Release();
    DestroyWindow(window);
    return Result();
}
