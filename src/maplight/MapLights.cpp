// SPDX-License-Identifier: GPL-3.0-or-later
// The hand-placed lights of a retail map read and turned into the client's point lights.

#include "maplight/MapLights.hpp"
#include "fog/Half.hpp"

#include <algorithm>
#include <cmath>
#include <climits>
#include <cstdint>
#include <cstring>

namespace wxl_modern_adt::maplight
{
    namespace
    {
        constexpr uint32_t Tag(const char (&s)[5])
        {
            // The files keep a tag's bytes reversed: "MPL3" is read as the bytes '3' 'L' 'P' 'M'.
            return static_cast<uint32_t>(static_cast<uint8_t>(s[3])) | static_cast<uint32_t>(static_cast<uint8_t>(s[2])) << 8 |
                   static_cast<uint32_t>(static_cast<uint8_t>(s[1])) << 16 | static_cast<uint32_t>(static_cast<uint8_t>(s[0])) << 24;
        }

        template <class T>
        T Read(const uint8_t* p)
        {
            T v;
            std::memcpy(&v, p, sizeof(T));
            return v;
        }

        // The fields MPL2, MPL3 and MSLT share at the same offsets (_lgt): id, colour, position, start, end,
        // intensity, rotation (0x20, unused here).
        Record Common(const uint8_t* p, bool spot)
        {
            Record r;
            r.id = Read<uint32_t>(p + 0x00);
            r.b = p[0x04];
            r.g = p[0x05];
            r.r = p[0x06];
            r.a = p[0x07];
            r.position = {Read<float>(p + 0x08), Read<float>(p + 0x0C), Read<float>(p + 0x10)};
            r.attenuationStart = Read<float>(p + 0x14);
            r.attenuationEnd = Read<float>(p + 0x18);
            r.intensity = Read<float>(p + 0x1C);
            r.spot = spot;
            return r;
        }

        void Points(std::span<const uint8_t> data, uint32_t stride, File& out)
        {
            out.pointStride = stride;
            for (size_t at = 0; at + stride <= data.size(); at += stride)
            {
                const uint8_t* p = data.data() + at;
                Record r = Common(p, false);
                r.tileX = Read<uint16_t>(p + 0x2C);
                r.tileY = Read<uint16_t>(p + 0x2E);
                r.animation = Read<int16_t>(p + 0x30);
                out.points.push_back(r);
            }
        }

        // MSLT: spotlightRadius, innerAngle, outerAngle at 0x2C-0x34, tiles at 0x38, MLTA index at 0x3C.
        void Spots(std::span<const uint8_t> data, File& out)
        {
            constexpr size_t kStride = 0x40;
            for (size_t at = 0; at + kStride <= data.size(); at += kStride)
            {
                const uint8_t* p = data.data() + at;
                Record r = Common(p, true);
                r.rotation = {Read<float>(p + 0x20), Read<float>(p + 0x24), Read<float>(p + 0x28)};
                r.spotRadius = Read<float>(p + 0x2C);
                r.innerAngle = Read<float>(p + 0x30);
                r.outerAngle = Read<float>(p + 0x34);
                r.tileX = Read<uint16_t>(p + 0x38);
                r.tileY = Read<uint16_t>(p + 0x3A);
                r.animation = Read<int16_t>(p + 0x3C);
                out.spots.push_back(r);
            }
        }

        uint32_t Hash(uint32_t v)
        {
            v ^= v >> 16;
            v *= 0x7FEB352Du;
            v ^= v >> 15;
            v *= 0x846CA68Bu;
            v ^= v >> 16;
            return v;
        }

        /// A value in [0, 1] per whole step `i` of light `seed`.
        float Noise(uint32_t seed, int64_t i)
        {
            return static_cast<float>(Hash(seed * 0x9E3779B9u ^ static_cast<uint32_t>(i) ^ static_cast<uint32_t>(i >> 32) * 0x85EBCA6Bu) >> 8) /
                   static_cast<float>(1u << 24);
        }
    }

