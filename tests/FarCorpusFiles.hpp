// SPDX-License-Identifier: GPL-3.0-or-later
// The far corpus tests' files: every tile's _obj1 of a list of map folders, with its _obj0 and root beside it.

#pragma once

#include "far/Records.hpp"

#include "wxl/corpus/Corpus.hpp"
#include "wxl/formats/Chunks.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace test::farfiles
{
    /// The folders of a ';' list (WXL_CORPUS_DIR's form).
    inline std::vector<std::string> Folders(const char* list)
    {
        std::vector<std::string> out;
        std::string current;
        for (const char* c = list ? list : ""; ; ++c)
        {
            if (*c == ';' || *c == '\0')
            {
                if (!current.empty())
                    out.push_back(current);
                current.clear();
                if (*c == '\0')
                    break;
            }
            else
                current += *c;
        }
        return out;
    }

    inline bool ReadWhole(const std::string& path, std::vector<uint8_t>& out)
    {
        out.clear();
        FILE* file = std::fopen(path.c_str(), "rb");
        if (!file)
            return false;
        std::fseek(file, 0, SEEK_END);
        const long size = std::ftell(file);
        std::fseek(file, 0, SEEK_SET);
        out.resize(size > 0 ? static_cast<size_t>(size) : 0);
        const bool whole = out.empty() || std::fread(out.data(), 1, out.size(), file) == out.size();
        std::fclose(file);
        return whole;
    }

    inline bool EndsWithNoCase(const std::string& text, const char* suffix)
    {
        const size_t n = std::char_traits<char>::length(suffix);
        if (text.size() < n)
            return false;
        for (size_t i = 0; i < n; ++i)
        {
            const char a = text[text.size() - n + i], b = suffix[i];
            if ((a | 0x20) != (b | 0x20))
                return false;
        }
        return true;
    }

    /// One tile of a corpus: its three files' bytes and where it lies.
    struct Tile
    {
        std::string folder;   ///< the corpus folder (world/maps of some client)
        std::string map;      ///< the map's folder name
        std::string obj1Path; ///< relative to the folder
        int x = -1, y = -1;   ///< from the name: <map>_<x>_<y>_obj1.adt
        std::span<const uint8_t> obj1;
        std::vector<uint8_t> obj0;
        std::vector<uint8_t> root;
        bool haveObj0 = false, haveRoot = false;
    };

    /// The tile's indices from its name, false when it has none.
    inline bool TileIndices(const std::string& name, int& x, int& y)
    {
        const size_t end = name.size() - 9; // "_obj1.adt"
        const size_t underY = name.rfind('_', end - 1);
        if (underY == std::string::npos || underY == 0)
            return false;
        const size_t underX = name.rfind('_', underY - 1);
        if (underX == std::string::npos)
            return false;
        x = std::atoi(name.c_str() + underX + 1);
        y = std::atoi(name.c_str() + underY + 1);
        return true;
    }

    /// Every _obj1 of every folder, its _obj0 and root read beside it. Returns false when a folder cannot be read.
    inline bool EachTile(const std::vector<std::string>& folders, const std::function<void(Tile&)>& fn)
    {
        bool all = true;
        for (const std::string& folder : folders)
        {
            const long read = wxl::corpus::Walk(folder, [](const std::string& path) { return EndsWithNoCase(path, "_obj1.adt"); },
                                                [&](const wxl::corpus::File& file) {
                                                    Tile tile;
                                                    tile.folder = folder;
                                                    tile.obj1Path = file.path;
                                                    tile.obj1 = file.bytes;
                                                    const size_t slash = file.path.find_first_of("/\\");
                                                    tile.map = slash == std::string::npos ? std::string() : file.path.substr(0, slash);
                                                    if (!TileIndices(file.path, tile.x, tile.y))
                                                        return;
                                                    std::string obj0 = folder + "/" + file.path;
                                                    obj0[obj0.size() - 5] = '0';
                                                    std::string root = folder + "/" + file.path;
                                                    root.erase(root.size() - 9, 5);
                                                    tile.haveObj0 = ReadWhole(obj0, tile.obj0);
                                                    tile.haveRoot = ReadWhole(root, tile.root);
                                                    fn(tile);
                                                });
            if (read < 0)
            {
                std::printf("FAIL %s cannot be read\n", folder.c_str());
                all = false;
            }
        }
        return all;
    }

    /// The records of one chunk of a file (the first with that tag), empty when absent.
    template <class T>
    std::span<const T> Records(std::span<const uint8_t> file, const char (&tag)[5])
    {
        wxl::formats::Chunk chunk;
        if (!wxl::formats::Chunks(file).Find(wxl::formats::Tag(tag), chunk))
            return {};
        return chunk.Array<T>();
    }
}
