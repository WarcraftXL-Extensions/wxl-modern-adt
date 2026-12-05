// SPDX-License-Identifier: GPL-3.0-or-later
// The shared parts of the height blend test: the client's ShaderCreate, file layer and texture loader stood in for, the
// draw log read back, and a split tile's texture tables. One executable, two test files: HeightBlendTest.cpp (the heights
// and main) and HeightBlendDrawsTest.cpp (the draws).

#pragma once

#include "Check.hpp"
#include "DrawScene.hpp"

#include "draw/Heights.hpp"
#include "draw/ProgramSlots.hpp"
#include "native/Natives.hpp"

#include "wxl/offsets/CGxShader.hpp"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <sstream>
#include <string>

namespace height_blend_test
{
    using namespace drawfx;
    namespace native = wxl_modern_adt::native;
    namespace draw = wxl_modern_adt::draw;
    namespace bind = wxl_modern_adt::bind;
    namespace slots = wxl_modern_adt::draw::slots;
    using test::Check;

    inline auto& MapFlags() { return Global<SMMapHeader>(off::CMap::header).m_flags; }

    // --- the client's ShaderCreate, file layer and texture loader, stood in for ---

    inline CGxShader g_pool[3000];
    inline uint32_t g_poolUsed = 0;
    inline bool g_refuse = false;
    inline std::map<const CGxShader*, std::string> g_names;
    inline std::string g_folder;

    /// The client's heap, which the programs' embedded code is allocated from.
    inline void* __stdcall HeapAlloc(size_t size, const char*, int32_t, uint32_t) { return std::calloc(size ? size : 1, 1); }
    inline int32_t __stdcall HeapFree(void* p, const char*, int32_t, uint32_t) { std::free(p); return 1; }

    inline void __fastcall ShaderCreate(void*, void*, CGxShader** shaders, uint32_t, const char* path, const char* name, uint32_t count)
    {
        g_folder = path;
        for (uint32_t k = 0; k < count && g_poolUsed < 3000; ++k) {
            CGxShader& s = g_pool[g_poolUsed++];
            std::memset(&s, 0, sizeof s);
            s.m_loaded = 1;
            s.m_valid = g_refuse ? 0 : 1;
            shaders[k] = &s;
            g_names[&s] = std::string(name) + ":" + std::to_string(k);
        }
    }

    inline std::set<std::string> g_present;
    inline std::vector<std::string> g_loaded;
    inline int32_t __stdcall OpenFile(const char* name, void** file)
    {
        std::string key(name);
        for (char& c : key)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return *file = g_present.count(key) ? reinterpret_cast<void*>(1) : nullptr, *file != nullptr;
    }
    inline int32_t __stdcall CloseFile(void*) { return 1; }
    inline CTexture* __cdecl LoadTexture(const char* name)
    {
        g_loaded.emplace_back(name);
        return FakeTexture(8 + static_cast<uint32_t>(g_loaded.size()) % 12);
    }
    inline int __cdecl NameOr(uint32_t id, const char* ext, char* out, uint32_t size)
    {
        if (id >= 100 && id < 200)
            return std::snprintf(out, size, "tileset\\byid\\%u_h.%s", id, ext), 1;
        return std::snprintf(out, size, "fdid\\%u.%s", id, ext), 0;
    }

    /// The client's single-pass program bound for the chunk: its name in the shader list.
    inline void BindClient(const char* key)
    {
        static char keys[8][32];
        static uint32_t at = 0;
        char* k = keys[at++ % 8];
        std::snprintf(k, 32, "%s", key);
        *reinterpret_cast<const char**>(reinterpret_cast<uint8_t*>(&g_shaders[5]) + ::wxl::offsets::CGxShader::fields::m_key_m_str) = k;
    }

