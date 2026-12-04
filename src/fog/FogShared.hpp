// SPDX-License-Identifier: GPL-3.0-or-later
// What the files of the retail fog share (RetailFog.hpp has the moment and the order of the passes): the frame's fog state
// as wxl.scene.fog publishes it and what the passes kept of it, the client's fog rows and the draws that escape them, the
// native pass and the world's views. Each group names the file that defines it.

#pragma once

#include "fog/FogDevice.hpp"
#include "fog/FogStyleFile.hpp"
#include "fog/RetailFogPixel.hpp"
#include "fog/VolumetricFog.hpp"
#include "client/Types.hpp"

#include "wxl/GxNative.hpp"
#include "wxl/Hook.hpp"
#include "wxl/Intercept.hpp"
#include "wxl/Light.hpp"
#include "wxl/Scene.hpp"
#include "wxl/SceneFog.hpp"
#include "wxl/offsets/free/S.hpp"

#include <cstdint>
#include <vector>

namespace wxl_modern_adt::fog
{
    namespace detail
    {
        using namespace wxl_modern_adt::client;

        // DayNight's override fog (DayNight::SetOverrideFog 0x007ED870): UpdateFog (0x007F16F0) takes the override's fog
        // instead of the light's while this is not 0.
        inline constexpr uintptr_t kOverrideFog = ::wxl::offsets::s_fogOverride;
        // The fog row that makes fog = min(pow(max(z * 0 + 1, 0), 1), 1) = 1: CShaderEffect::SetFogEnabled (0x00873390)
        // sends this very row when fog is off.
        inline constexpr float kNeutralRow[4] = {0.0f, 1.0f, 1.0f, 0.0f};
        inline constexpr const char* kNativeProgram = "wxl-modern-adt/fog";

        /// What the client is drawing (for the count of the draws the retail fog does not reach). CGWorldFrame::OnWorldRender
        /// (0x004F8EA0), above water: CWorldScene::Render (terrain, map objects, sky, liquid pass 0), CM2Scene::Draw(0),
        /// detail doodads, CM2Scene::Draw(2), then 0x00790A80: liquid pass 1 (Liquid::CRenderer::Flush 0x008A2240, where
        /// OnLiquidRender, so the retail pass, comes first), the ripples, weather (0x0077F030), the barriers, CM2Scene::Draw(1).
        enum Category : uint32_t { kCatWorld, kCatM2Pass0, kCatM2Pass1, kCatM2Pass2, kCatLiquid0, kCatLiquid1, kCatWeather, kCatCount };
        inline constexpr const char* kCatNames[kCatCount] = {"terrain, map objects and the rest", "models (CM2Scene::Draw 0)", "models (CM2Scene::Draw 1)",
                                                             "models (CM2Scene::Draw 2)", "liquids (pass 0)", "liquids (pass 1)", "weather"};

        /// Per category, the minute's draws: before the pass writing depth (the pass fogs them), before it writing none (the
        /// retail ramp or the client's fog kept, or no fog), after it (the client's fog only, or ours when g_lateOn).
        struct EscapeTally
        {
            uint32_t depth[kCatCount] = {}, depthlessOurs[kCatCount] = {}, depthlessClient[kCatCount] = {}, depthlessNone[kCatCount] = {};
            uint32_t after[kCatCount] = {}, afterNone[kCatCount] = {};
            uint32_t unfoggedBlend[12] = {};   // the unfogged draws after the pass, by EGxBlend, fogged by RetailFogUnfoggedDraws
            uint32_t frames = 0, lateFrames = 0;
            /// Outside the world (from OnWorldRenderEnd to the next OnWorldRender: the interface, its model scenes, the
            /// portraits): the draws, those that met the sky fog still ours, those whose fog row was ours or neutral.
            uint32_t outside = 0, outsideLate = 0, outsideRows = 0;
            uint64_t since = 0;
        };

        /// The late phase of a frame, kept for the line told when RetailFogLateDraws or its mask is turned off in play (the
        /// moment the user sees the screen all one colour): what was handed to the client and what its draws did with it.
        struct LateSnapshot
        {
            uint32_t frame = 0;
            bool swapped = false;
            DNFogInfo ours{}, client{};
            float k = 0.0f, opaque = 0.0f, farClip = 0.0f, worldFarClip = 0.0f;
            uint32_t draws[kCatCount] = {}, unfogged[kCatCount] = {}, depthWriting[kCatCount] = {};
            uint32_t blends[12] = {};
            uint32_t setFogCalls = 0;
            float setFogMinStart = 0.0f, setFogMinEnd = 0.0f, setFogMaxEnd = 0.0f, setFogMaxRate = 0.0f;
        };

