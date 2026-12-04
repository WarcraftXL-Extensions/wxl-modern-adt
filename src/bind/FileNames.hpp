// SPDX-License-Identifier: GPL-3.0-or-later
// FileDataID -> the canonical name the client opens: the wxl.fdid service's path, else "fdid\<id>.<ext>".

#pragma once

#include "wxl/abi/Fdid.h"

#include <cstdint>

namespace wxl_modern_adt::bind
{
    /// Room for any name NameOf writes.
    inline constexpr uint32_t kNameSize = 260;

    /// The name of a FileDataID as the client's file layer opens it: the path wxl.fdid gives (from the
    /// FileDataID tables, '\' separators), else the fallback "fdid\<id>.<extension>". False (and the fallback written)
    /// when no table names it, or when the service is absent (logged once).
    bool NameOf(uint32_t fileDataId, const char* extension, char (&out)[kNameSize]);

    /// Whether the name service is there (names by id resolve at all).
    bool HaveNames();

    /// The table NameOf asks instead of the published service (a harness hands its own; null: the service).
    void UseNames(const WXL_FdidApi* table);
}
