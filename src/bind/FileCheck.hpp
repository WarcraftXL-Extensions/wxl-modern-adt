// SPDX-License-Identifier: GPL-3.0-or-later
// Whether the client's file layer has a file, asked once per name (a capped cache), absent ones told once.

#pragma once

#include <cstdint>

namespace wxl_modern_adt::bind
{
    /// Whether `name` opens through the client's file layer. The answer is kept (4096 names; the cache starts over
    /// when full, counted). `firstMiss` is set the first time a name is found absent, so the caller logs it once.
    bool FileThere(const char* name, bool& firstMiss);

    /// Forgets every answer (a map change: another map's packs), and how often the cache started over.
    void ForgetFiles();
    uint32_t FileCacheResets();
}
