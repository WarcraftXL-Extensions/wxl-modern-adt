// SPDX-License-Identifier: GPL-3.0-or-later
// The far rules' fade levels beside Wow.exe's own: its tables as it starts, and as its environment detail scales them.

#include "Check.hpp"
#include "StockImage.hpp"
#include "far/Select.hpp"

#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/CWorldView.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace
{
    namespace stock = wxl::stock;
    namespace off = wxl::offsets;
    using namespace wxl_modern_adt::distance;
    using test::Check;

    using FadeLevelFn = int16_t(__cdecl*)(float);
    using ScaleFn = void(__cdecl*)(float);

    /// The client's tables as they stand in the image.
    Thresholds Tables()
    {
        Thresholds t;
        std::memcpy(t.size, reinterpret_cast<const void*>(off::CWorldView::s_fadeSize), sizeof t.size);
        std::memcpy(t.distSqr, reinterpret_cast<const void*>(off::CWorldView::s_fadeDistSqr), sizeof t.distSqr);
        return t;
    }

    bool Same(const Thresholds& a, const Thresholds& b)
    {
        return std::memcmp(&a, &b, sizeof a) == 0;
    }

    /// Distances around every bound (one float step either side) and a sweep: how many levels differ.
    int Differences(const Thresholds& t, int& tried)
    {
        const auto theirs = reinterpret_cast<FadeLevelFn>(off::CWorldView::GetFadeLevelForDistance);
        int differ = 0;
        auto one = [&](float d) {
            ++tried;
            differ += theirs(d) == ChunkFadeLevel(d, t) ? 0 : 1;
        };
        for (float d = -10.0f; d < 2500.0f; d += 0.125f)
            one(d);
        for (int level = 0; level < kFadeLevels; ++level)
        {
            const float bound = std::sqrt(t.distSqr[level]);
            for (float d = std::nextafter(bound, 0.0f), i = 0; i < 3; ++i, d = std::nextafter(d, 1e9f))
                one(d);
        }
        return differ;
    }
}

int main(int argc, char** argv)
{
    const char* exe = stock::ExePath(argc, argv);
    if (!exe)
    {
        std::printf("no Wow.exe (argument or WXL_WOW_EXE): skipped\n");
        return stock::kSkipped;
    }
    std::string why;
    if (!stock::Map(exe, why))
    {
        Check(false, why.c_str());
        return test::Result();
    }

    Check(Same(Tables(), kClientInitial), "fade tables: Wow.exe starts with the rules' own (environmentDetail 1.0)");

    const auto scale = reinterpret_cast<ScaleFn>(off::CWorldScene::ScaleFadeDist);
    char line[160];
    for (float detail : {0.5f, 0.75f, 1.0f, 1.25f, 1.5f})
    {
        scale(detail);
        const Thresholds t = Tables();
        int tried = 0;
        const int differ = Differences(t, tried);
        std::snprintf(line, sizeof line, "fade levels at environmentDetail %.2f: %d of %d distances as Wow.exe's (ends %.1f %.1f %.1f %.1f)",
                      detail, tried - differ, tried, DrawDistance(0, t), DrawDistance(1, t), DrawDistance(2, t), DrawDistance(3, t));
        Check(differ == 0, line);
        // A doodad drawn while its chunk's level is not above its own: so up to its level's end, never past.
        bool drawRule = true;
        for (int level = 0; level < 4; ++level)
        {
            const float end = DrawDistance(level, t);
            drawRule = drawRule && ChunkFadeLevel(std::nextafter(end, 0.0f), t) <= level && ChunkFadeLevel(end, t) > level;
        }
        std::snprintf(line, sizeof line, "draw distances at environmentDetail %.2f: each level drawn up to its end, not at it", detail);
        Check(drawRule, line);
    }
    scale(1.0f);
    Check(Same(Tables(), kClientInitial), "fade tables: back to Wow.exe's own at environmentDetail 1.0");
    return test::Result();
}
