// SPDX-License-Identifier: GPL-3.0-or-later
// Names by FileDataID (bind/FileNames.hpp) through the wxl.fdid service, its fallback names without it.

#include "bind/FileNames.hpp"

#include "wxl/Fdid.hpp"
#include "wxl/Log.hpp"
#include "wxl/formats/FileDataIds.hpp"

#include <cstring>

namespace wxl_modern_adt::bind
{
    namespace
    {
        const wxl::Service<wxl::Fdid> g_service;
        const WXL_FdidApi* g_given = nullptr;
        bool g_absentTold = false;

        /// The service (or the table a harness gave); false, logged once, when there is none.
        bool Names(wxl::Fdid& names)
        {
            if (g_given)
                return names = wxl::Fdid(g_given), true;
            if (const wxl::Fdid* fdid = g_service.Get())
                return names = *fdid, true;
            if (!g_absentTold)
                wxl::Log::Warn("names: no wxl.fdid service (published by wxl-db2): FileDataIDs take their fallback names "
                               "fdid\\<id>.<ext>");
            g_absentTold = true;
            return false;
        }
    }

    bool NameOf(uint32_t fileDataId, const char* extension, char (&out)[kNameSize])
    {
        if (wxl::Fdid names; Names(names))
            return names.NameOr(fileDataId, extension, out);
        char fallback[32];
        wxl::formats::FallbackName(fileDataId, extension, fallback);
        std::memcpy(out, fallback, std::strlen(fallback) + 1);
        return false;
    }

    bool HaveNames()
    {
        wxl::Fdid names;
        return Names(names);
    }

    void UseNames(const WXL_FdidApi* table) { g_given = table; }
}
