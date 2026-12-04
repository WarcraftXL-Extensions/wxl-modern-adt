// SPDX-License-Identifier: GPL-3.0-or-later
// A texture by name through the client's own texture cache (see ClientTexture.hpp).

#include "draw/ClientTexture.hpp"

#include "draw/Gx.hpp"

#include "wxl/Log.hpp"
#include "wxl/offsets/CGxTexFlags.hpp"
#include "wxl/offsets/CStatus.hpp"
#include "wxl/offsets/free/T.hpp"

namespace wxl_modern_adt::draw
{
    void* MakeClientTexture(const char* name, void*& handle, bool& tried, const char* tag)
    {
        if (tried)
            return handle;
        tried = true;
        if (!name || !name[0])
            return handle;
        // CGxTexFlags as TextureCreateWithDefaultGxFlags makes them (0x004E8D30), then TextureCreate (0x004B9760).
        uint32_t flags = 0;
        reinterpret_cast<void*(__fastcall*)(uint32_t*, void*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                                           uint32_t, uint32_t)>(::wxl::offsets::CGxTexFlags::ctor)(&flags, nullptr, 3, 0, 0, 0, 0, 0, 1, 0, 0, 0);
        // TextureCreate (0x004B9760) answers 0 without a status object ("status", SErrSetLastError 0x57): one is made as the
        // client's own callers make theirs on the stack (LoadingScreenMiniEnable 0x0040A6AD: the vtable 0x009E2F6C, a list of
        // link offset 8, its terminator, a count), then destroyed (CStatus::~CStatus 0x0047C500).
        struct ClientStatus
        {
            uintptr_t vtable, linkOffset, prev, next, count;
        } status{::wxl::offsets::CStatus::vftable, 8, 0, 0, 0};
        status.prev = reinterpret_cast<uintptr_t>(&status.prev);
        status.next = reinterpret_cast<uintptr_t>(&status.prev) | 1;
        handle = reinterpret_cast<void*(__cdecl*)(const char*, uint32_t, void*, int32_t)>(::wxl::offsets::TextureCreate_4B9760)(name, flags, &status, 0);
        reinterpret_cast<void(__fastcall*)(void*)>(::wxl::offsets::CStatus::dtor)(&status);
        wxl::Log::Info("{}: texture {} made: handle {}", tag, name, handle);
        return handle;
    }

    void* D3dTextureMade(client::CGxTex* texture, const char* tag)
    {
        if (!texture)
            return nullptr;
        if (NeedsCreation(texture)) {
            static uint32_t s_made = 0, s_waiting = 0;
            client::CGxDevice* device = gx::Device();
            // CGxDeviceD3d::ISetTexture 0x006A4900: (**(code**)*device)(tex), the device's first virtual (ITexMarkAsUpdated
            // 0x006A3070, a __thiscall of one argument), before it binds +0x38.
            if (device && device->m_context) {
                using MarkAsUpdated = void(__fastcall*)(void* self, void* edx, client::CGxTex* tex);
                (*reinterpret_cast<MarkAsUpdated* const*>(device))[0](device, nullptr, texture);
            }
            const bool made = !NeedsCreation(texture);
            uint32_t& count = made ? s_made : s_waiting;
            ++count;
            if ((count & (count - 1)) == 0)
                wxl::Log::Info("{}: a device texture released before a Reset (CGxTex +0x5B) {} through the client's ITexMarkAsUpdated "
                               "before its use ({} time(s) so far); its +0x38 is never bound while it waits",
                               tag, made ? "made again" : "not made yet, left out this frame,", count);
            if (!made)
                return nullptr;
        }
        return D3dTexture(texture);
    }

    client::CGxTex* LoadedTexture(void* handle, bool& loaded)
    {
        loaded = false;
        if (!handle)
            return nullptr;
        client::CGxTex* tex = gx::GxTex(static_cast<client::CTexture*>(handle), 0);
        loaded = reinterpret_cast<int32_t(__cdecl*)(void*)>(::wxl::offsets::TextureIsLoaded)(handle) != 0;
        if (!tex || !loaded)
            return tex;
        gx::Wrap(tex);
        return tex;
    }
}
