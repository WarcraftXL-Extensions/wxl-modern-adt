// SPDX-License-Identifier: GPL-3.0-or-later
// A second minimap translate table, read through the client's own reader.

#include "bind/MinimapNames.hpp"

namespace wxl_modern_adt::bind
{
    void LoadMinimapNames(void(__cdecl* load)(), const char** folder, const char* extra)
    {
        load();
        // The reader joins "<folder>\md5translate.trs", reads each "key<TAB>value" line into the client's hash
        // table (a key it has is given the new value) and does nothing when the file is not there.
        const char* const saved = *folder;
        *folder = extra;
        load();
        *folder = saved;
    }
}
