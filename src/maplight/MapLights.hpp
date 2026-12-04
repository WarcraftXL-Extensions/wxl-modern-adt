// SPDX-License-Identifier: GPL-3.0-or-later
// The hand-placed lights of a retail map (<map>_lgt.wdt: MPL3/MPL2 point lights, MSLT spot lights, MLTA animations) read
// and turned into the client's point lights (CM2Light: a colour and 1 / (c + l d + q d^2)). No client code: linked by the
// DLL and the tests.

#pragma once

#include "api/GxNativeApi.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

namespace wxl_modern_adt::maplight
{
    struct Vec3
    {
        float x, y, z;
    };

    /// One light of the file, point or spot, as the file keeps it (_lgt: MPL2 of Legion and later 0x34 bytes, MPL3
    /// of Shadowlands and later 0x38 bytes, MSLT 0x40 bytes). Position in game coordinates (x north, y west, z up): the file's own
    /// tileX / tileY are (32 - y / 533.33, 32 - x / 533.33) on 2706 and 2773 (tests/MapLightsTest.cpp).
    struct Record
    {
        uint32_t id = 0;
        uint8_t b = 0, g = 0, r = 0, a = 0; ///< CImVector: BGRA in the file
        Vec3 position{};
        float attenuationStart = 0.0f;
        float attenuationEnd = 0.0f;
        float intensity = 0.0f;
        uint16_t tileX = 0, tileY = 0;
        int16_t animation = -1; ///< index into MLTA, -1 none
        bool spot = false;      ///< from MSLT
        Vec3 rotation{};        ///< 0x20, radians (MSLT; MPL2/MPL3 keep one too, unused)
        float spotRadius = 0.0f, innerAngle = 0.0f, outerAngle = 0.0f; ///< MSLT 0x2C-0x34, radians for the angles
    };

    /// MLTA: amplitude, frequency, function (0 off, 1 sine, 2 noise, 3 noise step).
    struct Animation
    {
        float amplitude = 0.0f;
        float frequency = 0.0f;
        int32_t function = 0;
    };

    struct File
    {
        bool ok = false;      ///< a chunked file whose chunks fit it
        uint32_t version = 0; ///< MVER
        std::vector<Record> points;
        std::vector<Record> spots;
        std::vector<Animation> animations;
        uint32_t pointStride = 0; ///< 0x38 (MPL3) or 0x34 (MPL2); 0 without point lights
        uint32_t otherChunks = 0; ///< chunks not read (MTEX, MPLT of older files, ...)
    };

    /// The chunks of a _lgt.wdt (little-endian tags reversed as in every map file). Version 18 files hold MVER alone.
    File Parse(std::span<const uint8_t> bytes);

    /// The client's point light terms (CM2Light +0x54 constant, +0x58 linear, +0x5C quadratic): its programs light a vertex
    /// by colour * max(N.L, 0) / (c + l d + q d^2) (Shaders\Vertex\arbvp1 Diffuse_T1, MapObjDiffuse_T1, Terrain: c25-c27
    /// for the models and map objects, c30 for the terrain), with no end: the sum is clamped to 1 afterwards.
    struct Attenuation
    {
        float constant = 1.0f;
        float linear = 0.0f;
        float quadratic = 0.0f;
    };

    /// What is left of a light at its attenuationEnd. Retail's falloff curve is not known; 1/16 is a chosen value that makes the end
    /// where the light is lost against the sun's and ambient terms.
    inline constexpr float kEndLevel = 1.0f / 16.0f;
    /// The constant term's floor (a light whose start is far into its end would else divide by zero near it): 4 times the
    /// colour at the centre, clamped to 1 by the programs anyway. A chosen value.
    inline constexpr float kMinConstant = 0.25f;

    /// Retail's start and end as the client's terms: 1 at attenuationStart, kEndLevel at attenuationEnd (no linear term:
    /// 1 / (c + q d^2) with c + q s^2 = 1 and c + q e^2 = 1 / kEndLevel); when that c falls under kMinConstant (a start past
    /// a quarter of the end) c is kMinConstant and only the end is kept. The curve between is not confirmed; a start not under the
    /// end is read as 0, an end not above 0 as 1 yard.
    Attenuation Attenuate(float start, float end);

    /// The light's colour as the client's terms (CM2Light +0x3C m_dirColor): the file's BGRA bytes / 255 * intensity * scale,
    /// as the client makes an M2 light's colour (CM2Model::AnimateMT 0x0082F0F0: diffuse colour * diffuse intensity).
    /// Alpha left out (0 in every file seen).
    Vec3 Colour(const Record& light, float scale);

    /// Why a light is not made.
    enum class Skip : uint8_t
    {
        None,
        Dark,     ///< no colour or no intensity
        Range,    ///< attenuationEnd not above 0
        Position, ///< a position not finite
        Spot,     ///< a spot light, with spots off
        Count,
    };