    File Parse(std::span<const uint8_t> bytes)
    {
        File out;
        size_t at = 0;
        bool sized = true;
        while (at + 8 <= bytes.size())
        {
            const uint32_t tag = Read<uint32_t>(bytes.data() + at);
            const uint32_t size = Read<uint32_t>(bytes.data() + at + 4);
            if (size > bytes.size() - at - 8)
            {
                sized = false;
                break;
            }
            const std::span<const uint8_t> data = bytes.subspan(at + 8, size);
            if (tag == Tag("MVER") && size >= 4)
                out.version = Read<uint32_t>(data.data());
            else if (tag == Tag("MPL3"))
                Points(data, 0x38, out);
            else if (tag == Tag("MPL2") && out.pointStride != 0x38)
                Points(data, 0x34, out);
            else if (tag == Tag("MSLT"))
                Spots(data, out);
            else if (tag == Tag("MLTA"))
                for (size_t a = 0; a + 12 <= data.size(); a += 12)
                    out.animations.push_back({Read<float>(data.data() + a), Read<float>(data.data() + a + 4), Read<int32_t>(data.data() + a + 8)});
            else
                ++out.otherChunks;
            at += 8 + size;
        }
        out.ok = sized && at == bytes.size() && out.version != 0;
        return out;
    }

    Attenuation Attenuate(float start, float end)
    {
        if (!(end > 0.0f) || !std::isfinite(end))
            end = 1.0f;
        if (!(start >= 0.0f) || !(start < end))
            start = 0.0f;
        const float q = (1.0f / kEndLevel - 1.0f) / (end * end - start * start);
        const float c = 1.0f - q * start * start;
        if (c >= kMinConstant)
            return {c, 0.0f, q};
        // A start past a quarter of the end, near it: the end kept, the start's level given up (under 1 there).
        return {kMinConstant, 0.0f, (1.0f / kEndLevel - kMinConstant) / (end * end)};
    }

    Vec3 Colour(const Record& light, float scale)
    {
        const float k = light.intensity * scale / 255.0f;
        return {light.r * k, light.g * k, light.b * k};
    }

    Skip Rule(const Record& light, bool spots)
    {
        if (light.spot && !spots)
            return Skip::Spot;
        if (!std::isfinite(light.position.x) || !std::isfinite(light.position.y) || !std::isfinite(light.position.z))
            return Skip::Position;
        if (!(light.attenuationEnd > 0.0f) || !std::isfinite(light.attenuationEnd))
            return Skip::Range;
        if (!(light.intensity > 0.0f) || (light.r | light.g | light.b) == 0)
            return Skip::Dark;
        return Skip::None;
    }

    float Flicker(const Animation& animation, float seconds, uint32_t seed)
    {
        const float amplitude = std::clamp(animation.amplitude / 100.0f, 0.0f, 1.0f);
        const float rate = std::max(animation.frequency, 0.0f) / 10.0f;
        if (amplitude <= 0.0f || rate <= 0.0f || animation.function < 1 || animation.function > 3)
            return 1.0f;
        float wave = 0.0f; // 0 full, 1 dimmed by the whole amplitude
        const double t = static_cast<double>(seconds) * rate;
        if (animation.function == 1)
        {
            // Out of phase per light: the seed's own start.
            const double phase = (Hash(seed) & 0xFFFF) / 65536.0;
            wave = static_cast<float>(0.5 + 0.5 * std::sin(6.283185307179586 * (t + phase)));
        }
        else
        {
            const double whole = std::floor(t);
            const int64_t i = static_cast<int64_t>(whole);
            if (animation.function == 3)
                wave = Noise(seed, i);
            else
            {
                const float f = static_cast<float>(t - whole);
                const float s = f * f * (3.0f - 2.0f * f);
                wave = Noise(seed, i) + (Noise(seed, i + 1) - Noise(seed, i)) * s;
            }
        }
        return 1.0f - amplitude * wave;
    }

    float Daylight(float dayProgression)
    {
        const float height = -std::cos(6.2831853f * dayProgression);
        return std::clamp((height + 0.2f) / 0.4f, 0.0f, 1.0f);
    }

    int64_t Cell20(float v) { return static_cast<int64_t>(std::floor(static_cast<double>(v) * static_cast<double>(kGridScale))); }

