// SPDX-License-Identifier: GPL-3.0-or-later
// The retail water seen from above (procwaterabove, the newer client's program) drawn in place of the client's own water
// programs (vsLiquidWater / psLiquidWater): the scene under the surface refracted, the two light colours of the water by
// its depth, Fresnel, the reflection, the specular, the softened shore, the client's fog. Every formula is the one of
// src/water/WaterModel.hpp, which names the disassembly's lines (asm/pixel/procwaterabove/045.asm and 001.asm).
//
// Built once a permutation: VERTEX 1 for the vertex program (LIGHTS 0 to 3: the client's point lights), else
// the pixel program (SPEC 1: the client's water with specular, 0: its water without).
//
// Vertex rows, the client's (vsLiquidWater, read from its vs_3_0 code): c0-c3 projection, c4 fog (x scale, y offset,
// z exponent), c5-c8 world to view (rows: world x, y, z, translation), c9/c10/c12 the river texture's coordinates,
// c13/c14/c16 the depth texture's, c33 the sun's direction (view space, towards the ground), c34 ambient, c35 diffuse,
// c36 specular colour (w exponent), c37 + 3k / c38 + 3k / c39 + 3k point light k: position, colour, attenuation.
// The vertex the client writes (CChunkGeomFactory::WriteTransformedBuffers, 0x007CE390): position, normal (0, 0, 1),
// colour, texcoord0 = world xy * 0.06, texcoord1 = (0, depth coordinate).
//
// Vertex rows, ours (water/RetailWater.cpp): c46-c49 the instance's world matrix (rows), c50 / c51 the two normal-map
// layers' 2x2 matrices (scale and angle), c52 x / y their scrolls, z the seconds (cb1[33].x), w the foam's tile in yards (RetailWater.cpp: kFoamTileYards).
// Pixel rows: c4 the fog colour (the client's); ours from c8 (water/RetailWater.cpp). Samplers: s2 the type's normal
// map (LiquidType.Texture[2], newoceanbump), s3 the foam (Texture[3], waterchop7bw), s12 the scene's colour, s13 its depth.

#if VERTEX

float4 Projection[4] : register(c0);
float4 FogRow : register(c4);
float4 WorldView[4] : register(c5);
float4 RiverU : register(c9);
float4 RiverV : register(c10);
float4 RiverOffset : register(c12);
float4 DepthU : register(c13);
float4 DepthV : register(c14);
float4 DepthOffset : register(c16);
float4 SunDirection : register(c33);
float4 Ambient : register(c34);
float4 Diffuse : register(c35);
float4 SpecularRow : register(c36);
float4 PointLights[9] : register(c37);
float4 World[4] : register(c46);
float4 LayerA : register(c50);
float4 LayerB : register(c51);
float4 Scroll : register(c52);
float4 Drift : register(c53);      // the current's drift: xy layer A, zw layer B (texture lengths)
float4 FoamDrift : register(c54);  // xy the same drift in foam tiles

struct VertexIn
{
    float3 position : POSITION;
    float3 normal : NORMAL;
    float4 color : COLOR0;
    float2 river : TEXCOORD0;
    float2 depth : TEXCOORD1;
};

struct VertexOut
{
    float4 position : POSITION;
    float4 light : COLOR0;
    float4 river : TEXCOORD0;      // the normal map's two layers (procwater vertex o2): xy the first, zw the second
    float4 view : TEXCOORD1;       // xyz the view-space position, w the client's fog factor
    float4 clip : TEXCOORD2;       // zw the clip position's (the surface's own depth); x c36's blue
    float4 up : TEXCOORD3;         // world z in view space; w the depth coordinate the client gives (unused, logged)
    float4 axisX : TEXCOORD4;      // world x in view space; w c36's red
    float4 axisY : TEXCOORD5;      // world y in view space; w c36's green
    float4 sun : TEXCOORD6;        // c33, w the specular exponent
    float4 foam : TEXCOORD7;       // the foam's two taps (procwater vertex o4)
    float4 diffuse : COLOR1;       // c35, the sun's colour
};

