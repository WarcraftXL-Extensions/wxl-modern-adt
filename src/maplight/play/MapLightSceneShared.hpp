// SPDX-License-Identifier: GPL-3.0-or-later
// What the files of the map lights' scene side (src/maplight/play) share: the client's light and lighting layouts, a map's made
// lights and the minute's counts. MapLightScene.hpp is the public side.

#pragma once

#include "maplight/play/MapLightScene.hpp"
#include "maplight/MapLights.hpp"
#include "maplight/Kept.hpp"
#include "api/MapLight.hpp"

#include "wxl/Hook.hpp"
#include "wxl/offsets/CM2Lighting.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/DayNight.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/free/S.hpp"

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace wxl_modern_adt::maplight
{
    namespace detail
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

        inline constexpr uint32_t kPoint = 1;
        inline constexpr size_t kSceneFrameStamp = 0x14; // CM2Scene::m_frameStamp (cmp at 0x0081E545)
        inline constexpr size_t kSceneLightGrid = 0x24;  // CM2Scene::m_lightGrid (0x0081E526)
        inline constexpr size_t kDayProgression = 0x04; // DayNight::DNInfo::m_dayProgression
        /// A client light whose colour is under this on every channel adds nothing a vertex shows (8 bits a channel).
        inline constexpr float kDark = 0.5f / 255.0f;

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
        extern wxl::Hook<stock::SelectFn> g_select;

        extern Options g_options;
        extern bool g_rebuild;
        extern uint32_t g_generation; ///< wxl.maplight: raised at each Build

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
        extern Pool* g_active; ///< the lights the draws are given; null: none

        struct Map
        {
            bool loaded = false;
            std::string name;
            File file;
            bool hasFile = false;
            uint32_t skipped[static_cast<size_t>(Skip::Count)] = {};
            uint32_t animated = 0;
            bool told = false;
        };
        extern Map g_map;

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
        inline constexpr const char* kKindName[] = {"model", "map object group", "terrain chunk", "ground clutter", "liquid", "other"};

        inline constexpr size_t kKinds = static_cast<size_t>(Kind::Count);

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
        };
        extern Count g_count, g_mapCount;
        extern uint64_t g_choiceSkipped;   ///< the minute's chunks whose 4 lights were not chosen (MapLightTerrainSkipChoice)

        extern uint32_t g_frame; ///< world frames (Update): when a kept answer was last used
        /// What a kept choice depends on beside its sphere: the map's lights made and their scale (never 0).
        extern uint32_t g_choiceStamp;
        extern ChoiceTable g_choices;
        extern GroundTable g_grounds;
        /// One kept answer in this many given is worked out again and compared (the log counts those differing). A chosen value:
        /// often enough to tell within a minute, 0.4% of the work the keeping saves.
        inline constexpr uint32_t kCheckEvery = 256;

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
        };
        extern Cost g_cost;

        /// wxl.maplight's minute: calls, lights given, calls with more reaching than asked; their processor time (ticks of
        /// QueryPerformanceCounter) and the worst call's.
        struct Served
        {
            uint64_t calls = 0, lights = 0, truncated = 0, ticks = 0, worst = 0;
        };
        extern Served g_served;

        /// The terrain programs' minute: chunks drawn by ours and their lights, chunks left to the client's and why.
        struct TerrainCount
        {
            uint64_t chunks = 0, lights = 0, maxLights = 0, truncated = 0;
            uint64_t noLights = 0, otherProgram = 0, refused = 0;
            uint64_t raised = 0, noHeights = 0; ///< spheres raised far above the ground's box; chunks without heights
            /// Processor time (QueryPerformanceCounter ticks) of a chunk drawn by ours: its ground box, its lights (InBox),
            /// their rows and the program's binding; the worst chunk's in all.
            uint64_t groundTicks = 0, inBoxTicks = 0, rowsTicks = 0, worst = 0;
        };
        extern TerrainCount g_terrain;

        /// The client model lights in the cells the client reads for a draw, read before it does (it unlinks the stale
        /// ones): the same loops as 0x0081E431-0x0081E56B, wrapped by & 63.
        struct ModelLights
        {
            uint32_t fresh = 0, stale = 0;
            uint64_t sign = 0; ///< the fresh ones whatever their order (SetPosition relinks them each frame)
        };

        /// Cleared by Configure: ScaleNow works the scale out again.
        extern bool g_scaleKnown;
        /// wxl.maplight's ColourStamp: raised by each frame whose colours differ from the frame before's (another scale,
        /// other lights, the flicker).
        extern uint32_t g_colourStamp;

        /// The shared lights uploaded for the frame (wxl.gxnative v4), forgotten when the world is left.
        extern uint32_t g_sharedHostFrame;
        extern uint32_t g_sharedWorldFrame;
        extern bool g_sharedOk;

        /// wxl.maplight's table, published at Install.
        extern WXL_MapLightApi g_api;

        void NextChoiceStamp();
        /// The probe's draws forgotten (their lights' pointers are the map's).
        void ForgetDraws();
        /// The map's lights made from its file, or found made already with the same rule.
        void Build();
        void TellMap();
        /// The map the client loaded: its _lgt.wdt read (World\Maps\<name>\<name>_lgt.wdt, as CMap::Load names the WDT).
        void LoadMap(const char* name);
        /// The intensity times the day: what every map light's colour is multiplied by.
        float Scale();
        /// Scale() for the draws' choices, worked out again only when the day's progression or the settings changed.
        float ScaleNow();
        /// The lights' colour for the frame; whether it wrote them.
        bool Colours(Pool& pool);
        void TellMinute();
        void TellTerrainMinute();
        ModelLights ReadModelLights(const void* scene, const Lighting* lighting);
        void Probe(const void* scene, Kind kind, const Lighting* lighting, const Pool& pool, const ModelLights& models);
        /// The lights of `pool` whose reach touches `box` into `picks` (the most each gives the box first when more than
        /// `max`: Score over the box's sphere, as MapLightSelect); the count reaching.
        uint32_t InBox(const Pool& pool, const Box& box, std::vector<Pick>& picks, uint32_t max);
        /// After the client's CMapRenderChunk::SetVertexShader: the terrain's program with every map light reaching the chunk.
        void TerrainProgram(const void* renderChunk);

        inline bool Dark(const SceneLight* light)
        {
            return light->colour.x < kDark && light->colour.y < kDark && light->colour.z < kDark;
        }

        /// A light of a CM2Model (CM2Light::Initialize gives it the model's scene); the map's lights have none.
        inline bool IsModelLight(const SceneLight* light) { return light->scene != nullptr; }

        inline float Distance2(const Vec3& a, const Vec3& b)
        {
            const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
            return dx * dx + dy * dy + dz * dz;
        }

        /// CWorldScene's camera position (0x00CD8F5C, read by CMapRenderChunk::RenderSetup at 0x007D0585).
        inline Vec3 Camera() { return *reinterpret_cast<const Vec3*>(off::CWorldScene::s_camPos); }

        inline uint64_t Ticks()
        {
            LARGE_INTEGER t;
            QueryPerformanceCounter(&t);
            return static_cast<uint64_t>(t.QuadPart);
        }
        /// Microseconds in `ticks`.
        inline double Micros(uint64_t ticks)
        {
            static const double perTick = [] {
                LARGE_INTEGER hz;
                QueryPerformanceFrequency(&hz);
                return 1.0e6 / static_cast<double>(hz.QuadPart);
            }();
            return static_cast<double>(ticks) * perTick;
        }

        // The kinds' marks: a model's lights are chosen inside CM2Model::SetupLighting, a group's inside
        // CWorldScene::RenderMapObjDefGroups (its loop calls SelectLights once a group).
        using SetupLightingFn = void(__fastcall*)(void* model, void* edx);
        void __fastcall SetupLighting(void* model, void* edx);
        extern wxl::Hook<SetupLightingFn> g_setupLighting;

        using RenderGroupsFn = void(__cdecl*)();
        void __cdecl RenderGroups();
        extern wxl::Hook<RenderGroupsFn> g_renderGroups;

        using SetVertexShaderFn = void(__cdecl*)(void* renderChunk, int32_t layerCount, int32_t a3);
        void __cdecl SetVertexShader(void* renderChunk, int32_t layerCount, int32_t a3);
        extern wxl::Hook<SetVertexShaderFn> g_setVertexShader;
    }
}
