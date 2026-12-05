// SPDX-License-Identifier: GPL-3.0-or-later
// The client's liquid material for a liquid type's row, chosen from what its material is and what its row names.

#pragma once

#include "client/Types.hpp"

#include <cstdint>

namespace wxl_modern_adt::bind
{
    /// The client's liquid materials, by the number its material bank keeps each under.
    inline constexpr uint32_t kWater = 1, kMagma = 2, kProcWater = 3;
    /// The newer client's liquid material of marshes (swamp water): drawn by the client's magma, not its clear water.
    inline constexpr int32_t kSwampMaterial = 14;
    /// The client's texture name buffers (CMaterialSettings::m_textureNames) and its particle slot table's rows.
    inline constexpr uint32_t kTextureSlots = 6, kTextureNameBytes = 128, kParticleSlotRows = 5;
    /// The type the client falls back to when a type cannot be drawn: its water.
    inline constexpr uint32_t kFallbackType = 1;

    /// Where a client texture slot takes its name from, for a type whose row orders its textures otherwise.
    inline constexpr int8_t kRowSlot = -1;      ///< the slot's own: the row's texture of the same number (or none, if the material does not read it)
    inline constexpr int8_t kNoTexture = -2;    ///< empty
    inline constexpr int8_t kDepthTexture = -3; ///< the client's procedural river depth texture

    struct MaterialChoice
    {
        uint32_t material = kWater; ///< the client material that draws the type
        bool fallback = false;      ///< drawn with the fallback type's row (the client's water) instead of its own
        bool surface = false;       ///< a newer vertex format 3 type drawn by a client material that reads other numbers than its row holds
        /// Per client slot: kRowSlot, or the number of the row's texture to read instead (0 to 5), kNoTexture, kDepthTexture.
        int8_t source[6] = {kRowSlot, kRowSlot, kRowSlot, kRowSlot, kRowSlot, kRowSlot};
    };

    /// What draws a type: its material's vertex format and flags say which client material can (heights and
    /// texture coordinates: magma; heights or depths: water, procedural water with its six textures), its row's
    /// textures say whether that material can draw it; else the client's water, logged once a type.
    /// A newer client's vertex format 3 (surface liquids with a normal-map animation: swamp water, tar, toxic sludge,
    /// fel, azerite) has no client material of its own. Its row orders six textures (deep, shallow, specular, shore,
    /// emissive, animation); when its fifth is animated (a "%d" name) the client's water draws it over that texture and
    /// the procedural depths, when its sixth is, the client's magma, the one of the WMO slime, opaque over its shore colour
    /// texture (the animation is a normal map).
    MaterialChoice ChooseMaterial(uint32_t type, const client::LiquidTypeRec* row, const client::LiquidMaterialRec* material);

    /// The integers and floats the chosen material reads. A row the client's materials draw as they are keeps its own.
    /// A surface liquid of the newer vertex format orders its floats as (scale, angle in degrees, speed) triplets and
    /// holds colours or other numbers in its integers: the client's magma would read its scale and angle as a scroll
    /// speed (1 and 90 texture lengths a second) and its water a scale of 0.003 and a frame period of 0, so the magma
    /// takes the first triplet's speed along its angle and the water the client's own water numbers.
    void SettingsValues(const MaterialChoice& choice, const client::LiquidTypeRec* row, int32_t (&ints)[4], float (&floats)[18]);

    /// Whether a client material reads a texture slot of its settings.
    bool MaterialReads(uint32_t material, uint32_t slot);

    /// The name the chosen material's slot gets: the row's texture of the slot, the one `choice.source` names, or "".
    const char* SlotName(const MaterialChoice& choice, const client::LiquidTypeRec* row, uint32_t slot);

    /// A texture name copied into the client's 128-byte buffer: cut to 127 characters (logged once a type).
    void CopyTextureName(char (&to)[kTextureNameBytes], const char* from, uint32_t type);

    /// Whether a type's particle slot index lies inside the client's particulate table (nothing logged).
    inline bool ParticleSlotsFit(const client::LiquidTypeRec* row)
    {
        return static_cast<uint32_t>(row->m_particleTexSlots) < kParticleSlotRows;
    }

    /// Whether the client's particulate can draw a type's particles: its slot index inside the client's table
    /// (logged once a type when not).
    bool ParticlesDrawable(uint32_t type, const client::LiquidTypeRec* row);

    /// What the native liquid materials changed, for the log and the tests.
    struct MaterialCounts
    {
        uint32_t fallbacks = 0;     ///< types drawn with the client's water instead of their own row
        uint32_t cutNames = 0;      ///< texture names longer than the client's buffer
        uint32_t particlesOff = 0;  ///< types whose particles the client's table cannot place
    };
    MaterialCounts& MaterialCountsNow();
}
