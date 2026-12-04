// SPDX-License-Identifier: GPL-3.0-or-later
// A character's water effects from the retail rows (effects/WaterEffects.hpp; the evidence in effects/Sprays.hpp).
//
// Footstep sprays: CEffect::AddSpecialByPosition (0x006F93A0) is the client's one maker of the two sprays (indexes 0 and 1,
// CGUnit_C::FootstepAnimEventHit 0x00723A50 its only caller for them); for those it is made here as the client makes it
// (Effect_C.cpp, the function's own instructions), the record being the retail row's instead of the .dbc's. Its other
// indexes, or a spray whose rows or file are missing, go to the client's own.
// Ripples: the client makes and draws them; their two textures are named by FileDataID when CWaterRipple::Initialize
// (0x0079E1A0) makes them, and each kind is told with the unit's liquid type and its LiquidType row.

#include "effects/WaterEffects.hpp"
#include "effects/Sprays.hpp"

#include "bind/FileNames.hpp"
#include "gen/Types.gen.hpp"

#include "wxl/Db2.hpp"
#include "wxl/Hook.hpp"
#include "wxl/Log.hpp"
#include "wxl/db2/SpellVisualEffectName.h"
#include "wxl/db2/TerrainType.h"
#include "wxl/offsets/CEffect.hpp"
#include "wxl/offsets/CGUnit_C.hpp"
#include "wxl/offsets/CM2Model.hpp"
#include "wxl/offsets/CM2Scene.hpp"
#include "wxl/offsets/WaterRipple.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/free/C.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/S.hpp"

#include <bit>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <tuple>

namespace wxl_modern_adt::effects
{
    namespace
    {
        namespace stock
        {
            // CEffect::AddSpecialByPosition: thiscall (index, x, y, z, owner guid, flags, sequence callback), ret 0x1C.
            using AddSpecialFn = void(__fastcall*)(void* effect, void* edx, int32_t index, float x, float y, float z,
                                                   const uint32_t* guid, uint32_t flags, void* callback);
            // CGUnit_C::CreateRipple: thiscall (0 from CGUnit_C::PreAnimate, 201 from UpdateLiquidMovementState when the
            // unit crosses 0.4 of its height: entering or leaving), ret 4.
            using CreateRippleFn = void(__fastcall*)(void* unit, void* edx, uint32_t reason);
            // World::CreateWaterRipple: cdecl (position, angle, size, alpha, fade, speed, texture index, the active player's).
            using WorldRippleFn = void(__cdecl*)(const float* position, float angle, float size, float alpha, float fade, float speed,
                                                 uint32_t texture, uint32_t player);
            // CWaterRipple::Initialize: its textures and programs (from CMap::Initialize at the client's start).
            using RippleInitFn = void(__cdecl*)();

