// SPDX-License-Identifier: GPL-3.0-or-later
// Every chunk of every terrain file of a corpus: each must have a named handler and fit its layout.

#include "format/Walk.hpp"

#include "wxl/corpus/Corpus.hpp"

#include <array>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

namespace
{
    using namespace wxl_modern_adt::format;

    constexpr size_t kKinds = static_cast<size_t>(FileKind::Count);
    constexpr int kSkipped = 77;

    struct Totals
    {
        uint64_t files = 0, bytes = 0, problems = 0, errors = 0;
        std::array<uint64_t, kKinds> kindFiles{}, kindBytes{}, kindMax{};
        std::map<std::string, std::array<uint64_t, kKinds>> tiles;
    };

    std::string Base(const std::string& path)
    {
        const size_t slash = path.find_last_of('/');
        return path.substr(slash == std::string::npos ? 0 : slash + 1);
    }

    /// The tile a file belongs to: its name without the kind's suffix.
    std::string Tile(const std::string& path, FileKind kind)
    {
        std::string name = path.substr(0, path.size() - 4);
        for (const char* suffix : {"_tex0", "_obj0", "_obj1", "_lod"})
            if (name.size() > std::strlen(suffix) && name.ends_with(suffix))
                return name.substr(0, name.size() - std::strlen(suffix));
        return kind == FileKind::Root ? name : std::string();
    }

    void Read(const wxl::corpus::File& file, FileKind kind, wxl::corpus::Census& census, Totals& t)
    {
        const std::string top = KindName(kind), inner = top + (kind == FileKind::Dat ? "/ACNK" : "/MCNK");
        const WalkResult r = Walk(kind, file.bytes, [&](const Visit& v) {
            const std::string layer = top + "/ALYR";
            const std::string& where = v.scope == Scope::Top ? top : v.scope == Scope::Mcnk ? inner : layer;
            census.Count(where, v.chunk.tag, v.chunk.Size());
            if (v.handler)
                census.Handled(where, v.chunk.tag, v.handler->name);
            if (v.problem && t.problems++ < 10)
                std::printf("LAYOUT %s: %s\n", file.path.c_str(), v.problem);
        });
        census.EndFile();
        if (r.error && t.errors++ < 10)
            std::printf("ERROR %s: %s\n", file.path.c_str(), r.error);
        const size_t k = static_cast<size_t>(kind);
        ++t.files;
        t.bytes += file.bytes.size();
        ++t.kindFiles[k];
        t.kindBytes[k] += file.bytes.size();
        t.kindMax[k] = std::max<uint64_t>(t.kindMax[k], file.bytes.size());
        if (kind >= FileKind::Root && kind <= FileKind::Lod)
            t.tiles[Tile(file.path, kind)][k] += file.bytes.size();
    }

    void Report(const Totals& t)
    {
        std::printf("\n%llu files, %.2f GB\n", static_cast<unsigned long long>(t.files), static_cast<double>(t.bytes) / 1e9);
        for (size_t k = 0; k < kKinds; ++k)
        {
            if (!t.kindFiles[k])
                continue;
            std::printf("  %-5s %7llu files, average %8.1f KB, largest %8.1f KB\n", KindName(static_cast<FileKind>(k)),
                        static_cast<unsigned long long>(t.kindFiles[k]),
                        static_cast<double>(t.kindBytes[k]) / static_cast<double>(t.kindFiles[k]) / 1024.0,
                        static_cast<double>(t.kindMax[k]) / 1024.0);
        }
        const size_t root = static_cast<size_t>(FileKind::Root), tex0 = static_cast<size_t>(FileKind::Tex0),
                     obj0 = static_cast<size_t>(FileKind::Obj0);
        uint64_t tiles = 0, set = 0;
        for (const auto& [name, kinds] : t.tiles)
            if (kinds[root])
                ++tiles, set += kinds[root] + kinds[tex0] + kinds[obj0];
        if (tiles)
            std::printf("  %llu tiles: root + tex0 + obj0 average %.1f KB (the budget's base, + 8 KB)\n",
                        static_cast<unsigned long long>(tiles), static_cast<double>(set) / static_cast<double>(tiles) / 1024.0);
    }
}

int main(int argc, char** argv)
{
    if (argc < 2 || !argv[1][0])
    {
        std::printf("no corpus (WXL_CORPUS_DIR, world/maps folders separated by ';'): skipped\n");
        return kSkipped;
    }
    wxl::corpus::Census census;
    Totals totals;
    // Every folder of the list (';' between) into one census.
    for (std::string rest = argv[1]; !rest.empty();)
    {
        const size_t semi = rest.find(';');
        const std::string folder = rest.substr(0, semi);
        rest = semi == std::string::npos ? std::string() : rest.substr(semi + 1);
        if (folder.empty())
            continue;
        const long read = wxl::corpus::Walk(
            folder.c_str(), [](const std::string& path) { FileKind k; return KindOf(Base(path).c_str(), k); },
            [&](const wxl::corpus::File& file) {
                FileKind kind;
                KindOf(Base(file.path).c_str(), kind);
                Read(file, Sniff(kind, file.bytes), census, totals);
            });
        if (read < 0)
        {
            std::printf("FAIL %s cannot be read\n", folder.c_str());
            return 1;
        }
        std::printf("%s: %ld files\n", folder.c_str(), read);
    }
    census.Print(stdout);
    Report(totals);
    const int unhandled = census.Unhandled(stdout);
    std::printf("\n%d chunk ids without a handler, %llu layout problems, %llu walk errors\n", unhandled,
                static_cast<unsigned long long>(totals.problems), static_cast<unsigned long long>(totals.errors));
    return unhandled || totals.problems || totals.errors ? 1 : 0;
}
