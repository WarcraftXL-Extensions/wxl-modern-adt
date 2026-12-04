// SPDX-License-Identifier: GPL-3.0-or-later
// A terrain render chunk with no buffers of its own (CMapRenderChunk +0x8C, its CMapChunkBuf) is drawn through the device's
// stream buffers: CMapRenderChunk::RenderSetup (0x007D04A0) calls UseStreamingBufs (0x007D0420), which takes stream
// buffers (CGxDevice::BufStream) and makes the chunk's vertices and indices again in them at every draw
// (RenderPrepBufs 0x007D02C0: BufLock, CMapChunk::CreateVertices / CreateIndices, BufUnlock). The device's stream buffers
// are the driver's memory (write-combined, uncached): the particles built in such a buffer cost 1.3 to 1.8 us a particle,
// 0.3 once built in ordinary memory (wxl-modern-m2 ParticleScratch, 2026-11-07). The log counts each minute the chunk draws,
// those streamed and their time ("terrain buffers"). TerrainStreamScratch: inside UseStreamingBufs only, a lock of the
// device (CGxDeviceD3d::BufLock 0x0068FCE0) hands back a scratch of ordinary memory, copied whole (CGxBuf::m_size) into the
// device's buffer at its unlock (BufUnlock 0x0068FAE0), before the next link's unlock: the same bytes reach the device.
// Off at start (the default): nothing hooked, nothing measured; on at start: followed live after.

#pragma once

namespace wxl_modern_adt::draw::streamscratch
{
    /// The four links attached only when TerrainStreamScratch is on at start; off, none (told once).
    bool Install(bool on);
    void Configure(bool on);
}
