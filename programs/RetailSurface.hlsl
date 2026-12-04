// SPDX-License-Identifier: GPL-3.0-or-later
// The newer client's surface liquids drawn in place of the client's magma programs (vsLiquidMagma / psLiquidMagma),
// which draw them today: KIND 0 procfel (LiquidMaterial 13: fel, tar, toxic sludge, black blood), KIND 1 procswamp
// (LiquidMaterial 14: swamp water). Every formula is the one of src/water/SurfaceModel.hpp, which names the lines of the
// disassembly (asm/pixel/procfel/001.asm, asm/pixel/procswamp/001.asm, asm/vertex/procfel/000.asm).
//
// Built once a permutation: VERTEX 1 for the vertex program, else the pixel program of KIND.
//
// Vertex rows, the client's (vsLiquidMagma, read from its vs_3_0 code; the lighting rows as the water's, published by the
// same CM2 lighting call): c0-c3 projection, c4 fog, c5-c8 world to view, c33 the sun's direction (view space, towards the
// ground), c34 ambient, c35 diffuse. The vertex: position, colour, the liquid's own texture coordinates.
// Vertex rows, ours (water/RetailWater.cpp): c46-c48 three layers' 2x2 matrices, c49 xy / zw and c50 xy their offsets.
// Pixel rows: c4 the fog colour (the client's); ours from c8. Samplers (clear of s0, which the client's Draw binds): KIND 0: s4 deep, s5 shallow, s6 the glow (Texture[2]),
// s7 the animation's normal map (Texture[5], frame 1); KIND 1: s4 shallow, s5 mid, s6 deep; both: s12 the scene's colour,
// s13 its depth.

#if VERTEX

float4 Projection[4] : register(c0);
float4 FogRow : register(c4);
float4 WorldView[4] : register(c5);
float4 ClientU : register(c9);
float4 ClientV : register(c10);
float4 ClientOffset : register(c12);
float4 SunDirection : register(c33);
float4 Ambient : register(c34);
float4 Diffuse : register(c35);
float4 Layer[3] : register(c46);
float4 Offset01 : register(c49);
float4 Offset2 : register(c50);
float4 Mode : register(c51);   // x 1: the liquid's coordinates moved by the client's own drift (procswamp)

struct VertexIn
{
    float3 position : POSITION;
    float4 color : COLOR0;
    float2 uv : TEXCOORD0;
};

struct VertexOut
{
    float4 position : POSITION;
    float4 ambient : COLOR0;
    float4 diffuse : COLOR1;
    float4 uv01 : TEXCOORD0;   // procfel o2: layers 0 and 1
    float4 uv2 : TEXCOORD1;    // procfel o4: layer 2, two taps
    float4 anim : TEXCOORD2;   // procfel o3: the animation's coordinates
    float4 view : TEXCOORD3;   // xyz view position, w the client's fog factor
    float4 clip : TEXCOORD4;   // zw the clip position's
    float4 up : TEXCOORD5;     // world z in view space
    float4 sun : TEXCOORD6;    // the direction towards the sun, in world axes (procfel's cb1[0])
};

float2 Apply(float4 m, float2 uv) { return float2(dot(m.xy, uv), dot(m.zw, uv)); }

VertexOut main(VertexIn i)
{
    VertexOut o;
    float4 world = float4(i.position, 1.0);
    float4 view = WorldView[0] * world.x + WorldView[1] * world.y + WorldView[2] * world.z + WorldView[3];
    o.position = Projection[0] * view.x + Projection[1] * view.y + Projection[2] * view.z + Projection[3] * view.w;
    o.clip = float4(0.0, 0.0, o.position.zw);
    o.view = float4(view.xyz, min(pow(max(view.z * FogRow.x + FogRow.y, 0.0), FogRow.z), 1.0));
    // procfel vertex 000.asm l.51-65: each layer an affine transform of the liquid's own coordinates.
    o.uv01 = float4(Apply(Layer[0], i.uv) + Offset01.xy, Apply(Layer[1], i.uv) + Offset01.zw);
    float2 l2 = Apply(Layer[2], i.uv);
    o.uv2 = float4(l2 + Offset2.xy, -l2 - Offset2.xy);
    // procswamp vertex 000.asm l.92-100: its three layers are three affine transforms of the liquid's coordinates, made by the
    // CPU. Not confirmed: the shallow layer moves with the client's own drift (vsLiquidMagma's c9, c10, c12: the extension's swamp
    // numbers, 0.02 and 0.01), the mid one against it, the deep one stays.
    float2 drift = ClientU.xy * i.uv.x + ClientV.xy * i.uv.y + ClientOffset.xy;
    if (Mode.x > 0.5)
    {
        o.uv01 = float4(drift, 2.0 * i.uv - drift);
        o.uv2 = float4(i.uv, i.uv);
    }
    o.anim = float4(i.uv, 0.0, 0.0);
    o.up = float4(WorldView[2].xyz, 0.0);
    float3 toSun = -SunDirection.xyz;
    o.sun = float4(dot(toSun, WorldView[0].xyz), dot(toSun, WorldView[1].xyz), dot(toSun, WorldView[2].xyz), 0.0);
    o.ambient = float4(Ambient.xyz, 1.0);
    o.diffuse = float4(Diffuse.xyz, 1.0);
    return o;
}

