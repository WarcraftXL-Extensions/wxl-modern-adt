// SPDX-License-Identifier: GPL-3.0-or-later
// The surface liquids (LiquidMaterial 13 procfel, 14 procswamp) drawn by our programs on the client's magma (see
// RetailWater.hpp).

#include "water/WaterShared.hpp"

#include "draw/Gx.hpp"
#include "draw/Programs.hpp"
#include "water/WaterDevice.hpp"
#include "water/WaterModel.hpp"

#include "wxl/Hook.hpp"
#include "wxl/Log.hpp"
#include "wxl/Scene.hpp"
#include "wxl/d3d9/SceneDepth.hpp"
#include "wxl/offsets/Liquid.hpp"

#include <cmath>

namespace wxl_modern_adt::water::detail
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace off = ::wxl::offsets;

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
            if (!draw::programs::Ready(draw::programs::Feature::RetailSurface) || !g_on || !g_device || !settings)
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
            if (!SlotSettled(kColourSlot) || !SlotSettled(wxl::d3d9::kSceneDepthSampler))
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
    }

    wxl::Hook<DrawFn> g_drawMagma;

    void __fastcall DrawMagma(void* self, void* edx, void* env, void* geom, void* anim, void* camera, void* world, void* sphere,
                              Liquid::CMaterialSettings* settings)
    {
        Timed([&] { DrawMagmaBody(self, edx, env, geom, anim, camera, world, sphere, settings); });
    }
}
