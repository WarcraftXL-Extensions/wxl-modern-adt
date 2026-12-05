// SPDX-License-Identifier: GPL-3.0-or-later
// The render material of a liquid type, made the first time it is asked for and kept in the client's material bank
// under its number: the type's row read through the liquid system's database (a missing type reported and read as
// water), its material number chosen among the client's water, magma and procedural water by bind::ChooseMaterial,
// the material made by the shader or fixed function maker the device can run. Null while the bank is closed.

#include "bind/LiquidMaterials.hpp"
#include "native/Natives.hpp"

#include "wxl/offsets/CGxDevice.hpp"
#include "wxl/offsets/Liquid.hpp"
#include "wxl/offsets/TSGrowableArray.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/S.hpp"
#if __has_include("wxl/offsets/BSN.hpp")
#include "wxl/offsets/BSN.hpp"
#endif

#include <cstdint>

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        using MakeFn = Liquid::IMaterial*(__cdecl*)();

        namespace stock
        {
            namespace off = ::wxl::offsets;
            inline const auto SysMsgPrintf = reinterpret_cast<int32_t(__cdecl*)(int32_t, uint32_t, const char*, ...)>(off::SysMsgPrintf);
            inline const auto GrowToFit = reinterpret_cast<void(__fastcall*)(TSGrowableArray_Liquid_IMaterial_ptr*, void*, uint32_t, int32_t)>(
                off::TSGrowableArray_Liquid_IMaterial::GrowToFit);
            // The device's caps (CGxDevice::Caps, whose entry the linker shares with this encoder accessor).
            inline const auto Caps = reinterpret_cast<const CGxCaps*(__fastcall*)(CGxDevice*, void*)>(
                off::BSN::BSNEncodedObject_Battlenet_Presence_FieldVal_Protocol::GetEncoder);
            inline const auto MakeWater = reinterpret_cast<MakeFn>(off::Liquid::CMaterialWater::Create);
            inline const auto MakeWaterNoSpecular = reinterpret_cast<MakeFn>(off::Liquid::CMaterialWaterNoSpec::Create);
            inline const auto MakeWaterFixed = reinterpret_cast<MakeFn>(off::Liquid::CMaterialWaterFFP::Create);
            inline const auto MakeMagma = reinterpret_cast<MakeFn>(off::Liquid::CMaterialMagma::Create);
            inline const auto MakeMagmaFixed = reinterpret_cast<MakeFn>(off::Liquid::CMaterialMagmaFFP::Create);
            inline const auto MakeProcWater = reinterpret_cast<MakeFn>(off::Liquid::CMaterialProcWater::Create);
            inline const auto MakeProcWaterFixed = reinterpret_cast<MakeFn>(off::Liquid::CMaterialProcWaterFFP::Create);

            inline bool BankOpen() { return *reinterpret_cast<const int32_t*>(off::Liquid::s_materialBankRefCount) != 0; }
            inline bool ShadersEnabled() { return *reinterpret_cast<const int32_t*>(off::Liquid::s_shadersEnabled) != 0; }
            inline bool SpecularEnabled() { return *reinterpret_cast<const int32_t*>(off::Liquid::s_specularEnabled) != 0; }
            inline CGxDevice* Device() { return *reinterpret_cast<CGxDevice**>(off::g_theGxDevicePtr); }
            inline TSGrowableArray_Liquid_IMaterial_ptr& Bank()
            {
                return *reinterpret_cast<TSGrowableArray_Liquid_IMaterial_ptr*>(off::Liquid::CMaterialBank::s_materials);
            }

            /// A row through the liquid system's database interface: GetRecord, its table's second entry (thiscall).
            template <class Rec, class Db>
            const Rec* Record(uintptr_t global, int32_t id)
            {
                Db* db = *reinterpret_cast<Db**>(global);
                return reinterpret_cast<const Rec*(__fastcall*)(Db*, void*, int32_t)>(db->vftable[1])(db, nullptr, id);
            }
            inline const LiquidTypeRec* TypeRecord(int32_t id) { return Record<LiquidTypeRec, IDatabase_LiquidTypeRec>(off::Liquid::s_liquidTypeDB, id); }
            inline const LiquidMaterialRec* MaterialRecord(int32_t id)
            {
                return Record<LiquidMaterialRec, IDatabase_LiquidMaterialRec>(off::Liquid::s_liquidMaterialDB, id);
            }
        }

        constexpr const char* kMissingType = "Material Bank: Liquid type [%d] not found, defaulting to water!";
        /// The device the shader materials need: vertex shaders of target 1 and pixel shaders of target 3 or later.
        constexpr int32_t kVertexTarget = 1, kPixelTarget = 3;

        bool ShadersUsable()
        {
            if (!stock::ShadersEnabled())
                return false;
            const CGxCaps* caps = stock::Caps(stock::Device(), nullptr);
            return caps->m_shaderTargets[GxSh_Vertex] >= kVertexTarget && caps->m_shaderTargets[GxSh_Pixel] >= kPixelTarget;
        }

        Liquid::IMaterial* Make(uint32_t material)
        {
            const bool shaders = ShadersUsable();
            switch (material)
            {
            case bind::kMagma:
                return shaders ? stock::MakeMagma() : stock::MakeMagmaFixed();
            case bind::kProcWater:
                return shaders ? stock::MakeProcWater() : stock::MakeProcWaterFixed();
            default:   // bind::kWater (ChooseMaterial gives no other number)
                if (!shaders)
                    return stock::MakeWaterFixed();
                return stock::SpecularEnabled() ? stock::MakeWater() : stock::MakeWaterNoSpecular();
            }
        }
    }

    client::Liquid::IMaterial* __cdecl Liquid_CMaterialBank_GetMaterial(uint32_t liquidType)
    {
        // The type's row; a missing one is reported (each call, with the type asked for) and read as water's, the bank
        // checked before each read.
        uint32_t type = liquidType;
        const LiquidTypeRec* row = nullptr;
        for (;;)
        {
            if (!stock::BankOpen())
                return nullptr;
            row = stock::TypeRecord(static_cast<int32_t>(type));
            if (row)
                break;
            stock::SysMsgPrintf(STATUS_ERROR, 2, kMissingType, static_cast<int32_t>(liquidType));
            type = bind::kFallbackType;
        }
        const LiquidMaterialRec* materialRow = stock::MaterialRecord(row->m_materialID);
        const uint32_t material = bind::ChooseMaterial(type, row, materialRow).material;

        TSGrowableArray_Liquid_IMaterial_ptr& bank = stock::Bank();
        if (material < bank.m_count && bank.m_data[material])
            return bank.m_data[material];
        Liquid::IMaterial* made = Make(material);
        stock::GrowToFit(&bank, nullptr, material, 1);
        bank.m_data[material] = made;
        return made;
    }
}
