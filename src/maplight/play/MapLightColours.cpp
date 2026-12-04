// SPDX-License-Identifier: GPL-3.0-or-later
// The map lights of the world's scene (see MapLightScene.hpp): their colour scale, the day and the flicker, and the stamp the kept
// choices depend on.

#include "maplight/play/MapLightSceneShared.hpp"

#include <algorithm>
#include <cstring>

namespace wxl_modern_adt::maplight
{
    using namespace detail;

    namespace
    {
        /// The map lights' colour scale in full day (1: the file's colour times its intensity) and their intensity: the values
        /// installed when the owner validated the map lights (formerly MapLightIntensity and MapLightDayScale).
        constexpr float kIntensity = 1.0f;
        constexpr float kDayScale = 1.0f;

        float g_scaleNow = -1.0f; ///< never Scale()'s: the first value is a new one
        uint32_t g_scaleDay = 0;
        const Pool* g_coloured = nullptr;
        float g_colouredScale = -1.0f;
        bool g_colouredFlicker = false;
        uint32_t g_colouredGeneration = 0; ///< the Build the colours were last written under (g_generation)
    }

    namespace detail
    {
        uint32_t g_choiceStamp = 1;
        ChoiceTable g_choices;
        GroundTable g_grounds;
        bool g_scaleKnown = false;
        uint32_t g_colourStamp = 1;

        void NextChoiceStamp()
        {
            if (++g_choiceStamp == 0)
                g_choiceStamp = 1;
            ++g_cost.stamps;
        }

        /// The intensity times the day: what every map light's colour is multiplied by.
        float Scale()
        {
            const float day = 1.0f + (kDayScale - 1.0f) * Daylight(stock::DayProgression());
            return std::max(kIntensity, 0.0f) * std::clamp(day, 0.0f, 1.0f);
        }

        /// Scale() for the draws' choices, worked out again only when the day's progression or the settings changed (the same
        /// function of the same numbers: the same value); a new value makes the kept choices stale.
        float ScaleNow()
        {
            const float day = stock::DayProgression();
            uint32_t bits;
            std::memcpy(&bits, &day, sizeof bits);
            if (!g_scaleKnown || bits != g_scaleDay) {
                const float scale = Scale();
                if (std::memcmp(&scale, &g_scaleNow, sizeof scale) != 0)
                    NextChoiceStamp();
                g_scaleNow = scale;
                g_scaleDay = bits;
                g_scaleKnown = true;
            }
            return g_scaleNow;
        }

        /// The lights' colour: the file's, MapLightIntensity, the day (MapLightDayScale) and the flicker. Written only on a frame
        /// whose colours can differ from the frame before's (another pool or Build, another scale, the flicker on or just
        /// stopped): otherwise each light already holds made colour times the same scale (the same floats), and the loop over
        /// some 985 lights at Terremine is skipped (it cost about 0.005 ms a frame).
        /// Returns whether it wrote them.
        bool Colours(Pool& pool)
        {
            const float scale = Scale();
            const bool flickers = g_options.flicker && g_map.animated != 0;
            // A flickering frame differs from the one before, and so does the first one after the flicker stopped.
            const bool changed = &pool != g_coloured || std::memcmp(&scale, &g_colouredScale, sizeof scale) != 0 || flickers || g_colouredFlicker;
            if (changed) {
                g_coloured = &pool;
                g_colouredScale = scale;
                g_colouredFlicker = flickers;
                ++g_colourStamp;
            }
            // A Build gives the same pool again (its lights kept from the map's last visit): written again under the new Build.
            if (!changed && g_colouredGeneration == g_generation)
                return false;
            g_colouredGeneration = g_generation;
            const float seconds = static_cast<float>(static_cast<double>(GetTickCount64() % 3600000ull) / 1000.0);
            const auto& animations = g_map.file.animations;
            for (size_t i = 0; i < pool.made.size(); ++i)
            {
                const Made& m = pool.made[i];
                float k = scale;
                if (g_options.flicker && m.animation >= 0 && static_cast<size_t>(m.animation) < animations.size())
                    k *= Flicker(animations[static_cast<size_t>(m.animation)], seconds, m.seed);
                pool.lights[i].colour = {m.colour.x * k, m.colour.y * k, m.colour.z * k};
            }
            return true;
        }
    }
}