    uint32_t GridCell(float x, float y)
    {
        // As Link: the float times the float scale, floored in double (x87 at 0x00834CCD).
        return static_cast<uint32_t>((Cell20(y) & (kGridSide - 1)) * kGridSide + (Cell20(x) & (kGridSide - 1)));
    }

    CellRange ClientRange(float cx, float cy, float r)
    {
        const double k = kGridScale;
        CellRange out;
        if (!std::isfinite(cx) || !std::isfinite(cy) || !std::isfinite(r) || r < 0.0f)
            return out;
        out.minX = static_cast<int64_t>(std::floor((static_cast<double>(cx) - r) * k - 0.5));
        out.maxX = static_cast<int64_t>(std::floor((static_cast<double>(cx) + r) * k + 0.5));
        out.minY = static_cast<int64_t>(std::floor((static_cast<double>(cy) - r) * k - 0.5));
        out.maxY = static_cast<int64_t>(std::floor((static_cast<double>(cy) + r) * k + 0.5));
        return out;
    }

    void LightGrid::Build(std::span<const Vec3> positions)
    {
        *this = LightGrid{};
        if (positions.empty())
            return;
        int64_t minX = INT64_MAX, maxX = INT64_MIN, minY = INT64_MAX, maxY = INT64_MIN;
        for (const Vec3& p : positions)
        {
            minX = std::min(minX, Cell20(p.x)), maxX = std::max(maxX, Cell20(p.x));
            minY = std::min(minY, Cell20(p.y)), maxY = std::max(maxY, Cell20(p.y));
        }
        while ((Coarse(maxX) - Coarse(minX) + 1) > kGridMaxSide || (Coarse(maxY) - Coarse(minY) + 1) > kGridMaxSide)
            ++m_shift;
        m_x0 = Coarse(minX), m_y0 = Coarse(minY);
        m_w = Coarse(maxX) - m_x0 + 1, m_h = Coarse(maxY) - m_y0 + 1;
        const size_t cells = static_cast<size_t>(m_w * m_h);
        m_start.assign(cells + 1, 0);
        std::vector<size_t> cellOf(positions.size());
        for (size_t i = 0; i < positions.size(); ++i)
        {
            cellOf[i] = static_cast<size_t>((Coarse(Cell20(positions[i].y)) - m_y0) * m_w + (Coarse(Cell20(positions[i].x)) - m_x0));
            ++m_start[cellOf[i] + 1];
        }
        for (size_t c = 0; c < cells; ++c)
            m_start[c + 1] += m_start[c];
        m_items.resize(positions.size());
        std::vector<uint32_t> fill(m_start.begin(), m_start.end() - 1);
        for (size_t i = 0; i < positions.size(); ++i)
            m_items[fill[cellOf[i]]++] = static_cast<uint32_t>(i);
    }

    float Level(const Attenuation& a, float distance)
    {
        const float den = a.constant + a.linear * distance + a.quadratic * distance * distance;
        return den > 0.0f ? 1.0f / den : 0.0f;
    }

    float Score(const Offer& light, const Vec3& centre, float radius)
    {
        // The square inscribed in the sphere's horizontal disc: half a side r / sqrt(2), kScoreSide points a side.
        const float half = std::max(radius, 0.0f) * 0.70710678f;
        float sum = 0.0f;
        for (int i = 0; i < kScoreSide; ++i)
            for (int j = 0; j < kScoreSide; ++j)
            {
                const float u = kScoreSide > 1 ? (2.0f * static_cast<float>(i) / static_cast<float>(kScoreSide - 1) - 1.0f) : 0.0f;
                const float v = kScoreSide > 1 ? (2.0f * static_cast<float>(j) / static_cast<float>(kScoreSide - 1) - 1.0f) : 0.0f;
                const float dx = light.position.x - (centre.x + half * u);
                const float dy = light.position.y - (centre.y + half * v);
                const float dz = light.position.z - centre.z;
                sum += Level(light.terms, std::sqrt(dx * dx + dy * dy + dz * dz));
            }
        return light.brightness * sum / static_cast<float>(kScoreSide * kScoreSide);
    }

