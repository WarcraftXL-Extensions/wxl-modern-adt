// SPDX-License-Identifier: GPL-3.0-or-later
// The layers past the client's four, per render chunk: kept here, read by the drawing pass (step 4).

#pragma once

#include <cstddef>
#include <cstdint>

namespace wxl_modern_adt::bind
{
    /// The client draws four layers a render chunk (CMapRenderChunk::m_layers[4]); a retail chunk has eight,
    /// and a big-alpha render chunk is a pair of map chunks: up to sixteen, twelve past the client's four.
    inline constexpr uint32_t kClientLayers = 4;
    inline constexpr uint32_t kLayers = 8;
    inline constexpr uint32_t kExtraLayers = 2 * kLayers - kClientLayers;

    /// A render chunk's layers past the fourth: which map chunk of the pair and which MCLY entry (in the area's
    /// file buffer: the slot goes when the area does).
    struct ExtraLayers
    {
        const void* renderChunk = nullptr;
        const void* area = nullptr;
        uint32_t count = 0;
        uint8_t mapChunk[kExtraLayers] = {};
        const void* layer[kExtraLayers] = {};
        /// The drawing pass's alpha textures (client textures, closed when the slot goes) and their GPU bytes.
        void* passTexture[2] = {};
        uint32_t passBytes = 0;
        /// The height blend's form: one texture of the file's alphas of layers 4 to 7 (red to alpha), the client's
        /// own alphas left as the file has them.
        bool rawAlphas = false;
    };

    /// Called with a slot about to go (or begun again) while it holds pass textures: the drawing pass closes them.
    using ReleaseHook = void (*)(ExtraLayers& slot);
    void SetReleaseHook(ReleaseHook hook);

    /// The extra layers of a render chunk, emptied, for the area whose file they point into; null when the table
    /// is full (counted: see FirstDrop).
    ExtraLayers* BeginExtraLayers(const void* renderChunk, const void* area);

    /// The extra layers recorded for a render chunk, or null.
    const ExtraLayers* FindExtraLayers(const void* renderChunk);

    /// The slot of a render chunk (with or without extra layers), or null: the drawing pass keeps its textures there.
    ExtraLayers* FindSlot(const void* renderChunk);

    /// A render chunk the client frees or recycles: its slot goes.
    void ReleaseRenderChunk(const void* renderChunk);

    /// An area the client frees: every slot pointing into its file goes. Returns the slots released.
    uint32_t ReleaseArea(const void* area);

    /// The map the client unloads: every slot goes.
    void ReleaseAll();

    /// Slots in use, and layers or render chunks that could not be kept (none in a sane session).
    size_t ExtraLayersInUse();
    uint32_t ExtraLayersDropped();

    /// True once, at the first drop: the caller logs it.
    bool FirstDrop();

    /// A layer that did not fit (more than kExtraLayers past the client's four): counted.
    void DropLayer();
}
