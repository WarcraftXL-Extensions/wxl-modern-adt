// SPDX-License-Identifier: GPL-3.0-or-later
// A character's water effects from the retail rows: the rows read by field name on made-up tables, the client's record
// they become; with the retail tables (WXL_EFFECTS_DB2: a folder holding terraintype.db2 and spellvisualeffectname.db2,
// read by wxl-db2's decoder, the reference client's or an export's patch-db) TerrainType 11's sprays and their rows.

#include "Check.hpp"
#include "effects/Sprays.hpp"

#ifdef WXL_EFFECTS_DB2_DECODE
#include "table/Db2Table.hpp"
#endif

#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace
{
    using namespace wxl_modern_adt::effects;
    using test::Check;

    bool Near(float a, float b) { return std::fabs(a - b) <= 1e-4f * std::fmax(1.0f, std::fabs(b)); }

    /// Made-up rows: id -> field -> value.
    class FakeRows final : public Rows
    {
    public:
        std::map<uint32_t, std::map<std::string, uint32_t>> rows;
        bool Has(uint32_t id) const override { return rows.count(id) != 0; }
        uint32_t Value(uint32_t id, const char* field, uint32_t) const override
        {
            const auto r = rows.find(id);
            if (r == rows.end())
                return 0;
            const auto f = r->second.find(field);
            return f == r->second.end() ? 0 : f->second;
        }
    };

    void MadeUp()
    {
        FakeRows terrain;
        terrain.rows[11] = {{"FootstepSprayRun", 200}, {"FootstepSprayWalk", 201}, {"Flags", 1}};
        TerrainRow t;
        Check(ReadTerrain(terrain, 11, t) && t.Of(Spray::Run) == 200 && t.Of(Spray::Walk) == 201 && t.flags == 1,
              "a TerrainType row gives its run and walk sprays by the client's index (0 run, 1 walk)");
        Check(!ReadTerrain(terrain, 12, t), "a row the table lacks is refused");

        FakeRows effects;
        effects.rows[200] = {{"ModelFileDataID", 165421},
                             {"TextureFileDataID", 0},
                             {"Scale", std::bit_cast<uint32_t>(1.0f)},
                             {"MinAllowedScale", std::bit_cast<uint32_t>(0.01f)},
                             {"MaxAllowedScale", std::bit_cast<uint32_t>(100.0f)},
                             {"EffectRadius", std::bit_cast<uint32_t>(0.0f)}};
        EffectRow e;
        Check(ReadEffect(effects, 200, e) && e.model == 165421 && Near(e.scale, 1.0f) && Near(e.minScale, 0.01f) &&
                  Near(e.maxScale, 100.0f),
              "a SpellVisualEffectName row gives its model and its scales (floats by their bits)");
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

#ifdef WXL_EFFECTS_DB2_DECODE
    std::vector<uint8_t> Bytes(const std::string& path)
    {
        std::ifstream in(path, std::ios::binary);
        return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    }

    class TableRows final : public Rows
    {
    public:
        explicit TableRows(const wxl_db2::Table& t) : m_t(t) {}
        bool Has(uint32_t id) const override { return m_t.Find(id) != nullptr; }
        uint32_t Value(uint32_t id, const char* field, uint32_t element) const override
        {
            const auto* row = m_t.Find(id);
            return row ? m_t.Value(*row, field, element) : 0;
        }

    private:
        const wxl_db2::Table& m_t;
    };

    template <size_t N>
    bool Decode(wxl_db2::Table& t, const std::string& folder, const char* file, uint32_t layout, const Column (&columns)[N])
    {
        std::vector<wxl_db2::Field> fields;
        for (const Column& c : columns)
            fields.push_back({c.name, c.elements});
        const char* name = std::strrchr(file, '\\') + 1;
        const wxl_db2::Definition definition{name, file, layout, fields};
        const std::vector<uint8_t> bytes = Bytes(folder + "/" + name);
        std::string error;
        const bool ok = !bytes.empty() && t.LoadBytes(definition, bytes.data(), bytes.size(), &error);
        if (!ok)
            std::printf("     %s: %s\n", name, error.c_str());
        return ok;
    }

    void Retail(const std::string& folder)
    {
        wxl_db2::Table terrain, effects;
        const bool loaded = Decode(terrain, folder, kTerrainFile, kTerrainLayout, kTerrainColumns) &&
                            Decode(effects, folder, kEffectFile, kEffectLayout, kEffectColumns);
        Check(loaded, "the retail TerrainType and SpellVisualEffectName read in the declared field order and layout");
        if (!loaded)
            return;
        const TableRows terrainRows(terrain), effectRows(effects);
        TerrainRow water;
        Check(ReadTerrain(terrainRows, kWaterTerrain, water) && water.run == 200 && water.walk == 201,
              "TerrainType 11 (Water) names the sprays 200 (run) and 201 (walk), the client's HARDCODED water sprays' ids");
        Check(std::string(terrain.String(*terrain.Find(kWaterTerrain), "TerrainDesc")) == "Water", "row 11 is 'Water'");
        EffectRow run, walk;
        Check(ReadEffect(effectRows, 200, run) && run.model == 165421 && Near(run.scale, 1.0f) && Near(run.minScale, 0.01f) &&
                  Near(run.maxScale, 100.0f),
              "SpellVisualEffectName 200: model 165421 (particles/footstepspraywater.m2), scale 1 [0.01, 100]");
        Check(ReadEffect(effectRows, 201, walk) && walk.model == 165422 && Near(walk.scale, 1.0f),
              "SpellVisualEffectName 201: model 165422 (particles/footstepspraywaterwalk.m2), scale 1");
    }
#endif
}

int main()
{
    MadeUp();
#ifdef WXL_EFFECTS_DB2_DECODE
    if (const char* folder = std::getenv("WXL_EFFECTS_DB2"); folder && *folder)
        Retail(folder);
    else
        std::printf("skip the retail rows: WXL_EFFECTS_DB2 names no folder\n");
#else
    std::printf("skip the retail rows: built without wxl-db2's sources (WXL_DB2_SOURCE)\n");
#endif
    return test::Result();
}
