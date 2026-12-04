// SPDX-License-Identifier: GPL-3.0-or-later
// The retail rows behind a character's water effects, read by field name (effects/Sprays.hpp).

#include "effects/Sprays.hpp"

#include <bit>

namespace wxl_modern_adt::effects
{
    namespace
    {
        float Float(const Rows& rows, uint32_t id, const char* field) { return std::bit_cast<float>(rows.Value(id, field)); }
    }

    bool ReadTerrain(const Rows& rows, uint32_t id, TerrainRow& out)
    {
        if (!rows.Has(id))
            return false;
        out.id = id;
        out.run = rows.Value(id, "FootstepSprayRun");
        out.walk = rows.Value(id, "FootstepSprayWalk");
        out.flags = rows.Value(id, "Flags");
        return true;
    }

    bool ReadEffect(const Rows& rows, uint32_t id, EffectRow& out)
    {
        if (!rows.Has(id))
            return false;
        out.id = id;
        out.model = rows.Value(id, "ModelFileDataID");
        out.texture = rows.Value(id, "TextureFileDataID");
        out.scale = Float(rows, id, "Scale");
        out.minScale = Float(rows, id, "MinAllowedScale");
        out.maxScale = Float(rows, id, "MaxAllowedScale");
        out.radius = Float(rows, id, "EffectRadius");
        return true;
    }

    EffectNameRec RecordOf(const EffectRow& row, const char* name, const char* fileName)
    {
        return {static_cast<int32_t>(row.id), name, fileName, row.radius, row.scale, row.minScale, row.maxScale};
    }
}
