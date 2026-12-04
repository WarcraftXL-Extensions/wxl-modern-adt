// SPDX-License-Identifier: GPL-3.0-or-later
// The client's liquid material for a liquid type's row, chosen from what its material is and what its row names.

#include "bind/LiquidMaterials.hpp"

#include "wxl/Log.hpp"

#include <cmath>
#include <cstring>

namespace wxl_modern_adt::bind
{
    using namespace client;

    namespace
    {
        MaterialCounts g_counts;

        /// Types already logged, one bit each by cause (no allocation); ids past the table are logged every time.
        struct Logged
        {
            uint32_t bits[65536 / 32] = {};
            bool First(uint32_t type)
            {
                if (type >= 65536)
                    return true;
                const uint32_t bit = 1u << (type & 31);
                const bool first = !(bits[type >> 5] & bit);
                bits[type >> 5] |= bit;
                return first;
            }
        };
        Logged g_fallbackLogged, g_nameLogged, g_particleLogged;

        bool Named(const LiquidTypeRec* row, uint32_t slot) { return row->m_texture[slot] && row->m_texture[slot][0]; }

        /// The client's test for a texture it makes itself ("procedural" anywhere in the name, any case).
        bool Procedural(const LiquidTypeRec* row, uint32_t slot)
        {
            static constexpr char kWord[] = "procedural";
            const char* name = row->m_texture[slot];
            for (const char* at = name; at && *at; ++at)
            {
                uint32_t i = 0;
                while (kWord[i] && at[i] && (at[i] | 0x20) == kWord[i])
                    ++i;
                if (!kWord[i])
                    return true;
            }
            return false;
        }

        /// Whether a texture name is an animation: a frame number in it ("fast_a.%d.blp").
        bool Animated(const LiquidTypeRec* row, uint32_t slot)
        {
            return Named(row, slot) && std::strstr(row->m_texture[slot], "%d");
        }

        /// A newer vertex format 3 type onto the client's water or magma, by which of its textures animates.
        bool SurfaceLiquid(const LiquidTypeRec* row, uint32_t& material, bool& surface, int8_t (&source)[6])
        {
            if (row->m_materialID == kSwampMaterial && Named(row, 0))
            {
                // A marsh (swamp water, retail material 14) is not clear water: the client's opaque magma over its own
                // algae texture, scrolling slowly, as the client's slime is.
                material = kMagma;
                surface = true;
                const int8_t marsh[6] = {0, kNoTexture, kNoTexture, kNoTexture, kNoTexture, kNoTexture};
                std::memcpy(source, marsh, sizeof marsh);
                return true;
            }
            if (Animated(row, 4))
            {
                material = kWater;
                surface = true;
                const int8_t water[6] = {4, kDepthTexture, kNoTexture, kNoTexture, kNoTexture, kNoTexture};
                std::memcpy(source, water, sizeof water);
                return true;
            }
            if (Animated(row, 5) && (Named(row, 1) || Named(row, 0)))
            {
                // The client's magma reads one texture and scrolls it, drawn opaque (its own lava and slime are): the shore colour
                // texture (sludge: green, nearly opaque, 512 pixels; the deep one is 1024 pixels of 4 MB with an alpha of 25 to 205
                // and did not reach the device), else the deep or shallow one (the animation is a normal map, no colour; the shallow texture of a newer
                // type is dark with a low alpha, which a blended draw loses).
                material = kMagma;
                surface = true;
                const int8_t magma[6] = {Named(row, 3) ? int8_t(3) : Named(row, 0) ? int8_t(0) : int8_t(1), kNoTexture, kNoTexture, kNoTexture, kNoTexture, kNoTexture};
                std::memcpy(source, magma, sizeof magma);
                return true;
            }
            return false;
        }

        /// Why the client's materials cannot draw a row, or null when `material` can.
        const char* Refusal(const LiquidTypeRec* row, const LiquidMaterialRec* m, uint32_t& material, bool& surface, int8_t (&source)[6])
        {
            if (!m)
                return "its material is not in the client's table";
            if (m->m_flags & ~1)
                return "its material has flags the client's materials do not know";
            if (m->m_lvf == 1)
            {
                material = kMagma;
                return Named(row, 0) ? nullptr : "it names no texture";
            }
            if (m->m_lvf == 3)
                return SurfaceLiquid(row, material, surface, source) ? nullptr : "no client material reads its vertex format";
            if (m->m_lvf != 0 && m->m_lvf != 2)
                return "no client material reads its vertex format";
            bool all = true;
            for (uint32_t i = 0; i < kTextureSlots; ++i)
                all = all && Named(row, i);
            material = all && Procedural(row, 4) ? kProcWater : kWater;
            if (material == kWater && !(Named(row, 0) && Procedural(row, 1)))
                return "its textures are not the ones the client's water reads";
            return nullptr;
        }
    }