    bool Reaches(const Vec3& position, float end, const Vec3& centre, float radius)
    {
        const float dx = position.x - centre.x, dy = position.y - centre.y, dz = position.z - centre.z;
        const float reach = std::max(end, 0.0f) + std::max(radius, 0.0f);
        return dx * dx + dy * dy + dz * dz < reach * reach;
    }

    void ReachGrid::Build(std::span<const Vec3> positions, std::span<const float> ends)
    {
        *this = ReachGrid{};
        if (positions.empty() || ends.size() != positions.size())
            return;
        struct Box
        {
            int64_t x0, x1, y0, y1;
        };
        std::vector<Box> boxes(positions.size());
        int64_t minX = INT64_MAX, maxX = INT64_MIN, minY = INT64_MAX, maxY = INT64_MIN;
        for (size_t i = 0; i < positions.size(); ++i)
        {
            const float e = std::isfinite(ends[i]) ? std::max(ends[i], 0.0f) : 0.0f;
            boxes[i] = {Cell20(positions[i].x - e), Cell20(positions[i].x + e), Cell20(positions[i].y - e), Cell20(positions[i].y + e)};
            minX = std::min(minX, boxes[i].x0), maxX = std::max(maxX, boxes[i].x1);
            minY = std::min(minY, boxes[i].y0), maxY = std::max(maxY, boxes[i].y1);
        }
        while ((Coarse(maxX) - Coarse(minX) + 1) > kGridMaxSide || (Coarse(maxY) - Coarse(minY) + 1) > kGridMaxSide)
            ++m_shift;
        m_x0 = Coarse(minX), m_y0 = Coarse(minY);
        m_w = Coarse(maxX) - m_x0 + 1, m_h = Coarse(maxY) - m_y0 + 1;
        const size_t cells = static_cast<size_t>(m_w * m_h);
        m_start.assign(cells + 1, 0);
        const auto each = [&](size_t i, auto&& fn) {
            for (int64_t y = Coarse(boxes[i].y0); y <= Coarse(boxes[i].y1); ++y)
                for (int64_t x = Coarse(boxes[i].x0); x <= Coarse(boxes[i].x1); ++x)
                    fn(static_cast<size_t>((y - m_y0) * m_w + (x - m_x0)));
        };
        for (size_t i = 0; i < positions.size(); ++i)
            each(i, [&](size_t c) { ++m_start[c + 1]; });
        for (size_t c = 0; c < cells; ++c)
            m_start[c + 1] += m_start[c];
        m_items.resize(m_start[cells]);
        std::vector<uint32_t> fill(m_start.begin(), m_start.end() - 1);
        for (size_t i = 0; i < positions.size(); ++i)
            each(i, [&](size_t c) { m_items[fill[c]++] = static_cast<uint32_t>(i); });
        m_seen.assign(positions.size(), 0u);
        m_query = 0;
    }

    uint32_t KeepBest(std::span<Pick> picks, uint32_t keep)
    {
        const uint32_t n = static_cast<uint32_t>(std::min<size_t>(keep, picks.size()));
        // A stable partial sort: ties keep the order offered.
        std::stable_sort(picks.begin(), picks.end(), [](const Pick& a, const Pick& b) {
            if (a.score != b.score)
                return a.score > b.score;
            return a.distance2 < b.distance2;
        });
        return n;
    }

    void TerrainLightRows(float* rows, const Vec3& position, const Vec3& camera, float end, const Vec3& colour,
                          const Attenuation& terms)
    {
        rows[0] = position.x - camera.x;
        rows[1] = position.y - camera.y;
        rows[2] = position.z - camera.z;
        rows[3] = end > 0.0f && std::isfinite(end) ? 4.0f / end : 0.0f;
        rows[4] = colour.x, rows[5] = colour.y, rows[6] = colour.z, rows[7] = 0.0f;
        rows[8] = terms.constant, rows[9] = terms.linear, rows[10] = terms.quadratic, rows[11] = 0.0f;
    }

    bool ReachesBox(const Vec3& position, float end, const Box& box)
    {
        const float dx = std::max({box.b.x - position.x, 0.0f, position.x - box.t.x});
        const float dy = std::max({box.b.y - position.y, 0.0f, position.y - box.t.y});
        const float dz = std::max({box.b.z - position.z, 0.0f, position.z - box.t.z});
        return end > 0.0f && dx * dx + dy * dy + dz * dz < end * end;
    }

