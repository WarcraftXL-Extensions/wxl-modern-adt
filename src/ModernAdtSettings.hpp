// SPDX-License-Identifier: GPL-3.0-or-later
// What wxl-modern-adt turns on. The extension's own Direct3D 9 programs are not built in this version, so the retail water,
// the fog passes and the colour grading stay off, and the native passes are off by default. What remains is Enabled (off:
// the client's own path), the doodad and horizon studies, the settings a player adjusts and the traces and tools.
// Read once at start: a change takes effect on the next launch.

#pragma once

#include <wxl/Annotate.hpp>

#include <string>

struct WXL_SETTINGS("ModernAdt") ModernAdtSettings
{
    /// Read terrain files of newer clients natively. Off: every group below is off.
    WXL_SETTING() bool Enabled = true;
    /// A map's texture blob (<map>.tex) of newer clients, whose textures are named by FileDataID: laid with names the
    /// client's hash can key (read as the client reads it, it crashes the unload of the map).
    WXL_SETTING() bool TextureBlobs = true;
    /// Blend meshes of newer tiles (MBMH, drawn by their chunks' MCBB): the base of a placed map object faded into the
    /// terrain under it, lit and fogged as that terrain. A reconstruction, not a newer client's own draw; followed live.
    WXL_SETTING() bool BlendMeshes = false;
    /// A split tile's doodads made only once the client could draw them: within their size's draw distance (as the
    /// client sorts them, environmentDetail followed) plus FarCreateMargin, told by the tile's far file (_obj1) before
    /// any model loads; the same doodads drawn, fewer placements and models held. Off: all made with their chunk.
    WXL_SETTING() bool FarCreate = true;
    /// Yards added to a doodad's draw distance before it is made: its model has that long to load.
    WXL_SETTING(range(50, 1000)) int FarCreateMargin = 150;
    /// Doodads made at most each frame as they come in reach (the loading screen makes all those in reach at once).
    WXL_SETTING(range(16, 100000)) int FarCreatePerFrame = 256;
    /// With FarCreate: a doodad freed again (the client's own way) once its chunk has been far behind it, past its draw
    /// distance plus FarFreeMargin, for FarFreeAfter seconds; never within 300 yd of the camera or the player.
    WXL_SETTING() bool FarFree = true;
    /// Seconds a doodad stays past its distance before it is freed.
    WXL_SETTING(range(1, 120)) int FarFreeAfter = 5;
    /// Yards past its making distance before a doodad may be freed (it is made again on the way back).
    WXL_SETTING(range(25, 1000)) int FarFreeMargin = 100;
    /// Far map objects of a split tile's _obj1 on the horizon past the far clip, as the client draws the low-detail
    /// file's (silhouettes), each placement once; only map objects with LOD levels, drawn at their coarsest by the map
    /// object extension. Off until that extension draws the horizon.
    WXL_SETTING() bool FarHorizon = false;
    /// A far map object joins the horizon when its radius is at least this many thousandths of its distance.
    WXL_SETTING(range(5, 200)) int FarHorizonRatio = 30;
    /// Far map objects on the horizon at most.
    WXL_SETTING(range(16, 4096)) int FarHorizonMaxPlacements = 512;
    /// Far map objects behind the map's occlusion heights (<map>_occ.wdt, when the map has one) left off the horizon.
    WXL_SETTING() bool FarHorizonOcclusion = true;
    /// A second minimap translate table read beside the client's (Textures\Minimap\Extra\md5translate.trs): the minimap
    /// tiles a newer map's export brings, found by the client's own lookup.
    WXL_SETTING() bool Minimap = true;
    /// A lookup table's FileDataID used instead of the light state's, to look at one (the file named by wxl.fdid, else
    /// fdid\<id>.blp); 0: the light state's.
    WXL_SETTING(range(0, 99999999)) int ColorGradingForce = 0;
    /// The draws after the retail fog's pass (the second liquid pass: the water; weather; the blended models, those fading
    /// between levels of detail among them) take the retail fog through the client's own (its ramp made an exponential;
    /// not confirmed). Off: the client's sky fog, weak on retail maps. Followed live.
    /// Off by default: with it on, the screen went all the fog's colour at some camera poses (to find; turned off in play, the
    /// log tells the last frame's late phase).
    WXL_SETTING() bool RetailFogLateDraws = false;
    /// Which of those draws take it (to narrow the screen all one colour down): 1 the second liquid pass (the water), 2 the
    /// models' CM2Scene::Draw(1), 4 weather, 8 everything after the pass (the fog in place from the pass to the end, as
    /// before). Followed live; a change in play tells the last frame's late phase.
    WXL_SETTING(range(0, 15), step = 1) int RetailFogLateDrawsMask = 15;
    /// On retail maps, the client's far clip (World::s_farClip, the farclip CVar's) brought down to this many yards: the
    /// camera's far plane, so the terrain, map objects and models past it are neither culled in nor drawn, and the far chunks
    /// not loaded (fog/ViewDistance.hpp). Never above the client's own; neither the CVar nor WTF is written. 0: the client's.
    /// The value is a chosen one. Followed live.
    WXL_SETTING(range(0, 1583), step = 25) float RetailViewDistance = 1000.0f;
    /// A fog wall at the frontier of a map's playable area (fog/FogWall.hpp): a dense fog rising as the camera nears it, whole
    /// past it, hiding what lies beyond (the server sends the player back when he crosses it); drawn over the whole world at
    /// its end. Only the maps the server's boundary file (map_boundary.json beside the DLL) names. Ours, every number
    /// a chosen value. Off: no wall. Followed live; "fog wall:" lines tell the frontier and, each minute, the pass's cost.
    WXL_SETTING() bool RetailFogWall = true;
    /// The yards inside the frontier where the wall's fog starts (it is whole on the frontier). A chosen value. Followed live.
    WXL_SETTING(range(25, 1000), step = 25) int RetailFogWallInside = 150;
    /// A debug view of the fog wall: 1 the pass's whole cover in magenta (where it draws, at full opacity), to see that it
    /// reaches the screen; 0 the wall as drawn. Followed live; the line "fog wall: probe" reads the centre pixel back.
    WXL_SETTING(range(0, 1), step = 1) int RetailFogWallDebug = 0;
    /// After the camera jumps out of the wall's thick part (the server sends the player back into the town), the whole
    /// screen stays the fog's colour a quarter of a second, then clears over this many milliseconds: no cut from the fog to
    /// the town. 0: no veil. A chosen value. Followed live.
    WXL_SETTING(range(0, 10000), step = 100) int RetailFogWallVeil = 1500;
    /// Where wxl.light has no state at the camera (outside every Light of a map without a global one: Quillgrave past its
    /// lights), the height fog keeps the last state the map had at the camera instead of none at all (the world then
    /// unfogged). Off: no retail fog there. Followed live.
    WXL_SETTING() bool RetailFogHoldLight = true;
    /// A light row whose FogHeightCoefficients are all 0 (the older rows of lightdata.db2) shapes the height fog by a line:
    /// the main density (FogDensity) under FogHeight, the height density (FogHeightDensity) reached 1 / FogHeightScaler
    /// yards over it (not confirmed). Off: the four zeros taken as they are, the height density at every height (Greywake by day:
    /// 0.04 a yard, nothing seen past 75 yards). Followed live; the line "retail fog: LightParams ...: the height factor"
    /// tells which curve and where the fog becomes opaque.
    WXL_SETTING() bool RetailFogLinearHeightCurve = true;
    /// Under a renderer that draws the client's GX stream itself (wxl.gxnative: no Direct3D 9 device), the height fog as that
    /// renderer's native pass wxl-modern-adt/fog (shaders/fog.spv beside the DLL), at the same moment and with the same
    /// numbers as the Direct3D 9 pass, over the window's depth. Off: the client's own fog there. Direct3D 9 is not touched.
    /// Followed live; lines "retail fog (native)" tell the pass written or refused.
    /// Off by default: the native programs (.spv files) are built only with -DWXL_MODERN_ADT_NATIVE_PROGRAMS=ON.
    WXL_SETTING() bool RetailFogNative = false;
    /// Under a renderer that draws the client's GX stream itself (wxl.gxnative v3), the retail water drawn by native passes
    /// (shaders/water_*.spv beside the DLL): pre-water seabed depth capture, depth-only liquid mesh draws, then full-screen
    /// retail water shading (dual-layer waves, depth-checked refraction, SSR + live sky dome, foam, height fog). Off: the
    /// client's own water there. Direct3D 9 is not touched. Followed live; lines "retail water (native)".
    /// Off by default: the native programs (.spv files) are built only with -DWXL_MODERN_ADT_NATIVE_PROGRAMS=ON.
    WXL_SETTING() bool RetailWaterNative = false;
    /// Under a renderer that draws the client's GX stream itself (wxl.gxnative v3), screen-space Ground-Truth Horizon-Based
    /// Ambient Occlusion (shaders/ao_*.spv beside the DLL) drawn over the opaque world before height fog and
    /// water for soft contact shadows in crevices, under characters, piers, rocks, and buildings. Direct3D 9 is not touched.
    /// Followed live; lines "ambient occlusion (native)".
    /// Off by default: the native programs (.spv files) are built only with -DWXL_MODERN_ADT_NATIVE_PROGRAMS=ON.
    WXL_SETTING() bool RetailAmbientOcclusion = false;
    /// Strength of the native ambient occlusion contact shadows (0.0 off, 0.98 balanced default, up to 2.00 bold). Followed live.
    WXL_SETTING(range(0.0, 2.0), step = 0.05) float RetailAoStrength = 0.98f;
    /// World-space sampling radius of the native ambient occlusion in yards (0.40 tight crevices, 1.40 balanced default, up to 3.00 wide). Followed live.
    WXL_SETTING(range(0.4, 3.0), step = 0.05) float RetailAoRadius = 1.40f;
    /// Under a renderer that draws the client's GX stream itself (wxl.gxnative v4), volumetric screen-space sun shafts
    /// (godrays: shaders/sun_shafts.spv beside the DLL) masked by the 8-bit semantic stencil buffer and aligned to the
    /// skybox-aware sun direction. Direct3D 9 is not touched. Followed live; lines "sun shafts (native)".
    /// Off by default: the native programs (.spv files) are built only with -DWXL_MODERN_ADT_NATIVE_PROGRAMS=ON.
    WXL_SETTING() bool RetailSunShafts = false;
    /// Strength of the native volumetric sun shafts (0.0 off, 0.55 subtle cinematic default, up to 2.00 dramatic). Followed live.
    WXL_SETTING(range(0.0, 2.0), step = 0.05) float RetailSunShaftsStrength = 0.55f;
    /// Under a renderer that draws the client's GX stream itself and runs compute passes (wxl.gxnative version 2), the fog
    /// wall as a volumetric fog (fog/VolumetricFog.hpp, the programs vfog_*.spv beside the DLL): froxels filled by the wall,
    /// shaped by a moving noise and lit by the sun, then laid over the world by its depth. 1 the volumetric wall (its forms,
    /// wind and light from the fog style's wall members), 2 the same volume plain and unlit (the Direct3D 9 wall's look, to
    /// compare), 0 no wall there. Direct3D 9 is not touched. Every number is a chosen value. Followed live; lines "fog wall (native)".
    /// Off by default: the native programs (.spv files) are built only with -DWXL_MODERN_ADT_NATIVE_PROGRAMS=ON.
    WXL_SETTING(range(0, 2), step = 1) int RetailFogWallNative = 0;
    /// Under a renderer that draws the client's GX stream itself and runs compute passes (wxl.gxnative version 2), the map's
    /// volumetric fogs (VFOG of its _fogs.wdt) and its liquid fog volumes (liquids of a visual-only LiquidMaterial) as more
    /// sources of the same volumetric fog as the wall (fog/VolumetricFog.hpp): their densities added in its froxels, a VFOG
    /// as retail's material injection program fills them (its box or ellipsoid, edge, fades and phase; which field does what
    /// is not confirmed), a liquid fog under its surface. 1 as shipped (noise, lit by the sun and the ambient, shaped by the fog style's
    /// vfog... and liquidFog... members), 2 the same plain and unlit (to compare), 3 the debug view (the wall red, a VFOG
    /// green, a liquid fog blue), 0 none there. Their Direct3D 9 draws are not touched. Followed live; lines "fog volumes
    /// (native)" and "volumetric fog (native)".
    /// Off by default: the native programs (.spv files) are built only with -DWXL_MODERN_ADT_NATIVE_PROGRAMS=ON.
    WXL_SETTING(range(0, 3), step = 1) int RetailFogVolumesNative = 0;
    /// The fog styles of fog_styles.json beside the DLL (fog/FogStyles.hpp): by map, zone, area or place,
    /// the light row's fog moved (densities, heights, colours), read again when the file changes. No file: the retail fog.
    /// Off: the retail fog whatever the file says. Followed live; lines "fog styles:" tell the file and the style chosen.
    WXL_SETTING() bool RetailFogStyles = true;
    /// The lamps' grid as the camera moves into another of its 8-yard cells: the cells the old and new grids share kept,
    /// only the new ones summed (the same texels to the bit as a whole build; a whole build took about 5 ms, 260 to 500
    /// times a minute walking in the city). Off: built whole at each cell. Followed live; the line "volume fog: the lamps'
    /// grid" gives both costs.
    WXL_SETTING() bool RetailVolumeFogGridShift = true;
    /// A terrain chunk without buffers of its own (drawn through the device's stream buffers, its vertices and indices made
    /// again at each draw) has them made in ordinary memory, then copied whole into the device's buffers (the same bytes),
    /// instead of written field by field into the driver's memory. On at start: followed live after, the line "terrain buffers"
    /// counts each minute the chunks streamed and their time. Off at start: nothing hooked, nothing measured.
    WXL_SETTING() bool TerrainStreamScratch = false;
    /// The log, once a minute ("terrain stats"), from one frame in eight: the processor time of the terrain's single pass,
    /// a chunk's part by part (its setup: layers, lighting, the lights chosen with the map lights' links, the device's
    /// lights and fog; its draw: the vertex program with TerrainLightsVertex, the device's draw, its constants and states).
    /// Nothing drawn changes; its links cost a little on every frame (estimated under 0.1 ms). Read at start. A diagnostic: off
    /// by default.
    WXL_SETTING() bool TerrainStats = false;
    /// A debug view of the volumes: 1 their density alone (white fog), 2 lit by the light's colours alone (no lamps), 3 lit by
    /// the lamps alone; 0 the fog as drawn.
    WXL_SETTING(range(0, 3), step = 1) int RetailVolumeFogDebug = 0;
    /// The sound emitters of retail maps (SoundEmitters.db2 through wxl-db2's wxl.db2): each made with the chunk that holds
    /// it and ended with it, played as the client plays a chunk's own (its kit's distances); phased or conditional ones
    /// left out. Off: only the files' own emitters (MCSE).
    WXL_SETTING() bool SoundEmitters = true;
    /// Line emitters (SoundEmitterPillPoints) played from their point nearest the listener, moved as it moves (a chosen
    /// behaviour: the client has only points). Off: left out, counted in the log.
    WXL_SETTING() bool SoundEmitterLines = true;
    /// The map lights with an animation (MLTA: sine, noise, noise step) flicker; how strong and how fast are chosen values.
    /// Followed live.
    WXL_SETTING() bool MapLightFlicker = true;
    /// The log tells, each minute, the draws whose lights changed from one frame to the next with the same sphere, and at
    /// most one a second near the camera with its lights before and after (map lights probe). Followed live. A diagnostic:
    /// off by default.
    WXL_SETTING() bool MapLightProbe = false;
    /// A terrain chunk's 4 lights are not chosen among the map lights (nor probed) inside the client's
    /// SetVertexShader: TerrainLightsVertex lights the chunk by every map light reaching it from its own rows and never reads
    /// those 4 (the choice cost some 5 us a chunk, 0.4 to 0.9 ms a frame in the city). The same picture. Off: chosen as for
    /// the other draws. Followed live.
    WXL_SETTING() bool MapLightTerrainSkipChoice = true;
    /// The map lights' processor time told part by part once a minute ("map lights cost:"): the lights chosen for the draws
    /// after the client's CM2Scene::SelectLights by kind of draw (the client's function, our choice, our counts), the
    /// terrain's program, the wxl.maplight service and the lights' colours, in ms a frame; with MapLightChoiceKeep off, what
    /// keeping the draws' choices would do (the draws whose sphere was kept, and whether the kept choice was the same).
    /// Each draw's parts are read off the processor's time stamp counter. Nothing drawn changes. Followed live.
    WXL_SETTING() bool MapLightCost = true;
    /// A draw's map lights chosen once for its sphere and given again at the next draws of the very same
    /// sphere, while the map's lights and their scale (the day) stay and no light of the client's is
    /// left in the draw: the choice depends on nothing else. One kept choice in 256 is chosen again and compared, the log
    /// counts those differing ("map lights cost: MapLightChoiceKeep"). The same picture. Off: chosen again at each draw.
    /// Followed live.
    WXL_SETTING() bool MapLightChoiceKeep = false;
    /// A chunk's ground box (the least and greatest of its 145 heights) and the map lights reaching
    /// it kept for the chunk's square instead of worked out at each draw (3.5 of a chunk's 4.4 us in the city); the rows
    /// are still written each draw with the frame's camera and colours. A chunk reached by more lights than the program
    /// reads is never kept, and one kept chunk in 256 is worked out again and compared ("map lights terrain: the processor
    /// time"). The same picture. Off: worked out at each draw. Followed live.
    WXL_SETTING() bool MapLightTerrainKeep = true;
};
