// SPDX-License-Identifier: GPL-3.0-or-later
// The program families and the macros of each permutation.

#include "draw/ProgramFamilies.hpp"

#include <format>

namespace wxl_modern_adt::draw::programs
{
    namespace
    {
        using slots::Shadow;

        constexpr uint32_t kPartsPerMode = slots::kPartSlots * slots::kTotals;

        constexpr Family kFamilies[] = {
            // Beside the client's single-pass families, same index (Terrain1/2: 32, Terrain3: 3 modes, 96).
            {Id::TerrainHeight1, "TerrainHeight1", false, File::TerrainPixel, Form::TerrainBeside, slots::kNone, 32, true},
            {Id::TerrainHeight2, "TerrainHeight2", false, File::TerrainPixel, Form::TerrainBeside, slots::kTerrain2, 32, true},
            {Id::TerrainHeight2_pcf, "TerrainHeight2_pcf", false, File::TerrainPixel, Form::TerrainBeside, slots::kTerrain2Pcf, 32, true},
            {Id::TerrainHeight3, "TerrainHeight3", false, File::TerrainPixel, Form::TerrainBeside, slots::kTerrain3, 96, true},
            {Id::TerrainHeight3_pcf, "TerrainHeight3_pcf", false, File::TerrainPixel, Form::TerrainBeside, slots::kTerrain3Pcf, 96, true},
            // A chunk of five to eight layers drawn in parts: (mode, total, part slot).
            {Id::TerrainHeightPass1, "TerrainHeightPass1", false, File::TerrainPixel, Form::TerrainParts, slots::kNone, kPartsPerMode, true},
            {Id::TerrainHeightPass2, "TerrainHeightPass2", false, File::TerrainPixel, Form::TerrainParts, slots::kTerrain2, kPartsPerMode, true},
            {Id::TerrainHeightPass2_pcf, "TerrainHeightPass2_pcf", false, File::TerrainPixel, Form::TerrainParts, slots::kTerrain2Pcf,
             kPartsPerMode, true},
            {Id::TerrainHeightPass3, "TerrainHeightPass3", false, File::TerrainPixel, Form::TerrainParts, slots::kTerrain3, 3 * kPartsPerMode,
             true},
            {Id::TerrainHeightPass3_pcf, "TerrainHeightPass3_pcf", false, File::TerrainPixel, Form::TerrainParts, slots::kTerrain3Pcf,
             3 * kPartsPerMode, true},
            {Id::TerrainLightsVertex, "TerrainLightsVertex", true, File::TerrainVertex, Form::TerrainLights, slots::kNone, 64, true},
            {Id::TerrainBlendMeshVertex, "TerrainBlendMeshVertex", true, File::BlendMesh, Form::Single, slots::kNone, 1, true},
            {Id::TerrainBlendMesh, "TerrainBlendMesh", false, File::BlendMesh, Form::BlendMesh, slots::kNone, 32, true},
            {Id::RetailWaterVertex, "RetailWaterVertex", true, File::RetailWater, Form::WaterLights, slots::kNone, 4, true},
            {Id::RetailWater, "RetailWater", false, File::RetailWater, Form::WaterSpecular, slots::kNone, 2, true},
            {Id::RetailSurfaceVertex, "RetailSurfaceVertex", true, File::RetailSurface, Form::Single, slots::kNone, 1, true},
            {Id::RetailSurface, "RetailSurface", false, File::RetailSurface, Form::SurfaceKind, slots::kNone, 2, true},
            // The fog passes' programs, made on the Direct3D 9 device by the passes (fog/FogDevice.cpp, fog/FogWallDevice.cpp,
            // fog/VolumeFogDevice.cpp); the march's vertex program also serves the composite.
            {Id::RetailFogVertex, "RetailFogVertex", true, File::RetailFog, Form::Single, slots::kNone, 1, false},
            {Id::RetailFog, "RetailFog", false, File::RetailFog, Form::Single, slots::kNone, 1, false},
            {Id::FogVolumeVertex, "FogVolumeVertex", true, File::FogVolume, Form::Single, slots::kNone, 1, false},
            {Id::FogVolume, "FogVolume", false, File::FogVolume, Form::Single, slots::kNone, 1, false},
            {Id::FogWallVertex, "FogWallVertex", true, File::FogWall, Form::Single, slots::kNone, 1, false},
            {Id::FogWall, "FogWall", false, File::FogWall, Form::Single, slots::kNone, 1, false},
            {Id::VolumeFogVertex, "VolumeFogVertex", true, File::VolumeFogMarch, Form::Single, slots::kNone, 1, false},
            {Id::VolumeFogMarch, "VolumeFogMarch", false, File::VolumeFogMarch, Form::Single, slots::kNone, 1, false},
            {Id::VolumeFogComposite, "VolumeFogComposite", false, File::VolumeFogComposite, Form::Single, slots::kNone, 1, false},
        };
        constexpr uint32_t kCount = sizeof kFamilies / sizeof kFamilies[0];

