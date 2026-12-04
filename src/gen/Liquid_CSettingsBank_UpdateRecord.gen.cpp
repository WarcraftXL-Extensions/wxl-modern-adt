// SPDX-License-Identifier: GPL-3.0-or-later
// Liquid::CSettingsBank::UpdateRecord. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/Liquid.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto Liquid_CMaterialSettings_Destroy = reinterpret_cast<void(__fastcall*)(Liquid::CMaterialSettings*, void*)>(::wxl::offsets::Liquid::CMaterialSettings::Destroy);
            inline const auto Liquid_CMaterialSettings_InitTexture = reinterpret_cast<void(__fastcall*)(Liquid::CMaterialSettings*, void*)>(::wxl::offsets::Liquid::CMaterialSettings::InitTexture);
            inline auto& Liquid_s_liquidTypeDB = *reinterpret_cast<IDatabase_LiquidTypeRec **>(::wxl::offsets::Liquid::s_liquidTypeDB);
            inline auto& Liquid_s_liquidMaterialDB = *reinterpret_cast<IDatabase_LiquidMaterialRec **>(::wxl::offsets::Liquid::s_liquidMaterialDB);
        }
    }

    // Liquid::CSettingsBank::UpdateRecord, Wow.exe 0x008A27C0 (cdecl).
    bool __cdecl Liquid_CSettingsBank_UpdateRecord(Liquid::CMaterialSettings * settings, uint32_t liquidType)
    {
        stock::Liquid_CMaterialSettings_Destroy(settings, nullptr);

        LiquidTypeRec* typeRec = [&](void* wxl_o) { return reinterpret_cast<LiquidTypeRec *(__fastcall*)(void*, void*, int32_t)>((*reinterpret_cast<void* const* const*>(wxl_o))[1])(wxl_o, nullptr, liquidType); }(stock::Liquid_s_liquidTypeDB);

        if (!typeRec) {
            return false;
        }

        LiquidMaterialRec* materialRec = [&](void* wxl_o) { return reinterpret_cast<LiquidMaterialRec *(__fastcall*)(void*, void*, int32_t)>((*reinterpret_cast<void* const* const*>(wxl_o))[1])(wxl_o, nullptr, typeRec->m_materialID); }(stock::Liquid_s_liquidMaterialDB);

        if (!materialRec) {
            return false;
        }

        for (uint32_t i = 0; i < 6; i++) {
            const char* src = typeRec->m_texture[i];
            char* dst = settings->m_textureNames[i];

            while ((*dst++ = *src++) != 0) {
            }
        }

        settings->m_colors[0] = *reinterpret_cast<CImVector*>(&typeRec->m_color[0]);
        settings->m_colors[1] = *reinterpret_cast<CImVector*>(&typeRec->m_color[1]);
        settings->m_ints[0] = typeRec->m_int[0];
        settings->m_ints[1] = typeRec->m_int[1];
        settings->m_ints[2] = typeRec->m_int[2];
        settings->m_ints[3] = typeRec->m_int[3];

        for (uint32_t i = 0; i < 18; i++) {
            settings->m_floats[i] = typeRec->m_float[i];
        }

        settings->m_transparent = materialRec->m_flags & 0x1;
        stock::Liquid_CMaterialSettings_InitTexture(settings, nullptr);

        return true;
    }
}