    Skip Rule(const Record& light, bool spots);

    /// The light's brightness factor at `seconds` for its animation (1 when none or off); `seed` keeps two lights of one
    /// animation apart. Not confirmed: MLTA's amplitude read as a percentage of the intensity taken away at most (5 to 50 in the
    /// files), its frequency as tenths of a hertz (5 to 100: 0.5 to 10 changes a second); sine 1, noise 2, noise step 3.
    float Flicker(const Animation& animation, float seconds, uint32_t seed);

    /// How much of the day it is at DayNight's m_dayProgression (DNInfo +0x04, 0 midnight, 0.5 noon): 1 from about 7h to 17h,
    /// 0 from about 19h to 5h, a ramp between (the sun's height -cos(2 pi p) from -0.2 to 0.2). Not confirmed.
    float Daylight(float dayProgression);

    // The client's light grid (CM2Light::Link 0x00834C70, CM2Scene::SelectLights 0x0081E400): 64 x 64 cells of 20 yards
    // (s_lightGridScale 0.05 at 0x00AF59D4 and 0x00AF58A0), wrapped (& 63): cells 1280 yards apart are one.
    inline constexpr float kGridScale = 0.05f;
    inline constexpr int kGridSide = 64;
    inline constexpr float kGridWrap = kGridSide / kGridScale; // 1280 yards

    /// The cell CM2Light::Link puts a point light in: (floor(y * 0.05) & 63) * 64 + (floor(x * 0.05) & 63).
    uint32_t GridCell(float x, float y);

    /// The 20-yard cells (not wrapped) SelectLights reads for a draw's sphere: floor((c - r) * 0.05 - 0.5) to
    /// floor((c + r) * 0.05 + 0.5) on each axis, as 0x0081E431-0x0081E51A compute them before the & 63.
    struct CellRange
    {
        int64_t minX = 0, maxX = -1, minY = 0, maxY = -1;
    };
    CellRange ClientRange(float cx, float cy, float r);

    /// A map's lights by the client's 20-yard cells, not wrapped (so a light 1280 yards away is never in a draw's cells),
    /// coarser cells (20 * 2^k yards) when the map's lights span more than kGridMaxSide of them: a draw is given every light
    /// of the cells SelectLights would read (and, with coarser cells, a few more; AddLight keeps the nearest anyway).
    inline constexpr int kGridMaxSide = 1024;

    class LightGrid
    {
    public:
        void Build(std::span<const Vec3> positions);
        bool Empty() const { return m_items.empty(); }
        uint32_t Shift() const { return m_shift; }

        /// fn(index) for each light in the cells of `range` (once each).
        template <class Fn>
        void Query(const CellRange& range, Fn&& fn) const
        {
            if (m_items.empty() || range.maxX < range.minX || range.maxY < range.minY)
                return;
            const int64_t x0 = std::max<int64_t>(Coarse(range.minX), m_x0), x1 = std::min<int64_t>(Coarse(range.maxX), m_x0 + m_w - 1);
            const int64_t y0 = std::max<int64_t>(Coarse(range.minY), m_y0), y1 = std::min<int64_t>(Coarse(range.maxY), m_y0 + m_h - 1);
            for (int64_t y = y0; y <= y1; ++y)
                for (int64_t x = x0; x <= x1; ++x)
                {
                    const size_t cell = static_cast<size_t>((y - m_y0) * m_w + (x - m_x0));
                    for (uint32_t k = m_start[cell]; k < m_start[cell + 1]; ++k)
                        fn(m_items[k]);
                }
        }

    private:
        int64_t Coarse(int64_t cell20) const { return cell20 >= 0 ? cell20 >> m_shift : -((-cell20 + (int64_t(1) << m_shift) - 1) >> m_shift); }

        uint32_t m_shift = 0;
        int64_t m_x0 = 0, m_y0 = 0, m_w = 0, m_h = 0;
        std::vector<uint32_t> m_start; ///< m_w * m_h + 1
        std::vector<uint32_t> m_items;
    };

    /// The 20-yard cell of a coordinate, as Link and SelectLights floor it (before the & 63).
    int64_t Cell20(float v);

