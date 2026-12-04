// SPDX-License-Identifier: GPL-3.0-or-later
// FileThere: a fixed open-addressing table of 64-bit name hashes (case and separator folded) and their answer.

#include "bind/FileCheck.hpp"

#include "wxl/offsets/free/S.hpp"

#include <cstring>

namespace wxl_modern_adt::bind
{
    namespace
    {
        namespace stock
        {
            inline const auto SFileOpenFile = reinterpret_cast<::wxl::offsets::SFileOpenFileFn>(::wxl::offsets::SFileOpenFile);
            inline const auto SFileCloseFile = reinterpret_cast<::wxl::offsets::SFileCloseFileFn>(::wxl::offsets::SFileCloseFile);
        }

        constexpr uint32_t kEntries = 4096;
        constexpr uint32_t kFill = kEntries * 3 / 4;

        struct Entry
        {
            uint64_t hash;
            bool there;
        };
        Entry g_entries[kEntries];
        uint32_t g_used = 0;
        uint32_t g_resets = 0;

        /// FNV-1a 64 of the name as the archives compare it: case folded, '/' as '\'. Never 0 (0 marks a free entry).
        uint64_t HashOf(const char* name)
        {
            uint64_t hash = 0xCBF29CE484222325ull;
            for (const char* c = name; *c; ++c)
            {
                char ch = *c == '/' ? '\\' : *c;
                if (ch >= 'A' && ch <= 'Z')
                    ch = static_cast<char>(ch - 'A' + 'a');
                hash = (hash ^ static_cast<uint8_t>(ch)) * 0x100000001B3ull;
            }
            return hash ? hash : 1;
        }
    }

    bool FileThere(const char* name, bool& firstMiss)
    {
        firstMiss = false;
        const uint64_t hash = HashOf(name);
        uint32_t at = static_cast<uint32_t>(hash) % kEntries;
        while (g_entries[at].hash && g_entries[at].hash != hash)
            at = (at + 1) % kEntries;
        if (g_entries[at].hash)
            return g_entries[at].there;
        if (g_used >= kFill)
        {
            std::memset(g_entries, 0, sizeof g_entries);
            g_used = 0;
            ++g_resets;
            at = static_cast<uint32_t>(hash) % kEntries;
        }
        void* file = nullptr;
        const bool there = stock::SFileOpenFile(name, &file) && file;
        if (file)
            stock::SFileCloseFile(file);
        g_entries[at] = {hash, there};
        ++g_used;
        firstMiss = !there;
        return there;
    }

    void ForgetFiles()
    {
        std::memset(g_entries, 0, sizeof g_entries);
        g_used = 0;
    }

    uint32_t FileCacheResets() { return g_resets; }
}
