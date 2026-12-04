// SPDX-License-Identifier: GPL-3.0-or-later
// The hand-placed lights of a retail map given to the draws of the world's model scene as the client's own point lights.
//
// The client's scene (Wow.exe 12340): CM2Scene::SelectLights (0x0081E400) adds to a draw's CM2Lighting every light of
// m_lightList (+0x20), then every point light of the 64 x 64 grid m_lightGrid (+0x24) in the cells the draw's sphere
// covers (each side widened by half a cell, & 63); CM2Lighting::AddLight (0x00834F60) keeps the 4 nearest the sphere's
// centre (m_lights +0x84, m_lightDist +0x94, m_lightCount +0xA4), visible (+0x60) point lights (type +0x08 == 1) only.
// Who asks the world's scene (World::s_m2Scene, 0x00CD754C): CM2Model::SetupLighting (0x00831AF0: every model, map and map
// object doodads included, before their own callback, CMapDoodadDef::SelectLights 0x007C1150, adds the sun),
// CWorldScene::RenderMapObjDefGroups (0x007964A0: each map object group, its sphere +0x3C, then
// CMapObjDefGroup::SelectLights 0x007B3F30 adds the sun; the lights reach the programs through CWorldScene::SetupLighting
// 0x007A9160, c17-c27, the group's program picked by their count, 0x007A84D0), CMapRenderChunk::SetVertexShader
// (0x007D0050: the terrain, its 3 nearest at c28-c36), the detail doodads (0x007984A0) and the liquids (0x007D4F40).
//
// Nothing of the client's is linked or changed: after SelectLights has made its choice for a draw of the world's scene
// (another scene, a model frame's, is passed through untouched), this extension's lights in the same cells (its own grid,
// not wrapped) are offered to the same CM2Lighting::AddLight (MapLightSelect off), or the draw's 4 places are filled again
// by this extension's own choice (MapLightSelect on, maplight/MapLights.hpp: every light whose reach touches the draw, the
// most it gives the draw first). The client's own point lights whose colour is black (they add nothing to a vertex) are
// given up first, so they do not hold the 4 places. A map's lights are never freed: a model's CM2Lighting keeps pointers
// to the lights it was given until it is lit again.
//
// The client's model lights (a CM2Model's M2 lights, CM2Light with a scene) are offered by SelectLights only when their
// model was animated this frame (0x0081E53F: light +0x04 against the scene's m_frameStamp +0x14, else SetVisible(0)
// unlinks it); only CM2Model::AnimateST (0x00828A00) stamps them, for the models of the scene's animate list, and
// CWorldScene::CullDoodads (0x007987A0) puts a doodad there only when it is in the view's frustum and not occluded (or
// within 10 yards of the camera, or with static flag 0x400). So a doodad turned out of view takes its light from every
// draw near it, and gives its place to another light: what a draw is lit by follows the camera's direction.
// MapLightDropModelLights leaves them out of the world's draws on a map with map lights (not confirmed: that retail lights its
// maps by <map>_lgt.wdt and not by its doodads' M2 lights).

#include "maplight/play/MapLightScene.hpp"
#include "maplight/MapLights.hpp"
#include "maplight/Kept.hpp"
#include "api/GxNative.hpp"
#include "api/MapLight.hpp"
#include "draw/Gx.hpp"
#include "draw/Programs.hpp"

#include "wxl/Hook.hpp"
#include "wxl/Log.hpp"
#include "wxl/offsets/CM2Lighting.hpp"
#include "wxl/offsets/CM2Model.hpp"
#include "wxl/offsets/CM2Scene.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/DayNight.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/free/S.hpp"

