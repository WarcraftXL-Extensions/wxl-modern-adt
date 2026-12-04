// SPDX-License-Identifier: GPL-3.0-or-later
// The terrain's pixel programs (ps_3_0): the client's single-pass families with retail's height blend.
//
// Built once a permutation, which defines:
//   LAYERS        the client's layers in the draw's vertex program (1 to 4): where its coordinates are
//   BIG           1 when the alphas are summed (big alpha), 0 when each layer lies over the ones below
//   ENV           1 when layer 0 is a cube map (its coordinates a reflection)
//   UNLIT         1 when layers may be unlit (row c1 says which)
//   SHADOW        0 none (Terrain1), 1 Terrain2, 2 Terrain2_pcf, 3 Terrain3, 4 Terrain3_pcf; MODE 1 to 3
//   TOTAL         0 for the client's own layers; 5 to 8 for a chunk with more (big alpha), drawn in parts
//   FIRST, COUNT  with TOTAL: the layers this draw carries (FIRST 0 is the opaque draw, the others are added)
//   S_L0..S_L7, S_BLEND, S_EXTRA, S_H0..S_H7: the samplers of the layers drawn, the alphas, the heights
// Rows: c1 the client's unlit mask, c2 the fog colour, c3 to c10 the shadow taps' offsets; ours from c16 (below).

#define HAS_SHADOW_MAP (SHADOW != 0)
#define PCF (SHADOW == 2 || SHADOW == 4)
#define CASCADES ((SHADOW == 3 || SHADOW == 4) && MODE >= 2)
#define PARTS (TOTAL != 0)
#define SUMMED (BIG || PARTS)
// The client's one-layer programs with cascades, one over the other, leave the alpha texture out.
#define READS_BLEND (PARTS || LAYERS > 1 || BIG || !CASCADES)

float4 UnlitMask : register(c1);
float4 FogColor : register(c2);
float4 Tap1 : register(c3);
float4 Tap2 : register(c4);
float4 Tap3 : register(c5);
float4 Tap4 : register(c6);
float4 Tap5 : register(c7);
float4 Tap6 : register(c8);
float4 Tap7 : register(c9);
float4 Tap8 : register(c10);

// x of c16 turns the height blend on; c17/c18 the layers' heightScale (0-3, 4-7), c19/c20 their heightOffset;
// c21 + k layer k's coordinates from the alpha texture's (u v scale, u v offset); c29/c30 the lit mask of a part.
float4 HeightOn : register(c16);
float4 HeightScale0 : register(c17);
float4 HeightScale1 : register(c18);
float4 HeightOffset0 : register(c19);
float4 HeightOffset1 : register(c20);
float4 FromAlpha4 : register(c25);
float4 FromAlpha5 : register(c26);
float4 FromAlpha6 : register(c27);
float4 FromAlpha7 : register(c28);
float4 LitMask0 : register(c29);
float4 LitMask1 : register(c30);

#define SAMPLER(name, slot) sampler2D name : register(s##slot);
#define XSAMPLER(name, slot) SAMPLER(name, slot)
#if ENV && defined(S_L0)
samplerCUBE L0 : register(s0);
#elif defined(S_L0)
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
#ifdef S_L4
XSAMPLER(L4, S_L4)
#endif
#ifdef S_L5
XSAMPLER(L5, S_L5)
#endif
#ifdef S_L6
XSAMPLER(L6, S_L6)
#endif
#ifdef S_L7
XSAMPLER(L7, S_L7)
#endif
#ifdef S_BLEND
XSAMPLER(Blend, S_BLEND)
#endif
#ifdef S_EXTRA
XSAMPLER(Extra, S_EXTRA)
#endif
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
#ifdef S_H4
XSAMPLER(H4, S_H4)
#endif
#ifdef S_H5
XSAMPLER(H5, S_H5)
#endif
#ifdef S_H6
XSAMPLER(H6, S_H6)
#endif
#ifdef S_H7
XSAMPLER(H7, S_H7)
#endif
#if HAS_SHADOW_MAP
sampler2D Shadow0 : register(s5);
#endif
#if CASCADES
sampler2D Shadow1 : register(s6);
sampler2D Shadow2 : register(s7);
sampler2D Shadow3 : register(s8);
#endif

// The vertex program's coordinates: index k (layers 0 to LAYERS - 1, then the alpha texture's). With a shadow map
// they go two to a register: k odd in t((k + 1) / 2).xy, k even in its .wz.
#define COORDS (READS_BLEND ? LAYERS : LAYERS - 1)

