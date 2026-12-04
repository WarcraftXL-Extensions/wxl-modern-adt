// SPDX-License-Identifier: GPL-3.0-or-later
// The wxl.fdid table stood in for: names by FileDataID from the listfile among a test's in-memory files (the first file
// whose name ends in "listfile.csv", `id;path` lines), read through the SDK's FileDataID index.

#pragma once

#include "wxl/abi/Fdid.h"
#include "wxl/formats/FileDataIds.hpp"

#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace fake_names
{
    using Files = std::map<std::string, std::vector<uint8_t>>;

    inline const Files* g_from = nullptr;
    inline std::string g_csv;
    inline std::vector<uint8_t> g_bytes;
    inline wxl::formats::FdidIndex g_index;

    /// The index of the listfile now among the files, built again when its text changed.
    inline const wxl::formats::FdidIndex& Index()
    {
        static constexpr char kSuffix[] = "listfile.csv";
        constexpr size_t suffix = sizeof kSuffix - 1;
        std::string csv;
        if (g_from)
            for (const auto& [path, bytes] : *g_from)
                if (path.size() >= suffix && _stricmp(path.c_str() + path.size() - suffix, kSuffix) == 0)
                {
                    csv.assign(bytes.begin(), bytes.end());
                    break;
                }
        if (csv != g_csv || g_bytes.empty())
        {
            g_csv = csv;
            g_bytes = wxl::formats::BuildFdidIndex(g_csv, 0);
            g_index.Open(g_bytes);
        }
        return g_index;
    }

    inline const char* __cdecl Name(uint32_t id) { return Index().Name(id); }

    inline int __cdecl NameOr(uint32_t id, const char* extension, char* out, uint32_t size)
    {
        char fallback[32];
        const char* name = Index().Name(id);
        const char* given = name ? name : wxl::formats::FallbackName(id, extension, fallback);
        if (size)
        {
            const size_t n = std::min<size_t>(std::strlen(given), size - 1);
            std::memcpy(out, given, n);
            out[n] = 0;
        }
        return name ? 1 : 0;
    }

    inline const WXL_FdidApi g_table = {sizeof(WXL_FdidApi), WXL_FDID_API_VERSION, nullptr, &Name, &NameOr};

    /// The table, its names read from `files` (kept by the caller) at each lookup.
    inline const WXL_FdidApi* Table(const Files& files)
    {
        g_from = &files;
        return &g_table;
    }
}