        /// What the models' and map objects' fog row (vertex c30, sent by CShaderEffect::SetFogEnabled 0x00873390) holds:
        /// the sky's taken off (neutral), a fog of its own, or no fog (the material is unfogged).
        enum class Row30 { Other, Neutral, Off };
        /// A draw that writes no depth leaves the depth behind it in the scene's buffer: the pass fogs that pixel by the
        /// depth behind (or, over the cleared depth, not at all), so such a draw keeps the client's fog (its row put back for
        /// the draw: CGxDeviceD3d::Draw 0x006A3620 sends the cached rows in IStateSync before it draws).
        using DrawFn = void(__fastcall*)(void* self, void* edx, void* batch, int32_t indexed);

        enum Reason : uint32_t
        {
            kNoScene, kSceneOff, kSizes, kNoFogState, kFogInactive, kNoRecord, kGpu, kNoPass, kNoTexture, kReasons
        };

        /// The world's projection and viewport in SceneApi.h's terms, read from the client's device (CGxDevice::m_projNative,
        /// the matrix handed to the renderer, and m_viewport), as wxl-modern-scene's Runtime::CaptureProjection reads them.
        struct NativeProjection
        {
            bool valid = false;
            float depthRange[4] = {};   ///< zMin, 1 / (zMax - zMin), projA, projB
            float lens[2] = {};
            float window[4] = {0.0f, 0.0f, 1.0f, 1.0f};
            float zMin = 0.0f, zMax = 1.0f, u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
        };

        /// The last minute's native passes, told once a minute; the first written and every new refusal told at once.
        struct NativeTally
        {
            uint32_t written = 0, atLiquid = 0, atEnd = 0, refused = 0, noProjection = 0, frames = 0;
            uint64_t since = 0;
        };

        struct VolumeTally
        {
            uint32_t volumes = 0, cells = 0, waiting = 0;
            uint32_t types[8] = {}, counts[8] = {};
            uint32_t typeCount = 0;
        };

        // --- FogFrame.cpp: the frame, the fog state of wxl.scene.fog and what the passes kept of it ---

        /// This frame: the client's fog is taken off the opaque world (active), and whether the pass has run.
        extern bool g_active;
        extern bool g_drawn;
        extern uint32_t g_frames;
        extern uint32_t g_terrainRows, g_batchRows, g_batchKept, g_liquidPasses;
        extern bool g_inWorld;
        extern uint32_t g_frameDraws, g_frameWorld, g_frameModels;

        /// The opaque distance of the state the last height fog pass drew with, for the logs.
        extern float g_opaque;
        /// The fog we hand the client, watched each frame: the ramp's k (wxl.scene.fog's density), the sky fog we put in
        /// DNInfo::m_fog, the client's own. Aberrant (not finite, an end under 10 yards) is never handed on and told once with
        /// everything; the minute's extremes told.
        extern bool g_fogBadTold, g_clientFogBadTold;
        extern float g_minOpaque, g_maxK, g_minLateEnd, g_minClientEnd;
        extern uint32_t g_rampRefused, g_lateRefused;
        extern bool g_told[kReasons];
        /// The light state the record of this frame was made from is the one held (wxl.scene.fog lightHeld).
        extern bool g_heldThisFrame;
        /// The record this frame's passes drew with, for the fog wall's colour and the water (valid while g_recordFrame is
        /// this frame).
        extern FogRecord g_record;
        extern uint32_t g_recordFrame;
        /// The light colours of the last record a pass drew with (wxl.scene.fog ambient and direct), for the native wall's sun
        /// and its volumes' ambient; g_lightFrame ~0 before any.
        extern float g_ambient[3], g_direct[3];
        extern uint32_t g_lightFrame;

        int32_t MapId();
        void Tell(Reason reason, const char* why);
        DayNight::DNInfo& Info();
        wxl::Scene* SceneNow();
        /// wxl.scene.fog's state of this frame in `out`; false (told once) when the service is not published or its state
        /// lacks the members the drawing reads.
        bool ReadFog(WXL_SceneFogState& out);
        /// This frame's state with a record (ReadFog, recordValid): the light it was made from kept (g_heldThisFrame,
        /// g_ambient, g_direct), the fog style at `camera` chosen for the wall and the volumes. False: no record this frame.
        bool FrameFog(WXL_SceneFogState& out, const C3Vector& camera);
        /// The state's record as the passes read it.
        FogRecord RecordIn(const WXL_SceneFogState& state);
        /// The state's view rows (world axes to view space, and back); false when it holds none this frame.
        bool ViewOf(const WXL_SceneFogState& state, float (&toView)[3][4], float (&toWorld)[3][4]);
        /// Whether wxl.light has a state at the camera (the world is lit by the retail tables), and its LightParams set.
        bool RetailServed(uint32_t* paramsId = nullptr);
        /// The liquid type the camera is under, 0 when none.
        int32_t UnderwaterLiquid();
        C3Vector CameraPosition();
        /// Whether the map is one whose sky is never meant to be seen (a cavern): its sky covered at every angle.
        bool ClosedMap();
        /// Whether the sky (the cleared depth) is covered by the view's end colour: the far clip cut short by the scene
        /// (what the cut opens would show the client's sky dome through the far walls), or a closed map.
        bool CoverSky(const WXL_SceneFogState& state);

