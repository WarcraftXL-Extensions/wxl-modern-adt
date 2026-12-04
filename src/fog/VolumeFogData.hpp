// SPDX-License-Identifier: GPL-3.0-or-later
// The newer client's volumetric fogs of a map (<map>_fogs.wdt) and its placed point lights (<map>_lgt.wdt), read as the
// files hold them, and what the volumetric fog pass makes of them (no client code, no device: the tests link it).
//
// Sourced: the chunk layouts ("_fogs": MVER, VFOG 0x68, VFEX 0x60, VFE2 0xB0; "_lgt": MVER 20, MPL3 0x38),
// held over the whole corpus by format/extra/WdtFogsV2.cpp and WdtLgtV20.cpp. In VFOG: colour, position, rotation (a
// quaternion), modelFileDataId (the volume's shape), fogLevel (filtered by the client's volumeFogLevel) and id are named in
// the format description; intensity[3], radius[3], animationPeriods[4] and flags are not explained there. In VFEX only the
// first word and VFOG_ID are named. The newer client fills a froxel volume from these on its compute shaders (volumefogcompute,
// volumefogmaterialinjection, volumefoglightscatter), disassembled since but
// not the CPU code that fills their registers: how each field is used is not known here. Every use below that no source
// gives is a chosen value (not confirmed).

#pragma once

