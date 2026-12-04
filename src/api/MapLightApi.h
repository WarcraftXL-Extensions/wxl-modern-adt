/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The wxl.maplight service (wxl-modern-adt): the retail map's hand-placed lights (<map>_lgt.wdt) as the vertex programs read
   them, for the extensions that light their own draws by every light reaching them (a map object group, a model) with the
   same lights, curve and scale as the terrain and the volumetric fog. A consumer keeps a copy of this header (and of
   MapLight.hpp). Every function is __cdecl and is called on the render thread.

   A light is four rows of four floats (WXL_MapLightRows), the terrain's program (programs/TerrainVertex.hlsl) reading the
   same: with l the vector from the vertex to the light (both less the camera's position) and d its length,
     light += colour * saturate(dot(normalize(l), n)) * window * cone / (c + l1 * d + q * d * d)
     window = 1 - smoothstep(x),  x = saturate(d * rows[0].w - 3)        (0 at attenuationEnd, 1 within its 3/4)
     cone   = 1 for a point (rows[3].xyz zero), else smoothstep(rows[3].w, rows[1].w, dot(-normalize(l), rows[3].xyz))
   then the vertex's light is held under 1 a channel, as the client holds it. */

#ifndef WXL_MAPLIGHT_API_H
#define WXL_MAPLIGHT_API_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WXL_MAPLIGHT_API_NAME    "wxl.maplight"
#define WXL_MAPLIGHT_API_VERSION 1

typedef struct WXL_MapLightRows
{
    float position[3];  /* the light's position less the `camera` given (game coordinates: x north, y west, z up) */
    float endWindow;    /* 4 / attenuationEnd: the window's rate (0: no window) */
    float colour[3];    /* the file's colour * intensity * MapLightIntensity * the day (and the flicker with MapLightFlicker) */
    float cosInner;     /* a spot's cosine of its inner angle (full light within); 0 for a point */
    float constant;     /* the client's terms: 1 / (c + l d + q d^2), 1 at attenuationStart, 1/16 at attenuationEnd */
    float linear;
    float quadratic;
    float reserved;     /* 0 */
    float direction[3]; /* a spot's unit direction (where it shines); 0 0 0 for a point */
    float cosOuter;     /* a spot's cosine of its outer angle (no light past); 0 for a point */
} WXL_MapLightRows;

typedef struct WXL_MapLightApi
{
    uint32_t structSize; /* members are only ever appended: check it before using a newer one */
    uint32_t apiVersion;

    /* The lights whose reach (attenuationEnd) touches the world box (box[0..2] its least corner, box[3..5] its greatest):
       up to `max` written to `out`, the most each gives the box first when more reach it; returns the count written,
       `reached` (when not null) the count reaching. 0 without map lights (no file, MapLights off, outside the world). */
    uint32_t(__cdecl* LightsInBox)(const float box[6], const float camera[3], WXL_MapLightRows* out, uint32_t max, uint32_t* reached);

    /* What the colours are multiplied by now: MapLightIntensity times the day, 0 with MapLights off. */
    float(__cdecl* ColourScale)(void);

    /* Changes whenever the map's lights are made again (another map, MapLightSpots): cached answers are stale. */
    uint32_t(__cdecl* Generation)(void);

    /* Appended (check structSize): changes with each frame whose colours differ from the frame before's (the day's scale,
       MapLightIntensity, other lights, every frame with MapLightFlicker). Rows kept from an earlier call hold the colours
       of that call: while this stays, they are still the colours LightsInBox would write; Generation does not tell it. */
    uint32_t(__cdecl* ColourStamp)(void);
} WXL_MapLightApi;

#ifdef __cplusplus
}
#endif

#endif
