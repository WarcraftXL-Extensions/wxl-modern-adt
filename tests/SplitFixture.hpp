// SPDX-License-Identifier: GPL-3.0-or-later
// A made-up tile in the client's one-file layout, the same content split in three, and split by FileDataID.

#pragma once

#include "client/Types.hpp"

#include "wxl/formats/Chunks.hpp"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace split
{
    using Bytes = std::vector<uint8_t>;
    using namespace wxl_modern_adt::client;

    inline const char* const kTextures[] = {"tileset\\test\\a.blp", "tileset\\test\\b.blp", "tileset\\test\\c.blp"};
    inline const char* const kModels[] = {"world\\test\\m2a.m2", "world\\test\\m2b.m2"};
    inline const char* const kMapObjs[] = {"world\\test\\w1.wmo"};
    inline constexpr uint32_t kTextureFlags[] = {0, 1, 0};
    inline constexpr uint32_t kTextureIds = 1001, kModelIds = 2001, kMapObjIds = 3001;
    inline constexpr uint32_t kAlpha = 2048;

    inline size_t Put(Bytes& out, const char (&tag)[5], const Bytes& data)
    {
        const size_t at = out.size();
        const uint32_t head[2] = {wxl::formats::Tag(tag), static_cast<uint32_t>(data.size())};
        out.insert(out.end(), reinterpret_cast<const uint8_t*>(head), reinterpret_cast<const uint8_t*>(head) + 8);
        out.insert(out.end(), data.begin(), data.end());
        return at;
    }

    template <class T>
    Bytes Of(const T* items, size_t count)
    {
        return {reinterpret_cast<const uint8_t*>(items), reinterpret_cast<const uint8_t*>(items) + count * sizeof(T)};
    }

    inline Bytes Strings(const char* const* names, size_t count, std::vector<uint32_t>* offsets = nullptr)
    {
        Bytes out;
        for (size_t i = 0; i < count; ++i)
        {
            if (offsets)
                offsets->push_back(static_cast<uint32_t>(out.size()));
            out.insert(out.end(), names[i], names[i] + std::strlen(names[i]) + 1);
        }
        return out;
    }

    /// One chunk's content: what every layout holds the same.
    struct Chunk
    {
        SMChunk header;
        float heights[145];
        uint8_t normals[448];
        std::vector<SMLayer> layers;
        Bytes alpha, shadow;
        std::vector<uint32_t> doodadRefs, mapObjRefs;
    };

    inline Chunk MakeChunk(uint32_t i)
    {
        Chunk c{};
        c.header.m_index = {static_cast<int32_t>(i % 16), static_cast<int32_t>(i / 16)};
        c.header.m_areaid = 12;
        c.header.m_flags = 0x1 | (i % 2 ? 0x10000u : 0);
        c.header.m_position = {i * 33.0f, i * 2.0f, static_cast<float>(i)};
        for (uint32_t k = 0; k < 16; ++k)
            c.header.m_lowQualityTextureMap[k] = static_cast<uint8_t>(i + k);
        if (i % 2)
            for (uint32_t row = 0; row < 8; ++row)
                reinterpret_cast<uint8_t*>(&c.header)[0x14 + row] = static_cast<uint8_t>((i * 7 + row) & 0x81);
        else
            c.header.m_holes = static_cast<uint16_t>(i * 37);
        for (uint32_t k = 0; k < 145; ++k)
            c.heights[k] = static_cast<float>(i) + 0.5f * k;
        for (uint32_t k = 0; k < 448; ++k)
            c.normals[k] = static_cast<uint8_t>(i + k);
        const uint32_t n = i % 9;
        for (uint32_t j = 0; j < n; ++j)
            c.layers.push_back({(i + j) % 3, j ? 0x100u : 0u, j ? (j - 1) * kAlpha : 0u, 7 + j});
        c.alpha.resize(n > 1 ? (n - 1) * kAlpha : 0);
        for (size_t k = 0; k < c.alpha.size(); ++k)
            c.alpha[k] = static_cast<uint8_t>(k * 3 + i);
        c.shadow.resize(512);
        for (size_t k = 0; k < c.shadow.size(); ++k)
            c.shadow[k] = static_cast<uint8_t>(k ^ i);
        if (i % 4 == 0)
            c.doodadRefs = {i % 3, (i + 1) % 3};
        if (i % 8 == 0)
            c.mapObjRefs = {(i / 8) % 2};
        return c;
    }

    struct Placements
    {
        SMDoodadDef doodads[3];
        SMMapObjDef mapObjs[2];
    };

    inline Placements MakePlacements(bool byId)
    {
        Placements p{};
        for (uint32_t k = 0; k < 3; ++k)
        {
            SMDoodadDef& d = p.doodads[k];
            d.m_nameId = byId ? kModelIds + k % 2 : k % 2;
            d.m_uniqueId = 100 + k;
            d.m_position = {100.0f + k, 50.0f, 200.0f - k};
            d.m_rotation = {0.0f, 10.0f * k, 0.0f};
            d.m_scale = 1024;
            d.m_flags = byId ? 0x40 : 0;
        }
        for (uint32_t k = 0; k < 2; ++k)
        {
            SMMapObjDef& m = p.mapObjs[k];
            m.m_nameId = byId ? kMapObjIds : 0;
            m.m_uniqueId = 200 + k;
            m.m_position = {300.0f + k, 20.0f, 400.0f};
            m.m_extents = {{290.0f, 10.0f, 390.0f}, {310.0f, 30.0f, 410.0f + k}};
            m.m_flags = byId ? 0x8 : 0;
            m.m_doodadSet = static_cast<uint16_t>(k);
        }
        return p;
    }

    /// The tile in the client's own layout: MVER, MHDR whose offsets name MCIN and the tables, 256 MCNK.
    inline Bytes OneFile()
    {
        Bytes file;
        Put(file, "MVER", {18, 0, 0, 0});
        const size_t mhdr = Put(file, "MHDR", Bytes(64));
        const size_t data = mhdr + 8;
        auto slot = [&](int index, size_t at) {
            const uint32_t value = static_cast<uint32_t>(at - data);
            std::memcpy(&file[data + 4 * index], &value, 4);
        };
        const size_t mcin = Put(file, "MCIN", Bytes(256 * 16));
        slot(1, mcin);
        slot(2, Put(file, "MTEX", Strings(kTextures, 3)));
        std::vector<uint32_t> m2Offsets, wmoOffsets;
        slot(3, Put(file, "MMDX", Strings(kModels, 2, &m2Offsets)));
        slot(4, Put(file, "MMID", Of(m2Offsets.data(), m2Offsets.size())));
        slot(5, Put(file, "MWMO", Strings(kMapObjs, 1, &wmoOffsets)));
        slot(6, Put(file, "MWID", Of(wmoOffsets.data(), wmoOffsets.size())));
        const Placements p = MakePlacements(false);
        slot(7, Put(file, "MDDF", Of(p.doodads, 3)));
        slot(8, Put(file, "MODF", Of(p.mapObjs, 2)));
        slot(11, Put(file, "MTXF", Of(kTextureFlags, 3)));
        for (uint32_t i = 0; i < 256; ++i)
        {
            Chunk c = MakeChunk(i);
            c.header.m_nLayers = static_cast<uint32_t>(c.layers.size());
            c.header.m_nDoodadRefs = static_cast<uint32_t>(c.doodadRefs.size());
            c.header.m_nMapObjRefs = static_cast<uint32_t>(c.mapObjRefs.size());
            c.header.m_sizeAlpha = static_cast<uint32_t>(c.alpha.size()) + 8;
            c.header.m_sizeShadow = 512;
            Bytes mcnk = Of(&c.header, 1);
            Put(mcnk, "MCVT", Of(c.heights, 145));
            Put(mcnk, "MCNR", Of(c.normals, 448));
            Put(mcnk, "MCLY", Of(c.layers.data(), c.layers.size()));
            std::vector<uint32_t> refs = c.doodadRefs;
            refs.insert(refs.end(), c.mapObjRefs.begin(), c.mapObjRefs.end());
            Put(mcnk, "MCRF", Of(refs.data(), refs.size()));
            Put(mcnk, "MCSH", c.shadow);
            Put(mcnk, "MCAL", c.alpha);
            const uint32_t entry[4] = {static_cast<uint32_t>(file.size()), static_cast<uint32_t>(mcnk.size() + 8), 0, 0};
            std::memcpy(&file[mcin + 8 + 16 * i], entry, 16);
            Put(file, "MCNK", mcnk);
        }
        return file;
    }

    /// The same tile split as newer clients write it: a root without MCIN whose headers count no layers or refs,
    /// a _tex0 with textures (MTEX, or MDID by FileDataID), MTXP and the layers, an _obj0 with the placements.
    struct Split
    {
        Bytes root, tex0, obj0;
    };

    inline Split SplitFiles(bool byId)
    {
        Split s;
        Put(s.root, "MVER", {18, 0, 0, 0});
        Put(s.root, "MHDR", Bytes(64));
        Put(s.tex0, "MVER", {18, 0, 0, 0});
        Put(s.tex0, "MAMP", Bytes(4));
        if (byId)
        {
            const uint32_t ids[] = {kTextureIds, kTextureIds + 1, kTextureIds + 2};
            Put(s.tex0, "MDID", Of(ids, 3));
        }
        else
            Put(s.tex0, "MTEX", Strings(kTextures, 3));
        Bytes mtxp(3 * 16);
        for (uint32_t k = 0; k < 3; ++k)
            std::memcpy(&mtxp[16 * k], &kTextureFlags[k], 4), mtxp[16 * k + 4] = 0x40;
        Put(s.tex0, "MTXP", mtxp);
        Put(s.obj0, "MVER", {18, 0, 0, 0});
        if (!byId)
        {
            std::vector<uint32_t> m2Offsets, wmoOffsets;
            Put(s.obj0, "MMDX", Strings(kModels, 2, &m2Offsets));
            Put(s.obj0, "MMID", Of(m2Offsets.data(), m2Offsets.size()));
            Put(s.obj0, "MWMO", Strings(kMapObjs, 1, &wmoOffsets));
            Put(s.obj0, "MWID", Of(wmoOffsets.data(), wmoOffsets.size()));
        }
        const Placements p = MakePlacements(byId);
        Put(s.obj0, "MDDF", Of(p.doodads, 3));
        Put(s.obj0, "MODF", Of(p.mapObjs, 2));
        for (uint32_t i = 0; i < 256; ++i)
        {
            const Chunk c = MakeChunk(i);
            Bytes mcnk = Of(&c.header, 1);
            Put(mcnk, "MCVT", Of(c.heights, 145));
            Put(mcnk, "MCNR", Of(c.normals, 448));
            Put(s.root, "MCNK", mcnk);
            Bytes tex;
            Put(tex, "MCLY", Of(c.layers.data(), c.layers.size()));
            Put(tex, "MCSH", c.shadow);
            if (!c.alpha.empty())
                Put(tex, "MCAL", c.alpha);
            Put(s.tex0, "MCNK", tex);
            Bytes obj;
            if (!c.doodadRefs.empty())
                Put(obj, "MCRD", Of(c.doodadRefs.data(), c.doodadRefs.size()));
            if (!c.mapObjRefs.empty())
                Put(obj, "MCRW", Of(c.mapObjRefs.data(), c.mapObjRefs.size()));
            Put(s.obj0, "MCNK", obj);
        }
        return s;
    }

    /// The name list naming the by-FileDataID tile's files as the by-name tile names them.
    inline std::string Listfile()
    {
        std::string text;
        auto row = [&](uint32_t id, const char* name) {
            std::string path = name;
            for (char& c : path)
                c = c == '\\' ? '/' : c;
            text += std::to_string(id) + ";" + path + "\n";
        };
        for (uint32_t k = 0; k < 3; ++k)
            row(kTextureIds + k, kTextures[k]);
        for (uint32_t k = 0; k < 2; ++k)
            row(kModelIds + k, kModels[k]);
        row(kMapObjIds, kMapObjs[0]);
        return text;
    }
}
