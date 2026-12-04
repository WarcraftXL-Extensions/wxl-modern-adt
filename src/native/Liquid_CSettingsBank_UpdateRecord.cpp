// SPDX-License-Identifier: GPL-3.0-or-later
// Liquid::CSettingsBank::UpdateRecord filling the chosen material's settings, each name within the client's buffer (bind/LiquidMaterials).

// baseline: gen/Liquid_CSettingsBank_UpdateRecord.gen.cpp 0x0ec5ee73f8c29137

#include "gen/Types.gen.hpp"
#include "bind/LiquidFrames.hpp"
#include "bind/LiquidMaterials.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/Liquid.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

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
        // A type the client's materials cannot draw takes the row of the client's water, as its banks fall back.
        const bind::MaterialChoice choice = bind::ChooseMaterial(liquidType, typeRec, materialRec);

        if (choice.fallback) {
            typeRec = [&](void* wxl_o) { return reinterpret_cast<LiquidTypeRec *(__fastcall*)(void*, void*, int32_t)>((*reinterpret_cast<void* const* const*>(wxl_o))[1])(wxl_o, nullptr, bind::kFallbackType); }(stock::Liquid_s_liquidTypeDB);
            materialRec = typeRec ? [&](void* wxl_o) { return reinterpret_cast<LiquidMaterialRec *(__fastcall*)(void*, void*, int32_t)>((*reinterpret_cast<void* const* const*>(wxl_o))[1])(wxl_o, nullptr, typeRec->m_materialID); }(stock::Liquid_s_liquidMaterialDB) : nullptr;
        }

        if (!materialRec) {
            return false;
        }

        // The names the material reads, each within the client's buffer; the others empty (nothing loaded).
        for (uint32_t i = 0; i < 6; i++) {
            bind::CopyTextureName(settings->m_textureNames[i], bind::SlotName(choice, typeRec, i), liquidType);
        }

        settings->m_colors[0] = *reinterpret_cast<CImVector*>(&typeRec->m_color[0]);
        settings->m_colors[1] = *reinterpret_cast<CImVector*>(&typeRec->m_color[1]);
        // The numbers the chosen material reads: the row's own, or a surface liquid's turned to the client's scale.
        int32_t ints[4];
        float floats[18];
        bind::SettingsValues(choice, typeRec, ints, floats);
        for (uint32_t i = 0; i < 4; i++) {
            settings->m_ints[i] = ints[i];
        }
        for (uint32_t i = 0; i < 18; i++) {
            settings->m_floats[i] = floats[i];
        }
        // One byte, as Wow.exe stores it. A surface liquid drawn by the client's magma is opaque, as its own magma, except a
        // marsh (LiquidMaterial 14, transparent in retail: its flags hold 1): the transparent list draws after the opaque
        // models (Liquid::CInstance::SubmitToDrawList 0x008A20C0 picks the list by this byte), so a body standing in the
        // swamp is drawn before it and shows through the retail swamp's opacity.
        const bool opaqueSurface = choice.surface && choice.material == bind::kMagma && typeRec->m_materialID != bind::kSwampMaterial;
        *reinterpret_cast<uint8_t*>(&settings->m_transparent) = opaqueSurface ? 0 : materialRec->m_flags & 0x1;
        stock::Liquid_CMaterialSettings_InitTexture(settings, nullptr);
        // The client made thirty frames of each animated name: the frames the files have are the cycle.
        bind::TrimFrames(settings);

        return true;
    }
}