VertexOut main(VertexIn i)
{
    VertexOut o;
    float4 world = float4(i.position, 1.0);
    float4 view = WorldView[0] * world.x + WorldView[1] * world.y + WorldView[2] * world.z + WorldView[3];
    o.position = Projection[0] * view.x + Projection[1] * view.y + Projection[2] * view.z + Projection[3] * view.w;
    o.clip = float4(SpecularRow.z, 0.0, o.position.zw);

    // The client's depth coordinate (vsLiquidWater: c13, c14, c16), kept for the log.
    float2 depth = DepthU.xy * i.depth.x + DepthV.xy * i.depth.y + DepthOffset.xy;
    // The normal map's layers (procwater vertex 000.asm): uvA = M_A (p / 32), uvA.x += cb1[33].y; uvB = M_B (-(p + 0.5) / 32),
    // uvB.x -= cb1[33].z. p: the vertex's world position in yards (not confirmed: retail's v2, "the cell's coordinates").
    float2 p = (World[0] * i.position.x + World[1] * i.position.y + World[2] * i.position.z + World[3]).xy;
    p *= 1.0 / 4.1666667;   // yards to cells (533.33 / 128): not confirmed, retail's v2 counted in the liquid's cells
    float2 qa = p * (1.0 / 32.0);
    float2 qb = (p + 0.5) * (-1.0 / 32.0);
    float2 a = float2(dot(LayerA.xy, qa), dot(LayerA.zw, qa));
    float2 b = float2(dot(LayerB.xy, qb), dot(LayerB.zw, qb));
    // The foam's coordinates. 000.asm makes them 228 times layer A's (before its scroll) plus a small wobble by the time and
    // the position; layer A's unit (retail's v2, built by the CPU) is not in the programs, and taken as cells it tiles the
    // foam every 0.6 yard. A chosen value: one tile every kFoamTileYards (4) yards of the world (c52.w), the wobble kept.
    float2 wobble = float2(sin(Scroll.z * 4.0 + i.position.x), cos(Scroll.z * 2.0 + i.position.y));
    float2 f = p * 4.1666667 / Scroll.w + FoamDrift.xy;    // p is in cells here: back to yards; carried by the current
    o.foam = float4(f + wobble * 0.1, f + wobble * 0.05 + 0.5);
    a.x += Scroll.x;
    a += Drift.xy;
    b.x -= Scroll.y;
    b += Drift.zw;
    o.river = float4(a, b);

    // The client's fog factor (vsLiquidWater: mad r0.w, r0.z, c4.x, c4.y ; max 0 ; pow c4.z ; min 1).
    float fog = min(pow(max(view.z * FogRow.x + FogRow.y, 0.0), FogRow.z), 1.0);
    o.view = float4(view.xyz, fog);

    // The client's lighting (vsLiquidWater: the normal by c5-c7, ambient + diffuse * sat(dot(-c33, n)), point lights).
    float3 n = WorldView[0].xyz * i.normal.x + WorldView[1].xyz * i.normal.y + WorldView[2].xyz * i.normal.z;
    float3 lit = Ambient.xyz + Diffuse.xyz * saturate(dot(-SunDirection.xyz, n));
#if LIGHTS > 0
    [unroll] for (int k = 0; k < LIGHTS; ++k)
    {
        float3 to = PointLights[3 * k].xyz - view.xyz;
        float d = length(to);
        float3 l = to / d;
        float attenuation = 1.0 / (PointLights[3 * k + 2].x + PointLights[3 * k + 2].y * d + PointLights[3 * k + 2].z * d * d);
        lit += PointLights[3 * k + 1].xyz * saturate(dot(l, n)) * attenuation;
    }
#endif
    o.light = float4(lit, 1.0) * i.color;

    o.up = float4(WorldView[2].xyz, depth.y);
    o.axisX = float4(WorldView[0].xyz, SpecularRow.x);
    o.axisY = float4(WorldView[1].xyz, SpecularRow.y);
    o.sun = float4(SunDirection.xyz, SpecularRow.w);
    o.diffuse = float4(Diffuse.xyz, 1.0);
    return o;
}

#else

