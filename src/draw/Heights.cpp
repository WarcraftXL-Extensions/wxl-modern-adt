// SPDX-License-Identifier: GPL-3.0-or-later
// Each tile texture's height for the height blend: MTXP's numbers, the _h texture by MHID or by the diffuse's name.

#include "draw/Heights.hpp"

#include "bind/ChunkLayers.hpp"
#include "bind/FileNames.hpp"

#include "wxl/Log.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/free/H.hpp"
#include "wxl/offsets/free/S.hpp"

#include <cstdio>
#include <cstring>

namespace wxl_modern_adt::draw
{
    using namespace wxl_modern_adt::client;

    static_assert(sizeof(TextureHeight) == bind::kHeightEntryBytes, "the split state sizes the height block");

    namespace
    {
        namespace off = ::wxl::offsets;

        HeightCounters g_counters;
        bool g_loggedUnnamed = false, g_loggedMissing = false;

        float Float(uint32_t bits)
        {
            float f;
            std::memcpy(&f, &bits, 4);
            return f;
        }

        bool Exists(const char* name)
        {
            SFileImpl* file = nullptr;
            if (!reinterpret_cast<int32_t(__stdcall*)(const char*, SFileImpl**)>(off::SFileOpenFile)(name, &file) || !file)
                return false;
            reinterpret_cast<int32_t(__stdcall*)(SFileImpl*)>(off::SFileCloseFile)(file);
            return true;
        }

        /// The _h names of a diffuse texture, in the order looked for: "b_s.blp" (a specular diffuse) gives "b_h.blp"
        /// then "b_s_h.blp"; any other "b.blp" gives "b_h.blp".
        uint32_t HeightNames(const char* diffuse, char (&first)[bind::kNameSize], char (&second)[bind::kNameSize])
        {
            const size_t n = diffuse ? std::strlen(diffuse) : 0;
            if (n < 4 || n + 3 > bind::kNameSize || _strnicmp(diffuse + n - 4, ".blp", 4) != 0)
                return 0;
            const size_t stem = n - 4;
            if (stem >= 2 && diffuse[stem - 2] == '_' && (diffuse[stem - 1] == 's' || diffuse[stem - 1] == 'S')) {
                std::snprintf(first, sizeof first, "%.*s%c%s", static_cast<int>(stem - 1), diffuse, diffuse[stem - 1] == 's' ? 'h' : 'H',
                              diffuse + stem);
                std::snprintf(second, sizeof second, "%.*s_h%s", static_cast<int>(stem), diffuse, diffuse + stem);
                return 2;
            }
            std::snprintf(first, sizeof first, "%.*s_h%s", static_cast<int>(stem), diffuse, diffuse + stem);
            return 1;
        }

        /// The name of texture `id`'s _h texture that the archives hold, or false (counted and logged once a kind).
        bool HeightName(const CMapArea* area, const bind::SplitArea& split, uint32_t id, char (&out)[bind::kNameSize])
        {
            if (split.heightIds && id < split.heightIdCount) {
                const uint32_t fileId = split.heightIds[id];
                if (!fileId)
                    return false;
                if (!bind::NameOf(fileId, "blp", out)) {
                    ++g_counters.unnamed;
                    if (!g_loggedUnnamed)
                        g_loggedUnnamed = true,
                        wxl::Log::Warn("height blend: height texture {} named by no FileDataID table (first of its kind): its layer "
                                       "blends without height", fileId);
                    return false;
                }
                if (Exists(out))
                    return true;
            } else {
                char second[bind::kNameSize];
                const uint32_t names = HeightNames(area->m_textures.m_data[id].m_textureName, out, second);
                if (names >= 1 && Exists(out))
                    return true;
                if (names == 2 && Exists(second)) {
                    std::memcpy(out, second, sizeof second);
                    return true;
                }
            }
            ++g_counters.missing;
            if (!g_loggedMissing)
                g_loggedMissing = true,
                wxl::Log::Warn("height blend: {} in no archive (first of its kind): its layer blends without height", out);
            return false;
        }
    }

    bool HeightMap()
    {
        return g_height.on && (reinterpret_cast<const SMMapHeader*>(off::CMap::header)->m_flags & kHeightTexturing) != 0;
    }

    void LoadHeights(CMapArea* area, bind::SplitArea& split)
    {
        if (!HeightMap() || !area->m_textures.m_count)
            return;
        auto* heights = static_cast<TextureHeight*>(bind::MakeHeights(&split, area->m_textures.m_count));
        if (!heights)
            return;
        const auto load = reinterpret_cast<CTexture*(__cdecl*)(const char*)>(off::CMap::LoadTexture);
        for (uint32_t id = 0; id < split.heightCount; ++id) {
            TextureHeight& h = heights[id];
            h = TextureHeight{};
            uint32_t flags = 0;
            if (split.textureFlags && split.textureFlagStride == 4 && id < split.textureFlagCount) {
                const uint32_t* entry = split.textureFlags + id * 4;
                flags = entry[0];
                h.scale = Float(entry[1]);
                h.offset = Float(entry[2]);
            }
            // A cube map has no _h (MTXF/MTXP bit 0), nor a texture whose numbers say none (0 and 1): retail loads none.
            char name[bind::kNameSize] = {};
            if (!(flags & 0x1) && !(h.scale == 0.0f && h.offset == 1.0f) && HeightName(area, split, id, name)) {
                h.texture = load(name);
                if (h.texture)
                    ++g_counters.open, ++g_counters.loaded;
            }
            if (!h.texture)
                h.scale = 0.0f;
        }
    }

    void ReleaseHeights(bind::SplitArea& split)
    {
        auto* heights = static_cast<TextureHeight*>(split.heights);
        for (uint32_t id = 0; heights && id < split.heightCount; ++id) {
            if (!heights[id].texture)
                continue;
            reinterpret_cast<void(__cdecl*)(HOBJECT__*)>(off::HandleClose)(reinterpret_cast<HOBJECT__*>(heights[id].texture));
            heights[id].texture = nullptr;
            --g_counters.open;
        }
    }

    TextureHeight HeightOf(const CMapChunk* chunk, uint32_t textureId)
    {
        const bind::SplitArea* split = chunk && bind::AnySplit() ? bind::FindSplit(bind::AreaOf(chunk)) : nullptr;
        if (!split || !split->heights || textureId >= split->heightCount)
            return {};
        return static_cast<const TextureHeight*>(split->heights)[textureId];
    }

    HeightCounters HeightNow() { return g_counters; }

    void HeightDrawn(uint32_t draws)
    {
        g_counters.chunks += 1;
        g_counters.parts += draws;
    }

    void ResetHeightCounters()
    {
        g_counters = {};
        g_loggedUnnamed = g_loggedMissing = false;
    }
}
