// SPDX-License-Identifier: GPL-3.0-or-later
// The "wxl.wmo.horizon" service: published by the map object extension when it draws the client's horizon list
// itself (its own CWorldScene::RenderHorizon), so a producer of that list knows how many groups it may hold.

#ifndef WXL_WMO_HORIZON_API_H
#define WXL_WMO_HORIZON_API_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WXL_WMO_HORIZON_API_VERSION 1

typedef struct WXL_WmoHorizonApi
{
    uint32_t structSize;
    uint32_t apiVersion;
    /// The map object groups the horizon may hold in one frame, summed over its map objects (each counted by its
    /// root's group count); 0: no bound. Without the service the client's own draw holds 256.
    uint32_t maxGroups;
} WXL_WmoHorizonApi;

#ifdef __cplusplus
}
#endif

#endif // WXL_WMO_HORIZON_API_H