    void LightRows(float* rows, const Vec3& position, const Vec3& camera, float end, const Vec3& colour, const Attenuation& terms,
                   const Cone* cone)
    {
        TerrainLightRows(rows, position, camera, end, colour, terms);
        rows[7] = cone ? cone->cosInner : 0.0f;
        rows[12] = cone ? cone->direction.x : 0.0f;
        rows[13] = cone ? cone->direction.y : 0.0f;
        rows[14] = cone ? cone->direction.z : 0.0f;
        rows[15] = cone ? cone->cosOuter : 0.0f;
    }

    WXL_GxNativeLight PackNativeLight(const Vec3& position, float end, const Vec3& colour, const Attenuation& terms,
                                      const Cone* cone)
    {
        WXL_GxNativeLight out{};
        out.position[0] = position.x;
        out.position[1] = position.y;
        out.position[2] = position.z;
        out.radius = (end > 0.0f && std::isfinite(end)) ? end : 0.0f;
        out.color[0] = colour.x;
        out.color[1] = colour.y;
        out.color[2] = colour.z;
        out.intensity = 1.0f;

        uint32_t flags = kNativeLightFlagAtten | (fog::half::Bits(std::max(terms.constant, 0.0f)) << 16);
        uint32_t quadBits = 0;
        const float quad = (terms.quadratic >= 0.0f && std::isfinite(terms.quadratic)) ? terms.quadratic : 0.0f;
        std::memcpy(&quadBits, &quad, sizeof quadBits);
        out.pad[0] = quadBits;

        if (cone) {
            flags |= kNativeLightFlagSpot;
            const float len = std::sqrt(cone->direction.x * cone->direction.x +
                                        cone->direction.y * cone->direction.y +
                                        cone->direction.z * cone->direction.z);
            const float inv = len > 1.0e-5f ? 1.0f / len : 0.0f;
            const float dx = cone->direction.x * inv;
            const float dy = cone->direction.y * inv;
            const float dz = cone->direction.z * inv;
            if (dz < 0.0f)
                flags |= kNativeLightFlagDirNeg;
            out.pad[1] = (fog::half::Bits(dx) & 0xFFFFu) | ((fog::half::Bits(dy) & 0xFFFFu) << 16);
            out.pad[2] = (fog::half::Bits(cone->cosInner) & 0xFFFFu) | ((fog::half::Bits(cone->cosOuter) & 0xFFFFu) << 16);
        }
        out.flags = flags;
        return out;
    }

    Cone SpotCone(const Record& light)
    {
        const float cx = std::cos(light.rotation.x), sx = std::sin(light.rotation.x);
        const float cy = std::cos(light.rotation.y), sy = std::sin(light.rotation.y);
        const float cz = std::cos(light.rotation.z), sz = std::sin(light.rotation.z);
        // +Z through Rx, then Ry, then Rz.
        const Vec3 a{0.0f, -sx, cx};
        const Vec3 b{sy * a.z, a.y, cy * a.z};
        Cone c;
        c.direction = {cz * b.x - sz * b.y, sz * b.x + cz * b.y, b.z};
        const float outer = std::clamp(std::isfinite(light.outerAngle) ? light.outerAngle : 0.0f, 0.0f, 6.2831853f);
        const float inner = std::clamp(std::isfinite(light.innerAngle) ? light.innerAngle : 0.0f, 0.0f, outer);
        c.cosOuter = std::cos(outer * 0.5f);
        c.cosInner = std::max(std::cos(inner * 0.5f), c.cosOuter + 1e-3f);
        return c;
    }

    float ConeFactor(const Cone& cone, const Vec3& toPoint)
    {
        const float len = std::sqrt(toPoint.x * toPoint.x + toPoint.y * toPoint.y + toPoint.z * toPoint.z);
        if (!(len > 0.0f))
            return 1.0f;
        const float cosAngle = (toPoint.x * cone.direction.x + toPoint.y * cone.direction.y + toPoint.z * cone.direction.z) / len;
        const float x = std::clamp((cosAngle - cone.cosOuter) / (cone.cosInner - cone.cosOuter), 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    }
}
