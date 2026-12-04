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

#include <cstddef>
#include <cstdint>

namespace wxl_modern_adt::effects
{
    /// One physical field of a table, in file order (an array has elements > 1).
    struct Column
    {
        const char* name;
        uint16_t elements = 1;
    };

    // TerrainType 12.1.7: WDC5, 5 fields, ID in the id list, in file order: 0 TerrainDesc (string), 1 FootstepSprayRun,
    // 2 FootstepSprayWalk, 3 SoundID, 4 Flags. The names are the ones the reader asks the typed table of wxl.db2 by;
    // the layout hash (7A6E1ECD) is used by the tests, which decode the file by a declared layout.
    inline constexpr Column kTerrainColumns[] = {
        {"TerrainDesc"}, {"FootstepSprayRun"}, {"FootstepSprayWalk"}, {"SoundID"}, {"Flags"},
    };
    inline constexpr const char* kTerrainFile = "DBFilesClient\\terraintype.db2";
    inline constexpr uint32_t kTerrainLayout = 0x7A6E1ECDu;

    // SpellVisualEffectName 12.1.7: WDC5, 16 fields, 16-byte records, ID in the id list, layout 2245CEE6 (used by the
    // tests). Fields in file order (read in this order, row 200 gives ModelFileDataID 165421, Scale 1,
    // MinAllowedScale 0.01, MaxAllowedScale 100, Alpha 1); the names are the ones the reader asks the typed table by.
    inline constexpr Column kEffectColumns[] = {
        {"ModelFileDataID"}, {"BaseMissileSpeed"}, {"Scale"}, {"MinAllowedScale"}, {"MaxAllowedScale"}, {"Alpha"},
        {"Flags"}, {"TextureFileDataID"}, {"EffectRadius"}, {"Type"}, {"GenericID"}, {"RibbonQualityID"},
        {"DissolveEffectID"}, {"ModelPosition"}, {"Field_9_1_0_38549_014"}, {"Field_11_0_0_54210_015"},
    };
    inline constexpr const char* kEffectFile = "DBFilesClient\\spellvisualeffectname.db2";
    inline constexpr uint32_t kEffectLayout = 0x2245CEE6u;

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

    /// A table's rows by id, as the reader asks for them (the typed table of wxl.db2 in the client, wxl-db2's table in the tests).
    class Rows
    {
    public:
        virtual ~Rows() = default;
        virtual bool Has(uint32_t id) const = 0;
        /// A field's raw 32 bits (a float's bits for a float field), 0 when unknown.
        virtual uint32_t Value(uint32_t id, const char* field, uint32_t element = 0) const = 0;
    };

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

    /// False when the table lacks the row.
    bool ReadTerrain(const Rows& rows, uint32_t id, TerrainRow& out);
    bool ReadEffect(const Rows& rows, uint32_t id, EffectRow& out);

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
