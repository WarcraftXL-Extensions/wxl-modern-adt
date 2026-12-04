// SPDX-License-Identifier: GPL-3.0-or-later
// A second minimap translate table, read through the client's own reader.

#pragma once

#include "wxl/offsets/free/S.hpp"

namespace wxl_modern_adt::bind
{
    /// The folder the client reads its minimap translate table from (a pointer to "Textures\Minimap"), where the
    /// client's reader finds it: the table is "<folder>\md5translate.trs".
    inline constexpr unsigned kMinimapFolder = static_cast<unsigned>(::wxl::offsets::s_minimapTexturePath);

    /// The folder a second table lies in, Textures\Minimap\Extra: its entries name files under Textures\Minimap.
    inline constexpr const char* kExtraFolder = "Textures\\Minimap\\Extra";

    /// The client's minimap names loaded, then its own reader run again on the second table: the client's reader
    /// is given `extra` as the folder for the length of that run (a name not there is no table: no entry made),
    /// then the folder is put back, so every tile name resolves under the client's folder as before. `load` is the
    /// client's reader; `folder` is the pointer it reads (kMinimapFolder in the client).
    void LoadMinimapNames(void(__cdecl* load)(), const char** folder, const char* extra = kExtraFolder);
}
