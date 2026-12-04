// SPDX-License-Identifier: GPL-3.0-or-later
// TerrainStats: where the processor time of the terrain's single pass goes, one frame in eight, logged once a minute
// ("terrain stats"). Nothing drawn changes.
//
// CWorldScene::RenderChunksSinglePass (0x007989C0) timed whole; each chunk's CMapRenderChunk::RenderSetup (0x007D04A0) and
// RenderSinglePassVertexPixelShader (0x007D2D70) outermost (every extension's detour inside) and innermost (the client's
// alone), and at their innermost: AllocLayerTextures (0x007BA050), Liquid::BuildCM2Lighting (0x00790440),
// CM2Scene::SelectLights (0x0081E400, also outermost: the map lights' selection there), CMapRenderChunk::SelectLights
// (0x007B7BD0), CM2Lighting::SetupGxLights (0x008353D0) and SetupGxFog (0x00835750), CMapRenderChunk::SetVertexShader
// (0x007D0050, outermost and innermost: TerrainLightsVertex in between), the device's draw (CGxDeviceD3d::Draw 0x006A3620),
// its constants' flush (0x006A9FE0) and render states' sync (CGxDevice::IRsSync 0x00685B50). The time read with rdtsc, its
// rate measured against QueryPerformanceCounter over the minute. Its links run on every frame (a jump and a test); off
// (TerrainStats at start) none is attached.

#pragma once

namespace wxl_modern_adt::draw::terrainstats
{
    bool Install(bool on);
    void NewFrame();
}