struct Input
{
    float4 diffuse : COLOR0;
    float4 specular : COLOR1;
    float4 t0 : TEXCOORD0;
#if HAS_SHADOW_MAP
#if COORDS >= 1
    float4 t1 : TEXCOORD1;
#endif
#if COORDS >= 3
    float4 t2 : TEXCOORD2;
#endif
    float4 t4 : TEXCOORD4;
#if CASCADES
    float4 t5 : TEXCOORD5;
    float4 t6 : TEXCOORD6;
#endif
#else
#if COORDS >= 1
    float4 t1 : TEXCOORD1;
#endif
#if COORDS >= 2
    float4 t2 : TEXCOORD2;
#endif
#if COORDS >= 3
    float4 t3 : TEXCOORD3;
#endif
#if COORDS >= 4
    float4 t4 : TEXCOORD4;
#endif
#endif
    float fog : FOG;
};

#define C0 i.t0.xy
#if HAS_SHADOW_MAP
#define C1 i.t1.xy
#define C2 i.t1.wz
#define C3 i.t2.xy
#define C4 i.t2.wz
#else
#define C1 i.t1.xy
#define C2 i.t2.xy
#define C3 i.t3.xy
#define C4 i.t4.xy
#endif
#if LAYERS == 1
#define ALPHA_COORDS C1
#elif LAYERS == 2
#define ALPHA_COORDS C2
#elif LAYERS == 3
#define ALPHA_COORDS C3
#else
#define ALPHA_COORDS C4
#endif

// Layer k's coordinates: the vertex program's for the client's layers, else from the alpha texture's.
#define LC0 C0
#if LAYERS > 1
#define LC1 C1
#endif
#if LAYERS > 2
#define LC2 C2
#endif
#if LAYERS > 3
#define LC3 C3
#endif
#define LC4 (ALPHA_COORDS * FromAlpha4.xy + FromAlpha4.zw)
#define LC5 (ALPHA_COORDS * FromAlpha5.xy + FromAlpha5.zw)
#define LC6 (ALPHA_COORDS * FromAlpha6.xy + FromAlpha6.zw)
#define LC7 (ALPHA_COORDS * FromAlpha7.xy + FromAlpha7.zw)

// --- shadows: the client's shadow map taps, cascades and fade, as its programs read them ---

#if HAS_SHADOW_MAP
/// One tap: lit (1) or not (0) against depth z; with PCF the hardware compares. The PCF read is built as the
/// client's: an explicit level-0 read of (u, v, z, 0) (the build of the permutation makes this projected read one).
float Tap(sampler2D s, float2 uv, float z)
{
#if PCF
    return tex2Dproj(s, float4(uv, z, 0)).x;
#else
    return tex2Dlod(s, float4(uv, 0, 0)).x - z >= 0 ? 1.0 : 0.0;
#endif
}

float Taps5(sampler2D s, float2 at, float z)
{
    float2 uv = at * 0.5 + 0.5;
    return Tap(s, uv, z) + Tap(s, uv + Tap1.xy, z) + Tap(s, uv + Tap3.xy, z) + Tap(s, uv + Tap5.xy, z) + Tap(s, uv + Tap7.xy, z);
}

float Taps9(sampler2D s, float2 at, float z)
{
    float2 uv = at * 0.5 + 0.5;
    return Tap(s, uv, z) + Tap(s, uv + Tap1.xy, z) + Tap(s, uv + Tap2.xy, z) + Tap(s, uv + Tap3.xy, z) + Tap(s, uv + Tap4.xy, z) +
           Tap(s, uv + Tap5.xy, z) + Tap(s, uv + Tap6.xy, z) + Tap(s, uv + Tap7.xy, z) + Tap(s, uv + Tap8.xy, z);
}

/// The near map's fade: 1 well inside it, 0 past its edge.
float Fade(float2 at) { return saturate(max(abs(at.x), abs(at.y)) * -3.44827580e+00 + 3.41379309e+00); }
#endif

