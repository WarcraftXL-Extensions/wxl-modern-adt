// SPDX-License-Identifier: GPL-3.0-or-later
// Terrain chunks drawn through the device's stream buffers (draw/StreamScratch.hpp): counted, timed, and their vertices and
// indices made in ordinary memory then copied whole (TerrainStreamScratch).

#include "draw/StreamScratch.hpp"

#include "wxl/Hook.hpp"
#include "wxl/Log.hpp"
#include "wxl/offsets/CGxDeviceD3d9Ex.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"

#include <windows.h>
#include <intrin.h>

#include <cstdint>
#include <cstring>

namespace wxl_modern_adt::draw::streamscratch
{
    namespace
    {
        constexpr uintptr_t kRenderSetup = ::wxl::offsets::CMapRenderChunk::RenderSetup,
                            kUseStreamingBufs = ::wxl::offsets::CMapRenderChunk::UseStreamingBufs,
                            kBufLock = ::wxl::offsets::CGxDeviceD3d9Ex::BufLock, kBufUnlock = ::wxl::offsets::CGxDeviceD3d9Ex::BufUnlock;
        constexpr uintptr_t kBufSize = 0x14;   ///< CGxBuf::m_size
        /// A chosen size: room for the largest stream lock of a render chunk (two chunks: 290 vertices of 28 bytes, 1,536 indices).
        constexpr size_t kScratchBytes = 256 * 1024;
        alignas(64) uint8_t g_scratch[kScratchBytes];

        bool g_on = false, g_told = false;
        bool g_installed = false, g_lateTold = false;
        int g_inStream = 0;
        void* g_pendingBuf = nullptr;
        char* g_pendingReal = nullptr;
        uint32_t g_pendingSize = 0;

        struct Minute
        {
            uint64_t chunks = 0, streamed = 0, streamTicks = 0, copies = 0, bytes = 0, refused = 0;
        } g_minute;
        uint64_t g_since = 0, g_tscSince = 0;
        LARGE_INTEGER g_qpcSince{};

        using SetupFn = void(__fastcall*)(void*, void*, int32_t);
        using StreamFn = void(__fastcall*)(void*, void*);
        using LockFn = char*(__fastcall*)(void*, void*, void*);
        using UnlockFn = int32_t(__fastcall*)(void*, void*, void*, uint32_t);
        wxl::Hook<SetupFn> g_setup;
        wxl::Hook<StreamFn> g_stream;
        wxl::Hook<LockFn> g_lock;
        wxl::Hook<UnlockFn> g_unlock;

        void Tell()
        {
            const uint64_t now = GetTickCount64();
            LARGE_INTEGER qpc, hz;
            QueryPerformanceCounter(&qpc);
            QueryPerformanceFrequency(&hz);
            const uint64_t tsc = __rdtsc();
            if (!g_since) {
                g_since = now, g_qpcSince = qpc, g_tscSince = tsc;
                return;
            }
            if (now - g_since < 60000)
                return;
            const double seconds = static_cast<double>(qpc.QuadPart - g_qpcSince.QuadPart) / static_cast<double>(hz.QuadPart);
            const double usPerTick = tsc > g_tscSince ? seconds * 1.0e6 / static_cast<double>(tsc - g_tscSince) : 0.0;
            g_since = now, g_qpcSince = qpc, g_tscSince = tsc;
            const Minute m = g_minute;
            g_minute = {};
            if (!m.chunks)
                return;
            wxl::Log::Info("terrain buffers: last minute: {} chunk draws, {} of them through the device's stream buffers (their vertices "
                           "and indices made again at the draw: {:.2f} us each, {:.1f} ms in the minute), {} locks made in ordinary memory "
                           "and copied ({:.1f} KiB each), {} too large for it (TerrainStreamScratch {})",
                           m.chunks, m.streamed, m.streamed ? static_cast<double>(m.streamTicks) * usPerTick / static_cast<double>(m.streamed) : 0.0,
                           static_cast<double>(m.streamTicks) * usPerTick / 1000.0, m.copies,
                           m.copies ? static_cast<double>(m.bytes) / 1024.0 / static_cast<double>(m.copies) : 0.0, m.refused, g_on ? "on" : "off");
        }

        void __fastcall Setup(void* chunk, void* edx, int32_t a)
        {
            ++g_minute.chunks;
            g_setup(chunk, edx, a);
            Tell();
        }

        void __fastcall Stream(void* chunk, void* edx)
        {
            ++g_inStream;
            const uint64_t t = __rdtsc();
            g_stream(chunk, edx);
            g_minute.streamTicks += __rdtsc() - t;
            ++g_minute.streamed;
            --g_inStream;
            g_pendingBuf = nullptr;   // a lock left without its unlock (none known) is forgotten
        }

        char* __fastcall Lock(void* device, void* edx, void* buf)
        {
            if (!g_inStream || !g_on || !buf || g_pendingBuf)
                return g_lock(device, edx, buf);
            const uint32_t size = *reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(buf) + kBufSize);
            char* real = g_lock(device, edx, buf);
            if (!real || size > kScratchBytes) {
                g_minute.refused += real ? 1 : 0;
                return real;
            }
            g_pendingBuf = buf, g_pendingReal = real, g_pendingSize = size;
            return reinterpret_cast<char*>(g_scratch);
        }

        /// Our copy made before the next link's unlock.
        int32_t __fastcall Unlock(void* device, void* edx, void* buf, uint32_t size)
        {
            if (buf && buf == g_pendingBuf) {
                std::memcpy(g_pendingReal, g_scratch, g_pendingSize);
                ++g_minute.copies, g_minute.bytes += g_pendingSize;
                g_pendingBuf = nullptr;
            }
            return g_unlock(device, edx, buf, size);
        }
    }

    bool Install(bool on)
    {
        // Off at start: no hook at all (the four links cost each chunk draw and every lock of the device a call and two clock
        // reads, for a line that only measures). Turning it on takes a restart.
        if (!on)
        {
            wxl::Log::Info("terrain buffers: TerrainStreamScratch off at start: the stream buffers' locks not followed (no hook, no "
                           "\"terrain buffers\" line); turning it on takes a restart");
            return true;
        }
        g_installed = true;
        return g_setup.Attach("CMapRenderChunk::RenderSetup (terrain buffers)", kRenderSetup, &Setup, -2000) &&
               g_stream.Attach("CMapRenderChunk::UseStreamingBufs (terrain buffers)", kUseStreamingBufs, &Stream, -2000) &&
               g_lock.Attach("CGxDeviceD3d::BufLock (terrain buffers)", kBufLock, &Lock, -2000) &&
               g_unlock.Attach("CGxDeviceD3d::BufUnlock (terrain buffers)", kBufUnlock, &Unlock, -2000);
    }

    void Configure(bool on)
    {
        if (!g_installed)
        {
            if (on && !g_lateTold)
                wxl::Log::Info("terrain buffers: TerrainStreamScratch on, but it was off at start: no hook, the chunks made as the "
                               "client makes them until the next start");
            g_lateTold = on;
            return;
        }
        if (on != g_on || !g_told)
            wxl::Log::Info("terrain buffers: TerrainStreamScratch {} -> {} (a chunk drawn through the stream buffers {})", g_on ? "on" : "off",
                           on ? "on" : "off", on ? "made in ordinary memory, then copied into them" : "made in them, as the client does");
        g_on = on, g_told = true;
    }
}