#include "fog/VolumetricFog.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace wxl_modern_adt::fog
{
    /// One VFOG entry with its VFEX.
    struct FogVolumeDef
    {
        uint32_t id = 0;
        float colour[3] = {};       ///< VFOG +0x00, 1 = 255
        float intensity[3] = {};    ///< VFOG +0x0C (2706: 0.003..0.03, 0.5..1, 95..300)
        float unknown18 = 0.0f;     ///< VFOG +0x18
        float position[3] = {};     ///< VFOG +0x1C, map coordinates (the client's world x, y, z)
        float rotation[4] = {};     ///< VFOG +0x2C, quaternion x, y, z, w
        float radius[3] = {};       ///< VFOG +0x3C (2706: 1000 or 1200, 100 or 200, 1 or 1.5)
        int32_t periods[4] = {};    ///< VFOG +0x48 (2706: 10000, 20000, 50000, 60000 everywhere)
        uint32_t flags = 0;         ///< VFOG +0x58 (2706: 0x1, 0x3, 0x9, 0xB)
        uint32_t model = 0;         ///< VFOG +0x5C, the shape's M2 (FileDataID; 0: errorcube)
        uint32_t level = 0;         ///< VFOG +0x60, drawn when <= the client's volumeFogLevel
        bool hasExtra = false;
        float extra[16] = {};       ///< VFEX +0x04 (2706: three sizes, then ones)
    };

    /// One point light of the map (read by maplight::Parse, src/maplight/MapLights.hpp: MPL3 / MPL2).
    struct PointLightDef
    {
        float position[3] = {};
        float colour[3] = {};       ///< CImVector (B, G, R, A) / 255
        float attenuationStart = 0.0f, attenuationEnd = 0.0f, intensity = 0.0f;
        bool spot = false;          ///< a spot (MSLT, MapLightSpots): lit through its cone
        float direction[3] = {};    ///< a spot's direction (maplight::SpotCone)
        float cosInner = 0.0f, cosOuter = 0.0f;
    };

    /// The fogs of a _fogs.wdt (VFEX joined by VFOG_ID); false, with `why`, when the file is not one.
    bool ReadFogVolumes(const uint8_t* data, size_t size, std::vector<FogVolumeDef>& out, std::string& why);

    /// A volume as the pass draws it: an oriented box around the camera-relative centre.
    struct VolumeBox
    {
        float centre[3] = {};      ///< world
        float axis[3][3] = {};     ///< the box's x, y, z in world axes (unit)
        float half[3] = {};        ///< half sizes, yards
        float density = 0.0f;      ///< extinction a yard
        float noise = 0.0f;        ///< how much of the density the noise takes away, 0..1
        float falloff = 0.0f;      ///< yards over which the density halves upward from the box's floor (0: none)
        float soft = 0.5f;         ///< the share of the radius over which the density falls to 0 at the surface
        float fadeStart = 0.0f, fadeEnd = 0.0f;  ///< camera distance to the box over which it fades out
        float colour[3] = {};
    };

    /// The box of a volume. Every use here is a chosen value (not confirmed): the centre at VFOG's position; the sizes VFEX's first three floats (420,
    /// 310, 180 on 2706's 1763: the only values there that read as yards) as full sizes, 40 yards a side when no VFEX; the
    /// axes from the quaternion; intensity[0] the extinction a yard (0.003 to 0.03: a quarter to all of the light gone over
    /// 10 to 100 yards), intensity[1] the noise's share, intensity[2] the height over which the density halves (95 to 300,
    /// about the boxes' heights); radius[0] the camera distance at which the volume is gone, radius[1] the width of that
    /// fade; the shape the box's inscribed ellipsoid (the boxes' corners and flat faces showed as cubes), its density falling
    /// to 0 at its surface over half radius[2] of its radius (radius[2] 1 or 1.5 on 2706: a half or three quarters; held
    /// to 0.25 .. 0.9).
    VolumeBox BoxOf(const FogVolumeDef& v);

    /// The camera's distance to the box (0 inside).
    float DistanceToBox(const VolumeBox& b, const float (&camera)[3]);

    /// How much of the volume is drawn at that distance (1 near, 0 past fadeEnd).
    float DistanceFade(const VolumeBox& b, float distance);

    /// Where a ray (origin and unit direction, world) crosses the box (its corners included; the pass marches the ellipsoid): [enter, leave] in yards along it, false when it
    /// misses (or leaves behind the origin).
    bool RayBox(const VolumeBox& b, const float (&origin)[3], const float (&dir)[3], float& enter, float& leave);

    /// The noise's offset at `ms` milliseconds, in noise tiles: each axis wraps over its period (periods[0], [1], [2]
    /// for x, y, z). animationPeriods are read as the noise's scroll periods in milliseconds (not confirmed).
    void NoiseOffset(const FogVolumeDef& v, uint64_t ms, float (&out)[3]);

    /// A VFOG as a source of the native volumetric fog (fog/VolumetricFog.hpp Vfog: retail's material injection program, its
    /// structure sourced). Which field fills which register is a chosen value throughout (not confirmed), chosen so that both generations of
    /// records read sensibly (2706 and 2773: intensity (0.003..0.03, 0.5..1, 95..1250), shape models; 2863 and 2910's newer
    /// ones: intensity (0.015..0.7, 1, 1), model 0):
    ///   - the box as BoxOf (position, quaternion, VFEX's three sizes as full sizes, 40 yards without a VFEX);
    ///   - the ellipsoid (permutation 004) when the VFOG names a shape model, the box (000) when its model is 0 (the
    ///     model the files name then is a plain cube);
    ///   - intensity[0] the density a yard (cb1[17].x), times `density`; the colour cb1[18];
    ///   - _unk18 the edge's softness (cb1[21].z; 1 in every record seen), radius[2] its exponent (cb1[21].w);
    ///   - radius[0] and radius[1] the far fade by view depth (cb1[24].x, .y; nothing past radius[0]);
    ///   - intensity[1] the density's share near the eye and intensity[2] the yards over which it comes back (cb1[23]):
    ///     1 and 1 in the newer records (no near fade), 0.5..1 over 95..1250 yards in the older;
    ///   - the noise's two layers (cb1[19], cb1[20]): `tiles[0]` and `tiles[1]` tiles a yard, drifting one tile every
    ///     animationPeriods[2] ms along x and [3] along y (the second layer the other way round).
    volumetric::Vfog NativeVfog(const FogVolumeDef& v, const float (&camera)[3], double seconds, const float (&tiles)[2], float density);

    /// A 32 x 32 x 32 tileable noise (0..255), value noise of two octaves, the same for a seed: what the pass reads. Not
    /// retail's (whose noise the compute shaders hold); the noise here is a chosen substitute.
    std::vector<uint8_t> MakeNoise(uint32_t size, uint32_t seed);
}