        // --- FogInstall.cpp: what is installed and followed ---

        extern bool g_installed;
        extern bool g_heightOn;
        extern bool g_volumesOn;
        extern wxl::Interception g_setFog, g_terrainFog;

        // --- FogPass.cpp ---

        extern IDirect3DDevice9* g_device;
        void TellDepthless();
        void AfterPass();

        // --- ClientFog.cpp: the client's fog taken off the opaque world and given back ---

        extern Row30 g_row30;
        extern bool g_swapped;
        /// The ramp of the state the last height fog pass drew with (wxl.scene.fog rampValid, rampRow, colour): the retail
        /// fog as the client's ramp draws it, for the draws that write no depth and the draws after the pass.
        extern bool g_retailRowValid;
        extern float g_retailRow[4];
        extern float g_retailColour[3];
        void SetRow(uintptr_t at);
        void AfterSetFog(float start, float end, float rate);
        void SwapLiquidFog(bool on);
        void AfterFogEnabled(uint32_t on);
        CImVector ColourInt(const float (&rgb)[3]);
        /// The height fog pass draws with `state`: its ramp kept for the client's draws, its opaque distance for the logs.
        void TakeRamp(const WXL_SceneFogState& state);
        void OutdoorRows(float (&row)[4], float (&colour)[4], CImVector& colourInt);
        void GiveFogBack();

        // --- LateDraws.cpp: the draws after the pass and the count of those the pass does not reach ---

        extern bool g_lateOn;
        /// Which draws after the pass take the late fog (RetailFogLateDrawsMask): 1 the second liquid pass, 2 the models'
        /// CM2Scene::Draw(1), 4 weather, 8 everything else after the pass (then the fog stays from the pass to the end).
        extern uint32_t g_lateMask;
        extern bool g_lateArmed;   // this frame's pass drawn: a category in the mask may take the late fog
        extern Category g_cat;
        extern EscapeTally g_escape;
        /// The draws after the pass (the second liquid pass, the ripples, weather, CM2Scene::Draw(1): the blended models,
        /// the models fading between levels of detail among them) read the client's sky fog (DNInfo::m_fog: SetFogParams for
        /// models, Liquid::CClientEnv::SetupFogAndLight for liquids) when they draw: while they do, it is the retail fog as
        /// the client's ramp draws it (start 0, end n s_fogMul / k, rate n, with n and k from wxl.scene.fog's ramp row, the
        /// colour its colour at the opaque distance; the approximation the scene chose, as for the depthless draws).
        extern bool g_late;
        extern LateSnapshot g_snapNow, g_snapLast;
        extern wxl::Hook<DrawFn> g_draw;
        extern uint32_t g_depthlessDraws;
        void __fastcall DrawDetour(void* self, void* edx, void* batch, int32_t indexed);
        void LateFog(bool on);
        void LateCategory(uint32_t bit, bool on);
        void TellEscapes();

        // --- LiquidVolumes.cpp: the fog volumes of the liquids ---

        /// The chunks the client prepared to draw this frame (CMapChunk::RenderPrep), for their fog volumes.
        extern std::vector<CMapChunk*> g_chunks;
        extern std::vector<device::VolumeDraw> g_draws;
        void BuildVolumes(const C3Vector& camera, float seconds, VolumeTally& tally);
        void TellVolumes(const VolumeTally& t);
        uint32_t NativeLiquids(const C3Vector& camera, const styles::Style& style, volumetric::Sources& out);

        // --- FogNative.cpp: the native pass (wxl.gxnative) ---

        /// RetailFogNative: the height fog as a native pass under such a renderer. Off: the client's fog there.
        extern bool g_nativeOn;
        /// This frame's world is fogged by the native pass (chosen at OnWorldRender).
        extern bool g_frameNative;
        /// The one taken at OnWorldSceneEnd, for a pass at the world's end (after it, CGWorldFrame::RenderWorld 0x004FAF90 has
        /// put back the projection it found on entry).
        extern NativeProjection g_sceneProjection;
        extern uint32_t g_sceneProjectionFrame;
        extern NativeTally g_nativeTally;
        /// The world's projection as the world was drawn: read at a liquid pass, inside CGWorldFrame::OnWorldRender's
        /// own viewport (its depth range 0..0.94: wxl/d3d9/WorldDepth.hpp). FFX::Finish and OnWorldSceneEnd come after the
        /// client put the outer viewport back (0..1): a native pass written there reads the window's depth with the world's range.
        extern NativeProjection g_worldProjection;
        extern uint32_t g_worldProjectionFrame;
        const wxl::GxNative* NativeNow();
        NativeProjection ReadProjection();
        NativeProjection WorldDepthOf(NativeProjection p, const char* where);
        void PassNative(bool atLiquid);
        void TellNative();

        // --- FogWallCall.cpp: the fog wall's call ---

        void Wall(const char* where, bool onDevice);
    }
}