    // A draw's lights chosen by how much each gives the draw, not by its distance to the draw's centre (MapLightSelect).
    //
    // Why: the client gives a draw the 4 lights nearest its sphere's centre (CM2Lighting::AddLight 0x00834F60) among those
    // linked in the 20-yard cells the sphere covers (CM2Scene::SelectLights 0x0081E400), and the terrain only the first 3
    // (CMapRenderChunk::SetVertexShader 0x007D0050, c28-c36). A chunk, a map object group or a model is lit per vertex by
    // its own set: where two draws meet, a light kept by one and not the other ends in a straight line along their edge.
    // On 2706 (2706_lgt.wdt, 7680 chunks), 337 of the 768 lit chunks are reached by more than 3 lights, and 887 of the 3728
    // (light, chunk) pairs within attenuationEnd are outside the cells the client reads.
    //
    // The choice here: every light whose reach (attenuationEnd) touches the sphere is offered, each scored by its mean level
    // over kScoreSide x kScoreSide points of the square inscribed in the sphere's horizontal disc at its centre's height,
    // times its brightness; the best first. Simulated on 2706's chunk edges (terrain, 3 kept): steps of light over 0.3 from
    // 36 edges (the client's choice) to 8, the largest from 0.999 to 0.515. A chosen scheme: the points (the draw's surface and
    // normals are not known here: no N.L), the reach cut at attenuationEnd.

    /// A chosen value: the side of the grid of points a light is scored on.
    inline constexpr int kScoreSide = 3;

    /// The client's programs' level for a light: 1 / (c + l d + q d^2), no end (arbvp1 Diffuse_T1, Terrain).
    float Level(const Attenuation& a, float distance);

    /// A light offered to a draw: where, its terms, its brightness (the mean of its colour's channels).
    struct Offer
    {
        Vec3 position{};
        Attenuation terms{};
        float brightness = 0.0f;
    };

    /// How much `light` gives the draw of sphere (centre, radius): brightness times its mean Level over the points.
    float Score(const Offer& light, const Vec3& centre, float radius);

    /// Whether a light at `position` of reach `end` touches the sphere: |position - centre| - radius < end.
    bool Reaches(const Vec3& position, float end, const Vec3& centre, float radius);

    /// A light's brightness: the mean of its colour's channels.
    inline float Brightness(const Vec3& colour) { return (colour.x + colour.y + colour.z) * (1.0f / 3.0f); }

    /// The map's lights by every 20-yard cell their reach (attenuationEnd, a square on x and y) covers, coarser cells when
    /// the reaches span more than kGridMaxSide cells (as LightGrid): a draw is offered every light whose reach may touch
    /// its sphere, each once.
    class ReachGrid
    {
    public:
        void Build(std::span<const Vec3> positions, std::span<const float> ends);
        bool Empty() const { return m_items.empty(); }

        /// fn(index) once for each light in the cells the sphere's square (centre +- radius on x and y) covers.
        template <class Fn>
        void Query(const Vec3& centre, float radius, Fn&& fn) const
        {
            if (m_items.empty() || !(radius >= 0.0f) || !std::isfinite(centre.x) || !std::isfinite(centre.y) || !std::isfinite(radius))
                return;
            const int64_t x0 = std::max<int64_t>(Coarse(Cell20(centre.x - radius)), m_x0);
            const int64_t x1 = std::min<int64_t>(Coarse(Cell20(centre.x + radius)), m_x0 + m_w - 1);
            const int64_t y0 = std::max<int64_t>(Coarse(Cell20(centre.y - radius)), m_y0);
            const int64_t y1 = std::min<int64_t>(Coarse(Cell20(centre.y + radius)), m_y0 + m_h - 1);
            if (x1 < x0 || y1 < y0)
                return;
            if (++m_query == 0)
            {
                std::fill(m_seen.begin(), m_seen.end(), 0u);
                m_query = 1;
            }
            for (int64_t y = y0; y <= y1; ++y)
                for (int64_t x = x0; x <= x1; ++x)
                {
                    const size_t cell = static_cast<size_t>((y - m_y0) * m_w + (x - m_x0));
                    for (uint32_t k = m_start[cell]; k < m_start[cell + 1]; ++k)
                    {
                        const uint32_t i = m_items[k];
                        if (m_seen[i] == m_query)
                            continue;
                        m_seen[i] = m_query;
                        fn(i);
                    }
                }
        }

    private:
        int64_t Coarse(int64_t cell20) const { return cell20 >= 0 ? cell20 >> m_shift : -((-cell20 + (int64_t(1) << m_shift) - 1) >> m_shift); }

        uint32_t m_shift = 0;
        int64_t m_x0 = 0, m_y0 = 0, m_w = 0, m_h = 0;
        std::vector<uint32_t> m_start; ///< m_w * m_h + 1
        std::vector<uint32_t> m_items;
        mutable std::vector<uint32_t> m_seen; ///< per light: the last query that gave it
        mutable uint32_t m_query = 0;
    };

    /// A light a draw may keep, with its score and its squared distance to the draw's centre (CM2Lighting +0x94 keeps it).
    struct Pick
    {
        const void* light = nullptr;
        float score = 0.0f;
        float distance2 = 0.0f;
    };

    // The terrain's own vertex program (MapLightTerrainVS, programs/TerrainVertex.hlsl): every map light whose reach touches
    // a chunk's sphere, not the client's 3. A vertex on the edge of two chunks lies in both spheres, so a light reaching it
    // (distance under attenuationEnd) reaches both and is given to both, and the program fades every light to 0 at its end:
    // the vertex is lit the same from either side.