            // ClntObjMgrObjectPtr (0x004D4DB0, cdecl): guid low, high, type mask (8: unit), file, line.
            inline const auto ObjectPtr = reinterpret_cast<uint8_t*(__cdecl*)(uint32_t, uint32_t, uint32_t, const char*, int32_t)>(::wxl::offsets::ClntObjMgrObjectPtr);
            // CM2Scene::CreateModel (0x0081F8F0, thiscall): name, flags.
            inline const auto CreateModel = reinterpret_cast<void*(__fastcall*)(void* scene, void*, const char* name, uint32_t flags)>(::wxl::offsets::CM2Scene::CreateModel);
            // CM2Model::SetLoadedCallback (0x008251B0), SetSequenceCallback (0x00823FE0), SetEventCallback (0x00824060): thiscall.
            inline const auto SetLoadedCallback = reinterpret_cast<void(__fastcall*)(void* model, void*, uintptr_t fn, void* arg)>(::wxl::offsets::CM2Model::SetLoadedCallback);
            inline const auto SetSequenceCallback = reinterpret_cast<void(__fastcall*)(void* model, void*, void* fn, void* arg, uint32_t)>(::wxl::offsets::CM2Model::SetSequenceCallback);
            inline const auto SetEventCallback = reinterpret_cast<void(__fastcall*)(void* model, void*, uintptr_t fn, void* arg, uint32_t)>(::wxl::offsets::CM2Model::SetEventCallback);
            // CEffect::SetEmissionRateIgnoresDistance (0x006F75F0), CEffect::LinkTo (0x006F76C0): thiscall, one argument.
            inline const auto SetEmissionRateIgnoresDistance = reinterpret_cast<void(__fastcall*)(void* effect, void*, uint32_t)>(::wxl::offsets::CEffect::SetEmissionRateIgnoresDistance);
            inline const auto LinkTo = reinterpret_cast<void(__fastcall*)(void* effect, void*, void* list)>(::wxl::offsets::CEffect::LinkTo);
            constexpr uintptr_t kCreateModelFromEffect = ::wxl::offsets::CEffect::CreateModelFromEffect;
            constexpr uintptr_t kEffectEvent = ::wxl::offsets::CEffect::EffectEvent;
            // ".\\Effect_C.cpp" (0x00A32B38) and the line the client passes (0x1A0).
            inline const char* const kEffectFile = reinterpret_cast<const char*>(0x00A32B38);
            constexpr int32_t kEffectLine = 0x1A0;
            // World::s_m2Scene.
            inline void* M2Scene() { return *reinterpret_cast<void**>(::wxl::offsets::World::s_m2Scene); }
            // CWaterRipple's texture names (0x00ADF7F4): 0 splash.blp, 1 wake.blp.
            inline const char** RippleNames() { return reinterpret_cast<const char**>(::wxl::offsets::s_rippleTextureNames); }

            // CGUnit_C +0xB8: the unit's world entity. Its +0x7C flags (0x20 in a liquid, 0x100 the liquid ripples, 0x200 it
            // splashes: CMap::UpdateEntity 0x007A1BC0 from LiquidType flags 0x1 and 0x2), +0xBC the liquid type
            // (World::QueryObjectLiquid 0x0077F1E0).
            constexpr size_t kUnitEntity = 0xB8;
            constexpr size_t kEntityFlags = 0x7C;
            constexpr size_t kEntityLiquidType = 0xBC;
            // CGObject_C +0xA8: its effect list (CEffect::LinkTo).
            constexpr size_t kObjectEffects = 0xA8;
        }

        // CEffect's fields AddSpecialByPosition writes (Effect_C.h): model +0x00, source guid +0x08, record +0x20, flags +0x48,
        // position +0xA4, transport guid +0xC0, reference count +0xF4.
        template <class T>
        void Put(void* object, size_t offset, T value)
        {
            std::memcpy(static_cast<uint8_t*>(object) + offset, &value, sizeof value);
        }

        void __fastcall AddSpecialByPosition(void* effect, void* edx, int32_t index, float x, float y, float z, const uint32_t* guid,
                                             uint32_t flags, void* callback);
        void __fastcall CreateRipple(void* unit, void* edx, uint32_t reason);
        void __cdecl WorldRipple(const float* position, float angle, float size, float alpha, float fade, float speed, uint32_t texture,
                                 uint32_t player);
        void __cdecl RippleInit();

        wxl::Hook<stock::AddSpecialFn> g_addSpecial;
        wxl::Hook<stock::CreateRippleFn> g_createRipple;
        wxl::Hook<stock::WorldRippleFn> g_worldRipple;
        wxl::Hook<stock::RippleInitFn> g_rippleInit;
        const wxl::Service<wxl::Db2> g_db2;

        /// A spray made from the retail rows: the client's record, the names it points at.
        struct Made
        {
            TerrainRow terrain;
            EffectRow row;
            EffectNameRec record{};
            char name[64] = {};
            char file[bind::kNameSize] = {};
        };

