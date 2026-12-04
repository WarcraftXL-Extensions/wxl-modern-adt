// SPDX-License-Identifier: GPL-3.0-or-later
// A tile's liquid instances bound to the client's liquid tables, and the reader of the vertex formats it lacks.

#include "bind/Liquids.hpp"

#include "wxl/Log.hpp"
#include "wxl/offsets/Liquid.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/S.hpp"
#include "wxl/offsets/free/T.hpp"

#include <cstdio>
#include <cstring>
#include <vector>

namespace wxl_modern_adt::bind
{
    using namespace client;

    namespace
    {
        namespace off = wxl::offsets;

        LiquidCounts g_counts;
        /// Types and formats already logged: one bit each (no allocation).
        uint32_t g_typeLogged[65536 / 32];
        uint32_t g_fogLogged[65536 / 32];
        uint32_t g_formatLogged[65536 / 32];
        bool g_fogDrawn = false;

        bool FirstTime(uint32_t (&bits)[65536 / 32], uint16_t id)
        {
            const uint32_t bit = 1u << (id & 31);
            if (bits[id >> 5] & bit)
                return false;
            bits[id >> 5] |= bit;
            return true;
        }

        template <class Rec, class Db>
        const Rec* Record(const Db& db, int32_t id)
        {
            if (!db.m_recordsById || id < db.m_minID || id > db.m_maxID)
                return nullptr;
            return db.m_recordsById[id - db.m_minID];
        }

        // --- the vertex reader: the client's IVertexData interface, the instance's data where it lies ---

        /// The client's instance reader's layout (its size too), the format in the interface's word it leaves unused.
        struct InstanceVertices : Liquid::IVertexData
        {
            const uint8_t* m_data;
            const SMLiquidInstance* m_instance;
            uint32_t m_vertexCount;

            int32_t Format() const { return static_cast<int32_t>(unused_0004); }
            const uint8_t* Vertices() const { return m_instance->m_offsetVertexData ? m_data + m_instance->m_offsetVertexData : nullptr; }
        };
        static_assert(sizeof(InstanceVertices) == sizeof(Liquid::CInstanceVertexData));

        /// Heights first in every format that has them; none: the instance's minimum (depths only: 0, as the client).
        float __fastcall GetHeight(InstanceVertices* self, void*, uint32_t index)
        {
            const uint8_t* v = self->Vertices();
            if (self->Format() == limits::kDepthOnly)
                return 0.0f;
            if (!v || index >= self->m_vertexCount)
                return self->m_instance->m_minHeight;
            float h;
            std::memcpy(&h, v + 4 * index, sizeof h);
            return h;
        }

        /// Depths after the heights (and the coordinates in the full format), alone in the depth format; an
        /// instance without data is deep everywhere, as the client's ocean.
        uint8_t __fastcall GetDepth(InstanceVertices* self, void*, uint32_t index)
        {
            const uint8_t* v = self->Vertices();
            if (self->Format() == limits::kHeightUv)
                return 0;
            if (!v || index >= self->m_vertexCount)
                return 0xFF;
            const uint32_t n = self->m_vertexCount;
            const uint32_t at = self->Format() == limits::kHeightDepth ? 4 * n : self->Format() == limits::kHeightUvDepth ? 8 * n : 0;
            return v[at + index];
        }

        /// Texture coordinates after the heights, in the formats that have them; else the client's default.
        const uint16_t* __fastcall GetTexCoord(InstanceVertices* self, void*, uint32_t index)
        {
            const uint8_t* v = self->Vertices();
            const bool has = self->Format() == limits::kHeightUv || self->Format() == limits::kHeightUvDepth;
            if (!has || !v || index >= self->m_vertexCount)
                return reinterpret_cast<const uint16_t*>(off::Liquid::CAreaData::s_defaultTexCoord);
            return reinterpret_cast<const uint16_t*>(v + 4 * self->m_vertexCount + 4 * index);
        }

        /// The interface's deleting destructor: freed as the client frees its own vertex data.
        void* __fastcall Delete(InstanceVertices* self, void*, uint32_t flags)
        {
            if (flags & 1)
                reinterpret_cast<off::SMemFreeFn>(off::SMemFree)(self, ".\\MapChunk.cpp", -1, 0);
            return self;
        }

        // The client's IVertexData slots: deleting destructor, GetHeight, GetDepth, GetTexCoord.
        void* const kVtable[4] = {reinterpret_cast<void*>(&Delete), reinterpret_cast<void*>(&GetHeight),
                                  reinterpret_cast<void*>(&GetDepth), reinterpret_cast<void*>(&GetTexCoord)};
    }

    LiquidCounts& Counts() { return g_counts; }

    void SetFogVolumesDrawn(bool drawn) { g_fogDrawn = drawn; }