#else

float4 FogColour : register(c4);
float4 Fel : register(c8);        // x cb1[12].x emissive share, y cb1[12].w distortion, z cb1[13].z glow, w depth scale (yards)
float4 Swamp : register(c9);      // cb1[27]: the depths where shallow, mid and deep meet
float4 SwampRow : register(c10);  // x cb1[41].w emissive, y cb1[32].x opacity, w depth scale (yards)
float4 DepthRow : register(c11);  // zMin, 1 / (zMax - zMin), projA, projB
float4 Screen : register(c12);    // 1 / width, 1 / height

sampler2D Texture0 : register(s4);
sampler2D Texture1 : register(s5);
sampler2D Texture2 : register(s6);
#if KIND == 0
sampler2D Anim : register(s7);
#endif
sampler2D SceneColour : register(s12);
sampler2D SceneDepth : register(s13);

struct PixelIn
{
    float4 ambient : COLOR0;
    float4 diffuse : COLOR1;
    float4 uv01 : TEXCOORD0;
    float4 uv2 : TEXCOORD1;
    float4 anim : TEXCOORD2;
    float4 view : TEXCOORD3;
    float4 clip : TEXCOORD4;
    float4 up : TEXCOORD5;
    float4 sun : TEXCOORD6;
    float2 pixel : VPOS;
};

float Linear(float raw)
{
    float d = (raw - DepthRow.x) * DepthRow.y;
    return DepthRow.z / (d - DepthRow.w);
}

float4 main(PixelIn i) : COLOR0
{
    float2 uv = (i.pixel + 0.5) * Screen.xy;
    float surface = DepthRow.z / (i.clip.z / i.clip.w - DepthRow.w);
    float thick = Linear(tex2D(SceneDepth, uv).r) - surface;
    float dist = length(i.view.xyz);
    float3 V = i.view.xyz / dist;
    float vertical = thick > 0.0 ? thick * (dist / abs(i.view.z)) * abs(dot(V, normalize(i.up.xyz))) : 0.0;
    float3 col;
#if KIND == 0
    float d = saturate(vertical / Fel.w);   // stands for v5.y, the vertex's depth coordinate (not confirmed)
    // procfel 001.asm l.2-18: the animation's normal (one frame: the frame blend cb1[13].x is 0), z rebuilt, * 2 - 1,
    // flattened toward up where shallow (cb1[13].y: 1, not confirmed).
    float2 a = tex2D(Anim, i.anim.xy).xy;
    float3 n = float3(a, sqrt(max(1.0 - dot(a, a), 0.0))) * 2.0 - 1.0;
    n = lerp(n, float3(0.0, 0.0, 1.0), 1.0 - d);
    // l.19-30: the deep and shallow layers pushed by the normal, blended by the depth (cb1[12].z: 1, not confirmed, saturated).
    float2 push = Fel.y * n.xy;
    float3 deep = tex2D(Texture0, i.uv01.xy + push).rgb;
    float3 shallow = tex2D(Texture1, i.uv01.zw + push).rgb;
    col = lerp(deep, shallow, saturate(1.0 - d));
    // l.39-44: lit by the sun on the normal, toward unlit by the emissive share.
    float3 light = i.ambient.rgb + i.diffuse.rgb * saturate(dot(i.sun.xyz, n));
    col = lerp(col * light, col, Fel.x);
    // l.22-24, l.45-48: the glow, two taps of Texture[2], weighed by their alphas and the depth.
    float4 g0 = tex2D(Texture2, i.uv2.xy + push);
    float4 g1 = tex2D(Texture2, i.uv2.zw + push);
    col += (g1.rgb + g0.rgb) * g0.a * g1.a * (d * Fel.z);
    float alpha = 1.0;
#else
    float d = vertical / SwampRow.w;        // stands for v5.y: the MH2O depth byte (yards / 255), not confirmed
    // procswamp 001.asm l.22-37: shallow, mid and deep by three smoothsteps of the depth.
    float4 t9 = tex2D(Texture0, i.uv01.xy);
    float4 t10 = tex2D(Texture1, i.uv01.zw);
    float4 t11 = tex2D(Texture2, i.uv2.xy);
    float3 s = saturate((d - Swamp.xzy) / (Swamp.ywz - Swamp.xzy));
    s = s * s * (3.0 - 2.0 * s);
    float4 c = lerp(lerp(t9, t10, s.x), lerp(t10, t11, s.y), s.z);
    // l.38-50: ambient + diffuse * the sun's height, plus the emissive share; l.63-64 the opacity.
    float3 light = i.ambient.rgb + i.diffuse.rgb * saturate(i.sun.z);
    col = c.rgb * light + c.rgb * SwampRow.x;
    float alpha = max(c.a, 0.35) * SwampRow.y;
    // The client draws this liquid opaque: the opacity is laid over the scene's colour here (not retail's own blend).
    col = lerp(tex2D(SceneColour, uv).rgb, col, saturate(alpha));
#endif
    // The client's fog (psLiquidMagma: mad oC0.xyz, fog, colour - c4, c4).
    col = lerp(FogColour.rgb, col, i.view.w);
    return float4(col, 1.0);
}

#endif