        enum class Load : uint8_t
        {
            NotYet,
            Loaded,
            Failed,
        };
        Load g_load = Load::NotYet;
        Made g_sprays[2]; // by Spray
        bool g_have[2] = {};

        // The unit CreateRipple works for, while it runs (World::CreateWaterRipple has no unit).
        const uint8_t* g_rippleUnit = nullptr;
        uint32_t g_rippleReason = 0;
        bool g_rippleInitSeen = false;

        // What was told, and the tally: (effect kind, liquid type) -> count.
        std::set<std::tuple<uint32_t, uint32_t>> g_told;
        std::map<std::tuple<uint32_t, uint32_t>, uint32_t> g_counts;
        constexpr uint32_t kRunSpray = 0, kWalkSpray = 1, kRing = 2, kRingCross = 3, kWake = 4, kStockSpray = 5;
        const char* KindName(uint32_t kind)
        {
            switch (kind)
            {
            case kRunSpray: return "footstep spray (run)";
            case kWalkSpray: return "footstep spray (walk)";
            case kRing: return "ripple ring (in place or turning)";
            case kRingCross: return "ripple ring (entering or leaving the water)";
            case kWake: return "ripple wake (moving)";
            default: return "footstep spray (the client's own)";
            }
        }

        /// TerrainType's rows by id through wxl.db2's typed table, under the names the reader asks them by.
        class TerrainRows final : public Rows
        {
        public:
            explicit TerrainRows(const WXL_Db2TerrainTypeApi& api) : m_api(api) {}
            bool Has(uint32_t id) const override
            {
                WXL_Db2TerrainTypeRow row{};
                row.structSize = sizeof row;
                return m_api.Find(id, &row) != 0;
            }
            uint32_t Value(uint32_t id, const char* field, uint32_t) const override
            {
                WXL_Db2TerrainTypeRow row{};
                row.structSize = sizeof row;
                if (!m_api.Find(id, &row))
                    return 0;
                if (std::strcmp(field, "FootstepSprayRun") == 0)
                    return row.footstepSprayRun;
                if (std::strcmp(field, "FootstepSprayWalk") == 0)
                    return row.footstepSprayWalk;
                return std::strcmp(field, "Flags") == 0 ? row.flags : 0;
            }

        private:
            const WXL_Db2TerrainTypeApi& m_api;
        };

        /// SpellVisualEffectName's rows by id, the same way.
        class EffectRows final : public Rows
        {
        public:
            explicit EffectRows(const WXL_Db2SpellVisualEffectNameApi& api) : m_api(api) {}
            bool Has(uint32_t id) const override
            {
                WXL_Db2SpellVisualEffectNameRow row{};
                row.structSize = sizeof row;
                return m_api.Find(id, &row) != 0;
            }
            uint32_t Value(uint32_t id, const char* field, uint32_t) const override
            {
                WXL_Db2SpellVisualEffectNameRow row{};
                row.structSize = sizeof row;
                if (!m_api.Find(id, &row))
                    return 0;
                if (std::strcmp(field, "ModelFileDataID") == 0)
                    return row.modelFileDataId;
                if (std::strcmp(field, "TextureFileDataID") == 0)
                    return row.textureFileDataId;
                if (std::strcmp(field, "Scale") == 0)
                    return std::bit_cast<uint32_t>(row.scale);
                if (std::strcmp(field, "MinAllowedScale") == 0)
                    return std::bit_cast<uint32_t>(row.minAllowedScale);
                if (std::strcmp(field, "MaxAllowedScale") == 0)
                    return std::bit_cast<uint32_t>(row.maxAllowedScale);
                return std::strcmp(field, "EffectRadius") == 0 ? std::bit_cast<uint32_t>(row.effectRadius) : 0;
            }

        private:
            const WXL_Db2SpellVisualEffectNameApi& m_api;
        };

