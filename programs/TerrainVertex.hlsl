// SPDX-License-Identifier: GPL-3.0-or-later
// The terrain's vertex program with every map light reaching its chunk (MapLightTerrainVS), in place of the client's
// Shaders\Vertex\vs_3_0\Terrain.bls (128 permutations, 64 * point lights + 16 * (layers - 1) + 8 * specular + 4 * vertex
// colour + 2 * env + shadow, CMapRenderChunk::GetVertexShader 0x0079E470) and its 3 point lights (c28-c36).
//
// The client's program read back (d3dcompiler disassembly of each permutation, tests/ProgramsTest.cpp runs both): position
// c0-c3 world to view, c4-c7 projection; fog min(pow(max(z * c12.x + c12.y, 0), c12.z), 1); coordinate k (layers, then the
// alpha texture's) ((v.yx - c23.yx) * c(18 + k).yx + c(13 + k).yx), coordinate 0 a cube map's reflection with env (rows
// c8-c10, swizzled xzy); without a shadow map coordinate k in TEXCOORDk.xy, with one coordinate 0 in TEXCOORD0, k odd in
// TEXCOORD((k + 1) / 2).xy, k even in its .wz, the view position in TEXCOORD3.xyz, the cascades' rows c37-c48 in TEXCOORD4-6;
// diffuse min(c25 + c26 * sat(c24 . n) + lights, 1) times the vertex colour (or 0.5), alpha 1; specular pow(max(h . n, 0),
// c27.w) * c27 (alpha 1), or 0 without; a point light (camera-relative position by the rows c0-c2 alone)
// colour * sat(L . n) / (c + l d + q d^2).
//
// Ours: the same, the map's lights from c50 on, four rows each as wxl.maplight gives them (wxl/abi/MapLight.h: position
// camera-relative and 4 / attenuationEnd, colour and a spot's inner cosine, c l q, a spot's direction and outer cosine,
// zero for a point), their count in c49.x; each light also faded to 0 over the last quarter of its reach as the volumetric
// fog fades it (fog/VolumeLightGrid.cpp LampLevel: 1 - smoothstep from 0.75 to 1 of attenuationEnd; a value chosen by the fog,
// not confirmed), w 0 leaves a light whole (the client's), and a spot by its cone (smoothstep from its outer cosine to its
// inner one). Built once a permutation (TerrainLightsVertex): LAYERS 1 to 4, SPEC, VCOL, ENV,
// SHADOW 0/1 from the permutation (the client's index without its point lights bit).

#define MAX_LIGHTS 48

float4 WorldView[4] : register(c0);
float4 Projection[4] : register(c4);
float4 ViewTransposed[3] : register(c8);
float4 FogRow : register(c12);
float4 TexOffset[5] : register(c13);
float4 TexScale[5] : register(c18);
float4 ChunkCorner : register(c23);
float4 SunDirection : register(c24);
float4 Ambient : register(c25);
float4 Diffuse : register(c26);
float4 Specular : register(c27);
float4 Cascade[12] : register(c37);
float4 LightCount : register(c49);
float4 Lights[4 * MAX_LIGHTS] : register(c50);

struct VertexIn
{
    float3 position : POSITION;
    float3 normal : NORMAL;
#if VCOL
    float4 color : COLOR0;
#endif
};

struct VertexOut
{
    float4 position : POSITION;
    float4 diffuse : COLOR0;
    float4 specular : COLOR1;
#if ENV
    float3 t0 : TEXCOORD0;
#else
    float2 t0 : TEXCOORD0;
#endif
#if SHADOW
#if LAYERS >= 2
    float4 t1 : TEXCOORD1;
#else
    float2 t1 : TEXCOORD1;
#endif
#if LAYERS == 3
    float2 t2 : TEXCOORD2;
#elif LAYERS == 4
    float4 t2 : TEXCOORD2;
#endif
    float3 t3 : TEXCOORD3;
    float4 t4 : TEXCOORD4;
    float4 t5 : TEXCOORD5;
    float4 t6 : TEXCOORD6;
#else
    float2 t1 : TEXCOORD1;
#if LAYERS >= 2
    float2 t2 : TEXCOORD2;
#endif
#if LAYERS >= 3
    float2 t3 : TEXCOORD3;
#endif
#if LAYERS >= 4
    float2 t4 : TEXCOORD4;
#endif
#endif
    float fog : FOG;
};

