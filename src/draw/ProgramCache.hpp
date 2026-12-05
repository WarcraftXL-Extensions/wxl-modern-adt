// SPDX-License-Identifier: GPL-3.0-or-later
// The compiled programs kept on disk, a file for each program named by the hash of what it was compiled from (its
// source, entry, profile and macros), under the client's Cache\wxl-modern-adt folder. A file that does not read back
// whole is a miss and goes; a program whose source changed has another name, so a stale file is never read.

#pragma once

#include "draw/ProgramCode.hpp"

#include <cstdint>
#include <filesystem>
#include <unordered_set>

namespace wxl_modern_adt::draw::programs::cache
{
    /// The default folder: Cache\wxl-modern-adt beside the client's executable.
    std::filesystem::path DefaultFolder();

    /// The program kept under `key` in `folder`, or false (absent, or damaged: a damaged file is deleted).
    bool Load(const std::filesystem::path& folder, uint64_t key, Blob& out);

    /// Keeps a program under `key` (written whole to a temporary name, then renamed); false when it could not be kept.
    bool Store(const std::filesystem::path& folder, uint64_t key, const Blob& blob);

    /// Deletes the cache files of `folder` whose key is not in `live`; the count deleted.
    uint32_t Prune(const std::filesystem::path& folder, const std::unordered_set<uint64_t>& live);
}
