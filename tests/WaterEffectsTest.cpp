// SPDX-License-Identifier: GPL-3.0-or-later
// A character's water effects from the retail rows: the rows read through the typed tables of wxl.db2 on made-up rows,
// the client's record they become.

#include "Check.hpp"
#include "effects/Sprays.hpp"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>

namespace
{
    using namespace wxl_modern_adt::effects;
    using test::Check;

    bool Near(float a, float b) { return std::fabs(a - b) <= 1e-4f * std::fmax(1.0f, std::fabs(b)); }

    /// Made-up rows by id behind the typed tables' function tables: Find, the entry the reader calls.
    std::map<uint32_t, WXL_Db2TerrainTypeRow> g_terrainRows;
    std::map<uint32_t, WXL_Db2SpellVisualEffectNameRow> g_effectRows;

    template <class Row>
    int RowOf(const std::map<uint32_t, Row>& rows, uint32_t id, Row* out)
    {
        const auto found = rows.find(id);
        if (found == rows.end())
            return 0;
        *out = found->second;
        return 1;
    }

    WXL_Db2TerrainTypeApi TerrainApi()
    {
        WXL_Db2TerrainTypeApi api{};
        api.structSize = sizeof api;
        api.apiVersion = WXL_DB2_TERRAIN_TYPE_API_VERSION;
        api.Status = []() -> int { return 1; };
        api.Find = [](uint32_t id, WXL_Db2TerrainTypeRow* out) { return RowOf(g_terrainRows, id, out); };
        return api;
    }

    WXL_Db2SpellVisualEffectNameApi EffectApi()
    {
        WXL_Db2SpellVisualEffectNameApi api{};
        api.structSize = sizeof api;
        api.apiVersion = WXL_DB2_SPELL_VISUAL_EFFECT_NAME_API_VERSION;
        api.Status = []() -> int { return 1; };
        api.Find = [](uint32_t id, WXL_Db2SpellVisualEffectNameRow* out) { return RowOf(g_effectRows, id, out); };
        return api;
    }

    void MadeUp()
    {
        WXL_Db2TerrainTypeRow water{};
        water.structSize = sizeof water;
        water.id = 11;
        water.footstepSprayRun = 200;
        water.footstepSprayWalk = 201;
        water.flags = 1;
        g_terrainRows[11] = water;
        const WXL_Db2TerrainTypeApi terrain = TerrainApi();
        TerrainRow t;
        Check(ReadTerrain(terrain, 11, t) && t.Of(Spray::Run) == 200 && t.Of(Spray::Walk) == 201 && t.flags == 1,
              "a TerrainType row gives its run and walk sprays by the client's index (0 run, 1 walk)");
        Check(!ReadTerrain(terrain, 12, t), "a row the table lacks is refused");

        WXL_Db2SpellVisualEffectNameRow spray{};
        spray.structSize = sizeof spray;
        spray.id = 200;
        spray.modelFileDataId = 165421;
        spray.textureFileDataId = 0;
        spray.scale = 1.0f;
        spray.minAllowedScale = 0.01f;
        spray.maxAllowedScale = 100.0f;
        spray.effectRadius = 0.0f;
        g_effectRows[200] = spray;
        const WXL_Db2SpellVisualEffectNameApi effects = EffectApi();
        EffectRow e;
        Check(ReadEffect(effects, 200, e) && e.model == 165421 && Near(e.scale, 1.0f) && Near(e.minScale, 0.01f) &&
                  Near(e.maxScale, 100.0f),
              "a SpellVisualEffectName row gives its model and its scales");
        Check(!ReadEffect(effects, 201, e), "an effect the table lacks is refused");
        const char* file = "particles\\footstepspraywater.m2";
        const EffectNameRec rec = RecordOf(e, "SpellVisualEffectName 200 (retail)", file);
        Check(rec.id == 200 && rec.fileName == file && Near(rec.scale, 1.0f) && Near(rec.minAllowedScale, 0.01f) &&
                  Near(rec.maxAllowedScale, 100.0f),
              "the client's record names the model's file and keeps the row's id and scales");
        const auto* bytes = reinterpret_cast<const uint8_t*>(&rec);
        const char* atFile;
        std::memcpy(&atFile, bytes + 0x08, sizeof atFile);
        float atScale;
        std::memcpy(&atScale, bytes + 0x10, sizeof atScale);
        Check(atFile == file && Near(atScale, 1.0f), "the file at +0x08 and the scale at +0x10, where CEffect reads them");
    }
}

int main()
{
    MadeUp();
    return test::Result();
}