float4 FogColour : register(c4);
float4 Coefficient : register(c8);   // LiquidType.Coefficient (cb1[11])
float4 Shallow : register(c9);       // cb1[32]
float4 Deep : register(c10);         // cb1[33]
float4 Sky : register(c11);          // cb1[31] rgb; w the depth scale (yards)
float4 DepthRow : register(c12);     // zMin, 1 / (zMax - zMin), projA, projB
float4 Screen : register(c13);       // 1 / width, 1 / height of the scene's textures
float4 Weights : register(c14);      // x cb1[36].w, y cb1[38].y, z cb1[38].w, w cb1[39].w
float4 Steps : register(c15);        // x the second octave (cb1[33].w * 32), y the foam (cb1[36].y), z cb1[39].z
float4 Reflect : register(c16);      // x 1: the screen reflection on (RetailWaterReflections), y the march's steps (0: retail's one read);
                                     // z 1: the normal map is ours on s11 (a BC5 one the client cannot make), w 1: its X and Y swapped
float4 Window : register(c17);       // the world's viewport in the scene's textures: u0, v0, u1 - u0, v1 - v0
float4 ViewProjection[4] : register(c18);  // the client's projection, as its water's vertex program reads it (c0-c3)

sampler2D NormalMap : register(s2);
sampler2D NativeNormal : register(s11);

/// The normal map's X and Y (0..1): the client's on s2, or ours on s11 (water/RetailWater.cpp: a BC5 file made as ATI2 or
/// decoded); both read, the one chosen by the row (no gradients inside a branch).
float2 NormalXY(float2 uv)
{
    float2 client = tex2D(NormalMap, uv).xy;
    float2 ours = tex2D(NativeNormal, uv).xy;
    ours = Reflect.w > 0.5 ? ours.yx : ours;
    return Reflect.z > 0.5 ? ours : client;
}
sampler2D FoamTexture : register(s3);
sampler2D SceneColour : register(s12);
sampler2D SceneDepth : register(s13);

struct PixelIn
{
    float4 light : COLOR0;
    float4 river : TEXCOORD0;
    float4 view : TEXCOORD1;
    float4 clip : TEXCOORD2;
    float4 up : TEXCOORD3;
    float4 axisX : TEXCOORD4;
    float4 axisY : TEXCOORD5;
    float4 sun : TEXCOORD6;
    float4 foam : TEXCOORD7;
    float4 diffuse : COLOR1;
    float2 pixel : VPOS;
};

/// A view-space point (the client's water view space) projected as the client's water vertex program projects it.
float4 ProjectView(float3 q)
{
    return ViewProjection[0] * q.x + ViewProjection[1] * q.y + ViewProjection[2] * q.z + ViewProjection[3];
}

/// Where a projected point lands in the scene's textures.
float2 ScreenUv(float2 ndc)
{
    return Window.xy + float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5) * Window.zw;
}

float Linear(float raw);

/// Not retail: a short march of the reflected ray against the scene's depth, so what stands near the water (walls,
/// lamps) is found from a game camera too, where retail's one read 128 yards along the ray leaves the screen. Steps grow
/// as (k / n)^2 up to 128 yards; a step that goes behind the scene by less than its length (and at least a yard) is a hit,
/// refined by three halvings. Answers the hit's colour, and in w its fade by the screen's edges (0: no hit).
float4 March(float3 p, float3 r, float steps)
{
    // No break: fxc's ps_3_0 breaks came out as break_ne with equal operands (never taken); a flag ends the walk instead.
    float before = 0.0;
    float4 found = float4(0.0, 0.0, 0.0, 0.0);
    bool walking = true;
    [loop] for (int k = 0; k < 16; ++k)
    {
        if (walking && k < steps)
        {
            float a = (k + 1.0) / steps;
            float t = 128.0 * a * a;
            float4 c = ProjectView(p + r * t);
            float2 ndc = c.xy / max(c.w, 1.0e-4);
            if (c.w <= 0.0 || abs(ndc.x) > 1.0 || abs(ndc.y) > 1.0)
            {
                walking = false;
            }
            else
            {
                float behind = c.w - Linear(tex2Dlod(SceneDepth, float4(ScreenUv(ndc), 0.0, 0.0)).r);
                if (behind > 0.0 && behind < max(1.0, (t - before) * 1.5))
                {
                    float lo = before, hi = t;
                    [unroll] for (int b = 0; b < 3; ++b)
                    {
                        float m = (lo + hi) * 0.5;
                        float4 cm = ProjectView(p + r * m);
                        float zm = Linear(tex2Dlod(SceneDepth, float4(ScreenUv(cm.xy / cm.w), 0.0, 0.0)).r);
                        hi = cm.w > zm ? m : hi;
                        lo = cm.w > zm ? lo : m;
                    }
                    float4 ch = ProjectView(p + r * hi);
                    float2 nh = ch.xy / ch.w;
                    float2 n2 = nh * nh;
                    float edge = max(1.0 - n2.x * n2.x, 0.0) * saturate(1.0 - n2.y * n2.y);
                    found = float4(tex2Dlod(SceneColour, float4(ScreenUv(nh), 0.0, 0.0)).rgb, max(edge, 1.0e-4));
                    walking = false;
                }
                before = t;
            }
        }
    }
    return found;
}