    limits::Liquids LiquidsOf(const Liquid::CAreaData* area)
    {
        if (!area || !area->m_data)
            return {};
        uint32_t size;
        std::memcpy(&size, area->m_data - 4, sizeof size);
        return {area->m_data, size};
    }

    bool KnownLiquidType(uint32_t type)
    {
        const auto& types = *reinterpret_cast<const WowClientDB_LiquidTypeRec*>(off::g_liquidTypeDB);
        const auto& materials = *reinterpret_cast<const WowClientDB_LiquidMaterialRec*>(off::g_liquidMaterialDB);
        const LiquidTypeRec* rec = Record<LiquidTypeRec>(types, static_cast<int32_t>(type));
        return rec && Record<LiquidMaterialRec>(materials, rec->m_materialID);
    }

    bool FogLiquidType(uint32_t type)
    {
        const auto& types = *reinterpret_cast<const WowClientDB_LiquidTypeRec*>(off::g_liquidTypeDB);
        const auto& materials = *reinterpret_cast<const WowClientDB_LiquidMaterialRec*>(off::g_liquidMaterialDB);
        const LiquidTypeRec* rec = Record<LiquidTypeRec>(types, static_cast<int32_t>(type));
        const LiquidMaterialRec* material = rec ? Record<LiquidMaterialRec>(materials, rec->m_materialID) : nullptr;
        return material && (material->m_flags & kVisualOnlyMaterial);
    }

    uint32_t FogVolumes(const Liquid::CAreaData* area, uint32_t x, uint32_t y, FogVolume* out, uint32_t room)
    {
        const limits::Liquids m = LiquidsOf(area);
        const uint32_t c = x + 16 * y;
        if (x >= 16 || y >= 16 || !limits::ChunkFits(m, c))
            return 0;
        uint32_t instancesAt, count, attributesAt, found = 0;
        m.Chunk(c, instancesAt, count, attributesAt);
        for (uint32_t k = 0; k < count && found < room; ++k)
        {
            const limits::Instance i = m.At(instancesAt + k * limits::kInstanceBytes);
            if (i.x + i.width > 8 || i.y + i.height > 8 || !FogLiquidType(i.type))
                continue;
            out[found++] = {i.type, i.x, i.y, i.width, i.height, i.minHeight, i.maxHeight,
                            reinterpret_cast<const SMLiquidInstance*>(m.data + instancesAt + k * limits::kInstanceBytes)};
        }
        return found;
    }

    namespace
    {
        struct ObjectSeen
        {
            uint32_t type;
            TypeObject seen;
            uint32_t others[4];
        };
        std::vector<ObjectSeen> g_objects;

        /// The LiquidObject an instance names (an id at or past 42; below, the field is the vertex format).
        void NoteObject(uint32_t type, uint32_t formatOrObject)
        {
            if (formatOrObject < limits::kFirstLiquidObject)
                return;
            for (ObjectSeen& e : g_objects) {
                if (e.type != type)
                    continue;
                if (e.seen.object == formatOrObject)
                    return;
                for (uint32_t k = 0; k < e.seen.distinct - 1 && k < 4; ++k)
                    if (e.others[k] == formatOrObject)
                        return;
                if (e.seen.distinct - 1 < 4)
                    e.others[e.seen.distinct - 1] = formatOrObject;
                ++e.seen.distinct;
                return;
            }
            g_objects.push_back({type, {formatOrObject, 1}, {}});
        }
    }

    int32_t BindInstance(const Liquid::CAreaData* area, const SMLiquidInstance* instance)
    {
        const limits::Liquids m = LiquidsOf(area);
        limits::Instance i;
        std::memcpy(&i, instance, sizeof i);
        if (!KnownLiquidType(i.type))
        {
            ++g_counts.unknownType;
            if (FirstTime(g_typeLogged, i.type))
                wxl::Log::Warn("liquids: type {} is not in the client's liquid tables: its instances are left out", i.type);
            return -1;
        }
        // A fog volume is no liquid: no client material draws it and no liquid query may find it.
        if (FogLiquidType(i.type))
        {
            ++g_counts.fog;
            if (FirstTime(g_fogLogged, i.type))
                wxl::Log::Info("liquids: type {} is a fog volume (visual-only material): kept out of the client's liquids, {}", i.type,
                               g_fogDrawn ? "drawn by the retail fog volumes (RetailFogVolumes)" : "not drawn (RetailFogVolumes off)");
            return -1;
        }
        const int32_t format = limits::VertexFormat(m, i);
        if (format < 0 || format >= limits::kFormats)
        {
            ++g_counts.unknownFormat;
            if (FirstTime(g_formatLogged, i.formatOrObject))
                wxl::Log::Warn("liquids: no vertex format fits the data of an instance marked {}: left out", i.formatOrObject);
            return -1;
        }
        if (!limits::InstanceFits(m, i, format))
        {
            if (!g_counts.outside++)
                wxl::Log::Warn("liquids: an instance lies past its chunk or its tile's data: left out");
            return -1;
        }
        NoteObject(i.type, i.formatOrObject);
        return format;
    }