        /// A typed table's function table when its file is loaded; logged and null when it is not.
        template <class Api>
        const Api* TableOf(const wxl::Db2& service, const char* file)
        {
            const Api* api = service.Get<Api>();
            if (!api || api->Status() <= 0)
            {
                wxl::Log::Warn("water effects: {} not read: the table is not there or does not match its declaration: the client's own "
                               "footstep sprays",
                               file);
                return nullptr;
            }
            return api;
        }

        /// The sprays of TerrainType 11 and their SpellVisualEffectName rows, read once (the first footstep in a liquid).
        bool LoadSprays()
        {
            if (g_load != Load::NotYet)
                return g_load == Load::Loaded;
            g_load = Load::Failed;
            const wxl::Db2* service = g_db2.Get();
            if (!service)
            {
                wxl::Log::Warn("water effects: no wxl.db2 service (wxl-db2 not loaded): the client's own footstep sprays");
                return false;
            }
            const WXL_Db2TerrainTypeApi* terrain = TableOf<WXL_Db2TerrainTypeApi>(*service, kTerrainFile);
            const WXL_Db2SpellVisualEffectNameApi* effects =
                terrain ? TableOf<WXL_Db2SpellVisualEffectNameApi>(*service, kEffectFile) : nullptr;
            if (terrain && effects)
            {
                const TerrainRows terrainRows(*terrain);
                const EffectRows effectRows(*effects);
                TerrainRow water;
                if (!ReadTerrain(terrainRows, kWaterTerrain, water))
                    wxl::Log::Warn("water effects: TerrainType.db2 has no row {} (Water): the client's own footstep sprays", kWaterTerrain);
                else
                    for (Spray s : {Spray::Run, Spray::Walk})
                    {
                        Made& m = g_sprays[static_cast<uint32_t>(s)];
                        m.terrain = water;
                        const uint32_t id = water.Of(s);
                        if (!id || !ReadEffect(effectRows, id, m.row))
                        {
                            wxl::Log::Warn("water effects: {} spray: TerrainType {} names SpellVisualEffectName {}, which "
                                           "SpellVisualEffectName.db2 lacks: the client's own",
                                           SprayName(s), kWaterTerrain, id);
                            continue;
                        }
                        if (!m.row.model || !bind::NameOf(m.row.model, "m2", m.file))
                        {
                            wxl::Log::Warn("water effects: {} spray: SpellVisualEffectName {} model {} has no name (ModelFilePath.db2): "
                                           "the client's own",
                                           SprayName(s), id, m.row.model);
                            continue;
                        }
                        std::snprintf(m.name, sizeof m.name, "SpellVisualEffectName %u (retail)", id);
                        m.record = RecordOf(m.row, m.name, m.file);
                        g_have[static_cast<uint32_t>(s)] = true;
                        wxl::Log::Info("water effects: {} spray from TerrainType {} (Water, Flags {:#x}) FootstepSpray{} = "
                                       "SpellVisualEffectName {}: model {} '{}', texture {}, scale {} [{}, {}]",
                                       SprayName(s), water.id, water.flags, s == Spray::Run ? "Run" : "Walk", id, m.row.model,
                                       m.file, m.row.texture, m.row.scale, m.row.minScale, m.row.maxScale);
                    }
            }
            g_load = (g_have[0] || g_have[1]) ? Load::Loaded : Load::Failed;
            return g_load == Load::Loaded;
        }

        /// A unit's liquid: in one, its type and its entity's flags.
        struct UnitLiquid
        {
            bool in = false;
            uint32_t type = 0;
            uint32_t flags = 0;
        };

        UnitLiquid LiquidOf(const uint8_t* unit)
        {
            UnitLiquid l;
            const uint8_t* entity = nullptr;
            if (unit)
                std::memcpy(&entity, unit + stock::kUnitEntity, sizeof entity);
            if (!entity)
                return l;
            std::memcpy(&l.flags, entity + stock::kEntityFlags, sizeof l.flags);
            l.in = (l.flags & 0x20) != 0;
            uint16_t type = 0;
            std::memcpy(&type, entity + stock::kEntityLiquidType, sizeof type);
            l.type = l.in ? type : 0;
            return l;
        }

