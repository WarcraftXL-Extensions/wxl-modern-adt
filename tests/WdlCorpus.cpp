// SPDX-License-Identifier: GPL-3.0-or-later
// Every .wdl of one or more corpora through the native low-detail load: each MAOF area read in bounds, bytes kept.

#include "WdlFixture.hpp"
#include "native/Natives.hpp"

#include "wxl/corpus/Corpus.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

namespace
{
    namespace stock = wxl::stock;
    using namespace wdl;
    using wxl::formats::Tag;

    // A maps corpus holds no map objects: every name but a name list is there (an empty file).
    fake::Open g_present = {nullptr, 0};
    std::vector<uint8_t> g_empty;
    int32_t __stdcall OpenFile(const char* name, void** file)
    {
        if (fake::OpenFile(name, file))
            return 1;
        if (std::strstr(name, "listfile"))
            return 0;
        g_present = {&g_empty, 0};
        *file = &g_present;
        return 1;
    }
    int32_t __stdcall CloseFile(void* file) { return file == &g_present ? 1 : fake::CloseFile(file); }

    struct Totals
    {
        uint64_t files = 0, fileBytes = 0, keptBytes = 0, extensionBytes = 0, areas = 0, holes = 0, errors = 0;
        uint64_t farInFile = 0, farMade = 0, clientObjects = 0, newer = 0;
    };

    void Error(Totals& t, const std::string& file, const char* what, uint32_t at)
    {
        if (t.errors++ < 20)
            std::printf("ERROR %s at %u: %s\n", file.c_str(), at, what);
    }

    bool Inside(const char* p, size_t n, const CMapLowDetail& d, uint32_t size)
    {
        return p >= d.m_data && p + n <= d.m_data + size;
    }

    void One(const std::string& path, std::span<const uint8_t> bytes, Totals& t)
    {
        static CMapLowDetail d;
        Reset(d);
        const std::string folder = path.substr(0, path.find_last_of('/'));
        const std::string map = folder.substr(folder.find_last_of('/') + 1);
        std::snprintf(reinterpret_cast<char*>(off::CMap::mapName), 256, "%s", map.c_str());
        fake::g_files["World\\Maps\\Corpus\\Corpus.wdl"].assign(bytes.begin(), bytes.end());
        g_allocBytes = 0;
        native::CMapLowDetail_Load(&d, nullptr, "World\\Maps\\Corpus", "Corpus");
        const uint32_t size = static_cast<uint32_t>(bytes.size());

        // The reference: the file's own MARE chunks, MAHO after each, its far map objects.
        uint32_t mare = 0, maho = 0, far = 0;
        bool newer = false;
        for (const wxl::formats::Chunk& c : wxl::formats::Chunks(bytes))
        {
            mare += c.tag == Tag("MARE");
            maho += c.tag == Tag("MAHO");
            far += c.tag == Tag("MLMD") ? c.Size() / sizeof(bind::FarMapObjectDef) : 0;
            newer |= c.tag == Tag("MLDD") || c.tag == Tag("MLMD");
        }
        ++t.files;
        t.fileBytes += size;
        t.keptBytes += g_allocBytes;
        t.extensionBytes += bind::ExtensionBytes(d.m_data, size);
        t.newer += newer;
        if (!d.m_areaOffsets)
            return Error(t, path, "no MAOF", 0);
        uint32_t areas = 0, holes = 0;
        for (uint32_t i = 0; i < 4096; ++i)
        {
            const CMapAreaLow* area = d.m_areas[i];
            if (!d.m_areaOffsets[i] != !area)
                Error(t, path, area ? "an area MAOF does not list" : "an area MAOF lists left out", i);
            if (!area)
                continue;
            ++areas;
            if (!Inside(reinterpret_cast<const char*>(area->m_heights), 1090, d, size) ||
                reinterpret_cast<const char*>(area->m_heights) != d.m_data + d.m_areaOffsets[i] + 8)
                Error(t, path, "heights not the MARE MAOF names", i);
            if (area->m_holes && !Inside(reinterpret_cast<const char*>(area->m_holes), 32, d, size))
                Error(t, path, "holes out of the file", i);
            if (area->m_index.x != static_cast<int32_t>(i % 64) || area->m_index.y != static_cast<int32_t>(i / 64))
                Error(t, path, "area index", i);
            holes += area->m_holes != nullptr;
        }
        if (areas != mare)
            Error(t, path, "areas made != MARE chunks", areas);
        if (holes != maho)
            Error(t, path, "areas with holes != MAHO chunks", holes);
        t.areas += areas;
        t.holes += holes;
        t.farInFile += far;
        t.clientObjects += d.m_mapObjDefCount;
        t.farMade += d.m_mapObjDefList.m_count - d.m_mapObjDefCount;
    }
}

int main(int argc, char** argv)
{
    const char* exe = stock::ExePath(argc, argv);
    const char* corpora = std::getenv("WXL_CORPUS_DIR");
    if (!exe || !corpora || !corpora[0])
    {
        std::printf("no Wow.exe or no corpus (WXL_CORPUS_DIR, folders separated by ';'): skipped\n");
        return stock::kSkipped;
    }
    std::string why;
    if (!stock::Map(exe, why))
        return std::printf("FAIL %s\n", why.c_str()), 1;
    Install();
    stock::Stub(off::SFileOpenFile, reinterpret_cast<const void*>(&OpenFile));
    stock::Stub(off::SFileCloseFile, reinterpret_cast<const void*>(&CloseFile));
    if (const char* listfile = std::getenv("WXL_LISTFILE"); listfile && listfile[0])
    {
        std::ifstream in(listfile, std::ios::binary);
        fake::g_files["listfile.csv"].assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        std::printf("name list: %zu bytes\n", fake::g_files["listfile.csv"].size());
    }

    Totals t;
    const std::string list = corpora;
    for (size_t from = 0; from <= list.size();)
    {
        const size_t end = std::min(list.find(';', from), list.size());
        const std::string root = list.substr(from, end - from);
        from = end + 1;
        if (root.empty())
            continue;
        auto wdl = [](const std::string& p) { return p.size() > 4 && (p.ends_with(".wdl") || p.ends_with(".WDL")); };
        const uint64_t before = t.files;
        if (wxl::corpus::Walk(root, wdl, [&](const wxl::corpus::File& f) { One(f.path, f.bytes, t); }) < 0)
            return std::printf("FAIL cannot read %s\n", root.c_str()), 1;
        std::printf("%s: %llu .wdl\n", root.c_str(), static_cast<unsigned long long>(t.files - before));
    }
    std::printf("files %llu (%llu newer), %llu bytes; kept %llu bytes (the file, as the client keeps it, and the map "
                "objects' list), of which %llu in chunks no client structure points into\n",
                static_cast<unsigned long long>(t.files), static_cast<unsigned long long>(t.newer),
                static_cast<unsigned long long>(t.fileBytes), static_cast<unsigned long long>(t.keptBytes),
                static_cast<unsigned long long>(t.extensionBytes));
    std::printf("areas %llu, with holes %llu; map objects: %llu MODF, %llu far of %llu in MLMD\n",
                static_cast<unsigned long long>(t.areas), static_cast<unsigned long long>(t.holes),
                static_cast<unsigned long long>(t.clientObjects), static_cast<unsigned long long>(t.farMade),
                static_cast<unsigned long long>(t.farInFile));
    std::printf("%llu errors\n", static_cast<unsigned long long>(t.errors));
    return t.files && !t.errors ? 0 : 1;
}