    TypeObject LiquidObjectOf(uint32_t type)
    {
        for (const auto& e : g_objects)
            if (e.type == type)
                return e.seen;
        return {};
    }

    namespace
    {
        SettingsProbe g_probe = nullptr;

        /// "frames/loaded" of a type's first texture slot with frames: loaded = the device texture exists.
        void TextureState(uint32_t type, char* out, size_t room)
        {
            if (!g_probe)
            {
                std::snprintf(out, room, "");
                return;
            }
            const Liquid::CMaterialSettings* s = g_probe(type);
            if (!s)
            {
                std::snprintf(out, room, " [no settings]");
                return;
            }
            for (uint32_t slot = 0; slot < 6; ++slot)
            {
                const TSGrowableArray_CTexture_ptr& list = s->m_textures[slot];
                if (!list.m_count || list.m_count > 64 || !list.m_data)
                    continue;
                int ready = 0;
                for (uint32_t i = 0; i < list.m_count; ++i)
                    if (list.m_data[i] && reinterpret_cast<off::TextureGetGxTexFn>(off::TextureGetGxTex)(list.m_data[i], 0, 0))
                        ++ready;
                // m_transparent's low byte only: the client's UpdateRecord writes a byte there (0x008A28DA, mov byte [ebx+0x360]),
                // and so does ours (native/Liquid_CSettingsBank_UpdateRecord.cpp); the three bytes above are never written.
                std::snprintf(out, room, " [slot %u '%.127s': %u frames, %d on the device, transparent %u]", slot, s->m_textureNames[slot],
                              list.m_count, ready, static_cast<unsigned>(*reinterpret_cast<const uint8_t*>(&s->m_transparent)));
                return;
            }
            std::snprintf(out, room, " [no texture]");
        }
    }

    void SetSettingsProbe(SettingsProbe probe) { g_probe = probe; }

    namespace
    {
        struct Row
        {
            uint32_t type;
            int32_t format;
            uint32_t count;
        };
        Row g_rows[48];
        uint32_t g_used = 0, g_total = 0, g_frames = 0;

        /// The text of the summary: each type and format with its count.
        void Summary(const char* when)
        {
            char text[1400];
            size_t at = 0;
            for (uint32_t i = 0; i < g_used && at + 40 < sizeof text; ++i)
                at += static_cast<size_t>(std::snprintf(text + at, sizeof text - at, " %u/f%d x%u", g_rows[i].type, g_rows[i].format, g_rows[i].count));
            wxl::Log::Info("liquids: {} instances drawn {} (type/format xN):{}; left out: {} fog volumes, {} unknown types, {} unknown formats, {} outside",
                           g_total, when, text, g_counts.fog, g_counts.unknownType, g_counts.unknownFormat, g_counts.outside);
        }

        /// One line a type: its first texture slot with frames, the whole name, the frames and how many are on the device.
        void TextureLines(const char* when)
        {
            for (uint32_t i = 0; i < g_used; ++i)
            {
                if (i && g_rows[i].type == g_rows[i - 1].type)
                    continue;
                char state[420];
                TextureState(g_rows[i].type, state, sizeof state);
                wxl::Log::Info("liquids: {} type {}{}", when, g_rows[i].type, state);
            }
        }
    }

    void CountBound(uint32_t type, int32_t format)
    {
        bool found = false;
        for (uint32_t i = 0; i < g_used && !found; ++i)
            if (g_rows[i].type == type && g_rows[i].format == format)
                ++g_rows[i].count, found = true;
        if (!found && g_used < 48)
            g_rows[g_used++] = {type, format, 1};
        ++g_total;
        if (g_total == 1 || g_total == 64 || g_total == 512 || g_total == 4096 || g_total == 32768)
            Summary("so far");
    }

    void Tick()
    {
        // The textures load after the chunks: asked again some seconds into the world (frames, not time: no clock here).
        ++g_frames;
        if (g_probe && (g_frames == 900 || g_frames == 3600 || g_frames == 14400))
            TextureLines("texture state after the frames");
    }

    Liquid::IVertexData* NewInstanceVertices(const Liquid::CAreaData* area, const SMLiquidInstance* instance,
                                             int32_t format)
    {
        void* mem = reinterpret_cast<off::SMemAllocFn>(off::SMemAlloc)(sizeof(InstanceVertices), ".\\MapChunk.cpp", 0, 0);
        if (!mem)
            return nullptr;
        auto* v = static_cast<InstanceVertices*>(mem);
        v->vftable = kVtable;
        v->unused_0004 = static_cast<uint32_t>(format);
        v->m_data = area->m_data;
        v->m_instance = instance;
        v->m_vertexCount = (instance->m_width + 1u) * (instance->m_height + 1u);
        ++g_counts.retailReader;
        return v;
    }
}