        constexpr bool InOrder()
        {
            for (uint32_t i = 0; i < kCount; ++i)
                if (IndexOf(kFamilies[i].id) != i)
                    return false;
            return kCount == static_cast<uint32_t>(Id::Count);
        }
        static_assert(InOrder(), "the families' table follows Id");

        /// A parts family's permutation: its mode, the chunk's layers, the part and whether layer 0 is cube-mapped. A slot
        /// no chunk of that total draws (past its last part) is compiled as the first part's.
        struct Part
        {
            uint32_t mode, total, part;
            bool env;
        };
        Part DecodePart(Shadow shadow, uint32_t permutation)
        {
            const uint32_t slot = permutation % slots::kPartSlots;
            Part p{permutation / kPartsPerMode + 1, permutation / slots::kPartSlots % slots::kTotals + 5, slot < 2 ? 0 : slot - 1, slot == 1};
            if (p.part >= slots::Parts(shadow, p.total))
                p.part = 0, p.env = false;
            return p;
        }

        /// The sampler a texture is bound to, as the draw binds it (draw/HeightDraw.cpp, draw/BlendMeshes.cpp).
        slots::Map MapOf(const Family& family, uint32_t permutation)
        {
            if (family.form == Form::TerrainBeside) {
                const TerrainIndex t = DecodeTerrain(family.shadow, permutation);
                const bool cascades = family.shadow >= slots::kTerrain3 && t.mode >= 2;
                const bool readsBlend = t.layers > 1 || t.big || !cascades;
                return slots::MapOf(family.shadow, 0, t.layers, readsBlend, false, t.layers > 1 ? t.layers : 0);
            }
            if (family.form == Form::TerrainParts) {
                const Part p = DecodePart(family.shadow, permutation);
                const uint32_t per = slots::PartLayers(family.shadow, p.total), from = p.part * per;
                return slots::MapOf(family.shadow, from, p.total - from < per ? p.total - from : per, true, true, p.total);
            }
            if (family.form == Form::BlendMesh)
                return slots::BlendMeshMap(permutation % 4 + 1, permutation / 16 != 0);
            return {};
        }

        std::string Samplers(const slots::Map& map)
        {
            std::string text;
            for (uint32_t k = 0; k < slots::kMaxLayers; ++k)
                if (map.layer[k] >= 0)
                    text += std::format("#define S_L{} {}\n", k, static_cast<int>(map.layer[k]));
            if (map.blend >= 0)
                text += std::format("#define S_BLEND {}\n", static_cast<int>(map.blend));
            if (map.extra >= 0)
                text += std::format("#define S_EXTRA {}\n", static_cast<int>(map.extra));
            for (uint32_t k = 0; k < slots::kMaxLayers; ++k)
                if (map.height[k] >= 0)
                    text += std::format("#define S_H{} {}\n", k, static_cast<int>(map.height[k]));
            if (map.material >= 0)
                text += std::format("#define S_MATERIAL {}\n", static_cast<int>(map.material));
            return text;
        }