    inline std::vector<std::string> Tokens(const std::string& line)
    {
        std::istringstream in(line);
        std::vector<std::string> out;
        for (std::string t; in >> t;)
            out.push_back(t);
        return out;
    }
    inline uint32_t StateAt(const std::string& draw, uint32_t state) { return std::stoul(Tokens(draw)[3 + state], nullptr, 16); }
    inline std::vector<std::string> Draws(const std::vector<std::string>& log)
    {
        std::vector<std::string> out;
        for (const std::string& l : log)
            if (l.rfind("draw ", 0) == 0)
                out.push_back(l);
        return out;
    }
    inline uint32_t GxOf(const void* texture) { return texture ? static_cast<uint32_t>(reinterpret_cast<uintptr_t>(texture) + 0x100) : 0; }
    inline uint32_t Ptr(const void* p) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p)); }
    inline std::string NameAt(const std::string& draw)
    {
        const auto* s = reinterpret_cast<const CGxShader*>(static_cast<uintptr_t>(StateAt(draw, GxRs_PixelShader)));
        const auto it = g_names.find(s);
        return it == g_names.end() ? "the client's" : it->second;
    }
    inline bool RowWritten(const std::vector<std::string>& log, uint32_t index, const float v[4])
    {
        char line[96];
        std::snprintf(line, sizeof line, "row 1 %u %X %X %X %X", index, Bits(v[0]), Bits(v[1]), Bits(v[2]), Bits(v[3]));
        for (const std::string& l : log)
            if (l == line)
                return true;
        return false;
    }

    // --- a split tile's texture tables: MTXP (flags, heightScale, heightOffset, 0), MHID, names ---

    struct Tables
    {
        uint32_t mtxp[8][4] = {};
        uint32_t mhid[8] = {};
        char names[8][48] = {};
    };

    inline uint32_t FloatBits(float f) { return Bits(f); }
    inline float FloatOf(uint32_t bits)
    {
        float f;
        std::memcpy(&f, &bits, 4);
        return f;
    }

    /// The scene's area made a split tile with these tables, its heights loaded as the native ProcessIffChunks loads them.
    inline bind::SplitArea* Split(Scene& s, Tables& t, bool withMhid)
    {
        for (uint32_t k = 0; k < 8; ++k)
            s.textures[k].m_textureName = t.names[k];
        bind::SplitArea* split = bind::FindSplit(&s.area);
        if (!split)
            split = bind::BeginSplit(&s.area);
        split->textureFlags = &t.mtxp[0][0];
        split->textureFlagStride = 4;
        split->textureFlagCount = 8;
        split->heightIds = withMhid ? t.mhid : nullptr;
        split->heightIdCount = withMhid ? 8 : 0;
        draw::LoadHeights(&s.area, *split);
        return split;
    }

    inline void EndSplit(Scene& s)
    {
        if (bind::SplitArea* split = bind::FindSplit(&s.area)) {
            draw::ReleaseHeights(*split);
            bind::EndSplit(split);
        }
    }

    inline Tables Retail()
    {
        Tables t;
        const float scale[8] = {1.0f, 2.5f, 0.0f, 0.75f, 1.25f, 3.0f, 0.5f, 2.0f};
        const float offset[8] = {0.5f, 0.0f, 1.0f, 0.25f, 1.0f, 0.5f, 0.125f, 0.0f};
        for (uint32_t k = 0; k < 8; ++k) {
            t.mtxp[k][0] = (k % 3) << 4;   // texture scale 0, 1, 2
            t.mtxp[k][1] = FloatBits(scale[k]);
            t.mtxp[k][2] = FloatBits(offset[k]);
            t.mhid[k] = 100 + k;
            std::snprintf(t.names[k], sizeof t.names[k], k % 2 ? "tileset\\a\\t%u_s.blp" : "tileset\\a\\t%u.blp", k);
            g_present.insert("tileset\\byid\\" + std::to_string(100 + k) + "_h.blp");
        }
        return t;
    }

    // --- the checks, called by main ---

    void Heights();
    void OneDraw();
    void Parts();
    void RawAlphas();
    void ClientsOwn();
}
