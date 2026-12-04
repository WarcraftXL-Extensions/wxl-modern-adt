// SPDX-License-Identifier: GPL-3.0-or-later
// The retail rows behind a character's water effects (TerrainType, SpellVisualEffectName) and the client's record they
// become. No client code: linked by the DLL and the tests.
//
// The client's own (Wow.exe 3.3.5a):
//   - footstep sprays: CGUnit_C::FootstepAnimEventHit (0x00723A50), on a footstep in a liquid whose LiquidType flags hold
//     0x2 (the entity's bit 0x200, CMap::UpdateEntity 0x007A1BC0) and less than half the unit's height deep, makes
//     CEffect::AddSpecialByPosition (0x006F93A0) with index 0 (running) or 1 (walking); the index picks an id in
//     s_specialUnitEffectIDs (0x00CA050C), filled by name from SpellVisualEffectName.dbc (0x006F7520): 0 "HARDCODED
//     Footstep Water Run Spray" (row 200, Particles\FootstepSprayWater.mdl), 1 "HARDCODED Footstep Water Walk Spray"
//     (row 201, Particles\FootstepSprayWaterWalk.mdl);
//   - ripples: CGUnit_C::CreateRipple (0x0071CBA0), in a liquid whose LiquidType flags hold 0x1 (the entity's bit 0x100),
//     makes World::CreateWaterRipple (0x0077F400) -> CWaterRipple, drawn with one of two textures named in 0x00ADF7F4
//     (CWaterRipple::Initialize 0x0079E1A0): 0 XTextures\splash\splash.blp (rings: in place, turning, entering or
//     leaving), 1 XTextures\splash\wake.blp (the wake of a unit moving: table 0x00ADAC00 = {0, 0, 1, 0}).
//
// Retail 12.1.7 (its tables; its executable is not at hand):
//   - TerrainType 11 "Water" names FootstepSprayRun 200 and FootstepSprayWalk 201 (the client's own row 11 names none:
//     it keeps the sprays by name); SpellVisualEffectName 200 and 201 name ModelFileDataID 165421
//     (particles/footstepspraywater.m2) and 165422 (particles/footstepspraywaterwalk.m2), retail's MD21 files;
//   - not confirmed: that retail takes its liquid footstep sprays from TerrainType 11, as the data suggests (no other row
//     names 200 or 201; 12 "Sea Floor" names 8094 and 8095, the sea floor's own, under water);
//   - not confirmed: that retail's ripples keep the two textures by FileDataID 220021 (xtextures/splash/splash.blp, the same
//     image re-encoded in DXT1 in 12.1.7) and 220022 (xtextures/splash/wake.blp, the same bytes); no column of
//     LiquidType, LiquidTypeXTexture, LiquidMaterial or LiquidObject names an effect for them.

#pragma once

#include "wxl/db2/SpellVisualEffectName.h"
#include "wxl/db2/TerrainType.h"

#include <cstddef>
#include <cstdint>

namespace wxl_modern_adt::effects
{
    /// The retail ground type whose sprays a footstep in a liquid makes (not confirmed, see the header).
    inline constexpr uint32_t kWaterTerrain = 11;

    /// The ripple textures by FileDataID (not confirmed, see the header): index as CWaterRipple's (0 rings, 1 wake).
    inline constexpr uint32_t kRippleTextures[2] = {220021, 220022};

    /// The client's special effect index of a footstep spray (s_specialUnitEffectIDs): 0 running, 1 walking.
    enum class Spray : uint32_t
    {
        Run = 0,
        Walk = 1,
    };

    inline const char* SprayName(Spray s) { return s == Spray::Run ? "run" : "walk"; }

    /// A retail TerrainType row's sprays.
    struct TerrainRow
    {
        uint32_t id = 0;
        uint32_t run = 0;  ///< FootstepSprayRun: a SpellVisualEffectName id
        uint32_t walk = 0; ///< FootstepSprayWalk
        uint32_t flags = 0;
        uint32_t Of(Spray s) const { return s == Spray::Run ? run : walk; }
    };

    /// A retail SpellVisualEffectName row, the fields the client's record keeps and the files.
    struct EffectRow
    {
        uint32_t id = 0;
        uint32_t model = 0;   ///< ModelFileDataID
        uint32_t texture = 0; ///< TextureFileDataID
        float scale = 1.0f;
        float minScale = 0.0f;
        float maxScale = 0.0f;
        float radius = 0.0f; ///< EffectRadius (the client's AreaEffectSize, unused by footsteps)
    };

    /// The row `id` of the typed table of wxl.db2; false when the table lacks the row.
    bool ReadTerrain(const WXL_Db2TerrainTypeApi& table, uint32_t id, TerrainRow& out);
    bool ReadEffect(const WXL_Db2SpellVisualEffectNameApi& table, uint32_t id, EffectRow& out);

    /// The client's SpellVisualEffectNameRec (3.3.5, 0x1C bytes; Effect_C.h m_effectNameRec at CEffect +0x20): the file
    /// at +0x08 is what CM2Scene::CreateModel loads, the scales bound the effect's size (CEffect::UpdateScale).
    struct EffectNameRec
    {
        int32_t id;          // 0x00
        const char* name;    // 0x04
        const char* fileName; // 0x08
        float areaEffectSize; // 0x0C
        float scale;         // 0x10
        float minAllowedScale; // 0x14
        float maxAllowedScale; // 0x18
    };
#if INTPTR_MAX == INT32_MAX
    static_assert(sizeof(EffectNameRec) == 0x1C && offsetof(EffectNameRec, fileName) == 0x08 &&
                  offsetof(EffectNameRec, scale) == 0x10 && offsetof(EffectNameRec, maxAllowedScale) == 0x18);
#endif

    /// The client's record of a retail row: its id, its model's name (which must outlive the record), its scales.
    EffectNameRec RecordOf(const EffectRow& row, const char* name, const char* fileName);
}