/// Coordinate k: (y, x) from the chunk's corner by its rows.
float2 Coord(float3 v, int k)
{
    float2 d = v.yx - ChunkCorner.yx;
    return d * TexScale[k].yx + TexOffset[k].yx;
}

VertexOut main(VertexIn i)
{
    VertexOut o;
    float4 view = WorldView[0] * i.position.x + WorldView[1] * i.position.y + WorldView[2] * i.position.z + WorldView[3];
    o.position = Projection[0] * view.x + Projection[1] * view.y + Projection[2] * view.z + Projection[3] * view.w;
    float3 n = WorldView[0].xyz * i.normal.x + WorldView[1].xyz * i.normal.y + WorldView[2].xyz * i.normal.z;

    o.fog = min(pow(max(view.z * FogRow.x + FogRow.y, 0.0), FogRow.z), 1.0);

#if ENV
    float3 r = view.xyz - n * (2.0 * dot(view.xyz, n));
    o.t0 = r.x * ViewTransposed[0].xzy + r.y * ViewTransposed[1].xzy + r.z * ViewTransposed[2].xzy;
#else
    o.t0 = Coord(i.position, 0);
#endif
#if SHADOW
#if LAYERS >= 2
    o.t1 = float4(Coord(i.position, 1), Coord(i.position, 2).yx);
#else
    o.t1 = Coord(i.position, 1);
#endif
#if LAYERS == 3
    o.t2 = Coord(i.position, 3);
#elif LAYERS == 4
    o.t2 = float4(Coord(i.position, 3), Coord(i.position, 4).yx);
#endif
    o.t3 = view.xyz;
    o.t4 = float4(dot(view, Cascade[0]), dot(view, Cascade[1]), dot(view, Cascade[2]), dot(view, Cascade[9]));
    o.t5 = float4(dot(view, Cascade[3]), dot(view, Cascade[4]), dot(view, Cascade[5]), dot(view, Cascade[10]));
    o.t6 = float4(dot(view, Cascade[6]), dot(view, Cascade[7]), dot(view, Cascade[8]), dot(view, Cascade[11]));
#else
    o.t1 = Coord(i.position, 1);
#if LAYERS >= 2
    o.t2 = Coord(i.position, 2);
#endif
#if LAYERS >= 3
    o.t3 = Coord(i.position, 3);
#endif
#if LAYERS >= 4
    o.t4 = Coord(i.position, 4);
#endif
#endif

#if SPEC
    float3 h = normalize(SunDirection.xyz - view.xyz * rsqrt(dot(view.xyz, view.xyz)));
    o.specular = float4(pow(max(dot(h, n), 0.0), Specular.w) * Specular.xyz, 1.0);
#else
    o.specular = float4(0, 0, 0, 0);
#endif

    float3 lit = Diffuse.xyz * saturate(dot(SunDirection.xyz, n)) + Ambient.xyz;
    [loop] for (int k = 0; k < MAX_LIGHTS; ++k) {
        if (k >= LightCount.x)
            break;
        float4 at = Lights[4 * k];
        float4 colour = Lights[4 * k + 1];
        float4 terms = Lights[4 * k + 2];
        float4 spot = Lights[4 * k + 3];
        float3 p = WorldView[0].xyz * at.x + WorldView[1].xyz * at.y + WorldView[2].xyz * at.z;
        float3 l = p - view.xyz;
        float inv = rsqrt(dot(l, l));
        float d = 1.0 / inv;
        float x = saturate(d * at.w - 3.0);
        float window = 1.0 - x * x * (3.0 - 2.0 * x);
        [branch] if (dot(spot.xyz, spot.xyz) > 0.0) {
            float3 dir = WorldView[0].xyz * spot.x + WorldView[1].xyz * spot.y + WorldView[2].xyz * spot.z;
            window *= smoothstep(spot.w, colour.w, dot(-l * inv, normalize(dir)));
        }
        lit += colour.xyz * (saturate(dot(l * inv, n)) * window / (terms.x + terms.y * d + terms.z * d * d));
    }
#if VCOL
    o.diffuse = float4(min(lit, 1.0) * i.color.xyz, 1.0);
#else
    o.diffuse = float4(min(lit, 1.0) * 0.5, 1.0);
#endif
    return o;
}
