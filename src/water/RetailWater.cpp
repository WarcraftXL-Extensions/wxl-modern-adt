// SPDX-License-Identifier: GPL-3.0-or-later
// The retail water drawn by the client's water materials with the extension's programs (see RetailWater.hpp).
//
// The device is a pure device: nothing is read back from it. The client's own states, textures and rows go through its
// device (CGxDevice), whose cache stays true: the programs are the globals the client's Draw binds through RsSet, our rows
// go through its shader constant rows. The two textures of the scene are bound on samplers the client's water does not
// use (12 and 13) straight on the Direct3D device (water/WaterDevice), then given back as the client's cache holds them:
// the texture it sent, its cached sampler states marked unknown. No state block (BeginStateBlock writes the device's vtable
// back whole, taking the core's Reset and Present detours out).

#include "water/RetailWater.hpp"

#include "api/GxNative.hpp"
#include "bind/Liquids.hpp"
#include "draw/ClientTexture.hpp"
#include "draw/Gx.hpp"
#include "draw/OwnPrograms.hpp"
#include "draw/PassClock.hpp"
#include "draw/Programs.hpp"
#include "fog/RetailFog.hpp"
#include "gen/Types.gen.hpp"
#include "maplight/play/MapLightScene.hpp"
#include "water/NativeWater.hpp"
#include "water/WaterDevice.hpp"
#include "water/WaterModel.hpp"

#include "wxl/Db2.hpp"
#include "wxl/Hook.hpp"
#include "wxl/Light.hpp"
#include "wxl/Log.hpp"
#include "wxl/Scene.hpp"
#include "wxl/db2/LiquidObject.h"
#include "wxl/db2/LiquidType.h"
#include "wxl/offsets/DayNight.hpp"
#include "wxl/offsets/Liquid.hpp"
#include "wxl/offsets/free/S.hpp"
#include "wxl/offsets/free/T.hpp"
#include "water/Bc5Blp.hpp"

#include <d3d9.h>
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

