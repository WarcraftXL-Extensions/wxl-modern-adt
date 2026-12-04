// SPDX-License-Identifier: GPL-3.0-or-later
// A blend mesh (MBMH/MBNV/MBMI, drawn by its chunks' MCBB batches): the linked map object's DiffuseTerrain material faded
// into the terrain under it by the vertex's first colour's alpha, lit, shadowed and fogged as that terrain.
// A reconstruction: no newer client's program for it could be read.
//
// Built once a permutation: VERTEX 1 for the vertex program, else the pixel program; LAYERS (1 to 4) the
// chunk's layers, BIG summed alphas, ENV layer 0 a cube map, HEIGHT the height blend; S_* the samplers.
//
// Vertex rows: the terrain's (c0-c3 world to view, c4-c7 projection, c8-c10 view transposed, c12 fog, c13+k / c18+k
// layer k's coordinates, c23 the chunk's corner, c24 sun direction, c25 ambient, c26 diffuse); ours: c49-c52 the map
// object's placement matrix (rows), c53.x 1 when the first colour shades the mesh, c54/c55 the alpha texture's
// coordinates (scale, offset). Pixel rows: c2 the fog colour; c16-c20 the height blend's (as the terrain programs).

#if VERTEX

float4 WorldView[4] : register(c0);
float4 Projection[4] : register(c4);
float4 ViewTransposed[3] : register(c8);
float4 FogRow : register(c12);
float4 TexOffset[4] : register(c13);
float4 TexScale[4] : register(c18);
float4 ChunkCorner : register(c23);
float4 SunDirection : register(c24);
float4 Ambient : register(c25);
float4 Diffuse : register(c26);
float4 Placement[4] : register(c49);
float4 Shade : register(c53);
float4 AlphaScale : register(c54);
float4 AlphaOffset : register(c55);

struct VertexIn
{
    float3 position : POSITION;
    float3 normal : NORMAL;
    float4 color : COLOR0;
    float2 uv : TEXCOORD0;
};

struct VertexOut
{
    float4 position : POSITION;
    float4 diffuse : COLOR0;
    float2 uv : TEXCOORD0;
    float4 layers01 : TEXCOORD1;
    float4 layers23 : TEXCOORD2;
    float2 alphaCoords : TEXCOORD3;
    float3 reflection : TEXCOORD4;
    float fog : FOG;
};

/// The terrain's layer coordinates of a world position: (y, x) from the chunk's corner, by the layer's rows.
float2 LayerCoords(float3 world, float4 scale, float4 offset)
{
    float2 d = world.yx - ChunkCorner.yx;
    return d * scale.yx + offset.yx;
}

VertexOut main(VertexIn i)
{
    VertexOut o;
    float3 world = i.position.x * Placement[0].xyz + i.position.y * Placement[1].xyz + i.position.z * Placement[2].xyz +
                   Placement[3].xyz;
    float3 normal = normalize(i.normal.x * Placement[0].xyz + i.normal.y * Placement[1].xyz + i.normal.z * Placement[2].xyz);
    float4 view = WorldView[0] * world.x + WorldView[1] * world.y + WorldView[2] * world.z + WorldView[3];
    o.position = Projection[0] * view.x + Projection[1] * view.y + Projection[2] * view.z + Projection[3] * view.w;

    // The terrain's fog and light, from the mesh's own normal (in view space, as the terrain's).
    o.fog = min(pow(max(view.z * FogRow.x + FogRow.y, 0.0), FogRow.z), 1.0);
    float3 n = WorldView[0].xyz * normal.x + WorldView[1].xyz * normal.y + WorldView[2].xyz * normal.z;
    float light = saturate(dot(SunDirection.xyz, n));
    float3 shade = Shade.x > 0 ? i.color.xyz : float3(0.5, 0.5, 0.5);
    o.diffuse = float4(min(Ambient.xyz + Diffuse.xyz * light, 1.0) * shade, i.color.w);

    o.uv = i.uv;
    o.layers01 = float4(LayerCoords(world, TexScale[0], TexOffset[0]), LayerCoords(world, TexScale[1], TexOffset[1]));
    o.layers23 = float4(LayerCoords(world, TexScale[2], TexOffset[2]), LayerCoords(world, TexScale[3], TexOffset[3]));
    o.alphaCoords = LayerCoords(world, AlphaScale, AlphaOffset);

    // A cube-mapped ground layer: the view's reflection, in the world's axes, as the terrain's vertex program makes it.
    float3 r = view.xyz - n * (2.0 * dot(view.xyz, n));
    o.reflection = r.x * ViewTransposed[0].xzy + r.y * ViewTransposed[1].xzy + r.z * ViewTransposed[2].xzy;
    return o;
}

