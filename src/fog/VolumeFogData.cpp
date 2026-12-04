// SPDX-License-Identifier: GPL-3.0-or-later
// The volumetric fogs and point lights of a map (see VolumeFogData.hpp for the sources and what is not confirmed).

#include "fog/VolumeFogData.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace wxl_modern_adt::fog
{
    namespace
    {
        template <class T>
        T At(const uint8_t* p, size_t offset)
        {
            T v;
            std::memcpy(&v, p + offset, sizeof v);
            return v;
        }

        uint32_t Tag(const uint8_t* p) { return At<uint32_t>(p, 0); }
        constexpr uint32_t Fourcc(const char (&s)[5])
        {
            // Files hold the tag reversed: "MVER" is stored "REVM".
            return static_cast<uint32_t>(s[3]) | static_cast<uint32_t>(s[2]) << 8 | static_cast<uint32_t>(s[1]) << 16 |
                   static_cast<uint32_t>(s[0]) << 24;
        }

        /// The chunks of a file: tag, data, size; false when one runs past the end.
        template <class F>
        bool Walk(const uint8_t* data, size_t size, F&& each)
        {
            size_t o = 0;
            while (o + 8 <= size) {
                const uint32_t tag = Tag(data + o);
                const uint32_t length = At<uint32_t>(data, o + 4);
                if (length > size - o - 8)
                    return false;
                each(tag, data + o + 8, length);
                o += 8 + length;
            }
            return o == size;
        }

        float Smooth(float t) { return t * t * (3.0f - 2.0f * t); }
    }

    bool ReadFogVolumes(const uint8_t* data, size_t size, std::vector<FogVolumeDef>& out, std::string& why)
    {
        out.clear();
        uint32_t version = 0;
        std::vector<FogVolumeDef> fogs;
        std::vector<std::pair<uint32_t, const uint8_t*>> extras;
        bool badSize = false;
        const bool whole = Walk(data, size, [&](uint32_t tag, const uint8_t* p, uint32_t length) {
            if (tag == Fourcc("MVER") && length >= 4)
                version = At<uint32_t>(p, 0);
            else if (tag == Fourcc("VFOG")) {
                if (length % 0x68)
                    badSize = true;
                for (uint32_t k = 0; k + 0x68 <= length; k += 0x68) {
                    const uint8_t* e = p + k;
                    FogVolumeDef v;
                    std::memcpy(v.colour, e + 0x00, 12);
                    std::memcpy(v.intensity, e + 0x0C, 12);
                    v.unknown18 = At<float>(e, 0x18);
                    std::memcpy(v.position, e + 0x1C, 12);
                    std::memcpy(v.rotation, e + 0x2C, 16);
                    std::memcpy(v.radius, e + 0x3C, 12);
                    std::memcpy(v.periods, e + 0x48, 16);
                    v.flags = At<uint32_t>(e, 0x58);
                    v.model = At<uint32_t>(e, 0x5C);
                    v.level = At<uint32_t>(e, 0x60);
                    v.id = At<uint32_t>(e, 0x64);
                    fogs.push_back(v);
                }
            } else if (tag == Fourcc("VFEX")) {
                // One per chunk in the files seen (2706, 2773), the layout allows several: each 0x60.
                if (length % 0x60)
                    badSize = true;
                for (uint32_t k = 0; k + 0x60 <= length; k += 0x60)
                    extras.emplace_back(At<uint32_t>(p + k, 0x44), p + k);
            }
        });
        if (!whole || badSize) {
            why = !whole ? "a chunk runs past the file's end" : "a VFOG or VFEX chunk is not a whole number of records";
            return false;
        }
        if (version != 1 && version != 2) {
            why = "MVER " + std::to_string(version) + " (1 or 2 expected)";
            return false;
        }
        for (FogVolumeDef& v : fogs)
            for (const auto& [id, p] : extras)
                if (id == v.id) {
                    v.hasExtra = true;
                    std::memcpy(v.extra, p + 4, sizeof v.extra);
                }
        out = std::move(fogs);
        return true;
    }

    VolumeBox BoxOf(const FogVolumeDef& v)
    {
        VolumeBox b;
        std::memcpy(b.centre, v.position, sizeof b.centre);
        // The quaternion's rotation matrix; its columns are the box's axes in world axes.
        float x = v.rotation[0], y = v.rotation[1], z = v.rotation[2], w = v.rotation[3];
        const float n = std::sqrt(x * x + y * y + z * z + w * w);
        if (n > 1.0e-6f)
            x /= n, y /= n, z /= n, w /= n;
        else
            x = y = z = 0.0f, w = 1.0f;
        const float m[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)},
                               {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)},
                               {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}};
        for (int a = 0; a < 3; ++a)
            for (int r = 0; r < 3; ++r)
                b.axis[a][r] = m[r][a];
        for (int a = 0; a < 3; ++a)
            b.half[a] = 0.5f * (v.hasExtra && v.extra[a] > 0.0f ? v.extra[a] : 40.0f);
        b.density = std::max(v.intensity[0], 0.0f);
        b.noise = std::clamp(v.intensity[1], 0.0f, 1.0f);
        b.falloff = std::max(v.intensity[2], 0.0f);
        b.soft = std::clamp(0.5f * v.radius[2], 0.25f, 0.9f);
        b.fadeEnd = std::max(v.radius[0], 1.0f);
        b.fadeStart = std::max(b.fadeEnd - std::max(v.radius[1], 0.0f), 0.0f);
        std::memcpy(b.colour, v.colour, sizeof b.colour);
        return b;
    }

    float DistanceToBox(const VolumeBox& b, const float (&camera)[3])
    {
        float sum = 0.0f;
        for (int a = 0; a < 3; ++a) {
            const float along = (camera[0] - b.centre[0]) * b.axis[a][0] + (camera[1] - b.centre[1]) * b.axis[a][1] +
                                (camera[2] - b.centre[2]) * b.axis[a][2];
            const float out = std::max(std::fabs(along) - b.half[a], 0.0f);
            sum += out * out;
        }
        return std::sqrt(sum);
    }

    float DistanceFade(const VolumeBox& b, float distance)
    {
        if (distance <= b.fadeStart)
            return 1.0f;
        if (distance >= b.fadeEnd)
            return 0.0f;
        return 1.0f - Smooth((distance - b.fadeStart) / (b.fadeEnd - b.fadeStart));
    }

    bool RayBox(const VolumeBox& b, const float (&origin)[3], const float (&dir)[3], float& enter, float& leave)
    {
        enter = -1.0e30f, leave = 1.0e30f;
        for (int a = 0; a < 3; ++a) {
            const float o = (origin[0] - b.centre[0]) * b.axis[a][0] + (origin[1] - b.centre[1]) * b.axis[a][1] +
                            (origin[2] - b.centre[2]) * b.axis[a][2];
            const float d = dir[0] * b.axis[a][0] + dir[1] * b.axis[a][1] + dir[2] * b.axis[a][2];
            if (std::fabs(d) < 1.0e-8f) {
                if (std::fabs(o) > b.half[a])
                    return false;
                continue;
            }
            float t0 = (-b.half[a] - o) / d, t1 = (b.half[a] - o) / d;
            if (t0 > t1)
                std::swap(t0, t1);
            enter = std::max(enter, t0);
            leave = std::min(leave, t1);
        }
        enter = std::max(enter, 0.0f);
        return leave > enter;
    }

    void NoiseOffset(const FogVolumeDef& v, uint64_t ms, float (&out)[3])
    {
        for (int a = 0; a < 3; ++a) {
            const int32_t period = v.periods[a];
            out[a] = period > 0 ? static_cast<float>(ms % static_cast<uint64_t>(period)) / static_cast<float>(period) : 0.0f;
        }
    }

    volumetric::Vfog NativeVfog(const FogVolumeDef& v, const float (&camera)[3], double seconds, const float (&tiles)[2], float density)
    {
        const VolumeBox b = BoxOf(v);
        volumetric::Vfog f;
        std::memcpy(f.centre, b.centre, sizeof f.centre);
        std::memcpy(f.axis, b.axis, sizeof f.axis);
        for (int a = 0; a < 3; ++a)
            f.size[a] = 2.0f * b.half[a];
        f.ellipsoid = v.model != 0;
        f.density = std::max(v.intensity[0], 0.0f) * std::max(density, 0.0f);
        std::memcpy(f.colour, v.colour, sizeof f.colour);
        f.softness = std::clamp(v.unknown18 > 0.0f ? v.unknown18 : 1.0f, 0.05f, 4.0f);
        f.exponent = std::clamp(v.radius[2] > 0.0f ? v.radius[2] : 1.0f, 0.1f, 32.0f);
        f.farStart = std::max(v.radius[0], 1.0f);
        f.farWidth = std::clamp(v.radius[1], 0.0f, f.farStart);
        f.nearDensity = std::clamp(v.intensity[1], 0.0f, 1.0f);
        f.nearDistance = std::max(v.intensity[2], 0.0f);
        f.nearWidth = f.nearDistance;
        // The noise: q = world tiles - drift (retail: (world - time velocity) / scale), wrapped in double.
        auto drift = [&](int32_t period) { return period > 0 ? seconds * 1000.0 / static_cast<double>(period) : 0.0; };
        auto wrap = [](double x) { return static_cast<float>(x - std::floor(x)); };
        const double ax = drift(v.periods[2]), ay = drift(v.periods[3]);
        f.noiseA[0] = wrap(camera[0] * static_cast<double>(tiles[0]) - ax);
        f.noiseA[1] = wrap(camera[1] * static_cast<double>(tiles[0]) - ay);
        f.noiseA[2] = wrap(camera[2] * static_cast<double>(tiles[0]));
        f.noiseB[0] = wrap(camera[0] * static_cast<double>(tiles[1]) + ay);
        f.noiseB[1] = wrap(camera[1] * static_cast<double>(tiles[1]) - ax);
        return f;
    }

    std::vector<uint8_t> MakeNoise(uint32_t size, uint32_t seed)
    {
        // Lattice values from a hash, then two octaves (lattice 4 and 8 a tile) smoothly interpolated, tileable.
        auto hash = [seed](uint32_t x, uint32_t y, uint32_t z) {
            uint32_t h = seed ^ (x * 73856093u) ^ (y * 19349663u) ^ (z * 83492791u);
            h ^= h >> 13, h *= 0x5bd1e995u, h ^= h >> 15;
            return static_cast<float>(h & 0xFFFF) / 65535.0f;
        };
        auto octave = [&](float fx, float fy, float fz, uint32_t cells) {
            const float px = fx * cells, py = fy * cells, pz = fz * cells;
            const uint32_t x0 = static_cast<uint32_t>(px), y0 = static_cast<uint32_t>(py), z0 = static_cast<uint32_t>(pz);
            const float tx = Smooth(px - x0), ty = Smooth(py - y0), tz = Smooth(pz - z0);
            float c[2][2][2];
            for (uint32_t i = 0; i < 2; ++i)
                for (uint32_t j = 0; j < 2; ++j)
                    for (uint32_t k = 0; k < 2; ++k)
                        c[i][j][k] = hash((x0 + i) % cells, (y0 + j) % cells, (z0 + k) % cells + cells * 7);
            auto lerp = [](float a, float b, float t) { return a + (b - a) * t; };
            const float x00 = lerp(c[0][0][0], c[1][0][0], tx), x10 = lerp(c[0][1][0], c[1][1][0], tx);
            const float x01 = lerp(c[0][0][1], c[1][0][1], tx), x11 = lerp(c[0][1][1], c[1][1][1], tx);
            return lerp(lerp(x00, x10, ty), lerp(x01, x11, ty), tz);
        };
        std::vector<uint8_t> out(static_cast<size_t>(size) * size * size);
        for (uint32_t z = 0; z < size; ++z)
            for (uint32_t y = 0; y < size; ++y)
                for (uint32_t x = 0; x < size; ++x) {
                    const float fx = static_cast<float>(x) / size, fy = static_cast<float>(y) / size, fz = static_cast<float>(z) / size;
                    const float v = 0.65f * octave(fx, fy, fz, 4) + 0.35f * octave(fx, fy, fz, 8);
                    out[(static_cast<size_t>(z) * size + y) * size + x] = static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
                }
        return out;
    }
}
