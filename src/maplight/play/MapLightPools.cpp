// SPDX-License-Identifier: GPL-3.0-or-later
// The map lights of the world's scene (see MapLightScene.hpp): a map's _lgt.wdt read and its lights made, kept for the process.

#include "maplight/play/MapLightSceneShared.hpp"

#include "wxl/Log.hpp"

#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace wxl_modern_adt::maplight
{
    using namespace detail;

    namespace
    {
        std::map<std::string, std::vector<std::unique_ptr<Pool>>> g_pools;

        bool ReadFile(const std::string& name, std::vector<uint8_t>& out)
        {
            void* file = nullptr;
            if (!stock::SFileOpenFile(name.c_str(), &file) || !file)
                return false;
            const uint32_t size = stock::SFileGetFileSize(file, nullptr);
            bool ok = size >= 12 && size <= (16u << 20);
            if (ok)
            {
                out.resize(size);
                uint32_t read = 0;
                ok = stock::SFileReadFile(file, out.data(), size, &read, nullptr, 0) && read == size;
            }
            stock::SFileCloseFile(file);
            return ok;
        }
    }

    namespace detail
    {
        Pool* g_active = nullptr; ///< the lights the draws are given; null: none
        Map g_map;

        /// The map's lights made from its file, or found made already with the same rule.
        void Build()
        {
            g_rebuild = false;
            g_active = nullptr;
            ++g_generation;
            NextChoiceStamp(); // the kept choices are of the lights made before
            ForgetDraws();
            std::fill(std::begin(g_map.skipped), std::end(g_map.skipped), 0u);
            g_map.animated = 0;
            std::vector<const Record*> keep;
            const auto consider = [&](const Record& r) {
                const Skip why = Rule(r, true);
                if (why == Skip::None)
                    keep.push_back(&r);
                else
                    ++g_map.skipped[static_cast<size_t>(why)];
            };
            for (const Record& r : g_map.file.points)
                consider(r);
            for (const Record& r : g_map.file.spots)
                consider(r);
            for (const Record* r : keep)
                g_map.animated += (r->animation >= 0 && static_cast<size_t>(r->animation) < g_map.file.animations.size() &&
                                   g_map.file.animations[static_cast<size_t>(r->animation)].function != 0)
                                      ? 1
                                      : 0;
            auto& pools = g_pools[g_map.name];
            for (const auto& p : pools)
                if (p->made.size() == keep.size())
                    g_active = p.get();
            if (!g_active && !keep.empty())
            {
                auto pool = std::make_unique<Pool>();
                pool->keepable = keep.size() <= 0xFFFF;
                pool->lights = std::make_unique<SceneLight[]>(keep.size());
                pool->made.resize(keep.size());
                std::vector<Vec3> positions(keep.size());
                for (size_t i = 0; i < keep.size(); ++i)
                {
                    const Record& r = *keep[i];
                    SceneLight& l = pool->lights[i];
                    std::memset(&l, 0, sizeof(l));
                    l.type = kPoint;
                    l.visible = 1;
                    l.position = r.position;
                    const Attenuation a = Attenuate(r.attenuationStart, r.attenuationEnd);
                    l.constant = a.constant;
                    l.linear = a.linear;
                    l.quadratic = a.quadratic;
                    pool->made[i] = {Colour(r, 1.0f), r.animation, r.id};
                    l.colour = pool->made[i].colour;
                    positions[i] = r.position;
                    pool->ends.push_back(r.attenuationEnd);
                    pool->brightness.push_back(Brightness(pool->made[i].colour));
                    pool->cones.push_back(r.spot ? SpotCone(r) : Cone{});
                    pool->spot.push_back(r.spot ? 1 : 0);
                }
                pool->grid.Build(positions);
                pool->reach.Build(positions, pool->ends);
                pools.push_back(std::move(pool));
                g_active = pools.back().get();
            }
            if (!g_map.hasFile)
                return;
            const File& f = g_map.file;
            wxl::Log::Info("map lights: map {} ({}_lgt.wdt v{}): {} point and {} spot lights read, {} animations; {} made as the "
                           "client's point lights ({} with an animation, flicker {}), left out: "
                           "{} dark, {} without a range, {} off the map; given to the world's draws by the client's 20-yard cells{}; {}",
                           g_map.name, g_map.name, f.version, f.points.size(), f.spots.size(), f.animations.size(), keep.size(),
                           g_map.animated, g_options.flicker ? "on" : "off",
                           g_map.skipped[static_cast<size_t>(Skip::Dark)], g_map.skipped[static_cast<size_t>(Skip::Range)],
                           g_map.skipped[static_cast<size_t>(Skip::Position)],
                           g_active && g_active->grid.Shift() ? " (grouped " + std::to_string(1u << g_active->grid.Shift()) + " a side)" : "",
                           g_options.on ? "on" : "off");
        }

        void TellMap()
        {
            if (!g_map.loaded || !g_map.hasFile || !g_active || g_map.told)
                return;
            g_map.told = true;
            const Count& c = g_mapCount;
            wxl::Log::Info("map lights: map {}: {} lights made; {} draws asked the world's scene, {} kept a map light, {} client "
                           "point lights kept, {} black client lights given up",
                           g_map.name, g_active->made.size(), c.draws, c.lit, c.clientKept, c.clientDark);
        }

        /// The map the client loaded: its _lgt.wdt read (World\Maps\<name>\<name>_lgt.wdt, as CMap::Load names the WDT).
        void LoadMap(const char* name)
        {
            TellMap();
            g_active = nullptr;
            g_map = Map{};
            g_mapCount = {};
            g_map.loaded = true;
            g_map.name = name;
            std::vector<uint8_t> bytes;
            const std::string path = "World\\Maps\\" + g_map.name + "\\" + g_map.name + "_lgt.wdt";
            if (ReadFile(path, bytes))
            {
                g_map.file = Parse(bytes);
                g_map.hasFile = true;
                if (!g_map.file.ok)
                    wxl::Log::Warn("map lights: {} is cut or not a chunked file: its lights read up to there", path);
            }
            else
                wxl::Log::Info("map lights: map {}: no {}_lgt.wdt, no map lights", g_map.name, g_map.name);
            Build();
        }
    }
}