        /// The client's LiquidType row of a type (wxl-db2 serves the retail rows its .dbc lacks), or null. The area's
        /// override of the basic types (SDBGetLiquidTypeRec 0x009905C0) is not followed: the row the type names.
        const gen::LiquidTypeRec* LiquidRow(uint32_t type)
        {
            const auto& db = *reinterpret_cast<const gen::WowClientDB_LiquidTypeRec*>(wxl::offsets::g_liquidTypeDB);
            const int32_t id = static_cast<int32_t>(type);
            if (!db.m_recordsById || id < db.m_minID || id > db.m_maxID)
                return nullptr;
            return db.m_recordsById[id - db.m_minID];
        }

        /// Counts the effect; its first time on a liquid type told with the rows it came from.
        void Tell(uint32_t kind, const UnitLiquid& liquid, const char* source)
        {
            const auto key = std::make_tuple(kind, liquid.type);
            ++g_counts[key];
            if (!g_told.insert(key).second)
                return;
            const gen::LiquidTypeRec* row = LiquidRow(liquid.type);
            wxl::Log::Info("water effects: {} on liquid type {} (LiquidType row '{}', Flags {:#x}: ripples {}, sprays {}; entity "
                           "flags {:#x}) <- {}",
                           KindName(kind), liquid.type, row && row->m_name ? row->m_name : "?", row ? row->m_flags : 0,
                           row && (row->m_flags & 1) ? "yes" : "no", row && (row->m_flags & 2) ? "yes" : "no", liquid.flags, source);
        }

        void __fastcall AddSpecialByPosition(void* effect, void* edx, int32_t index, float x, float y, float z, const uint32_t* guid,
                                             uint32_t flags, void* callback)
        {
            if ((index != 0 && index != 1) || !LoadSprays() || !g_have[index])
            {
                if (index == 0 || index == 1)
                {
                    const uint8_t* unit = stock::ObjectPtr(guid[0], guid[1], 8, stock::kEffectFile, stock::kEffectLine);
                    Tell(kStockSpray, LiquidOf(unit),
                         index == 0 ? "SpellVisualEffectName.dbc 200 (HARDCODED Footstep Water Run Spray)"
                                    : "SpellVisualEffectName.dbc 201 (HARDCODED Footstep Water Walk Spray)");
                }
                g_addSpecial(effect, edx, index, x, y, z, guid, flags, callback);
                return;
            }
            // The client's own steps (0x006F93A0-0x006F94AF), the record the retail row's.
            uint8_t* unit = stock::ObjectPtr(guid[0], guid[1], 8, stock::kEffectFile, stock::kEffectLine);
            if (!unit)
                return;
            Made& m = g_sprays[index];
            Put(effect, 0x08, guid[0]);
            Put(effect, 0x0C, guid[1]);
            Put(effect, 0x48, flags | 2u);
            Put(effect, 0xA4, x);
            Put(effect, 0xA8, y);
            Put(effect, 0xAC, z);
            Put(effect, 0xC0, 0u);
            Put(effect, 0xC4, 0u);
            Put(effect, 0x20, static_cast<const EffectNameRec*>(&m.record));
            void* model = stock::CreateModel(stock::M2Scene(), nullptr, m.record.fileName, 0);
            Put(effect, 0x00, model);
            if (model)
            {
                uint32_t refs;
                std::memcpy(&refs, static_cast<uint8_t*>(effect) + 0xF4, sizeof refs);
                Put(effect, 0xF4, refs + 1);
                stock::SetLoadedCallback(model, nullptr, stock::kCreateModelFromEffect, effect);
                stock::SetSequenceCallback(model, nullptr, callback, effect, 0);
                stock::SetEventCallback(model, nullptr, stock::kEffectEvent, effect, 0);
                if ((flags | 2u) & 0x400000u)
                    stock::SetEmissionRateIgnoresDistance(effect, nullptr, 1);
            }
            stock::LinkTo(effect, nullptr, unit + stock::kObjectEffects);
            char source[160];
            std::snprintf(source, sizeof source, "TerrainType %u FootstepSpray%s -> SpellVisualEffectName %u -> model %u '%s'%s",
                          m.terrain.id, index == 0 ? "Run" : "Walk", m.row.id, m.row.model, m.file, model ? "" : " (not made)");
            Tell(index == 0 ? kRunSpray : kWalkSpray, LiquidOf(unit), source);
        }