    MaterialCounts& MaterialCountsNow() { return g_counts; }

    MaterialChoice ChooseMaterial(uint32_t type, const LiquidTypeRec* row, const LiquidMaterialRec* material)
    {
        MaterialChoice choice;
        const char* why = row ? Refusal(row, material, choice.material, choice.surface, choice.source) : "it has no row";
        if (!why)
            return choice;
        choice = {kWater, true};
        if (g_fallbackLogged.First(type))
        {
            ++g_counts.fallbacks;
            wxl::Log::Warn("liquids: type {} is drawn as the client's water: {}", type, why);
        }
        return choice;
    }

    void SettingsValues(const MaterialChoice& choice, const LiquidTypeRec* row, int32_t (&ints)[4], float (&floats)[18])
    {
        for (uint32_t i = 0; i < 4; ++i)
            ints[i] = row->m_int[i];
        for (uint32_t i = 0; i < 18; ++i)
            floats[i] = row->m_float[i];
        if (!choice.surface)
            return;
        std::memset(floats, 0, sizeof(float) * 18);
        std::memset(ints, 0, sizeof(int32_t) * 4);
        if (choice.material == kMagma && row->m_materialID == kSwampMaterial)
        {
            // The algae drift slowly, as the client's slime does (its numbers there are 0.025 and 0).
            floats[0] = 0.02f;
            floats[1] = 0.01f;
            return;
        }
        if (choice.material == kMagma)
        {
            // (scale, angle, speed): the scroll along the angle at the speed, the client's slime scrolling 0.025.
            const float radians = row->m_float[1] * 0.017453292f;
            const float speed = row->m_float[2];
            // The client's scroll is cycles a second, read as a period of 1000 / speed milliseconds: a negative speed
            // (the retail drifts run against their angle) is a period past the range of the integer, so no scroll at
            // all; the direction is lost, the speed kept, and a component the angle makes (almost) zero is zero.
            auto cycles = [](float v) { return std::fabs(v) < 1e-4f ? 0.0f : std::fabs(v); };
            floats[0] = cycles(speed * std::cos(radians));
            floats[1] = cycles(speed * std::sin(radians));
            return;
        }
        // The client's water: the numbers of its own water row (scales 1 and 1, no angle, a 1250 ms animation).
        floats[0] = 1.0f;
        floats[2] = 1.0f;
        ints[1] = 1250;
    }

    bool MaterialReads(uint32_t material, uint32_t slot)
    {
        switch (material)
        {
            case kMagma: return slot == 0;
            case kProcWater: return slot < kTextureSlots;
            default: return slot <= 1;
        }
    }

    const char* SlotName(const MaterialChoice& choice, const LiquidTypeRec* row, uint32_t slot)
    {
        if (slot >= kTextureSlots)
            return "";
        const int8_t from = choice.source[slot];
        if (from == kNoTexture || !MaterialReads(choice.material, slot))
            return "";
        if (from == kDepthTexture)
            return "proceduralRiverDepthTex";
        if (from == kRowSlot)
            return MaterialReads(choice.material, slot) ? row->m_texture[slot] : "";
        return from >= 0 && from < static_cast<int8_t>(kTextureSlots) ? row->m_texture[from] : "";
    }

    void CopyTextureName(char (&to)[kTextureNameBytes], const char* from, uint32_t type)
    {
        const size_t n = from ? std::strlen(from) : 0;
        const size_t kept = n < kTextureNameBytes ? n : kTextureNameBytes - 1;
        if (kept)
            std::memcpy(to, from, kept);
        to[kept] = 0;
        if (kept < n && g_nameLogged.First(type))
        {
            ++g_counts.cutNames;
            wxl::Log::Warn("liquids: type {} names a texture longer than {} characters: cut", type, kTextureNameBytes - 1);
        }
    }

    bool ParticlesDrawable(uint32_t type, const LiquidTypeRec* row)
    {
        if (static_cast<uint32_t>(row->m_particleTexSlots) < kParticleSlotRows)
            return true;
        if (g_particleLogged.First(type))
        {
            ++g_counts.particlesOff;
            wxl::Log::Warn("liquids: type {} places its particles in slots the client's particulate lacks: none drawn", type);
        }
        return false;
    }
}
