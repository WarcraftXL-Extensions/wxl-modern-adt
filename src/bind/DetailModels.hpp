// SPDX-License-Identifier: GPL-3.0-or-later
// The model file of a ground effect doodad: the client's folder and name, a newer table's whole or by-id name.

#pragma once

#include "bind/FileNames.hpp"

#include <cstdint>

namespace wxl_modern_adt::bind
{
    /// The client's folder of ground effect doodad models, in front of a record's path.
    inline constexpr const char* kDetailFolder = "World\\NoDXT\\Detail\\";

    /// The path a doodad record's model opens as: the client's folder and the record's path when that model is
    /// there (any extension: the client opens its .m2) or when nothing else is; a newer table's whole name (outside
    /// the folder) when that one is there; a fallback name "fdid\<id>.<ext>" asked of the name service again (a
    /// map's pack may name it now), else kept. Counts each way (Counts).
    void DetailModelPath(const char* recordPath, char (&out)[kNameSize]);

    /// The client's callback when a doodad's model is loaded (CDetailDoodadData::ModelLoadedCallback), for models of
    /// newer clients: the client opens the texture named in the model's first texture slot, a newer model names it
    /// by FileDataID (an empty name) and its shared model already holds that texture, so the doodad takes that one.
    /// A named texture is opened as the client does.
    void __cdecl DetailModelLoaded(void* model, void* data);

    /// The name a model's first texture slot holds, or null when the slot is empty or unnamed (the slot itself is
    /// read from the model's loaded data: shared +0x150, textures +0x54, name pointer +0x0C, name length +0x08).
    const char* DetailTextureName(const void* model);

    struct DetailModelCounts
    {
        uint32_t clientFolder = 0, wholeName = 0, namedById = 0, unnamed = 0, absent = 0;
    };
    const DetailModelCounts& DetailModels();
}
