// SPDX-License-Identifier: GPL-3.0-or-later
// The newer client's fog volumes (liquids of LiquidMaterial 10, its "visual only" material): their surface drawn by a port
// of the liquid fog program with the scene's depth and the height fog, asm/pixel/liquidfog/004.asm (vertex: asm/vertex/
// liquidfog/000.asm) of the disassembled liquid fog programs; src/fog/RetailFogModel.cpp holds the same formulas for the tests. The
// opacity is that of the fog between the surface and what the scene holds behind it; blended SRCALPHA / INVSRCALPHA, depth
// tested, not written. Compiled to vs_3_0 and ps_3_0.
//
// Vertex rows: c0-c2 the rows from world axes to view space (the client's view matrix), c3-c6 its projection (as handed to
// Direct3D 9), c7 and c8 the noise layers' 2x2 matrices (m00, m01, m10, m11), c9 their offsets (A.xy, B.xy).
// Pixel rows: c0-c13 the fog record; c14 the scene's depth range and projection (zMin, 1 / (zMax - zMin), projA, projB);
// c15 (1 / width, 1 / height); c16 the colour (cb1[18].xyz * cb1[18].w); c17 (density cb1[17].y, distance factor
// exp(-cb1[16].z cb1[17].x)). Samplers: 0 the noise (Texture[0], density.blp, wrapped), 1 the scene's depth (point).

#if VERTEX

float4 ToView[3] : register(c0);
row_major float4x4 Projection : register(c3);
float4 LayerA : register(c7);
float4 LayerB : register(c8);
float4 LayerOffset : register(c9);

struct VsIn
{
    float3 rel : POSITION;    // the vertex minus the camera, world axes
    float2 grid : TEXCOORD0;  // its place in liquid cells
};

struct VsOut
{
    float4 position : POSITION;
    float4 rel : TEXCOORD0;   // xyz rel, w the view depth
    float4 uv : TEXCOORD1;    // the two noise layers
};

VsOut main(VsIn i)
{
    VsOut o;
    float3 view = i.rel.x * ToView[0].xyz + i.rel.y * ToView[1].xyz + i.rel.z * ToView[2].xyz;
    o.position = mul(float4(view, 1.0), Projection);
    o.rel = float4(i.rel, view.z);
    // liquidfog vertex 000.asm: layer A from the grid position, layer B from it plus a half cell, each through a 2x2
    // matrix and an offset the CPU builds (cb1[17..32]); here one matrix and offset each (their columns are not confirmed).
    o.uv.xy = float2(dot(i.grid, LayerA.xy), dot(i.grid, LayerA.zw)) + LayerOffset.xy;
    float2 g = i.grid + 0.5;
    o.uv.zw = float2(dot(g, LayerB.xy), dot(g, LayerB.zw)) + LayerOffset.zw;
    return o;
}

#else

#include "RetailFog.hlsli"

float4 DepthRange : register(c14);
float4 Size : register(c15);
float4 Colour : register(c16);
float4 Volume : register(c17);

sampler2D Noise : register(s0);
sampler2D Depth : register(s1);

struct PsIn
{
    float4 rel : TEXCOORD0;
    float4 uv : TEXCOORD1;
};

float4 main(PsIn i, float2 vpos : VPOS) : COLOR0
{
    // 004.asm l.40-41, l.54: the noise of the two layers' alpha.
    float a = tex2D(Noise, i.uv.xy).a;
    float b = tex2D(Noise, i.uv.zw).a;
    float n = saturate(a * b + b);
    // l.42-49: the scene's view depth behind the surface (wxl.scene's INTZ, linearised), less the surface's.
    float raw = tex2D(Depth, (vpos + 0.5) * Size.xy).r;
    float d = (raw - DepthRange.x) * DepthRange.y;
    float scene = d < 0.99999 ? DepthRange.z / (d - DepthRange.w) : 1.0e6;
    float thick = scene - i.rel.w;
    // l.50-53, l.56-70: along the unit ray, the distance factor, held under 2n looking up through the surface.
    float3 dir = normalize(i.rel.xyz);
    float len = abs(thick) * Volume.y;
    float x = dir.z * thick > 0.01 ? min(n + n, len) : len;
    float alpha = 1.0 - min(exp(-x * n * Volume.x), 1.0);
    // l.71 and the height fog (as liquidfog/000.asm l.198-200 with this colour as the surface).
    float3 colour = RetailFogApply(i.rel.xyz, Colour.rgb);
    return float4(colour, alpha);
}

#endif
