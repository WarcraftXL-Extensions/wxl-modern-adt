// SPDX-License-Identifier: GPL-3.0-or-later
// The handler tables and the chunk walk on made-up files.

#include "Check.hpp"
#include "format/Walk.hpp"

#include <set>
#include <tuple>
#include <vector>

namespace
{
    using namespace wxl_modern_adt::format;
    using test::Check;
    using wxl::formats::Tag;

    void Put(std::vector<uint8_t>& out, const char (&tag)[5], const std::vector<uint8_t>& data)
    {
        const uint32_t head[2] = {Tag(tag), static_cast<uint32_t>(data.size())};
        out.insert(out.end(), reinterpret_cast<const uint8_t*>(head), reinterpret_cast<const uint8_t*>(head) + 8);
        out.insert(out.end(), data.begin(), data.end());
    }

    void Tables()
    {
        std::set<std::tuple<FileKind, Scope, uint32_t, uint32_t>> keys;
        size_t count = 0;
        bool unique = true, named = true;
        EachHandler([&](const Handler& h) {
            ++count;
            unique = keys.insert({h.kind, h.scope, h.tag, h.version}).second && unique;
            named = named && h.name && h.name[0];
        });
        Check(count == 146 && unique && named, "146 handlers, one per file kind, scope, chunk id and version, named");
        Check(Find(FileKind::Root, Scope::Mcnk, Tag("MCVT"), 18) != nullptr, "a root MCNK's heights have a handler");
        Check(Find(FileKind::Tex0, Scope::Mcnk, Tag("MCVT"), 18) == nullptr, "heights are not a texture file's chunk");
        Check(Find(FileKind::Root, Scope::Top, Tag("MHDR"), 17) == nullptr, "another version has its own table");
        const Handler* mcly = Find(FileKind::Tex0, Scope::Mcnk, Tag("MCLY"), 18);
        Check(mcly && !LayoutProblem(*mcly, 32) && LayoutProblem(*mcly, 33), "records of 16 bytes: 32 fits, 33 does not");
        const Handler* mhdr = Find(FileKind::Root, Scope::Top, Tag("MHDR"), 18);
        Check(mhdr && !LayoutProblem(*mhdr, 64) && LayoutProblem(*mhdr, 60), "a fixed 64-byte header");
    }

    void Kinds()
    {
        FileKind k;
        Check(KindOf("kultiras_31_27_tex0.adt", k) && k == FileKind::Tex0, "_tex0.adt is a texture file");
        Check(KindOf("Kultiras_31_27_OBJ1.adt", k) && k == FileKind::Obj1, "names compare without case");
        Check(KindOf("kultiras_31_27.adt", k) && k == FileKind::Root, "a tile's plain .adt is its root");
        Check(KindOf("kultiras.wdt", k) && k == FileKind::Wdt, "the map's own .wdt");
        Check(KindOf("kultiras_occ.wdt", k) && k == FileKind::WdtOcc, "its occlusion .wdt is a kind of its own");
        Check(KindOf("kultiras.tex", k) && k == FileKind::Tex, "the map's .tex");
        Check(KindOf("area_32_48.dat", k) && k == FileKind::Dat && !KindOf("kultiras.txt", k), "an editor tile; not a text file");
    }

    void Walking()
    {
        std::vector<uint8_t> mcnk(kRootChunkHeader, 0);
        Put(mcnk, "MCVT", std::vector<uint8_t>(580));
        Put(mcnk, "MZZZ", {1, 2});
        std::vector<uint8_t> file;
        Put(file, "MVER", {18, 0, 0, 0});
        Put(file, "MHDR", std::vector<uint8_t>(60));
        Put(file, "MCNK", mcnk);
        int top = 0, sub = 0, missing = 0, wrong = 0;
        const WalkResult r = Walk(FileKind::Root, file, [&](const Visit& v) {
            (v.scope == Scope::Top ? top : sub)++;
            missing += v.handler ? 0 : 1;
            wrong += v.problem ? 1 : 0;
        });
        Check(r.version == 18 && top == 3 && sub == 2 && !r.error, "version, top chunks and MCNK sub-chunks walked");
        Check(missing == 1 && wrong == 1, "an unknown sub-chunk has no handler; a short header is a layout problem");
        std::vector<uint8_t> lod;
        Put(lod, "MVER", {18, 0, 0, 0});
        Put(lod, "MLHD", std::vector<uint8_t>(28));
        Check(Sniff(FileKind::Root, lod) == FileKind::Lod && Sniff(FileKind::Root, file) == FileKind::Root,
              "a distance terrain file under a root's name is read as one");
        file.resize(file.size() - 1);
        Check(Walk(FileKind::Root, file, [](const Visit&) {}).error != nullptr, "a file cut short is an error");
    }
}

int main()
{
    Tables();
    Kinds();
    Walking();
    return test::Result();
}
