// SPDX-License-Identifier: GPL-3.0-or-later
// The retail water's formulas (see WaterModel.hpp): each as the disassembly computes it.

#include "water/WaterModel.hpp"

#include <cmath>

namespace wxl_modern_adt::water
{
    float Cubic(const float (&c)[4], float t)
    {
        // mul r6.x, t, t ; mad r6.y, c.y, t, c.x ; mul r0.x, t, r6.x ; mad r6.x, r6.x, c.z, r6.y ; mad_sat r0.x, r0.x, c.w, r6.x
        const float t2 = t * t;
        const float low = c[1] * t + c[0];
        const float t3 = t * t2;
        return Saturate(t3 * c[3] + (t2 * c[2] + low));
    }

    float ColourFactor(float curve, float scale, float waveY)
    {
        // mul r2.w, r2.w, 0.1 ; mad r0.x, r0.x, cb1[36].w, |r2.w|
        return curve * scale + std::fabs(waveY * 0.1f);
    }

    float Fresnel(float cosViewNormal) { return 1.0f - Saturate(cosViewNormal); }

    float LinearDepth(float raw, float zMin, float zMax, float projA, float projB)
    {
        const float d = (raw - zMin) / (zMax - zMin);
        return projA / (d - projB);
    }

    float RefractionStrength(float thick, float surfaceDepth, float fresnel)
    {
        // div r1.w, thick, v1.z ; mul r0.x, r1.w, 100 ; mad r1.w, -f, f, 1.2 ; mul_sat r0.x, r0.x, r1.w
        const float rel = thick / surfaceDepth;
        return Saturate(rel * 100.0f * (1.2f - fresnel * fresnel));
    }

    void RefractedUv(float u, float v, float nx, float ny, float strength, float& outU, float& outV)
    {
        // mul r8.xy, N.xy, 0.1 ; mad r8.xy, r8.xy, strength, uv
        outU = nx * 0.1f * strength + u;
        outV = ny * 0.1f * strength + v;
    }

    float WaterOpacity(float waterAlpha, float fresnel)
    {
        // mad r0.x, -f2, 0.1, 1 ; mul r0.x, water.a, r0.x
        return waterAlpha * (1.0f - fresnel * fresnel * 0.1f);
    }

    float ReflectionWeight(float fresnel) { return fresnel * fresnel * 0.5f + 0.1f; }

    float ShoreAlpha(float thick, float fresnel)
    {
        const float k = fresnel * fresnel * 0.5f + 0.2f;      // r9.y
        const float s = Saturate(thick * (1.0f / (1.2f * k))); // mul_sat r0.y, r0.y, r1.z
        const float smooth = s * s * (3.0f - 2.0f * s);
        return Saturate(Saturate(-thick) * (1.0f - smooth) + smooth);
    }

    float Specular(float nDotH, float exponent, float fade, float normalZ, float fresnel)
    {
        // log/mul/exp = pow(sat(N.H), cb1[5].w) ; mad r1.x, N.z, 1, -0.8 ; max ; mad r0.x, pow, fade, r1.x ; * f^2
        const float p = std::pow(Saturate(nDotH), exponent);
        const float glow = normalZ - 0.8f > 0.0f ? normalZ - 0.8f : 0.0f;
        return (p * fade + glow) * fresnel * fresnel;
    }

    float VerticalDepth(float thick, float rayLength, float rayDepth, float cosUp)
    {
        if (rayDepth <= 0.0f || thick <= 0.0f)
            return 0.0f;
        return thick * (rayLength / rayDepth) * std::fabs(cosUp);
    }

    float DepthScale(float maxDarkenDepth) { return maxDarkenDepth > 0.0f ? maxDarkenDepth : kDefaultDepthScale; }

    float DepthCoordinate(float verticalDepth, float depthScale) { return Saturate(verticalDepth / depthScale); }

    Waves WavesOf(const float (&f)[18])
    {
        Waves w;
        w.scaleA = f[0];
        w.angleA = f[1];
        w.speedA = f[2];
        w.scaleB = f[3];
        w.octave = f[4];
        w.angleB = f[5];
        w.normalScale = f[6];
        w.foam = f[7];
        w.speedB = f[8];
        w.colourScale = f[10];
        return w;
    }

    void LayerMatrix(float scale, float degrees, float (&m)[4])
    {
        const float r = degrees * 0.017453292f;
        const float c = std::cos(r), s = std::sin(r);
        m[0] = scale * c;
        m[1] = -scale * s;
        m[2] = scale * s;
        m[3] = scale * c;
    }

