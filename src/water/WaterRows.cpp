// SPDX-License-Identifier: GPL-3.0-or-later
// The retail water's liquid types: the settings the client's Draw gets, back to their type, and the type's numbers and flow
// (see RetailWater.hpp).

#include "water/WaterShared.hpp"

#include "bind/Liquids.hpp"

#include "wxl/Db2.hpp"
#include "wxl/Log.hpp"
#include "wxl/db2/LiquidObject.h"
#include "wxl/db2/LiquidType.h"
#include "wxl/offsets/Liquid.hpp"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace wxl_modern_adt::water::detail
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace off = ::wxl::offsets;

        // --- Liquid types: the settings the client's Draw gets, back to their type, and the type's numbers ---

        void LoadRetailTypes()
        {
            if (g_types.tried)
                return;
            g_types.tried = true;
            static const wxl::Service<wxl::Db2> db2;
            const wxl::Db2* service = db2.Get();
            const WXL_Db2LiquidTypeApi* api = service ? service->Get<WXL_Db2LiquidTypeApi>() : nullptr;
            if (!service)
                std::strcpy(g_types.error, "wxl.db2 is not published");
            else if (!api || !api->Find)
                std::strcpy(g_types.error, "wxl.db2 has no LiquidType table");
            else if (api->Status() <= 0)
                std::strcpy(g_types.error, "LiquidType.db2 is absent or does not match its declaration");
            else {
                g_types.api = api;
                return;
            }
            wxl::Log::Warn("retail water: LiquidType not read ({}): the client's rows, the identity curve", g_types.error);
        }

        /// LiquidObject.db2 through wxl.db2 (FlowDirection, FlowSpeed), for the flow an instance's LiquidObject gives its water.
        struct RetailObjects
        {
            bool tried = false;
            const WXL_Db2LiquidObjectApi* api = nullptr;
        } g_objectsTable;

        void LoadRetailObjects()
        {
            if (g_objectsTable.tried)
                return;
            g_objectsTable.tried = true;
            static const wxl::Service<wxl::Db2> db2;
            const wxl::Db2* service = db2.Get();
            const WXL_Db2LiquidObjectApi* api = service ? service->Get<WXL_Db2LiquidObjectApi>() : nullptr;
            const char* why = !service ? "wxl.db2 is not published" :
                              !api || !api->Find ? "wxl.db2 has no LiquidObject table" :
                              api->Status() <= 0 ? "LiquidObject.db2 is absent or does not match its declaration" :
                                                   nullptr;
            if (why)
                wxl::Log::Warn("retail water: LiquidObject not read ({}): the waves keep their row's speeds", why);
            else
                g_objectsTable.api = api;
        }

        std::vector<TypeInfo> g_infos;

        /// A type's textures and numbers: the waves, the normal map, the foam, the surface layers.
        void Fill(TypeInfo& info, const float (&floats)[18], const char* const (&textures)[6])
        {
            info.waves = WavesOf(floats);
            info.unplaced[0] = floats[9];
            info.unplaced[1] = floats[11];
            for (int k = 0; k < 6; ++k)
                info.textureNames[k] = textures[k] ? textures[k] : "";
            info.normalName = info.textureNames[2];
            info.foamOwn = info.textureNames[3][0] && floats[7] > 0.0f;
            info.foamName = info.foamOwn ? info.textureNames[3] : "";
            std::memcpy(info.floats, floats, sizeof info.floats);
            if (std::strstr(info.textureNames[5], "%d"))
                std::snprintf(info.animName, sizeof info.animName, info.textureNames[5], 1);
            else
                std::snprintf(info.animName, sizeof info.animName, "%s", info.textureNames[5]);
        }
    }

    RetailTypes g_types;

    /// The flow of a type's LiquidObject: FlowSpeed scales the waves' scroll (0: still), FlowDirection turns it. Not confirmed:
    /// the programs only receive the scroll already integrated (procwater vertex cb1[33].y/.z); an instance's
    /// LiquidObject (id at or past 42) is taken to carry its flow. Without a row (the ocean's 42, map objects' water)
    /// the waves keep the row's speeds.
    void ReadFlow(TypeInfo& info)
    {
        const bind::TypeObject seen = bind::LiquidObjectOf(info.type);
        if (seen.object == info.seenObject && info.flowRead)
            return;
        info.seenObject = seen.object;
        info.liquidObject = seen.object;
        info.objectsSeen = seen.distinct;
        info.flowRead = true;
        info.flowTold = false;
        info.flowSpeed = 1.0f;
        info.flowDirection = 0.0f;
        if (!seen.object)
            return;
        LoadRetailObjects();
        if (!g_objectsTable.api)
            return;
        WXL_Db2LiquidObjectRow object{};
        object.structSize = sizeof object;
        if (g_objectsTable.api->Find(seen.object, &object)) {
            info.flowDirection = object.flowDirection;
            info.flowSpeed = object.flowSpeed;
        } else {
            info.liquidObject = 0;   // no row (the ocean's 42): the row's speeds
            info.objectsSeen = seen.distinct;
        }
    }

    void TellFlow(const TypeInfo& info, float speedA, float speedB, float flow)
    {
        wxl::Log::Info("retail water: type {} ({}): LiquidObject {} ({} named by its instances{}), flow speed {:.3g} direction {:.3g}: "
                       "waves scroll {:.3g} and {:.3g} (Float[2] {:.3g}, Float[8] {:.3g}, x {:.3g}{}), foam wobble x {:.3g}, current drift {:.3g} yd/s",
                       info.type, info.name, info.liquidObject, info.objectsSeen,
                       info.liquidObject ? "" : ": none with a LiquidObject.db2 row, the row's speeds", info.flowSpeed,
                       info.flowDirection, speedA, speedB, info.waves.speedA, info.waves.speedB, kWaveSpeedScale,
                       info.liquidObject && info.flowSpeed == 0.0f ? ", x kStillWaterWaves 0.064: still water" : "",
                       info.liquidObject && info.flowSpeed == 0.0f ? kStillWaterWaves : 1.0f, flow);
    }

    TypeInfo& InfoOf(const Liquid::CMaterialSettings* settings)
    {
        for (TypeInfo& info : g_infos)
            if (info.settings == settings)
                return info;
        TypeInfo info;
        info.settings = settings;
        // The settings bank's array (Liquid::CSettingsBank::s_settings, a TSGrowableArray: count +4, data +8), by type.
        const auto* bank = reinterpret_cast<const uint8_t*>(off::Liquid::CSettingsBank::s_settings);
        const uint32_t count = *reinterpret_cast<const uint32_t*>(bank + 4);
        auto* const* data = *reinterpret_cast<Liquid::CMaterialSettings* const* const*>(bank + 8);
        for (uint32_t t = 0; data && t < count; ++t)
            if (data[t] == settings) {
                info.type = t;
                break;
            }
        void* db = *reinterpret_cast<void**>(off::Liquid::s_liquidTypeDB);
        const LiquidTypeRec* row = db ? reinterpret_cast<LiquidTypeRec*(__fastcall*)(void*, void*, int32_t)>(
                                             (*reinterpret_cast<void* const* const*>(db))[1])(db, nullptr, static_cast<int32_t>(info.type))
                                      : nullptr;
        if (row) {
            info.name = row->m_name ? row->m_name : "";
            info.maxDarkenDepth = row->m_maxDarkenDepth;
            // LiquidType's first column after the textures ("SoundBank" in the client's names): 1 is the ocean.
            // Not confirmed: the 3.3.5 client's types 2 (ocean) and 6 (the ocean of map objects) hold 1 there.
            info.ocean = row->m_soundBank == 1;
            info.materialId = row->m_materialID;
            const char* textures[6];
            for (int k = 0; k < 6; ++k)
                textures[k] = row->m_texture[k];
            Fill(info, row->m_float, textures);
        }
        info.depthScale = DepthScale(info.maxDarkenDepth);
        LoadRetailTypes();
        if (g_types.api && info.type) {
            WXL_Db2LiquidTypeRow r{};
            r.structSize = sizeof r;
            if (g_types.api->Find(info.type, &r)) {
                for (uint32_t k = 0; k < 4; ++k)
                    info.coefficient[k] = r.coefficient[k];
                info.retailColor[0] = r.color[0];
                info.retailColor[1] = r.color[1];
                info.coefficientRead = true;
                // The retail row of the same id wins for the textures and numbers: wxl-db2 keeps the client's own rows of
                // the ids its file has (water 1, ocean 2, slow water 5, WMO water 13...), which name no normal map and hold
                // the 3.3.5 client's numbers; the retail program reads the retail row's.
                float floats[18];
                for (uint32_t k = 0; k < 18; ++k)
                    floats[k] = r.floats[k];
                const char* textures[6];
                bool strings = true;
                for (uint32_t k = 0; k < 6; ++k)
                    strings = strings && (textures[k] = r.texture[k]) != nullptr;
                if (strings) {
                    Fill(info, floats, textures);
                    info.rowSource = "LiquidType.db2";
                } else {
                    info.rowSource = "the client's table (LiquidType.db2's Texture column unreadable)";
                }
            }
        }
        g_infos.push_back(info);
        return g_infos.back();
    }
}
