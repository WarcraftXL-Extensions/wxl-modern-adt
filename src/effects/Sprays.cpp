// SPDX-License-Identifier: GPL-3.0-or-later
// The retail rows behind a character's water effects, read through the typed tables of wxl.db2 (effects/Sprays.hpp).

#include "effects/Sprays.hpp"

namespace wxl_modern_adt::effects
{
    bool ReadTerrain(const WXL_Db2TerrainTypeApi& table, uint32_t id, TerrainRow& out)
    {
        WXL_Db2TerrainTypeRow row{};
        row.structSize = sizeof row;
        if (!table.Find(id, &row))
            return false;
        out.id = id;
        out.run = row.footstepSprayRun;
        out.walk = row.footstepSprayWalk;
        out.flags = row.flags;
        return true;
    }

    bool ReadEffect(const WXL_Db2SpellVisualEffectNameApi& table, uint32_t id, EffectRow& out)
    {
        WXL_Db2SpellVisualEffectNameRow row{};
        row.structSize = sizeof row;
        if (!table.Find(id, &row))
            return false;
        out.id = id;
        out.model = row.modelFileDataId;
        out.texture = row.textureFileDataId;
        out.scale = row.scale;
        out.minScale = row.minAllowedScale;
        out.maxScale = row.maxAllowedScale;
        out.radius = row.effectRadius;
        return true;
    }

    EffectNameRec RecordOf(const EffectRow& row, const char* name, const char* fileName)
    {
        return {static_cast<int32_t>(row.id), name, fileName, row.radius, row.scale, row.minScale, row.maxScale};
    }
}
