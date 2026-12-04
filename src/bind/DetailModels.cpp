// SPDX-License-Identifier: GPL-3.0-or-later
// A ground effect doodad's model path, its file asked once of the client's file layer.

#include "bind/DetailModels.hpp"

#include "bind/FileCheck.hpp"

#include "wxl/Log.hpp"
#include "wxl/offsets/CM2Model.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/free/H.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace wxl_modern_adt::bind
{
    namespace
    {
        DetailModelCounts g_counts;

        /// Whether a model is in the archives, as the client opens it: under its .m2 name.
        bool ModelThere(const char* path)
        {
            char m2[kNameSize];
            std::snprintf(m2, sizeof m2, "%s", path);
            char* dot = std::strrchr(m2, '.');
            const char* sep = std::strrchr(m2, '\\');
            if (dot && (!sep || dot > sep) && static_cast<size_t>(dot - m2) + 4 < sizeof m2)
                std::memcpy(dot, ".m2", 4);
            bool firstMiss = false;
            return FileThere(m2, firstMiss);
        }

        /// The id of a fallback name "fdid\<id>.<ext>", or 0.
        uint32_t FallbackId(const char* path)
        {
            if (std::strncmp(path, "fdid\\", 5) != 0)
                return 0;
            char* end = nullptr;
            const unsigned long id = std::strtoul(path + 5, &end, 10);
            return end && *end == '.' ? static_cast<uint32_t>(id) : 0;
        }
    }

    void DetailModelPath(const char* recordPath, char (&out)[kNameSize])
    {
        if (const uint32_t id = FallbackId(recordPath))
        {
            const bool named = NameOf(id, "m2", out);
            ++(named ? g_counts.namedById : g_counts.unnamed);
            if (!named)
                wxl::Log::Warn("ground effects: no FileDataID table names the doodad model {} (kept as {})", id, out);
            return;
        }
        std::snprintf(out, sizeof out, "%s%s", kDetailFolder, recordPath);
        if (ModelThere(out))
        {
            ++g_counts.clientFolder;
            return;
        }
        if (ModelThere(recordPath))
        {
            ++g_counts.wholeName;
            std::snprintf(out, sizeof out, "%s", recordPath);
            return;
        }
        ++g_counts.absent;
    }

    namespace
    {
        template <class T>
        T At(const void* base, size_t offset)
        {
            return *reinterpret_cast<const T*>(static_cast<const uint8_t*>(base) + offset);
        }

        /// CM2Shared: the model's data (M2Data) and the textures the shared model created.
        constexpr size_t kSharedOfModel = 0x2C, kDataOfShared = 0x150, kTexturesOfShared = 0x174;
        /// M2Data: its texture array; a texture slot is 16 bytes, its name an array of count at +8 and bytes at +0xC.
        constexpr size_t kTextureArray = 0x54, kTextureCount = 0x50, kSlotNameCount = 8, kSlotNameData = 0xC;
        constexpr size_t kModelFlags = 0x10, kDataOfDoodad = 0x8;
        constexpr uint32_t kLoadedFlag = 1;
    }

    const char* DetailTextureName(const void* model)
    {
        const void* shared = At<const void*>(model, kSharedOfModel);
        const void* data = shared ? At<const void*>(shared, kDataOfShared) : nullptr;
        if (!data || !At<uint32_t>(data, kTextureCount))
            return nullptr;
        const uint8_t* slot = At<const uint8_t*>(data, kTextureArray);
        if (!slot || At<uint32_t>(slot, kSlotNameCount) < 2)
            return nullptr;
        const char* name = At<const char*>(slot, kSlotNameData);
        return name && *name ? name : nullptr;
    }

    void __cdecl DetailModelLoaded(void* model, void* data)
    {
        uint8_t* doodad = static_cast<uint8_t*>(data);
        void* const loaded = At<void*>(doodad, 4);
        void* const m = loaded ? loaded : model;
        if (!(At<uint32_t>(m, kModelFlags) & kLoadedFlag))
            reinterpret_cast<wxl::offsets::CM2Model::WaitForLoadFn>(wxl::offsets::CM2Model::WaitForLoad)(m, nullptr, 0);

        void* texture = nullptr;
        if (const char* name = DetailTextureName(m))
            texture = reinterpret_cast<wxl::offsets::CMap::LoadTextureFn>(wxl::offsets::CMap::LoadTexture)(name);
        else
        {
            // A newer model: the shared model's own first texture (a runtime or solid one when it has no name).
            const void* shared = At<const void*>(m, kSharedOfModel);
            void* const* textures = shared ? At<void* const*>(shared, kTexturesOfShared) : nullptr;
            const void* mdata = shared ? At<const void*>(shared, kDataOfShared) : nullptr;
            // The doodad owns a reference of its own: the client releases its texture when the doodad set is
            // destroyed (CDetailDoodad::DestroyModels), as it does the one CMap::LoadTexture opened.
            if (textures && mdata && At<uint32_t>(mdata, kTextureCount) && textures[0])
                texture = reinterpret_cast<void*>(reinterpret_cast<wxl::offsets::HandleDuplicateFn>(wxl::offsets::HandleDuplicate)(
                    reinterpret_cast<uint32_t>(textures[0])));
        }
        *reinterpret_cast<void**>(doodad + kDataOfDoodad) = texture;
        // A doodad without a texture is added to a chunk and never drawn (the client skips a batch with none): told.
        static uint32_t s_loaded = 0, s_noTexture = 0;
        ++s_loaded;
        if (!texture && ++s_noTexture <= 16)
            wxl::Log::Warn("ground effects: a doodad model loaded without a texture ({} of {} so far): its doodads are never drawn", s_noTexture, s_loaded);
    }

    const DetailModelCounts& DetailModels()
    {
        return g_counts;
    }
}