    /// A box (b the least corner, t the greatest).
    struct Box
    {
        Vec3 b{}, t{};
    };

    /// Whether a light at `position` of reach `end` touches the box: its distance to the box under `end`. A chunk's ground
    /// box (its heights, not the client's sphere: CMapChunk +0x4C's top is raised to its doodads' tops, so the sphere of a
    /// chunk under a tall building reaches hundreds of lights in the air).
    bool ReachesBox(const Vec3& position, float end, const Box& box);

    /// The program's rows: c49.x the count, from c50 four a light (LightRows: wxl.maplight's).
    inline constexpr uint32_t kTerrainCountRow = 49;
    inline constexpr uint32_t kTerrainLightRow = 50;
    /// The lights the program reads at most (its MAX_LIGHTS: c50 + 4 * 48 - 1 = c241, under vs_3_0's 256 rows): 2706's
    /// chunks are reached by 43 at most with its spots, by their ground boxes.
    inline constexpr uint32_t kTerrainMaxLights = 48;

    /// One light's three rows (12 floats at `rows`): its position less the camera's (as CMapRenderChunk::SetVertexShader gives the client's,
    /// m_position = position - CWorldScene::s_activeWorldView) and 4 / attenuationEnd (the program's end window: x =
    /// saturate(d * w - 3)), its colour, its terms c l q.
    void TerrainLightRows(float* rows, const Vec3& position, const Vec3& camera, float end, const Vec3& colour,
                          const Attenuation& terms);

    /// A spot light's cone, as the rows carry it (wxl.maplight, src/api/MapLightApi.h): unit direction, cosines of its inner
    /// and outer angles.
    struct Cone
    {
        Vec3 direction{};
        float cosInner = 0.0f, cosOuter = 0.0f;
    };

    /// One light's four rows (16 floats at `rows`, WXL_MapLightRows): the terrain's three (TerrainLightRows), with the
    /// cone's inner cosine in the colour row's w and its direction and outer cosine in a fourth row (zero for a point).
    void LightRows(float* rows, const Vec3& position, const Vec3& camera, float end, const Vec3& colour, const Attenuation& terms,
                   const Cone* cone);

    /// Shared wxl.gxnative v4 48-byte NativePointLight flags (matching shaders/native/native_frame.hlsli).
    inline constexpr uint32_t kNativeLightFlagSpot   = 0x1u;
    inline constexpr uint32_t kNativeLightFlagAtten  = 0x2u;
    inline constexpr uint32_t kNativeLightFlagDirNeg = 0x4u;

    /// Packs one active map light into the 48-byte shared wxl.gxnative v4 WXL_GxNativeLight layout.
    WXL_GxNativeLight PackNativeLight(const Vec3& position, float end, const Vec3& colour, const Attenuation& terms,
                                      const Cone* cone);

    /// A spot light's cone from its record (MSLT). Not confirmed, nothing read states the convention; from 2706's and 2773's files:
    /// the light shines along +Z turned by Rz(rotation.z) * Ry(rotation.y) * Rx(rotation.x) (190 of 2706's 209 spots,
    /// about 12 yards above the ground, have rotation (pi, 0, pi): +Z turned half round x points them at the ground; the
    /// 2773 floodlights' x near pi and y of 0.3 to 1 tilt them down); its angles are the cone's whole openings (2706 has
    /// outer angles of 2.09 and 2.49 radians: as half angles they would light behind the spot), the cosines of their
    /// halves, the inner one kept above the outer.
    Cone SpotCone(const Record& light);

    /// What a cone lets through towards `toPoint` (from the light): smoothstep(cosOuter, cosInner, cos of the angle).
    float ConeFactor(const Cone& cone, const Vec3& toPoint);

    /// The `keep` best of `picks` (highest score first; ties: nearest the centre, then the order offered) moved to its front,
    /// in that order; the count kept.
    uint32_t KeepBest(std::span<Pick> picks, uint32_t keep);

    /// A SelectLights call is ours to add to only for the world's scene (World::s_m2Scene): a model frame's scene, the
    /// character screen's or any other, is the client's alone.
    inline bool ForWorld(const void* scene, const void* world) { return scene && scene == world; }

    /// The lights a draw kept (nearest first, with their squared distances) without those `drop` says (in order); the
    /// count left.
    template <class Light, class Drop>
    uint32_t Without(Light** lights, float* distance, uint32_t count, Drop&& drop)
    {
        uint32_t kept = 0;
        for (uint32_t i = 0; i < count; ++i)
        {
            if (drop(lights[i]))
                continue;
            lights[kept] = lights[i];
            distance[kept] = distance[i];
            ++kept;
        }
        return kept;
    }
}