float Linear(float raw)
{
    float d = (raw - DepthRow.x) * DepthRow.y;
    return DepthRow.z / (d - DepthRow.w);
}

float4 main(PixelIn i) : COLOR0
{
    float2 uv = (i.pixel + 0.5) * Screen.xy;
    float surface = DepthRow.z / (i.clip.z / i.clip.w - DepthRow.w);   // the surface's own depth (v1.z)
    float scene = Linear(tex2D(SceneDepth, uv).r);
    float thick = scene - surface;                                   // 045.asm l.73-74

    float dist = length(i.view.xyz);
    float3 V = i.view.xyz / dist;

    // The surface normal (001.asm l.35-58): two layers per octave of the normal map, the octaves blended by the
    // distance, times cb1[38].w; (n, 1) normalised is "bent" (its y tints the colour, l.74), (bent * cb1[38].y, 1) the normal.
    float2 n1 = NormalXY(i.river.xy) + NormalXY(i.river.zw) - 1.0;
    float2 n2 = (NormalXY(i.river.xy * Steps.x) + NormalXY(i.river.zw * Steps.x) - 1.0) * 1.4;
    float k = min(dist * 0.001 + 0.2, 1.0);
    float2 nA = (k * (n1 * 2.0 - n2) + n2) * Weights.z;
    float2 bent = normalize(float3(nA, 1.0)).xy;
    float3 local = normalize(float3(bent * Weights.y, 1.0));
    float3 N = normalize(i.axisX.xyz * local.x + i.axisY.xyz * local.y + i.up.xyz * local.z);

    float f = 1.0 - saturate(dot(-V, N));                           // l.156-157
    float f2 = f * f;                                                // l.158

    // The water's depth under the pixel, straight down, over the type's scale: the curve's input (stands for t14.x).
    float vertical = thick > 0.0 ? thick * (dist / abs(i.view.z)) * abs(dot(V, normalize(i.up.xyz))) : 0.0;
    float t = saturate(vertical / Sky.w);
    float curve = saturate(((Coefficient.w * t + Coefficient.z) * t + Coefficient.y) * t + Coefficient.x);   // l.171-175
    float c = curve * Weights.x + abs(bent.y * 0.1);                 // 045.asm l.176-177 (001.asm l.74-75)
    float4 water = lerp(Shallow, Deep, c);                           // l.178-179
    float3 lit = water.rgb * i.light.rgb;                            // l.180

    // The refraction (l.181-186, l.232-236): pushed by the normal, kept only where the scene there is behind the surface.
    float strength = saturate(thick / surface * 100.0 * (1.2 - f2));
    float2 offset = local.xy * 0.1 * strength;
    float pushed = Linear(tex2D(SceneDepth, uv + offset).r);
    float2 refractUv = surface < pushed ? uv + offset : uv;
    float3 refr = tex2D(SceneColour, refractUv).rgb;

    // The reflection (045.asm l.188-213, 001.asm l.86-109): the point 128 yards along the reflected ray (R = V - 2 (V.N) N)
    // projected to the screen and read there in a screen texture (t3), faded by the ray's height (max(0.75 - R.z^2, 0) / 0.75)
    // and by the screen's edges ((1 - x^4)(1 - y^4)); where it fades out, the sky colour (cb1[31]). One read, no march:
    // retail's own. Its t3 is read here in the scene's colour (not confirmed: which screen texture retail's t3 holds is not in
    // the programs); its planar reflection (t1, 045 l.214-225) is not drawn (no second scene pass).
    float3 screen = Sky.rgb;
    if (Reflect.x > 0.5)
    {
        float3 R = V - 2.0 * dot(V, N) * N;
        // The march first (not retail); a hit fades by the screen's edges only.
        float4 hit = Reflect.y > 0.5 ? March(i.view.xyz, R, Reflect.y) : float4(0.0, 0.0, 0.0, 0.0);
        if (hit.w > 0.0)
        {
            screen = lerp(Sky.rgb, hit.rgb, hit.w);
        }
        else
        {
            // Retail's one read 128 yards along the ray, faded by the ray's height and the screen's edges.
            float4 clipQ = ProjectView(i.view.xyz + R * 128.0);
            float2 ndc = clipQ.xy / clipQ.w;
            float rz = dot(R, normalize(i.up.xyz));
            float2 n2 = ndc * ndc;
            float fade = max(0.75 - rz * rz, 0.0) * 1.333333 * max(1.0 - n2.x * n2.x, 0.0) * saturate(1.0 - n2.y * n2.y);
            fade = clipQ.w > 0.0 ? fade : 0.0;
            screen = lerp(Sky.rgb, tex2Dlod(SceneColour, float4(ScreenUv(ndc), 0.0, 0.0)).rgb, fade);
        }
    }
    // l.108-109: toward the lit water by 0.6. l.110-113 add a second light (cb1[6], cb1[7]) the client does not have: left out.
    float3 refl = lerp(screen, lit, 0.6);

    float3 col = lerp(refr, lit, water.a * (1.0 - f2 * 0.1));        // l.237-240
    col = lerp(col, refl, f2 * 0.5 + 0.1);                           // l.187, l.241-242

    // The shore foam (001.asm l.138-160): where the water is thin, two taps of the foam pushed by the normal.
    float up = dot(V, normalize(i.up.xyz));
    float fk = f2 * 0.5 + 0.2;
    float fs = saturate(thick * (1.0 - up) * (1.0 / (2.5 * fk)));
    float fw = (1.0 - fs * fs * (3.0 - 2.0 * fs)) * Steps.y;
    float3 foam = tex2D(FoamTexture, i.foam.xy - local.xy).rgb + tex2D(FoamTexture, i.foam.zw + local.yx * 0.2).rgb;
    col += (1.1 - min(dist * 0.006667, 1.0)) * fw * local.z * foam;

#if SPEC
    // The specular (l.243-255): H between the sun and the eye; the client's own colour and exponent (c36).
    float3 H = normalize(-i.sun.xyz - V);
    float glow = max(local.z - 0.8, 0.0);
    float s = (pow(saturate(dot(H, N)), i.sun.w) + glow) * f2;
    col += float3(i.axisX.w, i.axisY.w, i.clip.x) * s * Weights.w;                               // l.288
#endif
    // The sun on the water colour (l.283-287): sat(dot(L, N)) * cb1[39].z * diffuse colour * lit.
    col += i.diffuse.rgb * lit * Steps.z * saturate(dot(-i.sun.xyz, N));

    // The shore softened by the depth (001.asm l.138-143, l.161-163).
    float ramp = 1.2 * (f2 * 0.5 + 0.2);
    float sh = saturate(thick / ramp);
    float smooth = sh * sh * (3.0 - 2.0 * sh);
    float alpha = saturate(saturate(-thick) * (1.0 - smooth) + smooth);

    // The client's fog (psLiquidWater: mad oC0.xyz, fog, colour - c4, c4).
    col = lerp(FogColour.rgb, col, i.view.w);
    return float4(col, alpha);
}

#endif