#else

#define SUMMED BIG

float4 FogColor : register(c2);
float4 HeightOn : register(c16);
float4 HeightScale0 : register(c17);
float4 HeightOffset0 : register(c19);

#define SAMPLER(name, slot) sampler2D name : register(s##slot);
#define XSAMPLER(name, slot) SAMPLER(name, slot)
#if ENV
samplerCUBE L0 : register(s0);
#else
XSAMPLER(L0, S_L0)
#endif
#ifdef S_L1
XSAMPLER(L1, S_L1)
#endif
#ifdef S_L2
XSAMPLER(L2, S_L2)
#endif
#ifdef S_L3
XSAMPLER(L3, S_L3)
#endif
XSAMPLER(Blend, S_BLEND)
#ifdef S_H0
XSAMPLER(H0, S_H0)
#endif
#ifdef S_H1
XSAMPLER(H1, S_H1)
#endif
#ifdef S_H2
XSAMPLER(H2, S_H2)
#endif
#ifdef S_H3
XSAMPLER(H3, S_H3)
#endif
XSAMPLER(Material, S_MATERIAL)

struct PixelIn
{
    float4 diffuse : COLOR0;
    float2 uv : TEXCOORD0;
    float4 layers01 : TEXCOORD1;
    float4 layers23 : TEXCOORD2;
    float2 alphaCoords : TEXCOORD3;
    float3 reflection : TEXCOORD4;
    float fog : FOG;
};

float Max4(float4 v) { return max(max(v.x, v.y), max(v.z, v.w)); }

#define HAS_LAYERS float4(1.0, LAYERS > 1, LAYERS > 2, LAYERS > 3)

float4 main(PixelIn i) : COLOR0
{
    float4 alphas = tex2D(Blend, i.alphaCoords);

    // The terrain under the mesh, mixed as its chunk mixes it (the client's weights, or the height blend's).
#if SUMMED
    float4 w = float4(1.0 - saturate(dot(alphas.xyz, 1.0)), alphas.xyz) * HAS_LAYERS;
#else
    float a1 = LAYERS > 1 ? alphas.x : 0.0, a2 = LAYERS > 2 ? alphas.y : 0.0, a3 = LAYERS > 3 ? alphas.z : 0.0;
    float4 w = float4((1.0 - a1) * (1.0 - a2) * (1.0 - a3), a1 * (1.0 - a2) * (1.0 - a3), a2 * (1.0 - a3), a3);
#endif
#if HEIGHT
    float4 h = float4(0, 0, 0, 0);
#ifdef S_H0
    h.x = tex2D(H0, i.layers01.xy).w;
#endif
#ifdef S_H1
    h.y = tex2D(H1, i.layers01.zw).w;
#endif
#ifdef S_H2
    h.z = tex2D(H2, i.layers23.xy).w;
#endif
#ifdef S_H3
    h.w = tex2D(H3, i.layers23.zw).w;
#endif
    float4 p = w * (h * HeightScale0 + HeightOffset0) * HAS_LAYERS;
    float top = max(0.0, Max4(p));
    p = p * (1.0 - saturate(top - p));
    float4 shares = p / max(dot(p, 1.0), 1.0e-6);
    if (HeightOn.x > 0)
        w = shares;
#endif

#if ENV
    float4 ground = texCUBE(L0, i.reflection) * w.x;
#else
    float4 ground = tex2D(L0, i.layers01.xy) * w.x;
#endif
#ifdef S_L1
    ground += tex2D(L1, i.layers01.zw) * w.y;
#endif
#ifdef S_L2
    ground += tex2D(L2, i.layers23.xy) * w.z;
#endif
#ifdef S_L3
    ground += tex2D(L3, i.layers23.zw) * w.w;
#endif

    // The map object's material faded in by the first colour's alpha (0 on the mesh's open edge: the terrain's).
    float4 material = tex2D(Material, i.uv);
    float3 albedo = lerp(ground.xyz, material.xyz, i.diffuse.w);

    // Lit, shadowed (the chunk's own shadow) and fogged as the terrain.
    float shadow = alphas.w;
    float3 color = albedo * (shadow * 0.3 + 0.7) * i.diffuse.xyz * 2.0;
    return float4(lerp(FogColor.xyz, color, i.fog), 1.0);
}

#endif
