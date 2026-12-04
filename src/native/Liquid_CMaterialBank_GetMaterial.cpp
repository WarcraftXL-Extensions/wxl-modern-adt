// SPDX-License-Identifier: GPL-3.0-or-later
// Liquid::CMaterialBank::GetMaterial with each type drawn by the client material its material and textures fit (bind/LiquidMaterials).

// baseline: gen/Liquid_CMaterialBank_GetMaterial.gen.cpp 0xc10a2b10176d53b2

#include "gen/Types.gen.hpp"
#include "bind/LiquidMaterials.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CGxDevice.hpp"
#include "wxl/offsets/Liquid.hpp"
#include "wxl/offsets/TSGrowableArray.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/S.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace stock
        {
            inline const auto SysMsgPrintf = reinterpret_cast<int32_t(__cdecl*)(STATUS_TYPE, uint32_t, const char *, ...)>(::wxl::offsets::SysMsgPrintf);
            inline const auto CGxDevice_Caps = reinterpret_cast<CGxCaps &(__fastcall*)(CGxDevice*, void*)>(::wxl::offsets::BSN::BSNEncodedObject_Battlenet_Presence_FieldVal_Protocol::GetEncoder);
            inline const auto Liquid_CMaterialWater_Create = reinterpret_cast<Liquid::CMaterialWater *(__cdecl*)()>(::wxl::offsets::Liquid::CMaterialWater::Create);
            inline const auto Liquid_CMaterialWaterNoSpec_Create = reinterpret_cast<Liquid::CMaterialWaterNoSpec *(__cdecl*)()>(::wxl::offsets::Liquid::CMaterialWaterNoSpec::Create);
            inline const auto Liquid_CMaterialWaterFFP_Create = reinterpret_cast<Liquid::CMaterialWaterFFP *(__cdecl*)()>(::wxl::offsets::Liquid::CMaterialWaterFFP::Create);
            inline const auto Liquid_CMaterialMagma_Create = reinterpret_cast<Liquid::CMaterialMagma *(__cdecl*)()>(::wxl::offsets::Liquid::CMaterialMagma::Create);
            inline const auto Liquid_CMaterialMagmaFFP_Create = reinterpret_cast<Liquid::CMaterialMagmaFFP *(__cdecl*)()>(::wxl::offsets::Liquid::CMaterialMagmaFFP::Create);
            inline const auto Liquid_CMaterialProcWater_Create = reinterpret_cast<Liquid::CMaterialProcWater *(__cdecl*)()>(::wxl::offsets::Liquid::CMaterialProcWater::Create);
            inline const auto Liquid_CMaterialProcWaterFFP_Create = reinterpret_cast<Liquid::CMaterialProcWaterFFP *(__cdecl*)()>(::wxl::offsets::Liquid::CMaterialProcWaterFFP::Create);
            inline const auto TSGrowableArray_Liquid_IMaterial_GrowToFit = reinterpret_cast<void(__fastcall*)(TSGrowableArray_Liquid_IMaterial_ptr*, void*, uint32_t, int32_t)>(::wxl::offsets::TSGrowableArray_Liquid_IMaterial::GrowToFit);
            inline auto& Liquid_s_materialBankRefCount = *reinterpret_cast<int32_t*>(::wxl::offsets::Liquid::s_materialBankRefCount);
            inline auto& Liquid_s_liquidTypeDB = *reinterpret_cast<IDatabase_LiquidTypeRec **>(::wxl::offsets::Liquid::s_liquidTypeDB);
            inline auto& Liquid_s_liquidMaterialDB = *reinterpret_cast<IDatabase_LiquidMaterialRec **>(::wxl::offsets::Liquid::s_liquidMaterialDB);
            inline auto& Liquid_CMaterialBank_s_materials = *reinterpret_cast<TSGrowableArray_Liquid_IMaterial_ptr*>(::wxl::offsets::Liquid::CMaterialBank::s_materials);
            inline auto& g_theGxDevicePtr = *reinterpret_cast<CGxDevice **>(::wxl::offsets::g_theGxDevicePtr);
            inline auto& Liquid_s_shadersEnabled = *reinterpret_cast<int32_t*>(::wxl::offsets::Liquid::s_shadersEnabled);
            inline auto& Liquid_s_specularEnabled = *reinterpret_cast<int32_t*>(::wxl::offsets::Liquid::s_specularEnabled);
        }
    }

    // TSBaseArray<Liquid::IMaterial *>::Count, inlined in Wow.exe: a function of its own here.
    static uint32_t __cdecl TSBaseArray_Liquid_IMaterial_Count(TSBaseArray_Liquid_IMaterial_ptr* self)
    {
        using T [[maybe_unused]] = Liquid::IMaterial *;
        return self->m_count;
    }

    // Liquid::CMaterialBank::GetMaterial, Wow.exe 0x008A1FA0 (cdecl).
    Liquid::IMaterial * __cdecl Liquid_CMaterialBank_GetMaterial(uint32_t liquidType)
    {
        LiquidTypeRec* typeRec;

        while (true) {
            if (!stock::Liquid_s_materialBankRefCount) {
                return nullptr;
            }

            typeRec = [&](void* wxl_o) { return reinterpret_cast<LiquidTypeRec *(__fastcall*)(void*, void*, int32_t)>((*reinterpret_cast<void* const* const*>(wxl_o))[1])(wxl_o, nullptr, liquidType); }(stock::Liquid_s_liquidTypeDB);

            if (typeRec) {
                break;
            }

            stock::SysMsgPrintf(STATUS_ERROR, 2, "Material Bank: Liquid type [%d] not found, defaulting to water!", liquidType);
            liquidType = 1;
        }

        // The client material that draws the type, from what its material is and what its row names: the bank
        // keeps the client's materials only (an id it has no material for would leave the instance without one).
        LiquidMaterialRec* materialRec = [&](void* wxl_o) { return reinterpret_cast<LiquidMaterialRec *(__fastcall*)(void*, void*, int32_t)>((*reinterpret_cast<void* const* const*>(wxl_o))[1])(wxl_o, nullptr, typeRec->m_materialID); }(stock::Liquid_s_liquidMaterialDB);
        uint32_t materialId = bind::ChooseMaterial(liquidType, typeRec, materialRec).material;

        if (materialId < TSBaseArray_Liquid_IMaterial_Count(&(stock::Liquid_CMaterialBank_s_materials)) && stock::Liquid_CMaterialBank_s_materials.m_data[materialId]) {
            return stock::Liquid_CMaterialBank_s_materials.m_data[materialId];
        }

        bool vertexShaders = stock::CGxDevice_Caps(stock::g_theGxDevicePtr, nullptr).m_shaderTargets[GxSh_Vertex] >= 1;
        bool shaders = stock::Liquid_s_shadersEnabled && vertexShaders && stock::CGxDevice_Caps(stock::g_theGxDevicePtr, nullptr).m_shaderTargets[GxSh_Pixel] >= 3;

        Liquid::IMaterial* material = nullptr;

        switch (materialId) {
            case 1:
                if (shaders) {
                    if (stock::Liquid_s_specularEnabled) {
                        material = stock::Liquid_CMaterialWater_Create();
                    } else {
                        material = stock::Liquid_CMaterialWaterNoSpec_Create();
                    }
                } else {
                    material = stock::Liquid_CMaterialWaterFFP_Create();
                }
                break;

            case 2:
                if (shaders) {
                    material = stock::Liquid_CMaterialMagma_Create();
                } else {
                    material = stock::Liquid_CMaterialMagmaFFP_Create();
                }
                break;

            case 3:
                if (shaders) {
                    material = stock::Liquid_CMaterialProcWater_Create();
                } else {
                    material = stock::Liquid_CMaterialProcWaterFFP_Create();
                }
                break;
        }

        stock::TSGrowableArray_Liquid_IMaterial_GrowToFit(&(stock::Liquid_CMaterialBank_s_materials), nullptr, materialId, 1);
        stock::Liquid_CMaterialBank_s_materials.m_data[materialId] = material;

        return material;
    }
}
