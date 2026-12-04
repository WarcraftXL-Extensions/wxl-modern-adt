// SPDX-License-Identifier: GPL-3.0-or-later
// The models a corpus' placements name: FileDataIDs to paths (name lists), paths to files (any case), each model's
// header bounds as the client keeps them (M2Data +0xA0: box, radius, then the collision bounds to +0xD8).

#pragma once

#include "FarCorpusFiles.hpp"

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace test::farfiles
{
    inline constexpr size_t kHeaderBytes = 0xD8;

    inline std::string Lower(std::string text)
    {
        for (char& c : text)
            c = c == '\\' ? '/' : static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
        return text;
    }

    /// FileDataIDs to lower-case paths, only for the ids asked for.
    class Names
    {
    public:
        void Want(uint32_t id) { m_wanted.insert(id); }

        /// Reads a name list (id;path lines); the first list naming an id wins.
        void Read(const std::string& path)
        {
            FILE* file = std::fopen(path.c_str(), "rb");
            if (!file)
                return;
            char line[1024];
            while (std::fgets(line, sizeof line, file))
            {
                char* sep = std::strchr(line, ';');
                if (!sep)
                    continue;
                const uint32_t id = static_cast<uint32_t>(std::strtoul(line, nullptr, 10));
                if (!m_wanted.count(id) || m_names.count(id))
                    continue;
                std::string name = sep + 1;
                while (!name.empty() && (name.back() == '\n' || name.back() == '\r'))
                    name.pop_back();
                m_names.emplace(id, Lower(name));
            }
            std::fclose(file);
        }

        const std::string* Find(uint32_t id) const
        {
            const auto at = m_names.find(id);
            return at == m_names.end() ? nullptr : &at->second;
        }

        size_t Wanted() const { return m_wanted.size(); }
        size_t Named() const { return m_names.size(); }

    private:
        std::unordered_set<uint32_t> m_wanted;
        std::unordered_map<uint32_t, std::string> m_names;
    };

    /// A folder's model files by lower-case relative path (names only: nothing read).
    class Files
    {
    public:
        void Index(const std::string& root)
        {
            wxl::corpus::Walk(root, [&](const std::string& path) {
                if (EndsWithNoCase(path, ".m2"))
                    m_paths.emplace(Lower(path), root + "/" + path);
                return false;
            }, [](const wxl::corpus::File&) {});
        }

        const std::string* Find(const std::string& lowerPath) const
        {
            const auto at = m_paths.find(lowerPath);
            return at == m_paths.end() ? nullptr : &at->second;
        }

        size_t Size() const { return m_paths.size(); }

    private:
        std::unordered_map<std::string, std::string> m_paths;
    };

    /// A model's header from its file: the MD20 block (inside MD21 for a newer file), its first kHeaderBytes.
    inline bool ReadHeader(const std::string& path, std::array<uint8_t, kHeaderBytes>& header)
    {
        FILE* file = std::fopen(path.c_str(), "rb");
        if (!file)
            return false;
        uint8_t head[8 + kHeaderBytes];
        const size_t got = std::fread(head, 1, sizeof head, file);
        std::fclose(file);
        size_t at = 0;
        if (got >= 8 && std::memcmp(head, "MD21", 4) == 0)
            at = 8;
        if (got < at + kHeaderBytes || std::memcmp(head + at, "MD20", 4) != 0)
            return false;
        std::memcpy(header.data(), head + at, kHeaderBytes);
        return true;
    }
}
