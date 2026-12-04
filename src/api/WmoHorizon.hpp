// SPDX-License-Identifier: GPL-3.0-or-later
// The "wxl.wmo.horizon" service in C++: `Service<WmoHorizon> horizon;`, then horizon->MaxGroups(). A consumer keeps
// a copy of it.

#pragma once

#include "WmoHorizonApi.h"

#include <wxl/Service.hpp>

class WmoHorizon
{
public:
    WmoHorizon() = default;
    explicit WmoHorizon(const WXL_WmoHorizonApi* api) : m_api(api) {}

    /// The groups the horizon may hold in one frame; 0: no bound.
    uint32_t MaxGroups() const { return m_api->maxGroups; }

private:
    const WXL_WmoHorizonApi* m_api = nullptr;
};

template <>
struct wxl::ServiceTraits<WmoHorizon>
{
    using Table = WXL_WmoHorizonApi;
    static constexpr const char* kName = "wxl.wmo.horizon";
    static constexpr uint32_t kVersion = WXL_WMO_HORIZON_API_VERSION;
};