        uint32_t Mask(const slots::Map& map)
        {
            uint32_t mask = 0;
            auto add = [&](int8_t slot) { mask |= slot >= 0 ? 1u << slot : 0u; };
            for (uint32_t k = 0; k < slots::kMaxLayers; ++k) {
                add(map.layer[k]);
                add(map.height[k]);
            }
            add(map.blend);
            add(map.extra);
            add(map.material);
            return mask;
        }
    }

    uint32_t FamilyCount() { return kCount; }

    const Family& FamilyAt(uint32_t index) { return kFamilies[index < kCount ? index : 0]; }

    TerrainIndex DecodeTerrain(Shadow shadow, uint32_t index)
    {
        const bool cascades = shadow >= slots::kTerrain3;
        TerrainIndex t;
        t.unlit = (index / (cascades ? 48 : 16)) % 2 != 0;
        t.big = (index / (cascades ? 24 : 8)) % 2 != 0;
        t.mode = cascades ? index / 8 % 3 + 1 : 1;
        t.layers = index / 2 % 4 + 1;
        t.env = index % 2 != 0;
        return t;
    }

    std::string Macros(const Family& family, uint32_t permutation)
    {
        std::string text = std::format("#define VERTEX {}\n", family.vertex ? 1 : 0);
        switch (family.form) {
        case Form::Single:
            break;
        case Form::TerrainBeside: {
            const TerrainIndex t = DecodeTerrain(family.shadow, permutation);
            text += std::format("#define LAYERS {}\n#define BIG {}\n#define ENV {}\n#define UNLIT {}\n#define SHADOW {}\n#define MODE {}\n"
                                "#define TOTAL 0\n#define FIRST 0\n#define COUNT {}\n",
                                t.layers, t.big ? 1 : 0, t.env ? 1 : 0, t.unlit ? 1 : 0, static_cast<uint32_t>(family.shadow), t.mode, t.layers);
            text += Samplers(MapOf(family, permutation));
            break;
        }
        case Form::TerrainParts: {
            // The vertex program carries four layers; the parts sum their layers' shares and read the lit masks (c29, c30).
            const Part p = DecodePart(family.shadow, permutation);
            const uint32_t per = slots::PartLayers(family.shadow, p.total), from = p.part * per;
            text += std::format("#define LAYERS 4\n#define BIG 1\n#define ENV {}\n#define UNLIT 0\n#define SHADOW {}\n#define MODE {}\n"
                                "#define TOTAL {}\n#define FIRST {}\n#define COUNT {}\n",
                                p.env ? 1 : 0, static_cast<uint32_t>(family.shadow), p.mode, p.total, from,
                                p.total - from < per ? p.total - from : per);
            text += Samplers(MapOf(family, permutation));
            break;
        }
        case Form::TerrainLights:
            text += std::format("#define LAYERS {}\n#define SPEC {}\n#define VCOL {}\n#define ENV {}\n#define SHADOW {}\n", permutation / 16 % 4 + 1,
                                permutation / 8 % 2, permutation / 4 % 2, permutation / 2 % 2, permutation % 2);
            break;
        case Form::BlendMesh:
            text += std::format("#define LAYERS {}\n#define BIG {}\n#define ENV {}\n#define HEIGHT {}\n", permutation % 4 + 1, permutation / 4 % 2,
                                permutation / 8 % 2, permutation / 16 % 2);
            text += Samplers(MapOf(family, permutation));
            break;
        case Form::WaterLights:
            text += std::format("#define LIGHTS {}\n", permutation);
            break;
        case Form::WaterSpecular:
            text += std::format("#define SPEC {}\n", permutation);
            break;
        case Form::SurfaceKind:
            text += std::format("#define KIND {}\n", permutation);
            break;
        }
        return text;
    }

    uint32_t BoundSamplers(const Family& family, uint32_t permutation)
    {
        if (family.form != Form::TerrainBeside && family.form != Form::TerrainParts && family.form != Form::BlendMesh)
            return 0;
        uint32_t mask = Mask(MapOf(family, permutation));
        if (family.form != Form::BlendMesh)
            for (uint32_t s = 0; s < slots::kSamplers; ++s)
                mask |= slots::ShadowSlot(family.shadow, s) ? 1u << s : 0u;
        return mask;
    }
}
