// SPDX-License-Identifier: GPL-3.0-or-later
// The retail water's textures and native resources: a type's normal map, foam and surface textures through the client's own
// texture cache, and the BC5 normal maps the client cannot make (see RetailWater.hpp).

#include "water/WaterShared.hpp"

#include "draw/ClientTexture.hpp"

#include "wxl/Log.hpp"
#include "wxl/offsets/CTexture.hpp"
#include "wxl/offsets/free/S.hpp"
#include "water/Bc5Blp.hpp"
#include "water/WaterDevice.hpp"

#include <string>
#include <vector>

namespace wxl_modern_adt::water::detail
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace off = ::wxl::offsets;

        struct NativeNormal
        {
            std::string name;
            IDirect3DTexture9* texture = nullptr;
            int mode = -1;   // the mode it was made in
        };
        std::vector<NativeNormal> g_natives;
        uint32_t g_madeAti2 = 0, g_madeDecoded = 0, g_notBc5 = 0, g_refused = 0;

        /// The type's normal map (Texture[2]: XTextures\ocean\newoceanbump.blp on the water rows; a normal map by its
        /// content, rg about 0.5 and b 1, as procwater's t5 reads it, 001.asm l.35-43), through the client's own texture
        /// cache, wrapped. Null until it is loaded (the client's water draws meanwhile).
        /// The first asks of each texture told: its handle, its pending read (m_asyncObject) and device texture (m_gxTex), what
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
            wxl::Log::Info("retail water: texture {} ask {}: handle {}, async {}, gx texture {}, TextureGetGxTex {}, loaded {}", name, entry->asks,
                           handle, *reinterpret_cast<void* const*>(bytes + off::CTexture::fields::m_asyncObject),
                           *reinterpret_cast<void* const*>(bytes + off::CTexture::fields::m_gxTex),
                           static_cast<void*>(tex), loaded);
            entry->done = ready;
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
    }

    int g_ati2 = -1;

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
}
