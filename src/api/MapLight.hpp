// SPDX-License-Identifier: GPL-3.0-or-later
// The C++ side of wxl.maplight: a small class over the table, and the traits that make Service<MapLight> work.
//
//     Service<MapLight> lights;
//     WXL_MapLightRows rows[44];
//     const uint32_t n = lights ? lights->InBox(box, camera, rows, 44) : 0;

#pragma once

#include "api/MapLightApi.h"

#include <wxl/Service.hpp>

#include <cstddef>

class MapLight
{
public:
    MapLight() = default;
    explicit MapLight(const WXL_MapLightApi* api) : m_api(api) {}

    /// The lights reaching the box (least corner, greatest corner), at most `max`, the most each gives first.
    uint32_t InBox(const float (&box)[6], const float (&camera)[3], WXL_MapLightRows* out, uint32_t max, uint32_t* reached = nullptr) const
    {
        return m_api->LightsInBox(box, camera, out, max, reached);
    }
    float ColourScale() const { return m_api->ColourScale(); }
    uint32_t Generation() const { return m_api->Generation(); }
    /// Changes with each frame whose colours differ from the frame before's; 0 from a table without the member (kept rows
    /// cannot be told stale by it).
    uint32_t ColourStamp() const
    {
        return m_api->structSize >= offsetof(WXL_MapLightApi, ColourStamp) + sizeof(m_api->ColourStamp) ? m_api->ColourStamp() : 0;
    }

private:
    const WXL_MapLightApi* m_api = nullptr;
};

template <>
struct wxl::ServiceTraits<MapLight>
{
    using Table                           = WXL_MapLightApi;
    static constexpr const char* kName    = WXL_MAPLIGHT_API_NAME;
    static constexpr uint32_t    kVersion = WXL_MAPLIGHT_API_VERSION;
};
