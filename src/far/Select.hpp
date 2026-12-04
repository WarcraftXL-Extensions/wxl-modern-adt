// SPDX-License-Identifier: GPL-3.0-or-later
// What distance decides for a far placement: when the client could draw a doodad, whether a cut drops it, whether a
// far map object joins the horizon. Pure: the client's thresholds come in, nothing is read from the game.

#pragma once

#include <cstdint>

namespace wxl_modern_adt::distance
{
    /// The client's fade tables: the largest box side of each doodad fade level (CWorldView::s_fadeSize) and the
    /// squared distance at which each level ends (CWorldView::s_fadeDistSqr, levels 1-3 scaled by environmentDetail).
    struct Thresholds
    {
        float size[5];
        float distSqr[5];
    };

    /// The tables as Wow.exe starts with them (environmentDetail 1.0).
    inline constexpr Thresholds kClientInitial = {{1.0f, 4.0f, 15.0f, 100.0f, 100000.0f},
                                                  {900.0f, 10000.0f, 40000.0f, 562500.0f, 1562500.0f}};

    inline constexpr int kFadeLevels = 5;
    /// The horizon's projection starts this far before the camera's far plane (CWorldScene::BuildHorizonProjection).
    inline constexpr float kHorizonNearOffset = 50.0f;

    /// A chunk's fade level at a distance from the camera, as CWorldView::GetFadeLevelForDistance.
    int ChunkFadeLevel(float distance, const Thresholds& t);

    /// A doodad's fade level from its box's largest side, as CMapDoodadDef::UpdateBounds.
    int SizeLevel(float size, const Thresholds& t);

    /// SizeLevel, one level larger when the size lies within `share` of its level's upper bound: a box given by the
    /// far file may differ a little from the one the client takes from the loaded model.
    int SafeSizeLevel(float size, const Thresholds& t, float share);

    /// How far a doodad of a fade level is drawn (the client draws it while its chunk's level is not above its own):
    /// the level's end for levels 0-3; levels 4 and past to any distance (a negative value).
    float DrawDistance(int level, const Thresholds& t);

    /// The far rules' settings, with their defaults.
    struct Rules
    {
        float createMargin = 150.0f;  ///< yards added to the client's draw distance before a doodad is made
        float sizeShare = 0.1f;       ///< SafeSizeLevel's share
        float cutRatio = 0.0f;        ///< past cutDistance, a doodad also needs radius >= ratio x distance (0: off)
        float cutDistance = 700.0f;
        float horizonRatio = 0.03f;   ///< a far map object joins the horizon with radius >= ratio x distance
        float horizonKeep = 0.9f;     ///< a listed one stays while it passes the rules eased by this factor
        float freeMargin = 100.0f;    ///< a made doodad is freed again only this far past its reach
        float freeAfter = 5.0f;       ///< ... for this many seconds
        float freeKeep = 300.0f;      ///< and never within this distance of the camera or the player
    };

    /// Where the client looks from, for the far rules: camera and player (the nearer counts), the far clip, the
    /// frustum's stretch (FrustumStretch) and the fade tables as the client holds them now.
    struct View
    {
        float camera[3] = {};
        float player[3] = {};
        float farClip = 1277.0f;
        float stretch = 2.0f;
        Thresholds t = kClientInitial;
    };

    inline constexpr float kDefaultStretch = 2.0f;
    inline constexpr float kMaxStretch = 4.0f;

    /// The Euclidean distance from the nearer of camera and player to a box (minimum x, y, z, then maximum).
    float BoxDistance(const float (&box)[6], const View& v);
    /// The box's diagonal.
    float BoxExtent(const float (&box)[6]);

    /// How much farther than its camera-plane distance a point of the frustum may lie: the largest |c - camera| /
    /// ((c - camera) . dir) over the frustum's corners in front of the camera, clamped to [1, kMaxStretch];
    /// kDefaultStretch when no corner is usable.
    float FrustumStretch(const float (*corners)[3], int count, const float (&camera)[3], const float (&dir)[3]);

    /// Whether the client may draw a doodad of a fade level in a chunk whose box lies at `distance` (BoxDistance) and
    /// spans `extent` (BoxExtent), within the margin. The client sorts a chunk by the camera-plane distance of the box
    /// corner nearest that plane: a point of the box in the frustum lies at most `stretch` times its plane distance
    /// away, and its plane distance at most `extent` past that corner's. So the client draws it only within
    /// stretch x min(farClip, level end + extent); the margin covers the model's load.
    bool Due(int level, float distance, float extent, const View& v, const Rules& rules);

    /// Whether the cut keeps a placement of a radius at a distance (always, with the cut off or within its distance).
    bool PassesCut(float radius, float distance, const Rules& rules);

    /// Whether a far map object belongs on the horizon: past the horizon's near plane (farZ - 50), within its far
    /// plane, large enough for its distance (`nearest`: its box's nearest point to the camera). A listed one stays
    /// while it passes the same rules eased by horizonKeep, so it does not flicker on a threshold.
    bool OnHorizon(bool listed, float radius, float nearest, float farZ, float horizonFar, const Rules& rules);
}
