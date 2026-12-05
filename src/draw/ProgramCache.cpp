// SPDX-License-Identifier: GPL-3.0-or-later
// The on-disk cache of compiled programs.

#include "draw/ProgramCache.hpp"

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <system_error>

namespace wxl_modern_adt::draw::programs::cache
{
    namespace fs = std::filesystem;

    namespace
    {
        constexpr uint32_t kMagic = 0x4350414Du;   // "MAPC" in the file's byte order
        constexpr uint32_t kFormat = 1;
        constexpr const char* kExtension = ".apc";

        /// The file's head: magic, format, the key, the code's size in bytes, the sampler mask, then the code and the
        /// hash of the code.
        struct Head
        {
            uint32_t magic, format;
            uint64_t key;
            uint32_t size;
            uint16_t samplers, reserved;
        };

        std::string Name(uint64_t key)
        {
            char text[32];
            std::snprintf(text, sizeof text, "%016llx%s", static_cast<unsigned long long>(key), kExtension);
            return text;
        }

        bool ReadAll(const fs::path& path, std::vector<uint8_t>& bytes)
        {
            std::FILE* file = _wfopen(path.c_str(), L"rb");
            if (!file)
                return false;
            std::fseek(file, 0, SEEK_END);
            const long size = std::ftell(file);
            std::fseek(file, 0, SEEK_SET);
            bool ok = size >= 0 && size < (1 << 24);
            if (ok) {
                bytes.resize(static_cast<size_t>(size));
                ok = std::fread(bytes.data(), 1, bytes.size(), file) == bytes.size();
            }
            std::fclose(file);
            return ok;
        }
    }

    fs::path DefaultFolder()
    {
        wchar_t path[MAX_PATH * 2] = {};
        const DWORD length = GetModuleFileNameW(nullptr, path, static_cast<DWORD>(sizeof path / sizeof path[0]));
        if (!length || length >= sizeof path / sizeof path[0])
            return {};
        return fs::path(path).parent_path() / L"Cache" / L"wxl-modern-adt";
    }

    bool Load(const fs::path& folder, uint64_t key, Blob& out)
    {
        if (folder.empty())
            return false;
        const fs::path path = folder / Name(key);
        std::vector<uint8_t> bytes;
        if (!ReadAll(path, bytes))
            return false;
        Head head;
        bool good = bytes.size() >= sizeof head + 8;
        if (good) {
            std::memcpy(&head, bytes.data(), sizeof head);
            good = head.magic == kMagic && head.format == kFormat && head.key == key && head.size >= 8 && head.size % 4 == 0 &&
                   bytes.size() == sizeof head + head.size + 8;
        }
        if (good) {
            const uint8_t* code = bytes.data() + sizeof head;
            uint64_t stored;
            std::memcpy(&stored, code + head.size, 8);
            good = stored == Hash(code, head.size);
            if (good) {
                out.code.assign(code, code + head.size);
                out.samplers = head.samplers;
                good = Valid(out);
            }
        }
        if (!good) {
            out = {};
            std::error_code ignored;
            fs::remove(path, ignored);
        }
        return good;
    }

    bool Store(const fs::path& folder, uint64_t key, const Blob& blob)
    {
        if (folder.empty() || !Valid(blob))
            return false;
        std::error_code error;
        fs::create_directories(folder, error);
        if (error)
            return false;
        const Head head{kMagic, kFormat, key, static_cast<uint32_t>(blob.code.size()), blob.samplers, 0};
        const uint64_t hash = Hash(blob.code.data(), blob.code.size());
        const fs::path path = folder / Name(key), temporary = folder / (Name(key) + ".tmp");
        std::FILE* file = _wfopen(temporary.c_str(), L"wb");
        if (!file)
            return false;
        const bool written = std::fwrite(&head, sizeof head, 1, file) == 1 &&
                             std::fwrite(blob.code.data(), 1, blob.code.size(), file) == blob.code.size() &&
                             std::fwrite(&hash, sizeof hash, 1, file) == 1;
        const bool closed = std::fclose(file) == 0;
        if (!written || !closed) {
            fs::remove(temporary, error);
            return false;
        }
        fs::rename(temporary, path, error);
        if (error) {
            // Where a rename cannot replace a file in use: the file that is there is another process's copy of the same program.
            fs::remove(temporary, error);
            return fs::exists(path, error);
        }
        return true;
    }

    uint32_t Prune(const fs::path& folder, const std::unordered_set<uint64_t>& live)
    {
        std::error_code error;
        if (folder.empty() || !fs::is_directory(folder, error))
            return 0;
        uint32_t removed = 0;
        for (const fs::directory_entry& entry : fs::directory_iterator(folder, error)) {
            const fs::path& path = entry.path();
            const std::string name = path.filename().string();
            if (path.extension() != kExtension || name.size() != 16 + std::strlen(kExtension))
                continue;
            const uint64_t key = std::strtoull(name.substr(0, 16).c_str(), nullptr, 16);
            if (live.count(key))
                continue;
            std::error_code ignored;
            removed += fs::remove(path, ignored) ? 1 : 0;
        }
        return removed;
    }
}
