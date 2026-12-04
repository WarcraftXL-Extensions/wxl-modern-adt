// SPDX-License-Identifier: GPL-3.0-or-later
// Handler lookup by file kind, scope, chunk id and version; file kinds by name.

#include "format/Tables.hpp"

#include "wxl/formats/Chunks.hpp"

#include <algorithm>
#include <cstring>
#include <tuple>
#include <vector>

namespace wxl_modern_adt::format
{
    namespace
    {
        auto Key(const Handler& h) { return std::make_tuple(h.kind, h.scope, h.tag, h.version); }

        /// Every handler sorted by its key, built on the first lookup.
        const std::vector<const Handler*>& Index()
        {
            static const std::vector<const Handler*> index = [] {
                std::vector<const Handler*> all;
                EachHandler([&](const Handler& h) { all.push_back(&h); });
                std::sort(all.begin(), all.end(), [](const Handler* a, const Handler* b) { return Key(*a) < Key(*b); });
                return all;
            }();
            return index;
        }
    }

    const Handler* Find(FileKind kind, Scope scope, uint32_t tag, uint32_t version)
    {
        const auto& index = Index();
        const auto want = std::make_tuple(kind, scope, tag, version);
        const auto it = std::lower_bound(index.begin(), index.end(), want,
                                         [](const Handler* h, const auto& key) { return Key(*h) < key; });
        return it != index.end() && Key(**it) == want ? *it : nullptr;
    }

    const char* KindName(FileKind kind)
    {
        static const char* const kNames[] = {"wdt",     "wdl",     "root",        "tex0", "obj0", "obj1", "lod",
                                             "wdt_occ", "wdt_lgt", "wdt_fogs", "wdt_mpv", "wdt_preload", "tex", "dat"};
        return kind < FileKind::Count ? kNames[static_cast<size_t>(kind)] : "?";
    }

    namespace
    {
        bool EndsWith(const char* name, size_t length, const char* suffix)
        {
            const size_t n = std::strlen(suffix);
            return length >= n && _strnicmp(name + length - n, suffix, n) == 0;
        }
    }

    bool KindOf(const char* name, FileKind& kind)
    {
        const size_t length = std::strlen(name);
        // The map's other .wdt files are named first: ".wdt" alone is the map file.
        static const struct
        {
            const char* suffix;
            FileKind kind;
        } kSuffixes[] = {{"_tex0.adt", FileKind::Tex0},       {"_obj0.adt", FileKind::Obj0},
                         {"_obj1.adt", FileKind::Obj1},       {"_lod.adt", FileKind::Lod},
                         {"_occ.wdt", FileKind::WdtOcc},      {"_lgt.wdt", FileKind::WdtLgt},
                         {"_fogs.wdt", FileKind::WdtFogs},    {"_mpv.wdt", FileKind::WdtMpv},
                         {"_preload.wdt", FileKind::WdtPreload}, {".wdl", FileKind::Wdl},
                         {".wdt", FileKind::Wdt},             {".tex", FileKind::Tex},
                         {".dat", FileKind::Dat}};
        for (const auto& s : kSuffixes)
            if (EndsWith(name, length, s.suffix))
                return kind = s.kind, true;
        if (EndsWith(name, length, ".adt") && !EndsWith(name, length, "_tex1.adt"))
            return kind = FileKind::Root, true;
        return false;
    }

    FileKind Sniff(FileKind named, std::span<const uint8_t> bytes)
    {
        if (named != FileKind::Root)
            return named;
        int index = 0;
        for (const wxl::formats::Chunk& chunk : wxl::formats::Chunks(bytes))
            if (index++ == 1)
                return chunk.tag == wxl::formats::Tag("MLHD") ? FileKind::Lod : named;
        return named;
    }
}
