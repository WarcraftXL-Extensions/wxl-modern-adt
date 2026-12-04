// SPDX-License-Identifier: GPL-3.0-or-later
// The client's liquid tables filled from rows for a test: its WowClientDB records and the liquid system's own
// database interfaces over them.

#pragma once

#include "LiquidRows.hpp"
#include "client/Types.hpp"

#include "wxl/offsets/Liquid.hpp"
#include "wxl/offsets/free/G.hpp"

#include <algorithm>
#include <deque>
#include <string>
#include <vector>

namespace liquid_tables
{
    using namespace wxl_modern_adt::client;
    namespace off = wxl::offsets;

    struct Tables
    {
        std::deque<LiquidTypeRec> types;
        std::deque<LiquidMaterialRec> materials;
        std::vector<LiquidTypeRec*> typesById;
        std::vector<LiquidMaterialRec*> materialsById;
        std::deque<std::string> names;   ///< texture names a test makes up
    };
    inline Tables g_tables;

    inline LiquidTypeRec Record(const liquid_rows::Row& r)
    {
        LiquidTypeRec t{};
        t.m_id = r.id, t.m_name = "", t.m_flags = r.flags, t.m_soundBank = r.soundBank, t.m_soundID = r.soundID;
        t.m_spellID = r.spellID, t.m_maxDarkenDepth = r.darken[0], t.m_fogDarkenIntensity = r.darken[1];
        t.m_ambDarkenIntensity = r.darken[2], t.m_dirDarkenIntensity = r.darken[3], t.m_lightID = r.lightID;
        t.m_particleScale = r.particleScale, t.m_particleMovement = r.particleMovement;
        t.m_particleTexSlots = r.particleTexSlots, t.m_materialID = r.material;
        for (int i = 0; i < 6; ++i)
            t.m_texture[i] = r.texture[i];
        for (int i = 0; i < 2; ++i)
            t.m_color[i] = static_cast<int32_t>(r.color[i]);
        for (int i = 0; i < 18; ++i)
            t.m_float[i] = r.floats[i];
        for (int i = 0; i < 4; ++i)
            t.m_int[i] = static_cast<int32_t>(r.ints[i]);
        return t;
    }

    // The liquid system reads its tables through IDatabase<T> (GetRecord in the interface's second slot).
    inline LiquidTypeRec* __fastcall TypeRecord(void*, void*, int32_t id);
    inline LiquidMaterialRec* __fastcall MaterialRecord(void*, void*, int32_t id);
    inline void* __fastcall Deleting(void* self, void*, uint32_t) { return self; }
    inline void* const kTypeTable[2] = {reinterpret_cast<void*>(&Deleting), reinterpret_cast<void*>(&TypeRecord)};
    inline void* const kMaterialTable[2] = {reinterpret_cast<void*>(&Deleting), reinterpret_cast<void*>(&MaterialRecord)};
    inline IDatabase_LiquidTypeRec g_typeDb{kTypeTable};
    inline IDatabase_LiquidMaterialRec g_materialDb{kMaterialTable};

    template <class Rec, class Db>
    Rec* Get(const Db& db, int32_t id)
    {
        return id < db.m_minID || id > db.m_maxID ? nullptr : db.m_recordsById[id - db.m_minID];
    }
    inline WowClientDB_LiquidTypeRec& TypeDb() { return *reinterpret_cast<WowClientDB_LiquidTypeRec*>(off::g_liquidTypeDB); }
    inline WowClientDB_LiquidMaterialRec& MaterialDb() { return *reinterpret_cast<WowClientDB_LiquidMaterialRec*>(off::g_liquidMaterialDB); }
    inline LiquidTypeRec* __fastcall TypeRecord(void*, void*, int32_t id) { return Get<LiquidTypeRec>(TypeDb(), id); }
    inline LiquidMaterialRec* __fastcall MaterialRecord(void*, void*, int32_t id) { return Get<LiquidMaterialRec>(MaterialDb(), id); }

    /// The liquid system's database interfaces over the client's WowClientDB records, as Liquid::Initialize sets them.
    inline void Point()
    {
        *reinterpret_cast<IDatabase_LiquidTypeRec**>(off::Liquid::s_liquidTypeDB) = &g_typeDb;
        *reinterpret_cast<IDatabase_LiquidMaterialRec**>(off::Liquid::s_liquidMaterialDB) = &g_materialDb;
    }

    /// The client's tables now hold these rows only (the WowClientDB records and the liquid system's interfaces).
    inline void Fill(const liquid_rows::Row* rows, size_t n, const int32_t (*materials)[3], size_t m,
                     const std::vector<LiquidTypeRec>& extra = {})
    {
        Tables& t = g_tables;
        t.types.clear(), t.materials.clear();
        for (size_t i = 0; i < n; ++i)
            t.types.push_back(Record(rows[i]));
        for (const LiquidTypeRec& r : extra)
            t.types.push_back(r);
        for (size_t i = 0; i < m; ++i)
            t.materials.push_back({materials[i][0], materials[i][1], materials[i][2]});
        auto index = [](auto& rows, auto& byId, auto& db) {
            int32_t lo = rows.front().m_id, hi = lo;
            for (auto& r : rows)
                lo = std::min(lo, r.m_id), hi = std::max(hi, r.m_id);
            byId.assign(hi - lo + 1, nullptr);
            for (auto& r : rows)
                byId[r.m_id - lo] = &r;
            db.m_minID = lo, db.m_maxID = hi, db.m_recordsById = byId.data();
        };
        index(t.types, t.typesById, TypeDb());
        index(t.materials, t.materialsById, MaterialDb());
        Point();
    }

    inline void FillStock()
    {
        Fill(liquid_rows::kStockTypes, std::size(liquid_rows::kStockTypes), liquid_rows::kStockMaterials,
             std::size(liquid_rows::kStockMaterials));
    }

    inline const LiquidTypeRec* Type(int32_t id) { return Get<LiquidTypeRec>(TypeDb(), id); }
}