#if CASCADES
/// The farther cascades: the first whose map holds the point, the last faded out at its edge.
float Far(float4 t4, float4 t5, float4 t6)
{
    if (max(abs(t5.x), abs(t5.y)) < 1.0)
        return Taps5(Shadow1, t5.xy, t5.z) * 0.2;
    if (max(abs(t6.x), abs(t6.y)) < 1.0)
        return Taps5(Shadow2, t6.xy, t6.z) * 0.2;
    float2 at = float2(t4.w, t5.w);
    float fade = saturate(max(abs(at.x), abs(at.y)) * -1.11111107e+01 + 1.10000000e+01);
    return fade * (Taps5(Shadow3, at, t6.w) * 0.2 - 1.0) + 1.0;
}
#endif

/// The shadow factor (1 lit): the chunk's own (the alpha texture's A) and the shadow maps'.
float ShadowOf(Input i, float baked)
{
#if !HAS_SHADOW_MAP
    return baked;
#elif CASCADES && MODE == 2
    float fade = Fade(i.t4.xy);
    float nearest = 1.0;
    if (fade > 0)
        nearest = fade * (Taps5(Shadow0, i.t4.xy, i.t4.z) * 0.2 - 1.0) + 1.0;
    return min(Far(i.t4, i.t5, i.t6), nearest);
#elif CASCADES
    if (Fade(i.t4.xy) > 0)
        return Taps9(Shadow0, i.t4.xy, i.t4.z) * 1.11111112e-01;
    return Far(i.t4, i.t5, i.t6);
#elif SHADOW == 3 || SHADOW == 4
    float fade = Fade(i.t4.xy);
    if (fade > 0)
        return min(fade * (Taps5(Shadow0, i.t4.xy, i.t4.z) * 0.2 - 1.0) + 1.0, baked);
    return baked;
#else
    return min(Fade(i.t4.xy) * (Taps5(Shadow0, i.t4.xy, i.t4.z) * 0.2 - 1.0) + 1.0, baked);
#endif
}

// --- the height blend (retail's: each share times the layer's height, those far below the highest cut, normalised) ---

float Max4(float4 v) { return max(max(v.x, v.y), max(v.z, v.w)); }

/// The layers a chunk has: 1 for each, 0 past them.
#define L_ALL (PARTS ? TOTAL : LAYERS)
#define HAS_LAYERS0 float4(1.0, L_ALL > 1, L_ALL > 2, L_ALL > 3)
#define HAS_LAYERS1 float4(L_ALL > 4, L_ALL > 5, L_ALL > 6, L_ALL > 7)

void HeightShares(inout float4 w0, inout float4 w1, float4 h0, float4 h1)
{
    float4 p0 = w0 * (h0 * HeightScale0 + HeightOffset0) * HAS_LAYERS0;
    float4 p1 = w1 * (h1 * HeightScale1 + HeightOffset1) * HAS_LAYERS1;
    float top = max(0.0, max(Max4(p0), Max4(p1)));
    p0 = p0 * (1.0 - saturate(top - p0));
    p1 = p1 * (1.0 - saturate(top - p1));
    float inv = 1.0 / max(dot(p0, 1.0) + dot(p1, 1.0), 1.0e-6);
    w0 = p0 * inv;
    w1 = p1 * inv;
}

