// SPDX-License-Identifier: GPL-3.0-or-later
// A liquid type's render settings filled from its row: the settings emptied first, then the six texture names the
// material bind::ChooseMaterial picks reads (each cut to its 128-byte buffer), the two colours, the integers and floats
// that material expects, the transparency byte; then the textures loaded and the animation frames whose files are
// missing dropped. A type the client's materials cannot draw takes the water's row. False when no row can be used.

#include "bind/LiquidFrames.hpp"
#include "bind/LiquidMaterials.hpp"
#include "native/Natives.hpp"

#include "wxl/offsets/Liquid.hpp"

#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace stock
        {
            namespace off = ::wxl::offsets;
            inline const auto Destroy = reinterpret_cast<void(__fastcall*)(Liquid::CMaterialSettings*, void*)>(off::Liquid::CMaterialSettings::Destroy);
            inline const auto InitTexture =
                reinterpret_cast<void(__fastcall*)(Liquid::CMaterialSettings*, void*)>(off::Liquid::CMaterialSettings::InitTexture);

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

        /// LiquidMaterial's flag of a material drawn in the transparent list.
        constexpr int32_t kTransparentFlag = 0x1;

        /// The transparency the settings keep in their first byte: a surface liquid drawn by the client's magma is
        /// opaque, unless its row is a marsh; any other row takes its material's flag.
        uint8_t Transparency(const bind::MaterialChoice& choice, const LiquidTypeRec* row, const LiquidMaterialRec* material)
        {
            if (choice.surface && choice.material == bind::kMagma && row->m_materialID != bind::kSwampMaterial)
                return 0;
            return (material->m_flags & kTransparentFlag) ? 1 : 0;
        }

        void Fill(Liquid::CMaterialSettings* settings, uint32_t liquidType, const bind::MaterialChoice& choice, const LiquidTypeRec* row,
                  const LiquidMaterialRec* material)
        {
            for (uint32_t slot = 0; slot < bind::kTextureSlots; ++slot)
                bind::CopyTextureName(settings->m_textureNames[slot], bind::SlotName(choice, row, slot), liquidType);
            static_assert(sizeof settings->m_colors == sizeof row->m_color);
            std::memcpy(settings->m_colors, row->m_color, sizeof settings->m_colors);

            int32_t ints[4];
            float floats[18];
            bind::SettingsValues(choice, row, ints, floats);
            // The client copies these floats through the x87 stack, which quiets a signalling NaN (its quiet bit set,
            // sign and payload kept).
            for (float& value : floats)
                if (std::isnan(value))
                    value = std::bit_cast<float>(std::bit_cast<uint32_t>(value) | 0x00400000u);
            static_assert(sizeof settings->m_ints == sizeof ints && sizeof settings->m_floats == sizeof floats);
            std::memcpy(settings->m_ints, ints, sizeof ints);
            std::memcpy(settings->m_floats, floats, sizeof floats);

            // Only the low byte: the three others keep what the settings held.
            const uint8_t transparent = Transparency(choice, row, material);
            std::memcpy(&settings->m_transparent, &transparent, sizeof transparent);
        }
    }

    bool __cdecl Liquid_CSettingsBank_UpdateRecord(client::Liquid::CMaterialSettings* settings, uint32_t liquidType)
    {
        stock::Destroy(settings, nullptr);
        const LiquidTypeRec* row = stock::TypeRecord(static_cast<int32_t>(liquidType));
        if (!row)
            return false;
        const LiquidMaterialRec* material = stock::MaterialRecord(row->m_materialID);
        const bind::MaterialChoice choice = bind::ChooseMaterial(liquidType, row, material);
        if (choice.fallback)
        {
            row = stock::TypeRecord(static_cast<int32_t>(bind::kFallbackType));
            material = row ? stock::MaterialRecord(row->m_materialID) : nullptr;
        }
        if (!row || !material)
            return false;

        Fill(settings, liquidType, choice, row, material);
        stock::InitTexture(settings, nullptr);
        bind::TrimFrames(settings);
        return true;
    }
}
