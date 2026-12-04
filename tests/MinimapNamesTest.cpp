// SPDX-License-Identifier: GPL-3.0-or-later
// The client's minimap name reader (Wow.exe's LoadMD5Names) run a second time on a table beside it: the files it asks
// for, in order, and the folder it reads put back (skipped without $WXL_WOW_EXE).

#include "Check.hpp"
#include "bind/MinimapNames.hpp"

#include "StockImage.hpp"
#include "wxl/offsets/free/L.hpp"
#include "wxl/offsets/free/S.hpp"

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace
{
    using test::Check;
    namespace bind = wxl_modern_adt::bind;

    std::vector<std::string> g_asked;

    // SFile::LoadFile (0x00424F50, stdcall): no file is there, so the reader makes no entry.
    int __stdcall LoadFile(const char* path, void**, uint32_t, uint32_t, uint32_t)
    {
        g_asked.push_back(path);
        return 0;
    }

    // Storm's formatter, stood in for (Wow.exe's needs the client's runtime set up).
    size_t __cdecl Format(char* out, size_t size, const char* format, ...)
    {
        va_list args;
        va_start(args, format);
        const int n = std::vsnprintf(out, size, format, args);
        va_end(args);
        return n < 0 ? 0 : static_cast<size_t>(n);
    }

    void Run()
    {
        wxl::stock::Stub(wxl::offsets::SStrPrintf, reinterpret_cast<const void*>(&Format));
        wxl::stock::Stub(0x00424F50, reinterpret_cast<const void*>(&LoadFile));
        const auto stock = reinterpret_cast<void(__cdecl*)()>(wxl::offsets::LoadMD5Names);
        const char** folder = reinterpret_cast<const char**>(static_cast<uintptr_t>(bind::kMinimapFolder));
        const std::string before = *folder;

        g_asked.clear();
        stock();
        Check(g_asked.size() == 1 && g_asked[0] == "Textures\\Minimap\\md5translate.trs",
              "the client's reader asks for Textures\\Minimap\\md5translate.trs");

        g_asked.clear();
        bind::LoadMinimapNames(stock, folder);
        Check(g_asked.size() == 2 && g_asked[0] == "Textures\\Minimap\\md5translate.trs" &&
                  g_asked[1] == "Textures\\Minimap\\Extra\\md5translate.trs",
              "the client's table, then the second one beside it");
        Check(*folder != nullptr && before == *folder, "the folder the client reads is put back");
    }
}

int main(int argc, char** argv)
{
    const char* exe = wxl::stock::ExePath(argc, argv);
    std::string why;
    if (!exe || !wxl::stock::Map(exe, why))
    {
        std::printf("skipped: %s\n", exe ? why.c_str() : "no Wow.exe");
        return wxl::stock::kSkipped;
    }
    Run();
    return test::Result();
}