float4 main(Input i) : COLOR0
{
#if READS_BLEND
    float4 alphas = tex2D(Blend, ALPHA_COORDS);
#else
    float4 alphas = float4(0, 0, 0, 1);
#endif
#ifdef S_EXTRA
    float4 extra = tex2D(Extra, ALPHA_COORDS);
#else
    float4 extra = float4(0, 0, 0, 0);
#endif

    // Each layer's share of the client's mix: summed, layer 0 the rest; one over the other, the lerps' products.
#if SUMMED
    float4 w0 = float4(1.0 - saturate(dot(alphas.xyz, 1.0) + dot(extra, 1.0)), alphas.xyz);
    float4 w1 = extra;
#else
    float a1 = LAYERS > 1 ? alphas.x : 0.0, a2 = LAYERS > 2 ? alphas.y : 0.0, a3 = LAYERS > 3 ? alphas.z : 0.0;
    float4 w0 = float4((1.0 - a1) * (1.0 - a2) * (1.0 - a3), a1 * (1.0 - a2) * (1.0 - a3), a2 * (1.0 - a3), a3);
    float4 w1 = float4(0, 0, 0, 0);
#endif

    // The heights of the chunk's layers (a cube-mapped layer 0 has none: its height scale is 0).
    float4 h0 = float4(0, 0, 0, 0), h1 = float4(0, 0, 0, 0);
#ifdef S_H0
    h0.x = tex2D(H0, LC0).w;
#endif
#ifdef S_H1
    h0.y = tex2D(H1, LC1).w;
#endif
#ifdef S_H2
    h0.z = tex2D(H2, LC2).w;
#endif
#ifdef S_H3
    h0.w = tex2D(H3, LC3).w;
#endif
#ifdef S_H4
    h1.x = tex2D(H4, LC4).w;
#endif
#ifdef S_H5
    h1.y = tex2D(H5, LC5).w;
#endif
#ifdef S_H6
    h1.z = tex2D(H6, LC6).w;
#endif
#ifdef S_H7
    h1.w = tex2D(H7, LC7).w;
#endif
    float4 s0 = w0, s1 = w1;
    HeightShares(s0, s1, h0, h1);
    if (HeightOn.x > 0) {
        w0 = s0;
        w1 = s1;
    }

    // The layers this draw carries, lit or not (by the client's mask, or ours past its layers), by their share.
    float3 lit2 = i.diffuse.xyz * 2.0;
#if PARTS
#define TEXEL(sampler, lc, w, mask) { float4 t = tex2D(sampler, lc); t.xyz = (mask) != 0 ? t.xyz * lit2 : t.xyz; mix += t * (w); }
#elif UNLIT
#define TEXEL(sampler, lc, w, mask) { float4 t = tex2D(sampler, lc); t.xyz = abs(mask) != 0 ? t.xyz * lit2 : t.xyz; mix += t * (w); }
#else
#define TEXEL(sampler, lc, w, mask) { mix += tex2D(sampler, lc) * (w); }
#endif
    float4 mix = float4(0, 0, 0, 0);
#if !SUMMED && !UNLIT
    // One over the other, as the client lerps them, unless the height blend shares them.
    float4 over = float4(0, 0, 0, 0);
#endif
#ifdef S_L0
#if ENV
    {
        float4 t = texCUBE(L0, i.t0.xyz);
#if PARTS
        t.xyz = LitMask0.x != 0 ? t.xyz * lit2 : t.xyz;
#elif UNLIT
        t.xyz = abs(UnlitMask.x) != 0 ? t.xyz * lit2 : t.xyz;
#endif
        mix += t * w0.x;
#if !SUMMED && !UNLIT
        over = t;
#endif
    }
#else
    TEXEL(L0, LC0, w0.x, PARTS ? LitMask0.x : UnlitMask.x)
#if !SUMMED && !UNLIT
    over = tex2D(L0, LC0);
#endif
#endif
#endif
#ifdef S_L1
    TEXEL(L1, LC1, w0.y, PARTS ? LitMask0.y : UnlitMask.y)
#if !SUMMED && !UNLIT
    over = lerp(over, tex2D(L1, LC1), alphas.x);
#endif
#endif
#ifdef S_L2
    TEXEL(L2, LC2, w0.z, PARTS ? LitMask0.z : UnlitMask.z)
#if !SUMMED && !UNLIT
    over = lerp(over, tex2D(L2, LC2), alphas.y);
#endif
#endif
#ifdef S_L3
    TEXEL(L3, LC3, w0.w, PARTS ? LitMask0.w : UnlitMask.w)
#if !SUMMED && !UNLIT
    over = lerp(over, tex2D(L3, LC3), alphas.z);
#endif
#endif
#ifdef S_L4
    TEXEL(L4, LC4, w1.x, LitMask1.x)
#endif
#ifdef S_L5
    TEXEL(L5, LC5, w1.y, LitMask1.y)
#endif
#ifdef S_L6
    TEXEL(L6, LC6, w1.z, LitMask1.z)
#endif
#ifdef S_L7
    TEXEL(L7, LC7, w1.w, LitMask1.w)
#endif
#if !SUMMED && !UNLIT
    if (!(HeightOn.x > 0))
        mix = over;
#endif

    float shadow = ShadowOf(i, alphas.w);
#if PARTS || UNLIT
    float3 color = mix.xyz * (shadow * 0.3 + 0.7) + i.specular.xyz * mix.w * shadow;
#else
    float3 color = mix.xyz * (shadow * 0.3 + 0.7) * i.diffuse.xyz * 2.0 + i.specular.xyz * mix.w * shadow;
#endif
#if PARTS && FIRST > 0
    // An added part: fogged towards black, the opaque part carried the fog colour.
    return float4(color * i.fog, 1.0);
#else
    return float4(lerp(FogColor.xyz, color, i.fog), 1.0);
#endif
}