namespace wxl_modern_adt::water
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace off = ::wxl::offsets;

        constexpr DWORD kColourSlot = 12, kDepthSlot = 13;
        constexpr uint32_t kFirstRow = 8, kRows = 14;

        using DrawFn = void(__fastcall*)(void* self, void* edx, void* env, void* geom, void* anim, void* camera, void* world,
                                         void* sphere, Liquid::CMaterialSettings* settings);

        void __fastcall DrawSpec(void* self, void* edx, void* env, void* geom, void* anim, void* camera, void* world, void* sphere,
                                 Liquid::CMaterialSettings* settings);
        void __fastcall DrawNoSpec(void* self, void* edx, void* env, void* geom, void* anim, void* camera, void* world, void* sphere,
                                   Liquid::CMaterialSettings* settings);
        void __fastcall DrawMagma(void* self, void* edx, void* env, void* geom, void* anim, void* camera, void* world, void* sphere,
                                  Liquid::CMaterialSettings* settings);
        wxl::Hook<DrawFn> g_drawSpec, g_drawNoSpec, g_drawMagma;
        bool g_installed = false;

        bool g_on = true;
        bool g_nativeOn = true;
        bool g_nativePassArmed = false;
        bool g_nativeDepthOnly = false;
        bool g_nativeNoiseSent = false;
        bool g_nativeTold = false;
        uint32_t g_nativeLastHostFrame = 0;
        uint32_t g_nativeDrawsThisFrame = 0;
        uint32_t g_nativeOceanCount = 0;
        double g_nativeOceanZSum = 0.0;
        uint32_t g_nativeLastRefusal = 0;
        native::FrameData g_nativeFrame{};

        struct NativeWaterMinute
        {
            uint64_t frames = 0;
            uint64_t shaded = 0;
            uint64_t draws = 0;
            uint64_t refused = 0;
            std::string why;
        } g_nativeMinute;
        draw::MinuteGate g_nativeGate;

        constexpr uintptr_t kDnInfo = off::DayNight::g_dnInfo;
        constexpr uintptr_t kLight0Dir = 0x170;

        GxNative* NativeNow()
        {
            static const wxl::Service<GxNative> native;
            return native.Get();
        }

        double QpcSeconds()
        {
            static LARGE_INTEGER freq{}, start{};
            LARGE_INTEGER now;
            if (!freq.QuadPart) {
                QueryPerformanceFrequency(&freq);
                QueryPerformanceCounter(&start);
            }
            QueryPerformanceCounter(&now);
            return static_cast<double>(now.QuadPart - start.QuadPart) / static_cast<double>(freq.QuadPart);
        }

        uint32_t SubmitNativePass(GxNative& gx, const native::PassDesc& desc, const void* params, uint32_t paramBytes)
        {
            WXL_GxNativePass pass = GxNative::Make(desc.name, desc.hasParams ? params : nullptr, desc.hasParams ? paramBytes : 0u);
            pass.flags = desc.flags;
            std::memcpy(pass.rect, desc.rect, sizeof pass.rect);
            pass.inputCount = desc.inputCount;
            pass.inputs = desc.inputCount ? desc.inputs : nullptr;
            return gx.Pass(pass);
        }

        void TellNativeMinute()
        {
            const NativeWaterMinute m = g_nativeMinute;
            g_nativeMinute = {};
            if (!m.frames && !m.shaded && !m.refused)
                return;
            wxl::Log::Info("retail water (native): last minute: {} frames, {} shaded ({} water draws), {} refused{}",
                           m.frames, m.shaded, m.draws, m.refused, m.why.empty() ? std::string() : " (" + m.why + ")");
        }
        /// The reflected ray's march (not retail: steps growing to 128 yards against the scene's depth). Fixed at 10, the
        /// value installed and judged in play (formerly RetailWaterReflectionSteps).
        constexpr int kReflectionSteps = 10;
        bool g_reflectionsTold = false;
        /// The foam's tile in yards of the world. Not confirmed: procwater's vertex program makes the foam's coordinates 228 times
        /// layer A's (000.asm), whose unit (retail's v2, built by the CPU) the programs do not hold; read as liquid cells that
        /// tiles the foam every 0.6 yard, a grid. 4 yards is what looked right in game (one tile of waterchop7bw).
        constexpr float kFoamTileYards = 4.0f;
        /// The waves' scroll speed, scaled down. Not confirmed: the speeds are LiquidType.Float[2] and [8] (1 and 0.5 on water) read
        /// as yards a second over the waves' cells / 32 (retail's CPU integrates them into cb1[33].y/.z, not in the
        /// programs); at full speed, then at half, the waves ran too fast in game: 0.256 was picked by eye.
        constexpr float kWaveSpeedScale = 0.256f;
        /// The waves of water without a current (its LiquidObject's FlowSpeed 0: puddles, slow water) keep this share of their
        /// scroll. Not confirmed: neither program has a motion of its own past the two layers' opposed scrolls (procwater vertex
        /// cb1[33].y/.z, the foam's wobble by cb1[33].x; procwaterabove's pixel program reads no time), and still water in
        /// retail barely moves; 0.064 was picked by eye in game (0.25 moved far too much). The foam's own wobble (its time,
        /// cb1[33].x) is slowed as much.
        constexpr float kStillWaterWaves = 0.064f;
        IDirect3DDevice9* g_device = nullptr;

        /// The BC5 normal maps (BLP2 pixel format 11) the client cannot make, made here in the managed pool (kept across a Reset), by
        /// name: mode 1, as ATI2 when the GPU makes it, else decoded to 8 bits a channel (2 would always decode). The value installed
        /// (formerly RetailWaterNativeNormals).
        constexpr int g_nativeMode = 1;
        int g_ati2 = -1;   // -1 not asked yet
        /// ATI2's channels as the GPU reads them: BC5's first block (X) comes back in green, its second (Y) in red (proved by the
        /// device test, tests/WaterDeviceTest.cpp: a block of X 255, Y 0 drawn as (0, 255)); decoded textures keep X in red.
        constexpr bool kAti2Swapped = true;
        struct NativeNormal
        {
            std::string name;
            IDirect3DTexture9* texture = nullptr;
            int mode = -1;   // the mode it was made in
        };
        std::vector<NativeNormal> g_natives;
        uint32_t g_madeAti2 = 0, g_madeDecoded = 0, g_notBc5 = 0, g_refused = 0;
        IDirect3DTexture9* g_copy = nullptr;
        UINT g_copyW = 0, g_copyH = 0;
        D3DFORMAT g_copyFormat = D3DFMT_UNKNOWN;
        uint32_t g_copyFrame = 0;
        int g_copyPass = -1;
        bool g_copyDone = false;
        /// The liquid pass the client is in (OnLiquidRender's): 0 its opaque list, before the models; 1 its transparent
        /// list, after the opaque models (CGWorldFrame::OnWorldRender 0x004F8EA0: CM2Scene::Draw(0), then 0x00790A80).
        int g_pass = -1;

        /// The water pass's minute (the scene's colour is copied at each liquid pass, water or not), told once a minute
        /// ("retail water: last minute"): the copies' processor time (the GPU's own copy is not
        /// measured: StretchRect is queued), whether a retail draw read each copy, and the liquid Draws we follow (the whole
        /// detour: our rows and states, and the client's Draw below).
        struct WaterMinute
        {
            uint64_t frames = 0;
            draw::PassClock copies;          ///< CopyTarget, by liquid pass
            uint64_t copiesUsed = 0;         ///< copies a retail draw read
            draw::PassClock retail, client;  ///< water and surface Draws drawn by our programs / passed to the client's
        } g_waterMinute;
        draw::MinuteGate g_waterGate;
        bool g_copyUsed = false;             ///< the current copy was read by a retail draw

        /// Each reason the client's water draws instead, told once (until the setting changes).
        enum Reason : uint32_t
        {
            kNoScene, kSceneOff, kNoCopy, kCopyFailed, kSizes, kPrograms, kNoLight, kSlots, kNormalMap, kSurfaceTextures, kReasons
        };
        bool g_told[kReasons] = {};
        void Tell(Reason reason, const char* why)
        {
            if (g_told[reason])
                return;
            g_told[reason] = true;
            wxl::Log::Warn("retail water: the client's water draws: {}", why);
        }

        template <class T>
        void Release(T*& p)
        {
            if (p)
                p->Release();
            p = nullptr;
        }

        wxl::Scene* SceneNow()
        {
            static const wxl::Service<wxl::Scene> scene;
            return scene.Get();
        }

        // --- Liquid types: the settings the client's Draw gets, back to their type, and the type's numbers ---

        /// The retail LiquidType.db2, through wxl.db2's typed table, for the curve (Coefficient) the client's table has no
        /// column for.
        struct RetailTypes
        {
            bool tried = false;
            const WXL_Db2LiquidTypeApi* api = nullptr;
            char error[160] = {};
        } g_types;

        void LoadRetailTypes()
        {
            if (g_types.tried)
                return;
            g_types.tried = true;
            static const wxl::Service<wxl::Db2> db2;
            const wxl::Db2* service = db2.Get();
            if (!service) {
                std::strcpy(g_types.error, "wxl.db2 is not published");
                return;
            }
            const WXL_Db2LiquidTypeApi* api = service->Get<WXL_Db2LiquidTypeApi>();
            if (!api || !api->Find)
                std::strcpy(g_types.error, "wxl.db2 has no LiquidType table");
            else if (api->Status() <= 0)
                std::strcpy(g_types.error, "LiquidType.db2 is absent or does not match its declaration");
            else
                g_types.api = api;
        }

        /// LiquidObject.db2 through wxl.db2 (FlowDirection, FlowSpeed), for the flow an instance's LiquidObject gives its water.
        struct RetailObjects
        {
            bool tried = false;
            const WXL_Db2LiquidObjectApi* api = nullptr;
            char error[160] = {};
        } g_objectsTable;

        void LoadRetailObjects()
        {
            if (g_objectsTable.tried)
                return;
            g_objectsTable.tried = true;
            static const wxl::Service<wxl::Db2> db2;
            const wxl::Db2* service = db2.Get();
            if (!service) {
                std::strcpy(g_objectsTable.error, "wxl.db2 is not published");
                return;
            }
            const WXL_Db2LiquidObjectApi* api = service->Get<WXL_Db2LiquidObjectApi>();
            if (!api || !api->Find)
                std::strcpy(g_objectsTable.error, "wxl.db2 has no LiquidObject table");
            else if (api->Status() <= 0)
                std::strcpy(g_objectsTable.error, "LiquidObject.db2 is absent or does not match its declaration");
            else
                g_objectsTable.api = api;
        }

        float FloatOf(uint32_t bits)
        {
            float f;
            std::memcpy(&f, &bits, sizeof f);
            return f;
        }

        /// What a type's water reads, found once a settings record and told at its first draw.
        struct TypeInfo
        {
            const Liquid::CMaterialSettings* settings = nullptr;
            uint32_t type = 0;
            const char* name = "";
            float coefficient[4] = {0.0f, 1.0f, 0.0f, 0.0f};   // identity when the retail row is not there
            bool coefficientRead = false;
            uint32_t retailColor[2] = {};
            float maxDarkenDepth = 0.0f;
            float depthScale = kDefaultDepthScale;
            bool ocean = false;
            bool told = false;
            Waves waves;
            float unplaced[2] = {};      // Float[9], Float[11]
            const char* normalName = "";  // Texture[2]
            void* normalMap = nullptr;    // its HTEXTURE, made once
            bool normalTried = false;
            uint64_t normalAsked = 0;     // GetTickCount64 at the first ask
            bool normalReadyTold = false, normalMissingTold = false;
            const char* foamName = "";    // Texture[3]
            bool foamOwn = false;         // the row's own foam (Texture[3] and Float[7])
            void* foamMap = nullptr;
            bool foamTried = false;
            // The surface liquids (LiquidMaterial 13 procfel, 14 procswamp): the row's numbers and textures.
            int32_t materialId = 0;
            float floats[18] = {};
            const char* textureNames[6] = {"", "", "", "", "", ""};
            char animName[160] = {};      // Texture[5]'s first frame
            void* surfaceMaps[4] = {};
            bool surfaceTried[4] = {};
            bool surfaceTold = false;
            // The flow of the LiquidObject the type's instances name (MH2O), read once the instances are bound.
            uint32_t liquidObject = 0, objectsSeen = 0, seenObject = 0;
            bool flowRead = false, flowTold = false;
            float flowSpeed = 1.0f, flowDirection = 0.0f;
            const char* rowSource = "the client's table (no LiquidType.db2 row)";
        };
        std::vector<TypeInfo> g_infos;

        /// The flow of a type's LiquidObject: FlowSpeed scales the waves' scroll (0: still), FlowDirection turns it. Not confirmed:
        /// the programs only receive the scroll already integrated (procwater vertex cb1[33].y/.z); an instance's
        /// LiquidObject (id at or past 42) is taken to carry its flow. Without a row (the ocean's 42, map objects' water)
        /// the waves keep the row's speeds.
        void ReadFlow(TypeInfo& info)
        {
            const bind::TypeObject seen = bind::LiquidObjectOf(info.type);
            if (seen.object == info.seenObject && info.flowRead)
                return;
            info.seenObject = seen.object;
            info.liquidObject = seen.object;
            info.objectsSeen = seen.distinct;
            info.flowRead = true;
            info.flowTold = false;
            info.flowSpeed = 1.0f;
            info.flowDirection = 0.0f;
            if (!seen.object)
                return;
            LoadRetailObjects();
            if (!g_objectsTable.api)
                return;
            WXL_Db2LiquidObjectRow object{};
            object.structSize = sizeof object;
            if (g_objectsTable.api->Find(seen.object, &object)) {
                info.flowDirection = object.flowDirection;
                info.flowSpeed = object.flowSpeed;
            } else {
                info.liquidObject = 0;   // no row (the ocean's 42): the row's speeds
                info.objectsSeen = seen.distinct;
            }
        }

        void TellFlow(const TypeInfo& info, float speedA, float speedB, float flow)
        {
            wxl::Log::Info("retail water: type {} ({}): LiquidObject {} ({} named by its instances{}), flow speed {:.3g} direction {:.3g}: "
                           "waves scroll {:.3g} and {:.3g} (Float[2] {:.3g}, Float[8] {:.3g}, x {:.3g}{}), foam wobble x {:.3g}, current drift {:.3g} yd/s",
                           info.type, info.name, info.liquidObject, info.objectsSeen,
                           info.liquidObject ? "" : ": none with a LiquidObject.db2 row, the row's speeds", info.flowSpeed,
                           info.flowDirection, speedA, speedB, info.waves.speedA, info.waves.speedB, kWaveSpeedScale,
                           info.liquidObject && info.flowSpeed == 0.0f ? ", x kStillWaterWaves 0.064: still water" : "",
                           info.liquidObject && info.flowSpeed == 0.0f ? kStillWaterWaves : 1.0f, flow);
        }

        /// A type's textures and numbers: the waves, the normal map, the foam, the surface layers.
        void Fill(TypeInfo& info, const float (&floats)[18], const char* const (&textures)[6])
        {
            info.waves = WavesOf(floats);
            info.unplaced[0] = floats[9];
            info.unplaced[1] = floats[11];
            for (int k = 0; k < 6; ++k)
                info.textureNames[k] = textures[k] ? textures[k] : "";
            info.normalName = info.textureNames[2];
            info.foamOwn = info.textureNames[3][0] && floats[7] > 0.0f;
            info.foamName = info.foamOwn ? info.textureNames[3] : "";
            std::memcpy(info.floats, floats, sizeof info.floats);
            if (std::strstr(info.textureNames[5], "%d"))
                std::snprintf(info.animName, sizeof info.animName, info.textureNames[5], 1);
            else
                std::snprintf(info.animName, sizeof info.animName, "%s", info.textureNames[5]);
        }

        TypeInfo& InfoOf(const Liquid::CMaterialSettings* settings)
        {
            for (TypeInfo& info : g_infos)
                if (info.settings == settings)
                    return info;
            TypeInfo info;
            info.settings = settings;
            // The settings bank's array (Liquid::CSettingsBank::s_settings, a TSGrowableArray: count +4, data +8), by type.
            const auto* bank = reinterpret_cast<const uint8_t*>(off::Liquid::CSettingsBank::s_settings);
            const uint32_t count = *reinterpret_cast<const uint32_t*>(bank + 4);
            auto* const* data = *reinterpret_cast<Liquid::CMaterialSettings* const* const*>(bank + 8);
            for (uint32_t t = 0; data && t < count; ++t)
                if (data[t] == settings) {
                    info.type = t;
                    break;
                }
            void* db = *reinterpret_cast<void**>(off::Liquid::s_liquidTypeDB);
            const LiquidTypeRec* row = db ? reinterpret_cast<LiquidTypeRec*(__fastcall*)(void*, void*, int32_t)>(
                                                 (*reinterpret_cast<void* const* const*>(db))[1])(db, nullptr, static_cast<int32_t>(info.type))
                                          : nullptr;
            if (row) {
                info.name = row->m_name ? row->m_name : "";
                info.maxDarkenDepth = row->m_maxDarkenDepth;
                // LiquidType's first column after the textures ("SoundBank" in the client's names): 1 is the ocean.
                // Not confirmed: the 3.3.5 client's types 2 (ocean) and 6 (the ocean of map objects) hold 1 there.
                info.ocean = row->m_soundBank == 1;
                info.materialId = row->m_materialID;
                const char* textures[6];
                for (int k = 0; k < 6; ++k)
                    textures[k] = row->m_texture[k];
                Fill(info, row->m_float, textures);
            }
            info.depthScale = DepthScale(info.maxDarkenDepth);
            LoadRetailTypes();
            if (g_types.api && info.type) {
                WXL_Db2LiquidTypeRow r{};
                r.structSize = sizeof r;
                if (g_types.api->Find(info.type, &r)) {
                    for (uint32_t k = 0; k < 4; ++k)
                        info.coefficient[k] = r.coefficient[k];
                    info.retailColor[0] = r.color[0];
                    info.retailColor[1] = r.color[1];
                    info.coefficientRead = true;
                    // The retail row of the same id wins for the textures and numbers: wxl-db2 keeps the client's own rows of
                    // the ids its file has (water 1, ocean 2, slow water 5, WMO water 13...), which name no normal map and hold
                    // the 3.3.5 client's numbers; the retail program reads the retail row's.
                    float floats[18];
                    for (uint32_t k = 0; k < 18; ++k)
                        floats[k] = r.floats[k];
                    const char* textures[6];
                    bool strings = true;
                    for (uint32_t k = 0; k < 6; ++k)
                        strings = strings && (textures[k] = r.texture[k]) != nullptr;
                    if (strings) {
                        Fill(info, floats, textures);
                        info.rowSource = "LiquidType.db2";
                    } else {
                        info.rowSource = "the client's table (LiquidType.db2's Texture column unreadable)";
                    }
                }
            }
            g_infos.push_back(info);
            return g_infos.back();
        }

        /// The type's normal map (Texture[2]: XTextures\ocean\newoceanbump.blp on the water rows; a normal map by its
        /// content, rg about 0.5 and b 1, as procwater's t5 reads it, 001.asm l.35-43), through the client's own texture
        /// cache, wrapped. Null until it is loaded (the client's water draws meanwhile).
        /// The first asks of each texture told: its handle, its pending read (+0x40) and device texture (+0x44), what
        /// TextureGetGxTex answered, then the ask that finds it loaded.
        void Probe(const char* name, void* handle, CGxTex* tex, bool loaded)
        {
            struct Seen
            {
                void* handle;
                uint32_t asks;
                bool done;
            };
            static std::vector<Seen> seen;
            Seen* entry = nullptr;
            for (Seen& e : seen)
                if (e.handle == handle)
                    entry = &e;
            if (!entry) {
                seen.push_back({handle, 0, false});
                entry = &seen.back();
            }
            ++entry->asks;
            const bool ready = tex && loaded;
            if (entry->done || (entry->asks > 5 && !ready))
                return;
            const auto* bytes = static_cast<const uint8_t*>(handle);
            wxl::Log::Info("retail water: texture {} ask {}: handle {}, +0x40 {}, +0x44 {}, TextureGetGxTex {}, loaded {}", name, entry->asks,
                           handle, *reinterpret_cast<void* const*>(bytes + 0x40), *reinterpret_cast<void* const*>(bytes + 0x44),
                           static_cast<void*>(tex), loaded);
            entry->done = ready;
        }

        /// A texture by name through the client's own cache (made once), its device texture once loaded, wrapped; else null.
        CGxTex* TextureOf(const char* name, void*& handle, bool& tried)
        {
            draw::MakeClientTexture(name, handle, tried, "retail water");
            if (!handle)
                return nullptr;
            // Asked every draw until it answers: TextureGetGxTex (0x004B6CB0) is what queues a texture's streaming read
            // (Texture_QueueStreamingLoad while its read is pending, +0x40) and answers null, without waiting, until the
            // device texture is there (+0x44). A texture only tested with TextureIsLoaded is never read.
            bool loaded = false;
            CGxTex* tex = draw::LoadedTexture(handle, loaded);
            Probe(name, handle, tex, loaded);
            return tex && loaded ? tex : nullptr;
        }

        bool ReadGameFile(const char* name, std::vector<uint8_t>& out)
        {
            void* file = nullptr;
            if (!reinterpret_cast<int32_t(__stdcall*)(const char*, void**)>(off::SFileOpenFile)(name, &file) || !file)
                return false;
            const uint32_t size = reinterpret_cast<uint32_t(__stdcall*)(void*, uint32_t*)>(off::SFileGetFileSize)(file, nullptr);
            bool ok = size > 0 && size <= (64u << 20);
            if (ok) {
                out.resize(size);
                uint32_t read = 0;
                ok = reinterpret_cast<off::SFileReadFileFn>(off::SFileReadFile)(file, out.data(), size, &read, nullptr, 0) && read == size;
            }
            reinterpret_cast<int32_t(__stdcall*)(void*)>(off::SFileCloseFile)(file);
            return ok;
        }

        void ReleaseNatives()
        {
            for (NativeNormal& n : g_natives)
                if (n.texture)
                    n.texture->Release();
            g_natives.clear();
        }

        /// The type's normal map as ours when its file is a BC5 BLP the client cannot make (read once by name); null when it is
        /// not one (the client makes it) or when it could not be made.
        IDirect3DTexture9* NativeNormalOf(const char* name)
        {
            if (!g_nativeMode || !name || !name[0] || !g_device)
                return nullptr;
            for (NativeNormal& n : g_natives)
                if (n.name == name) {
                    if (n.mode == g_nativeMode)
                        return n.texture;
                    if (n.texture)
                        n.texture->Release();
                    n = NativeNormal{name};
                    break;
                }
            if (g_ati2 < 0) {
                g_ati2 = device::Ati2Supported(g_device) ? 1 : 0;
                wxl::Log::Info("retail water: ATI2 (BC5) textures {} by the GPU (IDirect3D9::CheckDeviceFormat against the display mode); "
                               "the BC5 normal maps {} (RetailWaterNativeNormals)",
                               g_ati2 ? "made" : "NOT made", g_ati2 ? "made as ATI2, their blocks as they are" : "decoded to A8R8G8B8");
            }
            NativeNormal* entry = nullptr;
            for (NativeNormal& n : g_natives)
                if (n.name == name)
                    entry = &n;
            if (!entry) {
                g_natives.push_back(NativeNormal{name});
                entry = &g_natives.back();
            }
            entry->mode = g_nativeMode;
            const uint64_t start = GetTickCount64();
            std::vector<uint8_t> bytes;
            if (!ReadGameFile(name, bytes) || !IsBc5Blp(bytes)) {
                ++g_notBc5;
                return nullptr;
            }
            Bc5Image image;
            std::string why;
            const char* refused = "";
            const bool ati2 = g_nativeMode == 1 && g_ati2 == 1;
            if (ReadBc5Blp(bytes, image, why))
                entry->texture = device::MakeNormalTexture(g_device, image, ati2, &refused);
            else
                refused = why.c_str();
            if (!entry->texture) {
                ++g_refused;
                wxl::Log::Warn("retail water: normal map {} (BC5) not made: {}; the type draws on the client's plain stand-in", name, refused);
                return nullptr;
            }
            ++(ati2 ? g_madeAti2 : g_madeDecoded);
            wxl::Log::Info("retail water: normal map {}: BC5 {}x{}, {} levels, made {} in the managed pool in {} ms (so far: {} as ATI2, {} "
                           "decoded, {} refused; {} normal maps the client makes itself)",
                           name, image.width, image.height, image.levels.size(), ati2 ? "as ATI2" : "decoded to A8R8G8B8",
                           GetTickCount64() - start, g_madeAti2, g_madeDecoded, g_refused, g_notBc5);
            return entry->texture;
        }

        /// The type's normal map, asked again every draw until it is loaded; told once when it is (and how long it took).
        CGxTex* NormalMapOf(TypeInfo& info)
        {
            if (!info.normalAsked)
                info.normalAsked = GetTickCount64();
            CGxTex* tex = TextureOf(info.normalName, info.normalMap, info.normalTried);
            if (tex && !info.normalReadyTold) {
                info.normalReadyTold = true;
                wxl::Log::Info("retail water: type {} ({}): normal map {} loaded, {} ms after it was first asked", info.type, info.name,
                               info.normalName, GetTickCount64() - info.normalAsked);
            }
            return tex;
        }

        /// The foam's texture: the row's own (Texture[3]) with its weight (Float[7]), else LiquidType 1's with the
        /// none (as retail: 941 has neither).
        CGxTex* FoamOf(TypeInfo& info, float& weight)
        {
            weight = info.foamOwn ? info.waves.foam : 0.0f;
            return weight > 0.0f ? TextureOf(info.foamName, info.foamMap, info.foamTried) : nullptr;
        }

        void TellType(TypeInfo& info, bool spec, const WXL_LightState& light, const Colours& colours, const WXL_SceneFrame& frame)
        {
            if (info.told)
                return;
            info.told = true;
            std::string curve = info.coefficientRead ? "LiquidType.db2 Coefficient" :
                                g_types.api ? "identity (no LiquidType.db2 row)" :
                                std::string("identity (LiquidType.db2 not read: ") + g_types.error + ")";
            wxl::Log::Info("retail water: type {} ({}) drawn by the retail water ({}): curve ({:.5g}, {:.5g}, {:.5g}, {:.5g}) from {} (not confirmed, "
                           "cb1[11]); Color {:08X}/{:08X}; colours from LightParams {} ({}, not confirmed cb1[32]/[33]): close ({:.3f}, {:.3f}, "
                           "{:.3f}) alpha {:.3f}, far ({:.3f}, {:.3f}, {:.3f}) alpha {:.3f}; sky SkyFog ({:.3f}, {:.3f}, {:.3f}) (not confirmed "
                           "cb1[31]); depth scale {:.3g} yd ({}); scene {}x{}, copy {}x{} taken in liquid pass {}, drawn in pass {}; "
                           "row from {}; normal map {} (Texture[2]); waves from Float[]: layer A scale {:.3g} angle {:.3g} speed {:.3g}, layer B scale "
                           "{:.3g} angle {:.3g} speed {:.3g} (Float[3], [5], [8]: not confirmed), octave {:.3g} (Float[4], not confirmed cb1[33].w*32), "
                           "normal strength {:.3g} (Float[6], not confirmed cb1[38].w), foam {:.3g} (Float[7], not confirmed cb1[36].y) texture {} ({}), "
                           "colour scale {:.3g} (Float[10], not confirmed cb1[36].w); not placed Float[9] {:.3g}, Float[11] {:.3g}",
                           info.type, info.name, spec ? "with specular" : "without specular", info.coefficient[0], info.coefficient[1],
                           info.coefficient[2], info.coefficient[3], curve, info.retailColor[0], info.retailColor[1], light.paramsId,
                           info.ocean ? "Ocean Close/Far, OceanShallow/DeepAlpha" : "River Close/Far, WaterShallow/DeepAlpha",
                           colours.shallow.r, colours.shallow.g, colours.shallow.b, colours.shallow.a, colours.deep.r, colours.deep.g,
                           colours.deep.b, colours.deep.a, colours.sky.r, colours.sky.g, colours.sky.b, info.depthScale,
                           info.maxDarkenDepth > 0.0f ? "LiquidType MaxDarkenDepth" : "no MaxDarkenDepth: default (not confirmed)",
                           frame.width, frame.height, g_copyW, g_copyH, g_copyPass, g_pass, info.rowSource, info.normalName, info.waves.scaleA,
                           info.waves.angleA, info.waves.speedA, info.waves.scaleB, info.waves.angleB, info.waves.speedB, info.waves.octave,
                           info.waves.normalScale, info.waves.foam, info.foamName,
                           info.foamOwn ? "the row's Texture[3]" : "none in the row: no foam", info.waves.colourScale, info.unplaced[0], info.unplaced[1]);
        }

        // --- The draw ---

        /// Whether the client's cache holds a sampler's texture as sent (not waiting to be sent at the next draw).
        bool SlotSettled(uint32_t slot)
        {
            CGxDevice* device = draw::gx::Device();
            const auto which = static_cast<EGxRenderState>(GxRs_Texture0 + slot);
            const CGxAppRenderState& app = device->m_appRenderStates.m_data[which];
            return !app.m_dirty && app.m_value.m_data.p == device->m_hwRenderStates.m_data[which].m_data.p;
        }

        /// Samplers 12 and 13 given back as the client's cache holds them: the texture its sent state names (its device texture,
        /// CGxTex +0x38, as CGxDeviceD3d::ISetTexture 0x006A4900 binds it), its cached sampler states marked unknown.
        void RestoreSlots()
        {
            CGxDevice* gx = draw::gx::Device();
            IDirect3DBaseTexture9* restore[2] = {};
            const DWORD slots[2] = {kColourSlot, kDepthSlot};
            for (int k = 0; k < 2; ++k) {
                const void* sent = gx->m_hwRenderStates.m_data[GxRs_Texture0 + slots[k]].m_data.p;
                // A texture released before a Reset holds no Direct3D texture at +0x38 (draw::NeedsCreation): the Reset
                // left the slot empty, and so does this.
                restore[k] = static_cast<IDirect3DBaseTexture9*>(draw::D3dTexture(static_cast<const CGxTex*>(sent)));
            }
            device::RestoreSlots(g_device, restore, reinterpret_cast<uint32_t*>(reinterpret_cast<uint8_t*>(gx) + device::kSamplerCacheOffset));
        }

        /// The water's draw by our programs, or false when the client's must draw it.
        bool Ready(Liquid::CMaterialSettings* settings, bool spec, wxl::Scene*& scene, WXL_SceneFrame& frame, WXL_LightState& light,
                   CGxShader* (&vertex)[4], CGxShader*& pixel)
        {
            if (!draw::programs::kBuilt || !g_on || !g_device || !settings)
                return false;
            scene = SceneNow();
            if (!scene) {
                Tell(kNoScene, "wxl.scene is not published (wxl-modern-scene not installed)");
                return false;
            }
            frame = scene->Frame();
            if (!frame.valid || frame.stage < WXL_SCENE_STAGE_OPAQUE || !scene->DepthTexture()) {
                Tell(kSceneOff, "the scene's depth is not available (see wxl-modern-scene's lines: multisampling, no INTZ)");
                return false;
            }
            if (!g_copyDone || g_copyFrame != frame.frame || g_copyPass != g_pass || !g_copy) {
                Tell(kNoCopy, "no copy of the scene's colour in this liquid pass");
                return false;
            }
            if (g_copyW != frame.width || g_copyH != frame.height) {
                Tell(kSizes, "the scene's colour and depth differ in size");
                return false;
            }
            for (uint32_t k = 0; k < 4; ++k)
                if (!(vertex[k] = draw::programs::RetailWaterVertex(k))) {
                    Tell(kPrograms, "a retail water program was refused");
                    return false;
                }
            if (!(pixel = draw::programs::RetailWaterPixel(spec ? 1u : 0u))) {
                Tell(kPrograms, "a retail water program was refused");
                return false;
            }
            static const wxl::Service<wxl::Light> lights;
            const wxl::Light* service = lights.Get();
            if (!service || !service->Table()->Current(&light) || !light.valid) {
                Tell(kNoLight, "wxl.light has no light state here (its colours and alphas feed the water)");
                return false;
            }
            if (!SlotSettled(kColourSlot) || !SlotSettled(kDepthSlot)) {
                Tell(kSlots, "samplers 12 and 13 hold a texture the client has not sent yet");
                return false;
            }
            return true;
        }

        void RecordNativeDraw(TypeInfo& info, bool spec, const void* sphere)
        {
            ReadFlow(info);
            const bool flat = info.coefficientRead && !info.normalName[0];
            native::LayerData& dst = info.ocean ? g_nativeFrame.ocean : g_nativeFrame.river;
            // Deterministic selection across camera rotations: prefer the lowest LiquidType ID
            // (never dependent on frustum draw order, eliminating angle-based parameter pops).
            const bool take = !dst.present || (info.type > 0 && (dst.typeId == 0 || info.type < dst.typeId));
            if (take) {
                dst.present = true;
                dst.typeId = info.type;
                dst.specWeight = spec ? 1.0f : 0.82f;
                dst.colours = ColoursOf(g_nativeFrame.light, info.ocean);
                std::memcpy(dst.coefficient, info.coefficient, sizeof dst.coefficient);
                dst.waves = info.waves;
                if (flat)
                    dst.waves.normalScale = 0.0f;
                else if (dst.waves.normalScale <= 0.0f && !info.coefficientRead)
                    dst.waves.normalScale = 0.75f;
                dst.depthScale = info.depthScale;
                // Keep shoreline foam available for deep-water shores (shader suppresses foam on shallow puddles via depth neighborhood).
                const float baseFoam = info.foamOwn ? info.waves.foam : (info.coefficientRead ? 0.55f : 0.60f);
                dst.foamWeight = baseFoam;
                dst.still = info.liquidObject && info.flowSpeed == 0.0f;
                dst.flowSpeed = info.liquidObject ? info.flowSpeed : 0.0f;
                dst.flowDirection = info.flowDirection;
            } else if (spec) {
                dst.specWeight = 1.0f;
            }
            if (info.ocean && sphere) {
                const float z = static_cast<const float*>(sphere)[2];
                if (std::isfinite(z)) {
                    g_nativeOceanZSum += static_cast<double>(z);
                    ++g_nativeOceanCount;
                }
            }
            ++g_nativeDrawsThisFrame;
        }

        void Draw(wxl::Hook<DrawFn>& next, bool spec, uintptr_t vertexGlobals, uintptr_t pixelGlobal, void* self, void* edx, void* env,
                  void* geom, void* anim, void* camera, void* world, void* sphere, Liquid::CMaterialSettings* settings)
        {
            if (g_nativePassArmed && !g_device && settings) {
                RecordNativeDraw(InfoOf(settings), spec, sphere);
                g_copyUsed = true;
                g_nativeDepthOnly = true;
                next(self, edx, env, geom, anim, camera, world, sphere, settings);
                g_nativeDepthOnly = false;
                return;
            }
            wxl::Scene* scene = nullptr;
            WXL_SceneFrame frame{};
            WXL_LightState light{};
            CGxShader* vertex[4] = {};
            CGxShader* pixel = nullptr;
            if (!Ready(settings, spec, scene, frame, light, vertex, pixel)) {
                next(self, edx, env, geom, anim, camera, world, sphere, settings);
                return;
            }

            TypeInfo& info = InfoOf(settings);
            // Each type on its own: one whose normal map is still loading draws as the client's water this frame and is
            // asked again at the next; one that names none draws flat (cb1[38].w taken as 0: the retail program's normal is
            // then (0, 0, 1) whatever the texture reads), on the foam's texture or else the scene's own textures' sampler.
            float foamWeight = 0.0f;
            CGxTex* foamMap = FoamOf(info, foamWeight);
            if (!foamMap)
                foamWeight = 0.0f;   // not loaded yet, or no foam: weighed 0
            const bool flat = !info.normalName[0];
            // A BC5 normal map the client cannot make: ours on s11 (the client's sampler 2 then holds the stand-in below).
            IDirect3DTexture9* native = !flat ? NativeNormalOf(info.normalName) : nullptr;
            // A flat type still binds a texture on the normal map's sampler (read with a strength of 0): its foam, else the
            // water rows' normal map (LiquidType 1's Texture[2]).
            static void* flatStandIn = nullptr;
            static bool flatStandInTried = false;
            CGxTex* normalMap = !flat && !native ? NormalMapOf(info)
                              : foamMap ? foamMap : TextureOf("XTextures\\ocean\\newoceanbump.blp", flatStandIn, flatStandInTried);
            if (flat && !info.normalMissingTold) {
                info.normalMissingTold = true;
                wxl::Log::Warn("retail water: type {} ({}) names no normal map (LiquidType Texture[2]): drawn with a flat surface", info.type,
                               info.name);
            }
            if (!normalMap) {
                Tell(kNormalMap, flat ? "a type without a normal map waits for the texture it draws flat on"
                                      : "a type's normal map is loading: that type draws as the client's water until it is there");
                next(self, edx, env, geom, anim, camera, world, sphere, settings);
                return;
            }
            const Colours colours = ColoursOf(light, info.ocean);
            TellType(info, spec, light, colours, frame);

            // Our pixel rows (RetailWater.hlsl): kept by the client's device until its draw sends them.
            const float range = frame.zMax - frame.zMin;
            float rows[kRows][4] = {
                {info.coefficient[0], info.coefficient[1], info.coefficient[2], info.coefficient[3]},
                {colours.shallow.r, colours.shallow.g, colours.shallow.b, colours.shallow.a},
                {colours.deep.r, colours.deep.g, colours.deep.b, colours.deep.a},
                {colours.sky.r, colours.sky.g, colours.sky.b, info.depthScale},
                {frame.zMin, range != 0.0f ? 1.0f / range : 1.0f, frame.projA, frame.projB},
                {1.0f / static_cast<float>(frame.width), 1.0f / static_cast<float>(frame.height), 0.0f, 0.0f},
                // cb1[36].w: Float[10]; cb1[38].y: 1 (no column left for it; not confirmed); cb1[38].w: Float[6]; cb1[39].w: 1 (not confirmed).
                {info.waves.colourScale, 1.0f, flat ? 0.0f : info.waves.normalScale, 1.0f},
                // The second octave (cb1[33].w * 32): Float[4]; the foam (cb1[36].y): Float[7]; cb1[39].z: 1 (not confirmed).
                {info.waves.octave, foamWeight, 1.0f, 0.0f},
                {1.0f, static_cast<float>(kReflectionSteps), native ? 1.0f : 0.0f,
                 native && g_nativeMode == 1 && g_ati2 == 1 && kAti2Swapped ? 1.0f : 0.0f},
                {frame.viewport[0], frame.viewport[1], frame.viewport[2] - frame.viewport[0], frame.viewport[3] - frame.viewport[1]},
                {}, {}, {}, {},
            };
            // The projection the client's water Draw gives its vertex program (c0-c3): the device's projection
            // (CGxDevice +0xFC8), its third row negated when the device's API is 0 (CMaterialWater::Draw 0x008A5590,
            // CGxDevice::DeviceApi 0x00682D20: +0x1B4).
            {
                const auto* gx = reinterpret_cast<const uint8_t*>(draw::gx::Device());
                std::memcpy(&rows[10][0], gx + 0xFC8, sizeof(float) * 16);
                if (*reinterpret_cast<const int32_t*>(gx + 0x1B4) == 0)
                    for (int k = 0; k < 4; ++k)
                        rows[12][k] = -rows[12][k];
            }
            if (!g_reflectionsTold) {
                g_reflectionsTold = true;
                wxl::Log::Info("retail water: screen reflection on, march of {} steps ("
                               "not retail: steps growing to 128 yards against the scene's depth, three halvings, a hit faded by "
                               "the screen's edges only), then retail's one read of the scene's colour 128 yards along the reflected ray "
                               "faded by its height and the screen's edges, else the sky (procwaterabove 045.asm l.188-213); no planar pass",
                               kReflectionSteps);
            }
            draw::gx::Rows(GxSh_Pixel, kFirstRow, &rows[0][0], kRows);

            // Our vertex rows: the instance's world matrix (identity when the geometry says so, as the client's Draw asks it:
            // geom->vtable[4](world)), the two layers' matrices, their scrolls.
            const bool identity = reinterpret_cast<bool(__fastcall*)(void*, void*, void*)>(
                (*reinterpret_cast<void* const* const*>(geom))[4])(geom, nullptr, world);
            float vrows[7][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
            if (!identity && world)
                std::memcpy(vrows, world, sizeof(float) * 16);
            float ma[4], mb[4];
            LayerMatrix(info.waves.scaleA, info.waves.angleA, ma);
            LayerMatrix(info.waves.scaleB, info.waves.angleB, mb);
            const float seconds = static_cast<float>(static_cast<double>(GetTickCount64() % 3600000ull) / 1000.0);
            for (int k = 0; k < 4; ++k) {
                vrows[4][k] = ma[k];
                vrows[5][k] = mb[k];
            }
            ReadFlow(info);
            // Two motions. The waves (the two layers' opposed scrolls, Float[2] and Float[8]) always, at kStillWaterWaves of
            // their speed where the water has no current; the current's drift on top: FlowSpeed yards a second along
            // FlowDirection (degrees), one same world motion for both layers and the foam (the units of both columns are not confirmed).
            const bool still = info.liquidObject && info.flowSpeed == 0.0f;
            const float waveShare = still ? kStillWaterWaves : 1.0f;
            const float speedA = info.waves.speedA * kWaveSpeedScale * waveShare;
            const float speedB = info.waves.speedB * kWaveSpeedScale * waveShare;
            const float flow = info.liquidObject ? info.flowSpeed : 0.0f;
            if (!info.flowTold) {
                info.flowTold = true;
                TellFlow(info, speedA, speedB, flow);
            }
            float driftRows[2][4] = {};
            if (flow != 0.0f) {
                const double yards = static_cast<double>(flow) * static_cast<double>(seconds);
                const double angle = static_cast<double>(info.flowDirection) * 0.017453292519943295;
                // Yards to the layers' cells / 32 (RetailWater.hlsl), through each layer's matrix; layer B runs on -(p + 0.5).
                const double dx = yards * std::cos(angle) / (4.1666667 * 32.0), dy = yards * std::sin(angle) / (4.1666667 * 32.0);
                auto wrap = [](double v) { return static_cast<float>(v - std::floor(v)); };
                // The pattern at p now is the one at p - d before: layer A takes -M_A d, layer B (on -(p + 0.5)) +M_B d.
                driftRows[0][0] = wrap(-(ma[0] * dx + ma[1] * dy));
                driftRows[0][1] = wrap(-(ma[2] * dx + ma[3] * dy));
                driftRows[0][2] = wrap(mb[0] * dx + mb[1] * dy);
                driftRows[0][3] = wrap(mb[2] * dx + mb[3] * dy);
                driftRows[1][0] = wrap(-yards * std::cos(angle) / kFoamTileYards);
                driftRows[1][1] = wrap(-yards * std::sin(angle) / kFoamTileYards);
            }
            vrows[6][0] = ScrollOffset(speedA, seconds);
            vrows[6][1] = ScrollOffset(speedB, seconds);
            vrows[6][2] = seconds * waveShare;   // the foam's wobble time, slowed with the waves on still water
            vrows[6][3] = kFoamTileYards;
            draw::gx::Rows(GxSh_Vertex, 46, &vrows[0][0], 7);
            draw::gx::Rows(GxSh_Vertex, 53, &driftRows[0][0], 2);

            auto** vertexSlots = reinterpret_cast<CGxShader**>(vertexGlobals);
            auto** pixelSlot = reinterpret_cast<CGxShader**>(pixelGlobal);
            CGxShader* savedVertex[4];
            for (uint32_t k = 0; k < 4; ++k) {
                savedVertex[k] = vertexSlots[k];
                vertexSlots[k] = vertex[k];
            }
            CGxShader* savedPixel = *pixelSlot;
            *pixelSlot = pixel;

            // The normal map on sampler 2 through the client's device, inside our own push and pop of its states.
            reinterpret_cast<off::CGxDevice::RsPushFn>(off::CGxDevice::RsPush)(draw::gx::Device(), nullptr);
            draw::gx::Bind(GxRs_Texture2, normalMap);
            draw::gx::Bind(GxRs_Texture3, foamMap ? foamMap : normalMap);
            device::BindScene(g_device, g_copy, static_cast<IDirect3DTexture9*>(scene->DepthTexture()));
            g_copyUsed = true;
            if (native)
                device::BindNormal(g_device, native);

            next(self, edx, env, geom, anim, camera, world, sphere, settings);

            RestoreSlots();
            if (native) {
                CGxDevice* gx = draw::gx::Device();
                const void* sent = gx->m_hwRenderStates.m_data[GxRs_Texture0 + device::kNormalSlot].m_data.p;
                device::RestoreNormal(g_device, static_cast<IDirect3DBaseTexture9*>(draw::D3dTexture(static_cast<const CGxTex*>(sent))),
                                      reinterpret_cast<uint32_t*>(reinterpret_cast<uint8_t*>(gx) + device::kSamplerCacheOffset));
            }
            reinterpret_cast<off::CGxDevice::RsPopFn>(off::CGxDevice::RsPop)(draw::gx::Device(), nullptr);
            *pixelSlot = savedPixel;
            for (uint32_t k = 0; k < 4; ++k)
                vertexSlots[k] = savedVertex[k];
        }

        /// A liquid Draw timed into the water's minute, as drawn by our programs or by the client's.
        /// Our programs bound the scene's copy in it (BindScene) when g_copyUsed is set again by the body.
        template <class F>
        void Timed(F&& body)
        {
            const bool used = g_copyUsed;
            g_copyUsed = false;
            const uint64_t start = draw::ClockNow();
            body();
            const bool ours = g_copyUsed;
            (ours ? g_waterMinute.retail : g_waterMinute.client).Add(draw::ClockNow() - start);
            g_copyUsed = used || ours;
        }

        void __fastcall DrawSpec(void* self, void* edx, void* env, void* geom, void* anim, void* camera, void* world, void* sphere,
                                 Liquid::CMaterialSettings* settings)
        {
            Timed([&] {
                Draw(g_drawSpec, true, off::Liquid::CMaterialWater::s_vertexShaders, off::Liquid::CMaterialWater::s_pixelShader, self, edx,
                     env, geom, anim, camera, world, sphere, settings);
            });
        }

        void __fastcall DrawNoSpec(void* self, void* edx, void* env, void* geom, void* anim, void* camera, void* world, void* sphere,
                                   Liquid::CMaterialSettings* settings)
        {
            Timed([&] {
                Draw(g_drawNoSpec, false, off::Liquid::CMaterialWaterNoSpec::s_vertexShaders,
                     off::Liquid::CMaterialWaterNoSpec::s_pixelShader, self, edx, env, geom, anim, camera, world, sphere, settings);
            });
        }

        // --- The surface liquids (procfel, procswamp) on the client's magma ---

        /// The textures a kind reads, by sampler 4 to 7: procfel deep (Texture[0]), shallow ([1]), glow ([2]), the animation's
        /// first frame ([5]); procswamp shallow ([0]), mid ([1]), deep ([2]). Null when one is not loaded (yet).
        bool SurfaceMaps(TypeInfo& info, int kind, CGxTex* (&out)[4])
        {
            const char* names[4] = {info.textureNames[0], info.textureNames[1], info.textureNames[2], kind == 0 ? info.animName : ""};
            for (int k = 0; k < 4; ++k) {
                out[k] = names[k][0] ? TextureOf(names[k], info.surfaceMaps[k], info.surfaceTried[k]) : nullptr;
                if (names[k][0] && !out[k])
                    return false;
            }
            return true;
        }

        void TellSurface(TypeInfo& info, int kind)
        {
            if (info.surfaceTold)
                return;
            info.surfaceTold = true;
            const float* f = info.floats;
            if (kind == 0)
                wxl::Log::Info("retail surface: type {} ({}) drawn by procfel (LiquidMaterial 13) in liquid pass {}: deep {}, shallow {}, glow {}, "
                               "animation {} (frame 1); layers (scale, angle, speed) from Float[0..8] ({:.3g} {:.3g} {:.3g} / {:.3g} {:.3g} {:.3g} / "
                               "{:.3g} {:.3g} {:.3g}), emissive {:.3g} (Float[9]), push {:.3g} (Float[10]), glow {:.3g} (Float[11]), depth over "
                               "{:.3g} yd: all not confirmed",
                               info.type, info.name, g_pass, info.textureNames[0], info.textureNames[1], info.textureNames[2], info.animName,
                               f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7], f[8], f[9], f[10], f[11], kFelDepthYards);
            else
                wxl::Log::Info("retail surface: type {} ({}) drawn by procswamp (LiquidMaterial 14) in liquid pass {}: shallow {}, mid {}, deep {}; "
                               "depths {:.3g} {:.3g} {:.3g} {:.3g} (Float[0..3], cb1[27]) of yards / {:.3g}, emissive {:.3g} (Float[6], cb1[41].w), "
                               "opacity {:.3g} (Float[7], cb1[32].x), over the scene's colour: all not confirmed",
                               info.type, info.name, g_pass, info.textureNames[0], info.textureNames[1], info.textureNames[2], f[0], f[1], f[2],
                               f[3], kSwampDepthYards, f[6], f[7]);
        }

        void DrawMagmaBody(void* self, void* edx, void* env, void* geom, void* anim, void* camera, void* world, void* sphere,
                           Liquid::CMaterialSettings* settings)
        {
            auto pass = [&] { g_drawMagma(self, edx, env, geom, anim, camera, world, sphere, settings); };
            if (!draw::programs::kBuilt || !g_on || !g_device || !settings)
                return pass();
            TypeInfo& info = InfoOf(settings);
            const int kind = info.materialId == 13 ? 0 : info.materialId == 14 ? 1 : -1;
            if (kind < 0)
                return pass();
            wxl::Scene* scene = SceneNow();
            if (!scene)
                return Tell(kNoScene, "wxl.scene is not published (wxl-modern-scene not installed)"), pass();
            const WXL_SceneFrame frame = scene->Frame();
            if (!frame.valid || frame.stage < WXL_SCENE_STAGE_OPAQUE || !scene->DepthTexture())
                return Tell(kSceneOff, "the scene's depth is not available (see wxl-modern-scene's lines: multisampling, no INTZ)"), pass();
            if (!g_copyDone || g_copyFrame != frame.frame || g_copyPass != g_pass || !g_copy || g_copyW != frame.width || g_copyH != frame.height)
                return Tell(kNoCopy, "no copy of the scene's colour in this liquid pass"), pass();
            CGxShader* vertex = draw::programs::RetailSurfaceVertex();
            CGxShader* pixel = draw::programs::RetailSurfacePixel(static_cast<uint32_t>(kind));
            if (!vertex || !pixel)
                return Tell(kPrograms, "a retail surface program was refused"), pass();
            if (!SlotSettled(kColourSlot) || !SlotSettled(kDepthSlot))
                return Tell(kSlots, "samplers 12 and 13 hold a texture the client has not sent yet"), pass();
            CGxTex* maps[4] = {};
            if (!SurfaceMaps(info, kind, maps))
                return Tell(kSurfaceTextures, "a surface liquid's texture is not loaded (yet)"), pass();
            TellSurface(info, kind);

            const float* f = info.floats;
            const float range = frame.zMax - frame.zMin;
            const float rows[5][4] = {
                {f[9], f[10], f[11], kFelDepthYards},
                {f[0], f[1], f[2], f[3]},
                {f[6], f[7], 0.0f, kSwampDepthYards},
                {frame.zMin, range != 0.0f ? 1.0f / range : 1.0f, frame.projA, frame.projB},
                {1.0f / static_cast<float>(frame.width), 1.0f / static_cast<float>(frame.height), 0.0f, 0.0f},
            };
            draw::gx::Rows(GxSh_Pixel, kFirstRow, &rows[0][0], 5);
            // The layers: procfel's three (scale, angle, speed) triplets, scrolled along their own u in lengths a second
            // (not confirmed); procswamp's the liquid's own coordinates.
            float vrows[6][4] = {{1, 0, 0, 1}, {1, 0, 0, 1}, {1, 0, 0, 1}, {0, 0, 0, 0}, {0, 0, 0, 0}, {kind == 1 ? 1.0f : 0.0f, 0, 0, 0}};
            if (kind == 0) {
                const double seconds = static_cast<double>(GetTickCount64() % 3600000ull) / 1000.0;
                float offsets[3];
                for (int k = 0; k < 3; ++k) {
                    LayerMatrix(f[3 * k], f[3 * k + 1], vrows[k]);
                    const double o = static_cast<double>(f[3 * k + 2]) * seconds;
                    offsets[k] = static_cast<float>(o - std::floor(o));
                }
                vrows[3][0] = offsets[0];
                vrows[3][2] = offsets[1];
                vrows[4][0] = offsets[2];
            }
            draw::gx::Rows(GxSh_Vertex, 46, &vrows[0][0], 6);

            auto** vertexSlot = reinterpret_cast<CGxShader**>(off::Liquid::CMaterialMagma::s_vertexShader);
            auto** pixelSlot = reinterpret_cast<CGxShader**>(off::Liquid::CMaterialMagma::s_pixelShader);
            CGxShader* savedVertex = *vertexSlot;
            CGxShader* savedPixel = *pixelSlot;
            *vertexSlot = vertex;
            *pixelSlot = pixel;

            reinterpret_cast<off::CGxDevice::RsPushFn>(off::CGxDevice::RsPush)(draw::gx::Device(), nullptr);
            for (int k = 0; k < 4; ++k)
                draw::gx::Bind(static_cast<EGxRenderState>(GxRs_Texture4 + k), maps[k] ? maps[k] : maps[0]);
            device::BindScene(g_device, g_copy, static_cast<IDirect3DTexture9*>(scene->DepthTexture()));
            g_copyUsed = true;

            pass();

            RestoreSlots();
            reinterpret_cast<off::CGxDevice::RsPopFn>(off::CGxDevice::RsPop)(draw::gx::Device(), nullptr);
            *pixelSlot = savedPixel;
            *vertexSlot = savedVertex;
        }

        void __fastcall DrawMagma(void* self, void* edx, void* env, void* geom, void* anim, void* camera, void* world, void* sphere,
                                  Liquid::CMaterialSettings* settings)
        {
            Timed([&] { DrawMagmaBody(self, edx, env, geom, anim, camera, world, sphere, settings); });
        }

        void TellWaterMinute()
        {
            const WaterMinute m = g_waterMinute;
            g_waterMinute = {};
            if (!m.copies.calls && !m.retail.calls && !m.client.calls)
                return;
            const double frames = m.frames ? static_cast<double>(m.frames) : 1.0;
            wxl::Log::Info("retail water: last minute: {} frames; {} copies of the scene's colour (one a liquid pass), {} read by a retail "
                           "draw, {} for nothing; their processor time {:.4f} ms a frame (worst {:.3f} ms; the GPU's copy itself not "
                           "measured); liquid Draws: {} by our programs, {:.4f} ms a frame (worst {:.3f}), {} by the client's, {:.4f} ms "
                           "a frame (the client's Draw below ours in both)",
                           m.frames, m.copies.calls, m.copiesUsed, m.copies.calls - (std::min)(m.copiesUsed, m.copies.calls),
                           m.copies.Ms() / frames, m.copies.WorstMs(), m.retail.calls, m.retail.Ms() / frames, m.retail.WorstMs(),
                           m.client.calls, m.client.Ms() / frames);
        }
    }

    void Configure(bool on)
    {
        if (on != g_on)
            for (bool& told : g_told)
                told = false;
        g_on = on;
    }

    void ConfigureNative(bool on)
    {
        if (on != g_nativeOn)
            wxl::Log::Info("retail water: RetailWaterNative {} (native passes {} / {} / {} under a renderer of the GX stream)",
                           on ? "on" : "off", native::kProgramNoise, native::kProgramDepth, native::kProgramShade);
        g_nativeOn = on;
    }

    bool NativeDepthOnly() { return g_nativeDepthOnly; }

    void FlushAfter(int pass)
    {
        if (pass != 1 || !g_nativePassArmed)
            return;
        g_nativePassArmed = false;
        g_nativeDepthOnly = false;
        if (!g_nativeDrawsThisFrame)
            return;
        GxNative* gx = NativeNow();
        if (!gx || !gx->Available() || gx->ApiVersion() < 3)
            return;
        if (g_nativeOceanCount)
            g_nativeFrame.ocean.avgZ = static_cast<float>(g_nativeOceanZSum / static_cast<double>(g_nativeOceanCount));
        else
            g_nativeFrame.ocean.avgZ = 0.0f;

        g_nativeFrame.hasFogRecord = fog::LastFogRecord(g_nativeFrame.fogRecord);
        const bool sharedLights = (gx->ApiVersion() >= 4) && maplight::SharedLightsActive(*gx);
        if (sharedLights) {
            // Shared lights (v4): read point/spot lights from NativeFrame::lights BDA instead of duplicating up to 3,072 B in NPAS params.
            g_nativeFrame.lampCount = 0;
        } else {
            const WXL_GxNativeScene sceneNow = gx->Scene();
            if (sceneNow.world) {
                maplight::WorldLampRows lamps[native::kMaxLamps];
                const uint32_t n = maplight::NearestWorldLamps(sceneNow.camera, 180.0f, lamps, native::kMaxLamps);
                g_nativeFrame.lampCount = n;
                for (uint32_t k = 0; k < n; ++k)
                    std::memcpy(g_nativeFrame.lampRows[k * 4u], lamps[k].rows, sizeof(lamps[k].rows));
            } else {
                g_nativeFrame.lampCount = 0;
            }
        }
        const native::Params params = native::BuildParams(g_nativeFrame);
        const native::PassDesc shade = native::DescribeShade(g_nativeFrame.width, g_nativeFrame.height, sharedLights);
        const uint32_t res = SubmitNativePass(*gx, shade, params.rows, params.Bytes());
        if (res != WXL_GXNATIVE_OK) {
            ++g_nativeMinute.refused;
            const char* e = gx->LastError();
            g_nativeMinute.why = (e && *e) ? e : "water_shade refused";
            if (res != g_nativeLastRefusal) {
                g_nativeLastRefusal = res;
                wxl::Log::Warn("retail water (native): {} refused ({}: {})", native::kProgramShade, res, g_nativeMinute.why);
            }
            return;
        }
        g_nativeLastRefusal = 0;
        ++g_nativeMinute.shaded;
        g_nativeMinute.draws += g_nativeDrawsThisFrame;
        if (!g_nativeTold) {
            g_nativeTold = true;
            wxl::Log::Info("retail water (native): active on {}x{} (wxl.gxnative v{}): {} water draws this frame (river {}, ocean {}, oceanZ {:.2f}, "
                           "height fog {}); GPU times in renderer log (\"by program: wxl-modern-adt/water_...\")",
                           g_nativeFrame.width, g_nativeFrame.height, gx->ApiVersion(), g_nativeDrawsThisFrame,
                           g_nativeFrame.river.present ? "yes" : "no", g_nativeFrame.ocean.present ? "yes" : "no",
                           g_nativeFrame.ocean.avgZ, g_nativeFrame.hasFogRecord ? "on" : "off");
        }
    }

    void Install()
    {
        if (g_installed)
            return;
        g_installed = true;
        const bool spec = g_drawSpec.Attach("Liquid::CMaterialWater::Draw", off::Liquid::CMaterialWater::Render, &DrawSpec);
        const bool noSpec = g_drawNoSpec.Attach("Liquid::CMaterialWaterNoSpec::Draw", off::Liquid::CMaterialWaterNoSpec::Render, &DrawNoSpec);
        if (!spec || !noSpec)
            wxl::Log::Warn("retail water: the client's water Draws could not be attached ({}, {}): the client's water draws", spec, noSpec);
        if (!g_drawMagma.Attach("Liquid::CMaterialMagma::Draw", off::Liquid::CMaterialMagma::Render, &DrawMagma))
            wxl::Log::Warn("retail surface: the client's magma Draw could not be attached: the surface liquids keep the client's magma");
    }

    void WorldRender(void* device)
    {
        g_nativePassArmed = false;
        g_nativeDepthOnly = false;
        ++g_waterMinute.frames;
        if (g_waterGate.Due())
            TellWaterMinute();
        if (g_nativeGate.Due())
            TellNativeMinute();
        auto* d = static_cast<IDirect3DDevice9*>(device);
        if (d && d != g_device) {
            Release(g_copy);
            ReleaseNatives();
            g_ati2 = -1;
            g_device = d;
        }
    }

    void LiquidPass(int pass)
    {
        g_pass = pass;
        if (pass == 1 && g_on && g_nativeOn && !g_device) {
            g_nativePassArmed = false;
            g_nativeDepthOnly = false;
            g_nativeDrawsThisFrame = 0;
            g_nativeOceanCount = 0;
            g_nativeOceanZSum = 0.0;
            GxNative* gx = NativeNow();
            if (!gx || !gx->Available() || gx->ApiVersion() < 3)
                return;
            ++g_nativeMinute.frames;
            const WXL_GxNativeFrame nf = gx->Frame();
            const WXL_GxNativeScene sc = gx->Scene();
            if (!nf.inFrame || !nf.width || !nf.height || !sc.world)
                return;
            static const wxl::Service<wxl::Light> lights;
            const wxl::Light* lightSvc = lights.Get();
            WXL_LightState light{};
            if (!lightSvc || !lightSvc->Table()->Current || !lightSvc->Table()->Current(&light) || !light.valid)
                return;
            if (!g_nativeNoiseSent || nf.frame < g_nativeLastHostFrame) {
                const uint32_t nr = SubmitNativePass(*gx, native::DescribeNoise(), nullptr, 0);
                if (nr != WXL_GXNATIVE_OK) {
                    ++g_nativeMinute.refused;
                    const char* e = gx->LastError();
                    g_nativeMinute.why = (e && *e) ? e : "water_noise refused";
                    return;
                }
                g_nativeNoiseSent = true;
            }
            g_nativeLastHostFrame = nf.frame;
            const uint32_t dr = SubmitNativePass(*gx, native::DescribeDepth(nf.width, nf.height), nullptr, 0);
            if (dr != WXL_GXNATIVE_OK) {
                ++g_nativeMinute.refused;
                const char* e = gx->LastError();
                g_nativeMinute.why = (e && *e) ? e : "water_depth refused";
                return;
            }
            g_nativeFrame = {};
            g_nativeFrame.width = nf.width;
            g_nativeFrame.height = nf.height;
            g_nativeFrame.seconds = sc.seconds > 0.0 ? sc.seconds : QpcSeconds();
            const auto* dir = reinterpret_cast<const float*>(kDnInfo + kLight0Dir);
            g_nativeFrame.sunDir[0] = -dir[0];
            g_nativeFrame.sunDir[1] = -dir[1];
            g_nativeFrame.sunDir[2] = -dir[2];
            g_nativeFrame.light = light;
            g_nativePassArmed = true;
            return;
        }
        if (!draw::programs::kBuilt || !g_on || !g_device)
            return;
        wxl::Scene* scene = SceneNow();
        if (!scene)
            return;
        const WXL_SceneFrame frame = scene->Frame();
        // The frame counter moves at the world pass's start: this handler may run before wxl-modern-scene's own. Each liquid
        // pass copies what is drawn by then: the water is in the second (transparent) one, after the opaque models.
        if (!frame.frame || (g_copyDone && g_copyFrame == frame.frame && g_copyPass == pass))
            return;
        g_copyDone = false;
        if (g_copyUsed)
            ++g_waterMinute.copiesUsed;
        g_copyUsed = false;
        const uint64_t start = draw::ClockNow();
        const bool copied = device::CopyTarget(g_device, g_copy, g_copyW, g_copyH, g_copyFormat);
        g_waterMinute.copies.Add(draw::ClockNow() - start);
        if (!copied) {
            Tell(kCopyFailed, "the scene's colour could not be copied");
            return;
        }
        g_copyDone = true;
        g_copyFrame = frame.frame;
        g_copyPass = pass;
    }

    void DeviceLost()
    {
        Release(g_copy);
        g_copyW = g_copyH = 0;
        g_copyDone = false;
    }

    void AliveDefault(std::string& out)
    {
        if (!g_copy)
            return;
        if (!out.empty())
            out += ", ";
        out += "the retail water's copy of the scene";
    }
}