#include <windows.h>
#include <intrin.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace wxl_modern_adt::maplight
{
    namespace
    {
        namespace off = ::wxl::offsets;

        // CM2Light (M2Light.h, 0x6C bytes; offsets held by CM2Light::Link and CM2Lighting::AddLight's x86 code).
        struct SceneLight
        {
            void* scene;          // 0x00: null, never the scene's
            uint32_t stamp;       // 0x04
            uint32_t type;        // 0x08: 0 direct, 1 point
            Vec3 position;        // 0x0C: game coordinates
            Vec3 viewPosition;    // 0x18: written by CM2Lighting::CameraSpace
            Vec3 direction;       // 0x24
            Vec3 ambient;         // 0x30
            Vec3 colour;          // 0x3C: m_dirColor
            Vec3 specular;        // 0x48
            float constant;       // 0x54
            float linear;         // 0x58
            float quadratic;      // 0x5C
            uint32_t visible;     // 0x60
            SceneLight** prev;    // 0x64: never linked
            SceneLight* next;     // 0x68
        };
        static_assert(sizeof(SceneLight) == 0x6C && offsetof(SceneLight, type) == 0x08 && offsetof(SceneLight, position) == 0x0C &&
                      offsetof(SceneLight, colour) == 0x3C && offsetof(SceneLight, constant) == 0x54 &&
                      offsetof(SceneLight, visible) == 0x60 && offsetof(SceneLight, prev) == 0x64 && offsetof(SceneLight, next) == 0x68);

        // CM2Lighting: the draw's sphere and the lights it keeps.
        struct Lighting
        {
            uint8_t head[0x04];
            Vec3 centre;            // 0x04 m_sphere4.c
            float radius;           // 0x10 m_sphere4.r
            uint8_t middle[0x84 - 0x14];
            SceneLight* lights[4];  // 0x84
            float distance[4];      // 0x94 (squared)
            uint32_t count;         // 0xA4
        };
        static_assert(offsetof(Lighting, centre) == 0x04 && offsetof(Lighting, radius) == 0x10 && offsetof(Lighting, lights) == 0x84 &&
                      offsetof(Lighting, distance) == 0x94 && offsetof(Lighting, count) == 0xA4);

        constexpr uint32_t kPoint = 1;
        constexpr size_t kSceneFrameStamp = 0x14; // CM2Scene::m_frameStamp (cmp at 0x0081E545)
        constexpr size_t kSceneLightGrid = 0x24;  // CM2Scene::m_lightGrid (0x0081E526)
        constexpr size_t kDayProgression = 0x04; // DayNight::DNInfo::m_dayProgression
        /// A client light whose colour is under this on every channel adds nothing a vertex shows (8 bits a channel).
        constexpr float kDark = 0.5f / 255.0f;

        namespace stock
        {
            // CM2Scene::SelectLights: thiscall (scene; lighting), ret 4.
            using SelectFn = void(__fastcall*)(void* scene, void* edx, Lighting* lighting);
            // CM2Lighting::AddLight: thiscall (lighting; light), ret 4.
            inline const auto AddLight = reinterpret_cast<void(__fastcall*)(Lighting*, void*, SceneLight*)>(off::CM2Lighting::AddLight);
            inline void* WorldScene() { return *reinterpret_cast<void* const*>(off::World::s_m2Scene); }
            inline bool MapActive() { return *reinterpret_cast<const int32_t*>(off::CMap::bActive) != 0; }
            inline const char* MapName() { return reinterpret_cast<const char*>(off::CMap::mapName); }
            inline float DayProgression() { return *reinterpret_cast<const float*>(off::DayNight::g_dnInfo + kDayProgression); }
            inline const auto SFileOpenFile = reinterpret_cast<off::SFileOpenFileFn>(off::SFileOpenFile);
            inline const auto SFileGetFileSize = reinterpret_cast<off::SFileGetFileSizeFn>(off::SFileGetFileSize);
            inline const auto SFileReadFile = reinterpret_cast<off::SFileReadFileFn>(off::SFileReadFile);
            inline const auto SFileCloseFile = reinterpret_cast<off::SFileCloseFileFn>(off::SFileCloseFile);
        }

        void __fastcall SelectLights(void* scene, void* edx, Lighting* lighting);
        wxl::Hook<stock::SelectFn> g_select;

        Options g_options;
        bool g_rebuild = false;
        bool g_configured = false;
        uint32_t g_generation = 0; ///< wxl.maplight: raised at each Build

        /// What a made light keeps beside its CM2Light.
        struct Made
        {
            Vec3 colour;        ///< the file's colour * intensity, before MapLightIntensity, the day and the flicker
            int16_t animation;  ///< into the file's MLTA, -1 none
            uint32_t seed;      ///< the file's light id
        };

        /// One map's lights as made once; kept for the process (a model's CM2Lighting may still point at them).
        struct Pool
        {
            std::unique_ptr<SceneLight[]> lights;
            std::vector<Made> made;
            LightGrid grid;
            ReachGrid reach;                ///< by the cells their attenuationEnd covers (MapLightSelect)
            std::vector<float> ends;        ///< attenuationEnd
            std::vector<float> brightness;  ///< Brightness(made colour), before MapLightIntensity and the day
            std::vector<Cone> cones;        ///< a spot's cone (SpotCone), zero for a point
            std::vector<uint8_t> spot;      ///< 1 a spot: given to our programs (terrain, groups, fog) only, never to the client's
            bool keepable = false;          ///< its lights' indices fit the kept answers' 16 bits (maplight/Kept.hpp)
        };
        std::map<std::string, std::vector<std::unique_ptr<Pool>>> g_pools;
        Pool* g_active = nullptr; ///< the lights the draws are given; null: none

        struct Map
        {
            bool loaded = false;
            std::string name;
            File file;
            bool hasFile = false;
            uint32_t skipped[static_cast<size_t>(Skip::Count)] = {};
            uint32_t animated = 0;
            bool told = false;
        } g_map;

        /// SelectLights' count (the world's scene only): since the last line, and since the map was loaded.
        /// Who asked for a draw's lights: the client's call to CM2Scene::SelectLights whose return address is found
        /// nearest on the stack (another party's detour, the frame profile's, may stand between).
        enum class Kind : uint8_t
        {
            Model,   ///< CM2Model::SetupLighting (0x00831B58): models, map and map object doodads
            Group,   ///< CWorldScene::RenderMapObjDefGroups (0x00796727): a map object group, its sphere
            Terrain, ///< CMapRenderChunk::SetVertexShader (0x007D0094) or RenderSetup (0x007D0572): a chunk, 3 kept
            Clutter, ///< CWorldScene::RenderDetailDoodads (0x00798565)
            Liquid,  ///< Liquid::CClientEnv::SetupFogAndLight (0x007D50EA)
            Other,
            Count,
        };
        constexpr const char* kKindName[] = {"model", "map object group", "terrain chunk", "ground clutter", "liquid", "other"};

        /// The return addresses after those calls (each a 5-byte E8).
        Kind KindOf(void* const* stack)
        {
            for (int i = 0; i < 64; ++i)
                switch (reinterpret_cast<uintptr_t>(stack[i]))
                {
                    case 0x00831B5D: return Kind::Model;
                    case 0x0079672C: return Kind::Group;
                    case 0x007D0099:
                    case 0x007D0577: return Kind::Terrain;
                    case 0x0079856A: return Kind::Clutter;
                    case 0x007D50EF: return Kind::Liquid;
                    default: break;
                }
            return Kind::Other;
        }

        constexpr size_t kKinds = static_cast<size_t>(Kind::Count);

        /// SelectLights' count (the world's scene only): since the last line, and since the map was loaded.
        struct Count
        {
            uint64_t draws = 0, lit = 0, kept = 0, full = 0, clientKept = 0, clientDark = 0, modelDropped = 0;
            uint64_t offered = 0; ///< map lights offered to the draws
            // MapLightProbe: draws lit again with the same sphere the next frame, by kind; of them those whose lights
            // changed, and of these those whose client model lights (animated this frame, in the client's cells) changed too.
            uint64_t compared[kKinds] = {}, changed[kKinds] = {}, byModel[kKinds] = {};
            uint64_t modelFresh = 0, modelStale = 0;
            // By kind (every world draw): draws, at 4 lights, offered more than 4 lights, and the lights so left out.
            uint64_t kindDraws[kKinds] = {}, kindFull[kKinds] = {}, kindOver[kKinds] = {}, kindLeft[kKinds] = {};
        } g_count, g_mapCount;
        uint64_t g_countSince = 0;
        bool g_hooked = false;
        /// Inside CMapRenderChunk::SetVertexShader (0x007D0050): the draw asking for lights is a terrain chunk; inside
        /// CM2Model::SetupLighting (0x00831AF0) a model; inside CWorldScene::RenderMapObjDefGroups (0x007964A0) a map object
        /// group (the frame profile's stubs keep the client's return addresses off the stack, KindOf's way).
        int g_terrainDepth = 0, g_modelDepth = 0, g_groupDepth = 0;
        uint64_t g_choiceSkipped = 0;   ///< the minute's chunks whose 4 lights were not chosen (MapLightTerrainSkipChoice)

        // --- MapLightCost, MapLightChoiceKeep, MapLightTerrainKeep ------------------------------------------------------

        uint32_t g_frame = 0; ///< world frames (Update): when a kept answer was last used
        /// What a kept choice depends on beside its sphere: the map's lights made and their scale (never 0).
        uint32_t g_choiceStamp = 1;
        ChoiceTable g_choices;
        GroundTable g_grounds;
        /// One kept answer in this many given is worked out again and compared (the log counts those differing). A chosen value:
        /// often enough to tell within a minute, 0.4% of the work the keeping saves.
        constexpr uint32_t kCheckEvery = 256;
        uint32_t g_choiceGiven = 0, g_groundGiven = 0;

        /// The minute's processor time by part (ticks of the time stamp counter) and what the keeping did.
        struct Cost
        {
            uint64_t frames = 0;
            // CM2Scene::SelectLights for the world's scene, by kind: calls timed, the client's function below our hook, our
            // choice after it, our counts and the rest (the kind found, the probe).
            uint64_t calls[kKinds] = {}, client[kKinds] = {}, choice[kKinds] = {}, rest[kKinds] = {};
            uint64_t colours = 0; ///< Colours
            uint64_t colourFrames = 0; ///< frames whose colours were written (Colours returned true)
            // MapLightChoiceKeep, by kind: choices with a client light left (never kept), choices among the map lights alone,
            // of them those whose sphere had a choice kept; in all: kept ones given without choosing, kept ones chosen again
            // to compare and those differing, the stamp's changes.
            uint64_t withClient[kKinds] = {}, alone[kKinds] = {}, found[kKinds] = {};
            uint64_t given = 0, checked = 0, differing = 0, stamps = 0;
            // MapLightTerrainKeep: chunks given their kept ground and lights, worked out and kept, with more lights reaching
            // than the program reads (never kept), kept ones worked out again to compare and those differing.
            uint64_t groundGiven = 0, groundMade = 0, groundPast = 0, groundChecked = 0, groundDiffering = 0;
        } g_cost;
        uint64_t g_costTsc = 0, g_costQpc = 0; ///< the minute's start on both clocks (the counter's rate)

        void NextChoiceStamp()
        {
            if (++g_choiceStamp == 0)
                g_choiceStamp = 1;
            ++g_cost.stamps;
        }

        /// The probe's draws forgotten (their lights' pointers are the map's).
        void ForgetDraws();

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

        /// The map lights' colour scale in full day (1: the file's colour times its intensity) and their intensity: the values
        /// installed when the owner validated the map lights (formerly MapLightIntensity and MapLightDayScale).
        constexpr float kIntensity = 1.0f;
        constexpr float kDayScale = 1.0f;

        /// The intensity times the day: what every map light's colour is multiplied by.
        float Scale()
        {
            const float day = 1.0f + (kDayScale - 1.0f) * Daylight(stock::DayProgression());
            return std::max(kIntensity, 0.0f) * std::clamp(day, 0.0f, 1.0f);
        }

        /// Scale() for the draws' choices, worked out again only when the day's progression or the settings changed (the same
        /// function of the same numbers: the same value); a new value makes the kept choices stale.
        float g_scaleNow = -1.0f; ///< never Scale()'s: the first value is a new one
        uint32_t g_scaleDay = 0;
        bool g_scaleKnown = false;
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

        /// wxl.maplight's ColourStamp: raised by each frame whose colours differ from the frame before's (another scale,
        /// other lights, the flicker).
        uint32_t g_colourStamp = 1;
        const Pool* g_coloured = nullptr;
        float g_colouredScale = -1.0f;
        bool g_colouredFlicker = false;
        uint32_t g_colouredGeneration = 0; ///< the Build the colours were last written under (g_generation)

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

        void TellMinute()
        {
            const uint64_t now = GetTickCount64();
            if (!g_countSince)
                g_countSince = now;
            if (now - g_countSince < 60000)
                return;
            g_countSince = now;
            const Count c = g_count;
            g_count = {};
            if (!g_active || !c.draws)
                return;
            wxl::Log::Info("map lights: last minute: {} draws asked the world's scene for lights, {} kept a map light ({:.1f}%), {:.2f} "
                           "map lights kept per lit draw ({:.2f} offered per draw), {} draws at 4 lights; {} client point lights "
                           "kept, {} black client lights given up, {} client model lights left out; "
                           "lights chosen by what each gives the draw",
                           c.draws, c.lit, 100.0 * static_cast<double>(c.lit) / static_cast<double>(c.draws),
                           c.lit ? static_cast<double>(c.kept) / static_cast<double>(c.lit) : 0.0,
                           static_cast<double>(c.offered) / static_cast<double>(c.draws), c.full, c.clientKept, c.clientDark,
                           c.modelDropped);
            {
                std::string byKind;
                for (size_t k = 0; k < kKinds; ++k) {
                    if (!c.kindDraws[k])
                        continue;
                    char text[200];
                    std::snprintf(text, sizeof text, "%s%s %llu (%llu at 4 lights, %llu offered more than 4, %llu lights left out)",
                                  byKind.empty() ? "" : ", ", kKindName[k], static_cast<unsigned long long>(c.kindDraws[k]),
                                  static_cast<unsigned long long>(c.kindFull[k]), static_cast<unsigned long long>(c.kindOver[k]),
                                  static_cast<unsigned long long>(c.kindLeft[k]));
                    byKind += text;
                }
                wxl::Log::Info("map lights draws: last minute by kind: {}", byKind);
            }
            if (!g_options.probe)
                return;
            std::string kinds;
            for (size_t k = 0; k < kKinds; ++k)
            {
                if (!c.compared[k])
                    continue;
                kinds += (kinds.empty() ? "" : ", ") + std::string(kKindName[k]) + " " + std::to_string(c.changed[k]) + " of " +
                         std::to_string(c.compared[k]) + " (" + std::to_string(c.byModel[k]) + " with their client model lights changed)";
            }
            wxl::Log::Info("map lights probe: last minute: draws lit again with the same sphere the next frame whose lights changed: "
                           "{}; client model lights met in the draws' cells: {} of models animated this frame, {} of models not "
                           "animated (out of the view: the client leaves them out)",
                           kinds.empty() ? "none compared" : kinds, c.modelFresh, c.modelStale);
        }

        bool Dark(const SceneLight* light)
        {
            return light->colour.x < kDark && light->colour.y < kDark && light->colour.z < kDark;
        }

        /// A light of a CM2Model (CM2Light::Initialize gives it the model's scene); the map's lights have none.
        bool IsModelLight(const SceneLight* light) { return light->scene != nullptr; }

        float Distance2(const Vec3& a, const Vec3& b)
        {
            const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
            return dx * dx + dy * dy + dz * dz;
        }

        uint64_t Mix(uint64_t v)
        {
            v ^= v >> 33;
            v *= 0xFF51AFD7ED558CCDull;
            v ^= v >> 33;
            v *= 0xC4CEB9FE1A85EC53ull;
            v ^= v >> 33;
            return v;
        }

        // --- MapLightProbe: what a draw kept, against the same draw the frame before ----------------------------------

        /// The client model lights in the cells the client reads for a draw, read before it does (it unlinks the stale
        /// ones): the same loops as 0x0081E431-0x0081E56B, wrapped by & 63.
        struct ModelLights
        {
            uint32_t fresh = 0, stale = 0;
            uint64_t sign = 0; ///< the fresh ones whatever their order (SetPosition relinks them each frame)
        };

        ModelLights ReadModelLights(const void* scene, const Lighting* lighting)
        {
            ModelLights out;
            const uint8_t* base = static_cast<const uint8_t*>(scene);
            SceneLight* const* grid = *reinterpret_cast<SceneLight* const* const*>(base + kSceneLightGrid);
            if (!grid)
                return out;
            const uint32_t stamp = *reinterpret_cast<const uint32_t*>(base + kSceneFrameStamp);
            const float cx = lighting->centre.x, cy = lighting->centre.y, r = lighting->radius;
            if (!std::isfinite(cx) || !std::isfinite(cy) || !std::isfinite(r) || std::fabs(cx) > 1e6f || std::fabs(cy) > 1e6f || r > 1e6f)
                return out;
            const auto cell = [](float v) { return static_cast<uint32_t>(static_cast<int32_t>(std::floor(v))) & 63u; };
            const uint32_t maxX = cell((cx + r) * kGridScale + 0.5f);
            const uint32_t minY = cell((cy - r) * kGridScale - 0.5f);
            const uint32_t maxY = cell((cy + r) * kGridScale + 0.5f);
            const uint32_t minX = cell((cx - r) * kGridScale - 0.5f);
            for (uint32_t x = minX, nx = 0; nx < 64; x = (x + 1) & 63u, ++nx)
            {
                for (uint32_t y = minY, ny = 0; ny < 64; y = (y + 1) & 63u, ++ny)
                {
                    for (const SceneLight* l = grid[x + 64 * y]; l; l = l->next)
                    {
                        if (!IsModelLight(l))
                            continue;
                        if (l->stamp == stamp)
                        {
                            ++out.fresh;
                            out.sign += Mix(reinterpret_cast<uintptr_t>(l));
                        }
                        else
                            ++out.stale;
                    }
                    if (y == maxY)
                        break;
                }
                if (x == maxX)
                    break;
            }
            return out;
        }

        struct KeptLight
        {
            Vec3 position{};
            int64_t id = -1; ///< the file's light id; -1 a client light
            bool model = false;
        };

        struct DrawState
        {
            uint32_t frame = 0;
            uint64_t kept = 0;
            uint64_t models = 0;
            uint32_t modelsFresh = 0;
            uint32_t count = 0;
            KeptLight lights[4];
            Vec3 camera{};
        };
        std::unordered_map<uint64_t, DrawState> g_draws;
        void ForgetDraws() { g_draws.clear(); }
        uint64_t g_lastDetail = 0;
        uint32_t g_detailsThisMinute = 0;
        uint64_t g_detailMinute = 0;

        /// CWorldScene's camera position (0x00CD8F5C, read by CMapRenderChunk::RenderSetup at 0x007D0585).
        Vec3 Camera() { return *reinterpret_cast<const Vec3*>(off::CWorldScene::s_camPos); }

        std::string Describe(const KeptLight* lights, uint32_t count)
        {
            if (!count)
                return "none";
            std::string out;
            for (uint32_t i = 0; i < count; ++i)
            {
                char text[96];
                const KeptLight& k = lights[i];
                if (k.id >= 0)
                    std::snprintf(text, sizeof(text), "map #%lld", static_cast<long long>(k.id));
                else
                    std::snprintf(text, sizeof(text), "%s at (%.1f %.1f %.1f)", k.model ? "model light" : "client light",
                                  k.position.x, k.position.y, k.position.z);
                out += (i ? ", " : "") + std::string(text);
            }
            return out;
        }

        void Probe(const void* scene, Kind kind, const Lighting* lighting, const Pool& pool, const ModelLights& models)
        {
            const uint32_t frame = *reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(scene) + kSceneFrameStamp);
            const uint32_t count = std::min(lighting->count, 4u);
            const SceneLight* first = pool.lights.get();
            DrawState now;
            now.frame = frame;
            now.count = count;
            now.models = models.sign;
            now.modelsFresh = models.fresh;
            now.camera = Camera();
            uint64_t sign = 0x9E3779B97F4A7C15ull;
            for (uint32_t i = 0; i < count; ++i)
            {
                const SceneLight* l = lighting->lights[i];
                sign = Mix(sign ^ reinterpret_cast<uintptr_t>(l));
                KeptLight& k = now.lights[i];
                k.position = l->position;
                const bool ours = l >= first && l < first + pool.made.size();
                k.id = ours ? static_cast<int64_t>(pool.made[static_cast<size_t>(l - first)].seed) : -1;
                k.model = !ours && IsModelLight(l);
            }
            now.kept = sign;
            // The same draw: the same caller and sphere (to a 16th of a yard).
            const auto q = [](float v) { return static_cast<uint64_t>(static_cast<int64_t>(std::lround(v * 16.0f))); };
            const uint64_t key = Mix(Mix(Mix(Mix(static_cast<uint64_t>(kind)) ^ q(lighting->centre.x)) ^ q(lighting->centre.y)) ^
                                     q(lighting->centre.z)) ^ q(lighting->radius);
            if (g_draws.size() > 200000)
                g_draws.clear();
            auto [it, added] = g_draws.try_emplace(key, now);
            if (added)
                return;
            DrawState& before = it->second;
            if (before.frame == frame)
                return; // asked again in the same frame (a multi-pass chunk): the frame's first call stands
            const size_t k = static_cast<size_t>(kind);
            if (before.frame + 1 == frame)
            {
                for (Count* c : {&g_count, &g_mapCount})
                    ++c->compared[k];
                if (before.kept != now.kept)
                {
                    const bool byModel = before.models != now.models;
                    for (Count* c : {&g_count, &g_mapCount})
                    {
                        ++c->changed[k];
                        c->byModel[k] += byModel ? 1 : 0;
                    }
                    const uint64_t tick = GetTickCount64();
                    if (tick / 60000 != g_detailMinute)
                    {
                        g_detailMinute = tick / 60000;
                        g_detailsThisMinute = 0;
                    }
                    const float nearby = 60.0f + lighting->radius;
                    if (tick - g_lastDetail >= 1000 && g_detailsThisMinute < 30 && Distance2(now.camera, lighting->centre) < nearby * nearby)
                    {
                        g_lastDetail = tick;
                        ++g_detailsThisMinute;
                        const float moved = std::sqrt(Distance2(now.camera, before.camera));
                        wxl::Log::Info("map lights probe: {} at ({:.1f} {:.1f} {:.1f}) radius {:.1f}, the same sphere as the frame before: its "
                                       "lights changed; the camera moved {:.2f} yd since (now at {:.1f} {:.1f} {:.1f}); client model "
                                       "lights in its cells of models animated this frame: {} (before {}){}, of models not animated: {}; "
                                       "before: {}; now: {}; lights chosen by what each gives the draw, model lights left out",
                                       kKindName[k], lighting->centre.x, lighting->centre.y, lighting->centre.z, lighting->radius, moved,
                                       now.camera.x, now.camera.y, now.camera.z, models.fresh, before.modelsFresh,
                                       byModel ? ", that set changed" : ", the same set", models.stale,
                                       Describe(before.lights, before.count), Describe(now.lights, now.count));
                    }
                }
            }
            before = now;
        }

        /// The draw's places filled again (MapLightSelect): the client's kept lights (black ones and, with
        /// MapLightDropModelLights, model ones left out) and every map light whose reach touches the sphere, the most each
        /// gives the draw first (maplight/MapLights.hpp, Score).
        ///
        /// MapLightChoiceKeep: with no client light left, the choice is a function of the sphere, the map's lights and
        /// their scale alone (each light's score is its made brightness times the scale times its level over the sphere:
        /// the flicker is not in it), so the choice kept for the very same sphere under the same lights and scale is given
        /// without choosing; one in kCheckEvery given is chosen again and compared. With MapLightCost and the keeping off,
        /// the choices are kept all the same and each one found is compared, never given (what the keeping would do, told).
        uint32_t Choose(Lighting* lighting, const Pool& pool, Kind kind, uint32_t& dark, uint32_t& dropped, uint32_t& offered)
        {
            static std::vector<Pick> picks;
            picks.clear();
            const Vec3 c = lighting->centre;
            const float r = lighting->radius;
            const uint32_t count = std::min(lighting->count, 4u);
            for (uint32_t i = 0; i < count; ++i)
            {
                SceneLight* l = lighting->lights[i];
                if (Dark(l))
                {
                    ++dark;
                    continue;
                }
                if (IsModelLight(l))
                {
                    ++dropped;
                    continue;
                }
                picks.push_back({l, Score({l->position, {l->constant, l->linear, l->quadratic}, Brightness(l->colour)}, c, r),
                                 Distance2(l->position, c)});
            }
            const float scale = ScaleNow(); // before the stamp is read: a new scale changes it
            const size_t kk = static_cast<size_t>(kind);
            const SceneLight* first = pool.lights.get();
            const bool keeping = g_options.choiceKeep;
            const bool kept = pool.keepable && (keeping || g_options.cost);
            const bool alone = picks.empty();
            const float sphere[4] = {c.x, c.y, c.z, r};
            const KeptChoice* before = nullptr;
            if (kept && alone)
            {
                ++g_cost.alone[kk];
                before = g_choices.Find(sphere, g_choiceStamp, g_frame);
                if (before)
                {
                    ++g_cost.found[kk];
                    if (keeping && (++g_choiceGiven % kCheckEvery) != 0)
                    {
                        for (uint32_t i = 0; i < before->count; ++i)
                        {
                            lighting->lights[i] = const_cast<SceneLight*>(first + before->light[i]);
                            lighting->distance[i] = before->distance2[i];
                        }
                        lighting->count = before->count;
                        offered = before->offered;
                        ++g_cost.given;
                        return before->offered;
                    }
                }
            }
            else if (kept)
                ++g_cost.withClient[kk];
            pool.reach.Query(c, r, [&](uint32_t i) {
                const SceneLight& l = pool.lights[i];
                // A spot only through our programs (its cone): the client's would light all around it.
                if (pool.spot[i] || !Reaches(l.position, pool.ends[i], c, r))
                    return;
                ++offered;
                picks.push_back({&l, Score({l.position, {l.constant, l.linear, l.quadratic}, pool.brightness[i] * scale}, c, r),
                                 Distance2(l.position, c)});
            });
            const uint32_t keep = KeepBest(picks, 4);
            for (uint32_t i = 0; i < keep; ++i)
            {
                lighting->lights[i] = const_cast<SceneLight*>(static_cast<const SceneLight*>(picks[i].light));
                lighting->distance[i] = picks[i].distance2;
            }
            lighting->count = keep;
            if (kept && alone && offered <= 0xFFFF)
            {
                KeptChoice now;
                now.count = static_cast<uint8_t>(keep);
                now.offered = static_cast<uint16_t>(offered);
                for (uint32_t i = 0; i < keep; ++i)
                {
                    now.light[i] = static_cast<uint16_t>(static_cast<const SceneLight*>(picks[i].light) - first);
                    now.distance2[i] = picks[i].distance2;
                }
                const bool same = before && *before == now;
                if (before)
                {
                    ++g_cost.checked;
                    g_cost.differing += same ? 0 : 1;
                }
                if (!same)
                    g_choices.Store(sphere, g_choiceStamp, g_frame) = now;
            }
            return static_cast<uint32_t>(picks.size());
        }

        void __fastcall SelectLights(void* scene, void* edx, Lighting* lighting)
        {
            // Only the world's scene, only while lights are made and on: any other scene (a model frame's) is the client's alone.
            Pool* pool = g_active;
            const bool ours = pool && g_options.on && lighting && ForWorld(scene, stock::WorldScene());
            if (!ours) {
                g_select(scene, edx, lighting);
                return;
            }
            // MapLightCost: the call's parts off the time stamp counter (start, the client's function, our choice, the end).
            const bool timed = g_options.cost;
            const uint64_t tStart = timed ? __rdtsc() : 0;
            ModelLights models;
            const Kind kind = g_terrainDepth ? Kind::Terrain
                            : g_modelDepth   ? Kind::Model
                            : g_groupDepth   ? Kind::Group
                                             : KindOf(reinterpret_cast<void* const*>(_AddressOfReturnAddress()));
            const size_t kk = static_cast<size_t>(kind);
            if (g_options.probe)
                models = ReadModelLights(scene, lighting);
            const uint64_t tClient = timed ? __rdtsc() : 0;
            g_select(scene, edx, lighting);
            const uint64_t tOurs = timed ? __rdtsc() : 0;
            // MapLightTerrainSkipChoice: a chunk TerrainLightsVertex draws (TerrainProgram, after the client's SetVertexShader)
            // reads every map light reaching it from its own rows, never the 4 chosen here; the choice (some 5 us a chunk,
            // TerrainStats 2026-11-07) left out, the client's own lights left as SelectLights gave them.
            if (kind == Kind::Terrain && g_options.terrainSkipChoice) {
                ++g_choiceSkipped;
                if (timed) {
                    ++g_cost.calls[kk];
                    g_cost.client[kk] += tOurs - tClient;
                    g_cost.rest[kk] += tClient - tStart;
                }
                return;
            }
            uint32_t dark = 0, dropped = 0, offered = 0;
            const uint32_t candidates = Choose(lighting, *pool, kind, dark, dropped, offered);
            const uint64_t tChosen = timed ? __rdtsc() : 0;
            const uint32_t count = std::min(lighting->count, 4u);
            const SceneLight* first = pool->lights.get();
            uint32_t mine = 0;
            for (uint32_t i = 0; i < count; ++i)
                mine += (lighting->lights[i] >= first && lighting->lights[i] < first + pool->made.size()) ? 1 : 0;
            for (Count* c : {&g_count, &g_mapCount})
            {
                ++c->draws;
                c->lit += mine ? 1 : 0;
                c->kept += mine;
                c->full += count >= 4 ? 1 : 0;
                c->clientKept += count - mine;
                c->clientDark += dark;
                c->modelDropped += dropped;
                c->offered += offered;
                c->modelFresh += models.fresh;
                c->modelStale += models.stale;
                ++c->kindDraws[kk];
                c->kindFull[kk] += count >= 4 ? 1 : 0;
                c->kindOver[kk] += candidates > 4 ? 1 : 0;
                c->kindLeft[kk] += candidates > count ? candidates - count : 0;
            }
            if (g_options.probe)
                Probe(scene, kind, lighting, *pool, models);
            if (timed) {
                const uint64_t tEnd = __rdtsc();
                ++g_cost.calls[kk];
                g_cost.client[kk] += tOurs - tClient;
                g_cost.choice[kk] += tChosen - tOurs;
                g_cost.rest[kk] += (tClient - tStart) + (tEnd - tChosen);
            }
        }

        // --- MapLightTerrainVS: the terrain's own vertex program with every map light reaching the chunk ----------------

        /// wxl.maplight's minute: calls, lights given, calls with more reaching than asked; their processor time (ticks of
        /// QueryPerformanceCounter) and the worst call's.
        struct Served
        {
            uint64_t calls = 0, lights = 0, truncated = 0, ticks = 0, worst = 0;
        } g_served;

        uint64_t Ticks()
        {
            LARGE_INTEGER t;
            QueryPerformanceCounter(&t);
            return static_cast<uint64_t>(t.QuadPart);
        }
        /// Microseconds in `ticks`.
        double Micros(uint64_t ticks)
        {
            static const double perTick = [] {
                LARGE_INTEGER hz;
                QueryPerformanceFrequency(&hz);
                return 1.0e6 / static_cast<double>(hz.QuadPart);
            }();
            return static_cast<double>(ticks) * perTick;
        }

        /// The lights of `pool` whose reach touches `box` into `picks` (the most each gives the box first when more than
        /// `max`: Score over the box's sphere, as MapLightSelect); the count reaching.
        uint32_t InBox(const Pool& pool, const Box& box, std::vector<Pick>& picks, uint32_t max)
        {
            picks.clear();
            const Vec3 c{(box.b.x + box.t.x) * 0.5f, (box.b.y + box.t.y) * 0.5f, (box.b.z + box.t.z) * 0.5f};
            pool.reach.Query(c, std::max(box.t.x - box.b.x, box.t.y - box.b.y) * 0.5f, [&](uint32_t i) {
                if (ReachesBox(pool.lights[i].position, pool.ends[i], box))
                    picks.push_back({&pool.lights[i], 0.0f, Distance2(pool.lights[i].position, c)});
            });
            const uint32_t reached = static_cast<uint32_t>(picks.size());
            if (reached > max) {
                const float r = std::sqrt(Distance2(box.t, c));
                for (Pick& p : picks) {
                    const SceneLight& l = *static_cast<const SceneLight*>(p.light);
                    p.score = Score({l.position, {l.constant, l.linear, l.quadratic}, Brightness(l.colour)}, c, r);
                }
                picks.resize(KeepBest(picks, max));
            }
            return reached;
        }

        // --- wxl.maplight (api/MapLightApi.h) ------------------------------------------------------------------------

        uint32_t __cdecl ApiLightsInBox(const float box[6], const float camera[3], WXL_MapLightRows* out, uint32_t max, uint32_t* reached)
        {
            if (reached)
                *reached = 0;
            const Pool* pool = g_active;
            if (!pool || !g_options.on || !box || !camera || !out || !max)
                return 0;
            const uint64_t start = Ticks();
            const Box b{{box[0], box[1], box[2]}, {box[3], box[4], box[5]}};
            static std::vector<Pick> picks;
            const uint32_t n = InBox(*pool, b, picks, max);
            if (reached)
                *reached = n;
            const Vec3 eye{camera[0], camera[1], camera[2]};
            for (size_t k = 0; k < picks.size(); ++k) {
                const SceneLight& l = *static_cast<const SceneLight*>(picks[k].light);
                const size_t i = static_cast<size_t>(&l - pool->lights.get());
                LightRows(reinterpret_cast<float*>(&out[k]), l.position, eye, pool->ends[i], l.colour, {l.constant, l.linear, l.quadratic},
                          pool->spot[i] ? &pool->cones[i] : nullptr);
            }
            ++g_served.calls;
            g_served.lights += picks.size();
            g_served.truncated += n > max ? 1 : 0;
            const uint64_t spent = Ticks() - start;
            g_served.ticks += spent;
            g_served.worst = std::max(g_served.worst, spent);
            return static_cast<uint32_t>(picks.size());
        }
        float __cdecl ApiColourScale() { return g_options.on ? Scale() : 0.0f; }
        uint32_t __cdecl ApiGeneration() { return g_generation; }
        uint32_t __cdecl ApiColourStamp() { return g_colourStamp; }

        WXL_MapLightApi g_api{sizeof(WXL_MapLightApi), WXL_MAPLIGHT_API_VERSION, &ApiLightsInBox, &ApiColourScale, &ApiGeneration,
                              &ApiColourStamp};

        /// The terrain programs' minute: chunks drawn by ours and their lights, chunks left to the client's and why.
        struct TerrainCount
        {
            uint64_t chunks = 0, lights = 0, maxLights = 0, truncated = 0;
            uint64_t noLights = 0, otherProgram = 0, refused = 0;
            uint64_t raised = 0, noHeights = 0; ///< spheres raised far above the ground's box; chunks without heights
            /// Processor time (QueryPerformanceCounter ticks) of a chunk drawn by ours: its ground box, its lights (InBox),
            /// their rows and the program's binding; the worst chunk's in all.
            uint64_t groundTicks = 0, inBoxTicks = 0, rowsTicks = 0, worst = 0;
        } g_terrain;

        /// The ground's box of a render chunk: its one or two CMapChunk (+0x10, +0x14, as CMapRenderChunk::AddBatch 0x007B7AF0
        /// reads them), x and y from each one's box (+0x4C: the tile's square, never raised), z from its 145 heights (+0x11C)
        /// above its corner (+0x7C), as CMapChunk's own box is made before doodads raise its top (MapChunk.cpp: 29 x 5
        /// heights, + m_topLeftCoords.z).
        bool GroundBox(const void* renderChunk, Box& out)
        {
            const auto* rc = static_cast<const gen::CMapRenderChunk*>(renderChunk);
            bool any = false;
            for (const gen::CMapChunk* chunk : rc->m_mapChunks) {
                if (!chunk)
                    continue;
                const float* h = chunk->m_height;
                if (!h)
                    return false;
                float lo = h[0], hi = h[0];
                for (int k = 1; k < 145; ++k)
                    lo = std::min(lo, h[k]), hi = std::max(hi, h[k]);
                const Box b{{chunk->m_bbox.b.x, chunk->m_bbox.b.y, lo + chunk->m_topLeftCoords.z},
                            {chunk->m_bbox.t.x, chunk->m_bbox.t.y, hi + chunk->m_topLeftCoords.z}};
                if (!std::isfinite(b.b.z) || !std::isfinite(b.t.z))
                    return false;
                if (!any)
                    out = b;
                else
                    out = {{std::min(out.b.x, b.b.x), std::min(out.b.y, b.b.y), std::min(out.b.z, b.b.z)},
                           {std::max(out.t.x, b.t.x), std::max(out.t.y, b.t.y), std::max(out.t.z, b.t.z)}};
                any = true;
            }
            return any;
        }

        /// GroundBox's x and y alone (the chunks' squares joined, the same numbers), without reading the heights: what a kept
        /// ground is found by (MapLightTerrainKeep). False where GroundBox is without reading a height: no chunk, or one
        /// without heights.
        bool GroundSquare(const void* renderChunk, float (&out)[4])
        {
            const auto* rc = static_cast<const gen::CMapRenderChunk*>(renderChunk);
            bool any = false;
            for (const gen::CMapChunk* chunk : rc->m_mapChunks) {
                if (!chunk)
                    continue;
                if (!chunk->m_height)
                    return false;
                const float bx = chunk->m_bbox.b.x, by = chunk->m_bbox.b.y, tx = chunk->m_bbox.t.x, ty = chunk->m_bbox.t.y;
                if (!any)
                    out[0] = bx, out[1] = by, out[2] = tx, out[3] = ty;
                else
                    out[0] = std::min(out[0], bx), out[1] = std::min(out[1], by), out[2] = std::max(out[2], tx), out[3] = std::max(out[3], ty);
                any = true;
            }
            return any;
        }
        uint64_t g_terrainSince = 0;
        bool g_terrainRefusedTold = false;

        /// MapLightCost's lines: the minute's processor time a frame by part, the draws' lights by kind, and what the keeping
        /// of the choices did (or, off, would do).
        void TellCost(const TerrainCount& terrain, const Served& served)
        {
            const uint64_t tsc = __rdtsc(), qpc = Ticks();
            const Cost c = g_cost;
            g_cost = {};
            // The counter's rate over the minute, against QueryPerformanceCounter.
            const double micros = g_costTsc && tsc > g_costTsc ? Micros(qpc - g_costQpc) / static_cast<double>(tsc - g_costTsc) : 0.0;
            g_costTsc = tsc, g_costQpc = qpc;
            if (!g_active || !c.frames)
                return;
            const double frames = static_cast<double>(c.frames);
            const auto each = [&](const uint64_t (&v)[kKinds]) {
                uint64_t sum = 0;
                for (uint64_t x : v)
                    sum += x;
                return sum;
            };
            if (g_options.cost && micros > 0.0) {
                const double choice = micros * static_cast<double>(each(c.choice)) / 1000.0 / frames;
                const double rest = micros * static_cast<double>(each(c.rest)) / 1000.0 / frames;
                const double client = micros * static_cast<double>(each(c.client)) / 1000.0 / frames;
                const double ground = Micros(terrain.groundTicks) / 1000.0 / frames, inBox = Micros(terrain.inBoxTicks) / 1000.0 / frames;
                const double rows = Micros(terrain.rowsTicks) / 1000.0 / frames;
                const double service = Micros(served.ticks) / 1000.0 / frames;
                const double colours = micros * static_cast<double>(c.colours) / 1000.0 / frames;
                wxl::Log::Info("map lights cost: last minute, {} frames, ms a frame: {:.3f} ours in all: the draws' lights after the "
                               "client's CM2Scene::SelectLights {:.3f} (our choice {:.3f}, our counts and the rest {:.3f}), the "
                               "terrain's program {:.3f} (a chunk's ground box {:.3f}, its lights {:.3f}, their rows and the program "
                               "{:.3f}), wxl.maplight {:.4f}, the lights' colours {:.4f} (written on {} of the frames, the others unchanged); beside ours, "
                               "the client's SelectLights "
                               "below our hook {:.3f} (its own choice in its cells, any other detour's with it); the measure's own "
                               "time stamps are in these, 4 a draw (MapLightCost)",
                               c.frames, choice + rest + ground + inBox + rows + service + colours, choice + rest, choice, rest,
                               ground + inBox + rows, ground, inBox, rows, service, colours, c.colourFrames, client);
                std::string byKind;
                for (size_t k = 0; k < kKinds; ++k) {
                    if (!c.calls[k])
                        continue;
                    const double calls = static_cast<double>(c.calls[k]);
                    char text[240];
                    std::snprintf(text, sizeof text, "%s%s %.1f calls, %.2f / %.2f / %.2f us (%.3f ms a frame ours)", byKind.empty() ? "" : "; ",
                                  kKindName[k], calls / frames, micros * static_cast<double>(c.client[k]) / calls,
                                  micros * static_cast<double>(c.choice[k]) / calls, micros * static_cast<double>(c.rest[k]) / calls,
                                  micros * static_cast<double>(c.choice[k] + c.rest[k]) / 1000.0 / frames);
                    byKind += text;
                }
                wxl::Log::Info("map lights cost: the draws' lights by kind, a frame: calls, us a call (the client's SelectLights / our "
                               "choice / our counts and the rest): {}",
                               byKind.empty() ? "none" : byKind);
            }
            if (!(g_options.choiceKeep || g_options.cost))
                return;
            const uint64_t alone = each(c.alone), found = each(c.found), withClient = each(c.withClient);
            std::string kinds;
            for (size_t k = 0; k < kKinds; ++k) {
                if (!c.alone[k])
                    continue;
                kinds += (kinds.empty() ? "" : ", ") + std::string(kKindName[k]) + " " + std::to_string(c.found[k]) + " of " +
                         std::to_string(c.alone[k]);
            }
            const uint64_t replaced = g_choices.TakeReplaced();
            if (g_options.choiceKeep)
                wxl::Log::Info("map lights cost: MapLightChoiceKeep on: last minute {} draws given the choice kept for their sphere "
                               "without choosing, {} chosen (a sphere not kept yet, or kept under other lights or another scale), "
                               "{} with a client light left chosen as before (never kept); of the kept ones {} chosen again to "
                               "compare (one in {}): {} differing; kept of those that can be, by kind: {}; {} kept choices pushed "
                               "out by another's ({} places), the lights or their scale changed {} times",
                               c.given, alone - found, withClient, c.checked, kCheckEvery, c.differing, kinds.empty() ? "none" : kinds,
                               replaced, ChoiceTable::kBuckets * ChoiceTable::kWays, c.stamps);
            else
                wxl::Log::Info("map lights cost: MapLightChoiceKeep off: every draw's lights chosen again; what keeping would do: of "
                               "{} choices among the map lights alone (no client light left in the draw: what can be kept), {} had "
                               "the very sphere of a choice kept under the same lights and scale ({:.1f}%), {} of them the same "
                               "lights, distances and count, {} differing; by kind: {}; {} choices with a client light left (never "
                               "kept); {} kept choices pushed out by another's ({} places), the lights or their scale changed {} "
                               "times",
                               alone, found, alone ? 100.0 * static_cast<double>(found) / static_cast<double>(alone) : 0.0,
                               c.checked - c.differing, c.differing, kinds.empty() ? "none" : kinds, withClient, replaced,
                               ChoiceTable::kBuckets * ChoiceTable::kWays, c.stamps);
        }

        void TellTerrainMinute()
        {
            const uint64_t now = GetTickCount64();
            if (!g_terrainSince) {
                g_terrainSince = now;
                g_costTsc = __rdtsc(), g_costQpc = Ticks();
                g_cost = {};
            }
            if (now - g_terrainSince < 60000)
                return;
            g_terrainSince = now;
            const TerrainCount c = g_terrain;
            g_terrain = {};
            const Served served = g_served;
            g_served = {};
            const Cost kept = g_cost; // before TellCost empties it: the terrain's keeping is told with its time below
            TellCost(c, served);
            if (served.calls)
                wxl::Log::Info("map lights service: last minute: wxl.maplight asked {} times, {:.2f} lights given a call, {} calls with "
                               "more reaching than asked; {:.2f} us a call on average, at most {:.1f} ({:.1f} ms in the minute)",
                               served.calls, static_cast<double>(served.lights) / static_cast<double>(served.calls), served.truncated,
                               Micros(served.ticks) / static_cast<double>(served.calls), Micros(served.worst), Micros(served.ticks) / 1000.0);
            if (!c.chunks && !c.noLights && !c.otherProgram && !c.refused && !c.noHeights)
                return;
            wxl::Log::Info("map lights terrain: last minute: {} chunk draws by TerrainLightsVertex (MapLightTerrainVS), lights a chunk: "
                           "{:.2f} on average, {} at most ({} chunks past {}, their weakest left out); left to the client's program "
                           "(3 lights): {} without map lights (none on the map, or MapLights off), {} with another program bound, {} "
                           "ours refused; lights chosen by the chunks' ground box (heights): {} draws whose client sphere rose over 30 "
                           "yards above it (doodads' tops), {} without heights (the sphere used); {} chunks' 4 lights left unchosen "
                           "(MapLightTerrainSkipChoice: TerrainLightsVertex never reads them)",
                           c.chunks, c.chunks ? static_cast<double>(c.lights) / static_cast<double>(c.chunks) : 0.0, c.maxLights,
                           c.truncated, kTerrainMaxLights, c.noLights, c.otherProgram, c.refused, c.raised, c.noHeights, g_choiceSkipped);
            g_choiceSkipped = 0;
            if (c.chunks)
                wxl::Log::Info("map lights terrain: the processor time of a chunk drawn by TerrainLightsVertex: {:.2f} us on average "
                               "(its ground box {:.2f}, its lights {:.2f}, their rows and the program {:.2f}), at most {:.1f}; {:.1f} ms in "
                               "the minute; MapLightTerrainKeep {}: {} chunks given the ground and lights kept for their square, {} "
                               "worked out and kept, {} reached by more lights than the program reads worked out each time (never "
                               "kept), {} kept ones worked out again to compare (one in {}): {} differing",
                               Micros(c.groundTicks + c.inBoxTicks + c.rowsTicks) / static_cast<double>(c.chunks),
                               Micros(c.groundTicks) / static_cast<double>(c.chunks), Micros(c.inBoxTicks) / static_cast<double>(c.chunks),
                               Micros(c.rowsTicks) / static_cast<double>(c.chunks), Micros(c.worst),
                               Micros(c.groundTicks + c.inBoxTicks + c.rowsTicks) / 1000.0, g_options.terrainKeep ? "on" : "off",
                               kept.groundGiven, kept.groundMade, kept.groundPast, kept.groundChecked, kCheckEvery, kept.groundDiffering);
        }

        /// After the client's CMapRenderChunk::SetVertexShader (it bound CMap::vertexShader_Terrain[index] and its rows c0-c36,
        /// 0x007D0050): ours beside the same permutation without its point lights bit, every map light reaching the chunk's
        /// sphere (+0x24) in c49 on.
        void TerrainProgram(const void* renderChunk)
        {
            Pool* pool = g_active;
            if (!pool || !g_options.on || !renderChunk) {
                ++g_terrain.noLights;
                return;
            }
            const void* bound = draw::gx::State(gen::GxRs_VertexShader);
            const auto* table = reinterpret_cast<const void* const*>(off::CMap::vertexShader_Terrain);
            int index = -1;
            for (int k = 0; k < 128 && index < 0; ++k)
                index = bound && table[k] == bound ? k : -1;
            if (index < 0) {
                ++g_terrain.otherProgram;
                return;
            }
            gen::CGxShader* ours = draw::programs::TerrainLightsVertex(static_cast<uint32_t>(index) & 63u);
            if (!ours) {
                ++g_terrain.refused;
                if (!g_terrainRefusedTold) {
                    g_terrainRefusedTold = true;
                    wxl::Log::Warn("map lights terrain: TerrainLightsVertex:{} not made: the terrain keeps the client's program and "
                                   "its 3 lights", index & 63);
                }
                return;
            }
            // The ground's box: the chunks' heights (not the render chunk's sphere +0x24, whose box's top the doodads raise).
            const uint64_t t0 = Ticks();
            // MapLightTerrainKeep: the ground and the lights reaching it are the chunk's and the map's alone (its heights, the
            // lights made: nothing of the frame), so those kept for the chunks' square are given; one in kCheckEvery given is
            // worked out again and compared. A chunk reached by more lights than the program reads is never kept: its weakest
            // are left out by the frame's colours (InBox).
            float square[4];
            const bool keepable = g_options.terrainKeep && pool->keepable && g_generation != 0 && GroundSquare(renderChunk, square);
            const KeptGround* kept = keepable ? g_grounds.Find(square, g_generation, g_frame) : nullptr;
            const bool given = kept && (++g_groundGiven % kCheckEvery) != 0;
            Box box;
            const bool ground = given || GroundBox(renderChunk, box);
            if (given)
                box = {{square[0], square[1], kept->low}, {square[2], square[3], kept->high}};
            if (!ground) {
                const float* sphere = reinterpret_cast<const float*>(static_cast<const uint8_t*>(renderChunk) + 0x24);
                box = {{sphere[0] - sphere[3], sphere[1] - sphere[3], sphere[2] - sphere[3]},
                       {sphere[0] + sphere[3], sphere[1] + sphere[3], sphere[2] + sphere[3]}};
                ++g_terrain.noHeights;
            } else {
                const float sphereTop = reinterpret_cast<const float*>(static_cast<const uint8_t*>(renderChunk) + 0x24)[2] +
                                        reinterpret_cast<const float*>(static_cast<const uint8_t*>(renderChunk) + 0x24)[3];
                g_terrain.raised += sphereTop > box.t.z + 0.5f * (box.t.x - box.b.x) + 30.0f ? 1 : 0;
            }
            static std::vector<Pick> picks;
            const SceneLight* first = pool->lights.get();
            const uint64_t t1 = Ticks();
            uint32_t reached = 0, count = 0;
            if (given) {
                reached = count = kept->count;
                ++g_cost.groundGiven;
            } else {
                reached = InBox(*pool, box, picks, kTerrainMaxLights);
                count = static_cast<uint32_t>(std::min<size_t>(picks.size(), kTerrainMaxLights));
                if (keepable && ground && reached <= kTerrainMaxLights) {
                    KeptGround now;
                    now.low = box.b.z, now.high = box.t.z;
                    now.count = static_cast<uint16_t>(count);
                    for (uint32_t k = 0; k < count; ++k)
                        now.light[k] = static_cast<uint16_t>(static_cast<const SceneLight*>(picks[k].light) - first);
                    const bool same = kept && *kept == now;
                    if (kept) {
                        ++g_cost.groundChecked;
                        g_cost.groundDiffering += same ? 0 : 1;
                    } else
                        ++g_cost.groundMade;
                    if (!same)
                        g_grounds.Store(square, g_generation, g_frame) = now;
                } else {
                    g_cost.groundPast += keepable && ground ? 1 : 0;
                    if (kept) { // a kept ground whose chunk has no ground any more, or more lights: never on one map's lights
                        ++g_cost.groundChecked;
                        ++g_cost.groundDiffering;
                    }
                }
            }
            const uint64_t t2 = Ticks();
            g_terrain.truncated += reached > kTerrainMaxLights ? 1 : 0;
            static float rows[(1 + 4 * kTerrainMaxLights) * 4];
            rows[0] = static_cast<float>(count), rows[1] = rows[2] = rows[3] = 0.0f;
            const Vec3 camera = Camera();
            for (uint32_t k = 0; k < count; ++k) {
                const size_t i = given ? kept->light[k] : static_cast<size_t>(static_cast<const SceneLight*>(picks[k].light) - first);
                const SceneLight& l = first[i];
                LightRows(rows + 4 + 16 * k, l.position, camera, pool->ends[i], l.colour, {l.constant, l.linear, l.quadratic},
                          pool->spot[i] ? &pool->cones[i] : nullptr);
            }
            draw::gx::Rows(gen::GxSh_Vertex, kTerrainCountRow, rows, 1 + 4 * count);
            draw::gx::Bind(gen::GxRs_VertexShader, ours);
            const uint64_t t3 = Ticks();
            g_terrain.groundTicks += t1 - t0, g_terrain.inBoxTicks += t2 - t1, g_terrain.rowsTicks += t3 - t2;
            g_terrain.worst = std::max<uint64_t>(g_terrain.worst, t3 - t0);
            ++g_terrain.chunks;
            g_terrain.lights += count;
            g_terrain.maxLights = std::max<uint64_t>(g_terrain.maxLights, reached);
        }

        // The kinds' marks: a model's lights are chosen inside CM2Model::SetupLighting, a group's inside
        // CWorldScene::RenderMapObjDefGroups (its loop calls SelectLights once a group).
        using SetupLightingFn = void(__fastcall*)(void* model, void* edx);
        void __fastcall SetupLighting(void* model, void* edx);
        wxl::Hook<SetupLightingFn> g_setupLighting;
        void __fastcall SetupLighting(void* model, void* edx)
        {
            ++g_modelDepth;
            g_setupLighting(model, edx);
            --g_modelDepth;
        }

        using RenderGroupsFn = void(__cdecl*)();
        void __cdecl RenderGroups();
        wxl::Hook<RenderGroupsFn> g_renderGroups;
        void __cdecl RenderGroups()
        {
            ++g_groupDepth;
            g_renderGroups();
            --g_groupDepth;
        }

        using SetVertexShaderFn = void(__cdecl*)(void* renderChunk, int32_t layerCount, int32_t a3);
        void __cdecl SetVertexShader(void* renderChunk, int32_t layerCount, int32_t a3);
        wxl::Hook<SetVertexShaderFn> g_setVertexShader;

        /// CMapRenderChunk::SetVertexShader: the lights SelectLights gives inside are a terrain chunk's (the probe's kind),
        /// then the program ours.
        void __cdecl SetVertexShader(void* renderChunk, int32_t layerCount, int32_t a3)
        {
            ++g_terrainDepth;
            g_setVertexShader(renderChunk, layerCount, a3);
            --g_terrainDepth;
            TerrainProgram(renderChunk);
        }
    }

    void Install()
    {
        g_hooked = g_select.Attach("CM2Scene::SelectLights (map lights)", off::CM2Scene::SelectLights, &SelectLights);
        if (!g_hooked)
            wxl::Log::Warn("map lights: CM2Scene::SelectLights not hooked: no map lights");
        if (!g_setVertexShader.Attach("CMapRenderChunk::SetVertexShader (map lights)", off::CMapRenderChunk::SetVertexShader,
                                      &SetVertexShader))
            wxl::Log::Warn("map lights: CMapRenderChunk::SetVertexShader not hooked: the terrain keeps the client's program "
                           "and the probe cannot tell its chunks");
        wxl::Log::Info("map lights: service wxl.maplight v{} {}", WXL_MAPLIGHT_API_VERSION,
                       wxl::Publish<MapLight>(&g_api) ? "published" : "not published");
        if (!g_setupLighting.Attach("CM2Model::SetupLighting (map lights kind)", off::CM2Model::SetupLighting, &SetupLighting))
            wxl::Log::Warn("map lights: CM2Model::SetupLighting not hooked: models told by the stack only");
        if (!g_renderGroups.Attach("CWorldScene::RenderMapObjDefGroups (map lights kind)", off::CWorldScene::RenderMapObjDefGroups,
                                   &RenderGroups))
            wxl::Log::Warn("map lights: CWorldScene::RenderMapObjDefGroups not hooked: groups told by the stack only");
    }

    float ColourScale() { return g_options.on ? Scale() : 0.0f; }

    bool Spots() { return true; }

    uint32_t NearestWorldLamps(const float camera[3], float maxDist, WorldLampRows* out, uint32_t maxCount)
    {
        const Pool* pool = g_active;
        if (!pool || !g_options.on || !camera || !out || !maxCount || !(maxDist > 0.0f))
            return 0;

        const Vec3 eye{camera[0], camera[1], camera[2]};
        const Vec3 zero{0.0f, 0.0f, 0.0f};
        const Box box{{eye.x - maxDist, eye.y - maxDist, eye.z - maxDist},
                      {eye.x + maxDist, eye.y + maxDist, eye.z + maxDist}};

        static std::vector<Pick> picks;
        picks.clear();
        pool->reach.Query(eye, maxDist, [&](uint32_t i) {
            const SceneLight& l = pool->lights[i];
            if (Brightness(l.colour) <= kDark)
                return;
            if (ReachesBox(l.position, pool->ends[i], box))
                picks.push_back({&pool->lights[i], 0.0f, Distance2(l.position, eye)});
        });

        if (picks.size() > maxCount) {
            std::partial_sort(picks.begin(), picks.begin() + maxCount, picks.end(),
                              [](const Pick& a, const Pick& b) { return a.distance2 < b.distance2; });
            picks.resize(maxCount);
        }

        for (size_t k = 0; k < picks.size(); ++k) {
            const SceneLight& l = *static_cast<const SceneLight*>(picks[k].light);
            const size_t i = static_cast<size_t>(&l - pool->lights.get());
            LightRows(reinterpret_cast<float*>(out[k].rows), l.position, zero, pool->ends[i], l.colour,
                      {l.constant, l.linear, l.quadratic}, pool->spot[i] ? &pool->cones[i] : nullptr);
        }
        return static_cast<uint32_t>(picks.size());
    }

    namespace
    {
        constexpr uint32_t kMaxSharedLights = 128u;
        constexpr float kSharedLightRange = 220.0f;
        uint32_t g_sharedHostFrame = ~0u;
        uint32_t g_sharedWorldFrame = ~0u;
        bool g_sharedOk = false;
        bool g_sharedTold = false;
        uint32_t g_sharedRefusal = WXL_GXNATIVE_OK;

        uint32_t GatherNativeLights(const Vec3& eye, WXL_GxNativeLight* out, uint32_t maxCount)
        {
            const Pool* pool = g_active;
            if (!pool || !g_options.on || !out || !maxCount)
                return 0;
            const Box box{{eye.x - kSharedLightRange, eye.y - kSharedLightRange, eye.z - kSharedLightRange},
                          {eye.x + kSharedLightRange, eye.y + kSharedLightRange, eye.z + kSharedLightRange}};

            static std::vector<Pick> picks;
            picks.clear();
            pool->reach.Query(eye, kSharedLightRange, [&](uint32_t i) {
                const SceneLight& l = pool->lights[i];
                if (Brightness(l.colour) <= kDark)
                    return;
                if (ReachesBox(l.position, pool->ends[i], box))
                    picks.push_back({&pool->lights[i], 0.0f, Distance2(l.position, eye)});
            });

            if (picks.size() > maxCount) {
                std::partial_sort(picks.begin(), picks.begin() + maxCount, picks.end(),
                                  [](const Pick& a, const Pick& b) { return a.distance2 < b.distance2; });
                picks.resize(maxCount);
            } else {
                std::sort(picks.begin(), picks.end(),
                          [](const Pick& a, const Pick& b) { return a.distance2 < b.distance2; });
            }

            for (size_t k = 0; k < picks.size(); ++k) {
                const SceneLight& l = *static_cast<const SceneLight*>(picks[k].light);
                const size_t i = static_cast<size_t>(&l - pool->lights.get());
                out[k] = PackNativeLight(l.position, pool->ends[i], l.colour,
                                         {l.constant, l.linear, l.quadratic}, pool->spot[i] ? &pool->cones[i] : nullptr);
            }
            return static_cast<uint32_t>(picks.size());
        }

        bool PushSharedLights(const GxNative& gx)
        {
            if (!gx.Available() || gx.ApiVersion() < 4)
                return false;
            const WXL_GxNativeFrame nf = gx.Frame();
            if (!nf.inFrame)
                return false;
            if (g_sharedHostFrame == nf.frame && g_sharedWorldFrame == g_frame)
                return g_sharedOk;

            const WXL_GxNativeScene sc = gx.Scene();
            const Vec3 eye = sc.world ? Vec3{sc.camera[0], sc.camera[1], sc.camera[2]} : Camera();
            WXL_GxNativeLight packed[kMaxSharedLights];
            const uint32_t count = GatherNativeLights(eye, packed, kMaxSharedLights);
            const uint32_t res = gx.SetSceneLights(count ? packed : nullptr, count);
            g_sharedHostFrame = nf.frame;
            g_sharedWorldFrame = g_frame;
            g_sharedOk = (res == WXL_GXNATIVE_OK);
            if (!g_sharedOk) {
                if (res != g_sharedRefusal) {
                    g_sharedRefusal = res;
                    wxl::Log::Warn("map lights (native v4): SetSceneLights refused ({}): {}; falling back to per-pass params",
                                   res, gx.LastError());
                }
            } else {
                g_sharedRefusal = WXL_GXNATIVE_OK;
                if (!g_sharedTold && count > 0u) {
                    g_sharedTold = true;
                    wxl::Log::Info("map lights (native v4): shared per-frame SetSceneLights active ({} lights uploaded, up to {}; "
                                   "water_shade & vfog_integrate read NativeFrame::lights BDA directly)",
                                   count, kMaxSharedLights);
                }
            }
            return g_sharedOk;
        }
    }

    void UploadSharedLights()
    {
        static const wxl::Service<GxNative> native;
        const GxNative* gx = native.Get();
        if (gx)
            PushSharedLights(*gx);
    }

    bool SharedLightsActive(const GxNative& gx)
    {
        return PushSharedLights(gx);
    }

    void Configure(const Options& options)
    {
        const bool told = g_configured && options.probe == g_options.probe;
        if (g_configured && options.terrainSkipChoice != g_options.terrainSkipChoice)
            wxl::Log::Info("map lights terrain: MapLightTerrainSkipChoice {} -> {} (a chunk's 4 lights {})", g_options.terrainSkipChoice ? "on" : "off",
                           options.terrainSkipChoice ? "on" : "off",
                           options.terrainSkipChoice ? "not chosen among the map lights: TerrainLightsVertex reads every one reaching it"
                                                     : "chosen among the map lights, as for the other draws");
        if (!g_configured || options.cost != g_options.cost || options.choiceKeep != g_options.choiceKeep ||
            options.terrainKeep != g_options.terrainKeep)
            wxl::Log::Info("map lights cost: MapLightCost {} (the map lights' processor time by part, a line a minute{}); "
                           "MapLightChoiceKeep {} (a draw's map lights {}); MapLightTerrainKeep {} (a chunk's ground box and the "
                           "lights reaching it {})",
                           options.cost ? "on" : "off",
                           options.cost && !options.choiceKeep ? ", and what keeping the draws' choices would do" : "",
                           options.choiceKeep ? "on" : "off",
                           options.choiceKeep ? "chosen once for its sphere and given again while the lights made and their scale "
                                                "stay, when no client light is left in the draw; one kept choice in 256 chosen "
                                                "again and compared"
                                              : "chosen again at each draw",
                           options.terrainKeep ? "on" : "off",
                           options.terrainKeep ? "kept for its square, one in 256 worked out again and compared; the rows still "
                                                 "written each draw, with the frame's camera and colours"
                                               : "worked out at each draw");
        g_scaleKnown = false;
        g_configured = true;
        g_options = options;
        if (!told)
            wxl::Log::Info("map lights: a draw's lights chosen by what each gives the draw, every map light reaching it offered; the "
                           "client's model lights left out of the world's draws on a map with map lights; probe {} (MapLightProbe); "
                           "terrain lit by every map light reaching a chunk, up to 32 (TerrainLightsVertex)",
                           options.probe ? "on" : "off");
        if (!options.probe)
            ForgetDraws();
    }

    void Update()
    {
        if (!g_hooked)
            return;
        if (!stock::MapActive())
        {
            if (g_map.loaded)
            {
                TellMap();
                g_active = nullptr;
                g_map = Map{};
            }
            return;
        }
        const char* name = stock::MapName();
        if (!g_map.loaded || g_map.name != name)
            LoadMap(name);
        else if (g_rebuild)
            Build();
        ++g_frame;
        ++g_cost.frames;
        if (g_options.on && g_active) {
            const uint64_t start = g_options.cost ? __rdtsc() : 0;
            if (Colours(*g_active))
                ++g_cost.colourFrames;
            if (g_options.cost)
                g_cost.colours += __rdtsc() - start;
        }
        TellMinute();
        TellTerrainMinute();
    }

    void Leave()
    {
        TellMap();
        g_map.told = false; // the same map entered again is told again when left
        g_mapCount = {};
        g_sharedHostFrame = ~0u;
        g_sharedWorldFrame = ~0u;
        g_sharedOk = false;
    }

    void Stop()
    {
        g_active = nullptr;
        g_sharedHostFrame = ~0u;
        g_sharedWorldFrame = ~0u;
        g_sharedOk = false;
    }
}