    float ScrollOffset(float speed, float seconds)
    {
        const double v = static_cast<double>(speed) * static_cast<double>(seconds) / 32.0;
        return static_cast<float>(v - std::floor(v));
    }

    SurfaceNormal NormalOf(const float (&n1)[2], const float (&n2)[2], float dist, float normalScale, float amplitude)
    {
        // mul r3.x, dist, 0.006667 ; mad r0.x, dist, 0.001, 0.2 ; min 1 ; mad n, n1, 2, -n2 ; mad n, k, n, n2 ; * cb1[38].w
        const float k = std::fmin(dist * 0.001f + 0.2f, 1.0f);
        float n[2];
        for (int i = 0; i < 2; ++i)
            n[i] = (k * (n1[i] * 2.0f - n2[i]) + n2[i]) * normalScale;
        const float l = 1.0f / std::sqrt(n[0] * n[0] + n[1] * n[1] + 1.0f);
        SurfaceNormal out{};
        out.bent[0] = n[0] * l;
        out.bent[1] = n[1] * l;
        const float x = out.bent[0] * amplitude, y = out.bent[1] * amplitude;
        const float m = 1.0f / std::sqrt(x * x + y * y + 1.0f);
        out.normal[0] = x * m;
        out.normal[1] = y * m;
        out.normal[2] = m;
        return out;
    }

    float FoamAmount(float thick, float viewUp, float fresnel, float foamWeight, float dist, float normalZ)
    {
        const float k = fresnel * fresnel * 0.5f + 0.2f;                    // r9.y
        const float s = Saturate(thick * (1.0f - viewUp) * (1.0f / (2.5f * k)));
        const float w = (1.0f - s * s * (3.0f - 2.0f * s)) * foamWeight;   // cb1[36].y
        return (1.1f - std::fmin(dist * 0.006667f, 1.0f)) * w * normalZ;
    }

    FelParams FelOf(const float (&f)[18])
    {
        FelParams p;
        for (int k = 0; k < 3; ++k)
            for (int j = 0; j < 3; ++j)
                p.layer[k][j] = f[3 * k + j];
        p.emissive = f[9];
        p.distortion = f[10];
        p.glow = f[11];
        return p;
    }

    void SwampWeights(float d, const float (&e)[4], float (&s)[3])
    {
        // add r3.xyz, -cb1[27].xzy, cb1[27].ywz ; add r4.xyz, d, -cb1[27].xzy ; rcp ; mul_sat ; smoothstep
        const float lo[3] = {e[0], e[2], e[1]}, hi[3] = {e[1], e[3], e[2]};
        for (int k = 0; k < 3; ++k) {
            const float t = Saturate((d - lo[k]) * (1.0f / (hi[k] - lo[k])));
            s[k] = t * t * (3.0f - 2.0f * t);
        }
    }

    float FelLit(float colour, float light, float emissive)
    {
        // mul r2, col, light ; mad r0, -light, col, col ; mad r0, cb1[12].x, r0, r2
        return emissive * (colour - light * colour) + colour * light;
    }

    float FelGlow(float a, float b, float alphaA, float alphaB, float d, float glow) { return (b + a) * alphaA * alphaB * (d * glow); }

    float SwampOpacity(float alpha, float scale) { return std::fmax(alpha, 0.35f) * scale; }

    float ReflectionFade(float rayUp, float ndcX, float ndcY)
    {
        // mad r0.x, -R.z, R.z, 0.75 ; max 0 ; mul 1.333333 ; ndc^2 ; mad 1 - (ndc^2)^2 ; max r1.w, r10.y, 0 ; mov_sat r10.x
        const float angle = std::fmax(0.75f - rayUp * rayUp, 0.0f) * 1.333333f;
        const float x2 = ndcX * ndcX, y2 = ndcY * ndcY;
        return angle * std::fmax(1.0f - x2 * x2, 0.0f) * Saturate(1.0f - y2 * y2);
    }

    Colours ColoursOf(const WXL_LightState& light, bool ocean)
    {
        const WXL_LightRgb& close = ocean ? light.oceanClose : light.riverClose;
        const WXL_LightRgb& far = ocean ? light.oceanFar : light.riverFar;
        Colours c;
        c.shallow = {close.r, close.g, close.b, ocean ? light.oceanShallowAlpha : light.waterShallowAlpha};
        c.deep = {far.r, far.g, far.b, ocean ? light.oceanDeepAlpha : light.waterDeepAlpha};
        c.sky = {light.skyFog.r, light.skyFog.g, light.skyFog.b, 1.0f};
        return c;
    }
}
