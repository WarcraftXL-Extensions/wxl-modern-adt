// SPDX-License-Identifier: GPL-3.0-or-later
// What the files of the retail water share (see RetailWater.hpp): the state of the draw and of the copy of the scene, a type's
// numbers and textures, and the functions that read them. Private to src/water.

#pragma once

#include "draw/PassClock.hpp"
#include "client/Types.hpp"
#include "water/NativeWater.hpp"
#include "water/WaterModel.hpp"

#include "wxl/Hook.hpp"
#include "wxl/Light.hpp"
#include "wxl/Scene.hpp"
#include "wxl/db2/LiquidType.h"

#include <d3d9.h>
#include <windows.h>

#include <cstdint>

namespace wxl_modern_adt::water::detail
{
    inline constexpr DWORD kColourSlot = 12;
    inline constexpr uint32_t kFirstRow = 8, kRows = 14;

    using DrawFn = void(__fastcall*)(void* self, void* edx, void* env, void* geom, void* anim, void* camera, void* world,
                                     void* sphere, client::Liquid::CMaterialSettings* settings);

    void __fastcall DrawSpec(void* self, void* edx, void* env, void* geom, void* anim, void* camera, void* world, void* sphere,
                             client::Liquid::CMaterialSettings* settings);
    void __fastcall DrawNoSpec(void* self, void* edx, void* env, void* geom, void* anim, void* camera, void* world, void* sphere,
                               client::Liquid::CMaterialSettings* settings);
    void __fastcall DrawMagma(void* self, void* edx, void* env, void* geom, void* anim, void* camera, void* world, void* sphere,
                              client::Liquid::CMaterialSettings* settings);
    extern wxl::Hook<DrawFn> g_drawSpec, g_drawNoSpec, g_drawMagma;

    extern bool g_on;
    extern bool g_nativePassArmed;
    extern bool g_nativeDepthOnly;
    extern uint32_t g_nativeDrawsThisFrame;
    extern uint32_t g_nativeOceanCount;
    extern double g_nativeOceanZSum;
    extern native::FrameData g_nativeFrame;

    /// The reflected ray's march (not retail: steps growing to 128 yards against the scene's depth). Fixed at 10, the
    /// value installed and judged in play (formerly RetailWaterReflectionSteps).
    inline constexpr int kReflectionSteps = 10;
    /// The foam's tile in yards of the world. Not confirmed: procwater's vertex program makes the foam's coordinates 228 times
    /// layer A's (000.asm), whose unit (retail's v2, built by the CPU) the programs do not hold; read as liquid cells that
    /// tiles the foam every 0.6 yard, a grid. 4 yards is what looked right in game (one tile of waterchop7bw).
    inline constexpr float kFoamTileYards = 4.0f;
    /// The waves' scroll speed, scaled down. Not confirmed: the speeds are LiquidType.Float[2] and [8] (1 and 0.5 on water) read
    /// as yards a second over the waves' cells / 32 (retail's CPU integrates them into cb1[33].y/.z, not in the
    /// programs); at full speed, then at half, the waves ran too fast in game: 0.256 was picked by eye.
    inline constexpr float kWaveSpeedScale = 0.256f;
    /// The waves of water without a current (its LiquidObject's FlowSpeed 0: puddles, slow water) keep this share of their
    /// scroll. Not confirmed: neither program has a motion of its own past the two layers' opposed scrolls (procwater vertex
    /// cb1[33].y/.z, the foam's wobble by cb1[33].x; procwaterabove's pixel program reads no time), and still water in
    /// retail barely moves; 0.064 was picked by eye in game (0.25 moved far too much). The foam's own wobble (its time,
    /// cb1[33].x) is slowed as much.
    inline constexpr float kStillWaterWaves = 0.064f;

    extern IDirect3DDevice9* g_device;

    /// The BC5 normal maps (BLP2 pixel format 11) the client cannot make, made here in the managed pool (kept across a Reset), by
    /// name: mode 1, as ATI2 when the GPU makes it, else decoded to 8 bits a channel (2 would always decode). The value installed
    /// (formerly RetailWaterNativeNormals).
    inline constexpr int g_nativeMode = 1;
    extern int g_ati2;   // -1 not asked yet

    extern IDirect3DTexture9* g_copy;
    extern UINT g_copyW, g_copyH;
    extern D3DFORMAT g_copyFormat;
    extern uint32_t g_copyFrame;
    extern int g_copyPass;
    extern bool g_copyDone;
    /// The liquid pass the client is in (OnLiquidRender's): 0 its opaque list, before the models; 1 its transparent
    /// list, after the opaque models (CGWorldFrame::OnWorldRender 0x004F8EA0: CM2Scene::Draw(0), then 0x00790A80).
    extern int g_pass;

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
    };
    extern WaterMinute g_waterMinute;
    extern bool g_copyUsed;              ///< the current copy was read by a retail draw

    /// Each reason the client's water draws instead, told once (until the setting changes).
    enum Reason : uint32_t
    {
        kNoScene, kSceneOff, kNoCopy, kCopyFailed, kSizes, kPrograms, kNoLight, kSlots, kNormalMap, kSurfaceTextures, kReasons
    };

    void Tell(Reason reason, const char* why);

    wxl::Scene* SceneNow();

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

    /// The retail LiquidType.db2, through wxl.db2's typed table, for the curve (Coefficient) the client's table has no
    /// column for.
    struct RetailTypes
    {
        bool tried = false;
        const WXL_Db2LiquidTypeApi* api = nullptr;
        char error[160] = {};
    };
    extern RetailTypes g_types;

    /// What a type's water reads, found once a settings record and told at its first draw.
    struct TypeInfo
    {
        const client::Liquid::CMaterialSettings* settings = nullptr;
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

    void ReadFlow(TypeInfo& info);
    void TellFlow(const TypeInfo& info, float speedA, float speedB, float flow);
    TypeInfo& InfoOf(const client::Liquid::CMaterialSettings* settings);

    client::CGxTex* TextureOf(const char* name, void*& handle, bool& tried);
    void ReleaseNatives();
    IDirect3DTexture9* NativeNormalOf(const char* name);
    client::CGxTex* NormalMapOf(TypeInfo& info);
    client::CGxTex* FoamOf(TypeInfo& info, float& weight);
    void TellType(TypeInfo& info, bool spec, const WXL_LightState& light, const Colours& colours, const WXL_SceneFrame& frame);

    bool SlotSettled(uint32_t slot);
    void RestoreSlots();
}