        void __fastcall CreateRipple(void* unit, void* edx, uint32_t reason)
        {
            const uint8_t* previous = g_rippleUnit;
            const uint32_t previousReason = g_rippleReason;
            g_rippleUnit = static_cast<const uint8_t*>(unit);
            g_rippleReason = reason;
            g_createRipple(unit, edx, reason);
            g_rippleUnit = previous;
            g_rippleReason = previousReason;
        }

        void __cdecl WorldRipple(const float* position, float angle, float size, float alpha, float fade, float speed, uint32_t texture,
                                 uint32_t player)
        {
            g_worldRipple(position, angle, size, alpha, fade, speed, texture, player);
            const uint32_t kind = texture == 1 ? kWake : (g_rippleReason == 201 ? kRingCross : kRing);
            char source[200];
            std::snprintf(source, sizeof source, "CWaterRipple texture %u: FileDataID %u%s", texture, kRippleTextures[texture & 1],
                          g_rippleInitSeen ? " (named by it at the client's start)" : " (made before the extension: the client's path)");
            Tell(kind, LiquidOf(g_rippleUnit), source);
        }

        void __cdecl RippleInit()
        {
            // The two names by FileDataID while the client makes the textures, its own put back after (only this reads them).
            static char names[2][bind::kNameSize];
            const char** table = stock::RippleNames();
            const char* own[2] = {table[0], table[1]};
            for (uint32_t i = 0; i < 2; ++i)
            {
                if (bind::NameOf(kRippleTextures[i], "blp", names[i]))
                    table[i] = names[i];
                else
                    wxl::Log::Warn("water effects: ripple texture {} has no name (TextureFilePath.db2): the client's '{}'",
                                   kRippleTextures[i], own[i]);
            }
            wxl::Log::Info("water effects: ripple textures (CWaterRipple::Initialize): rings {} '{}', wake {} '{}' (the client's "
                           "'{}' and '{}')",
                           kRippleTextures[0], table[0], kRippleTextures[1], table[1], own[0], own[1]);
            g_rippleInit();
            table[0] = own[0];
            table[1] = own[1];
            g_rippleInitSeen = true;
        }
    }

    void Install()
    {
        const bool spray = g_addSpecial.Attach("CEffect::AddSpecialByPosition", ::wxl::offsets::CEffect::AddSpecialByPosition, &AddSpecialByPosition);
        const bool ripple = g_createRipple.Attach("CGUnit_C::CreateRipple", ::wxl::offsets::CGUnit_C::CreateRipple, &CreateRipple) &&
                            g_worldRipple.Attach("World::CreateWaterRipple", ::wxl::offsets::World::CreateWaterRipple, &WorldRipple);
        const bool textures = g_rippleInit.Attach("CWaterRipple::Initialize", ::wxl::offsets::WaterRipple::Initialize, &RippleInit);
        wxl::Log::Info("water effects: footstep sprays {}, ripples told {}, ripple textures {}", spray ? "hooked" : "NOT hooked",
                       ripple ? "hooked" : "NOT hooked", textures ? "hooked" : "NOT hooked");
    }

    void Summary()
    {
        if (g_counts.empty())
            return;
        for (const auto& [key, count] : g_counts)
            wxl::Log::Info("water effects: {} x{} on liquid type {}", KindName(std::get<0>(key)), count, std::get<1>(key));
        g_counts.clear();
        g_told.clear();
    }
}
