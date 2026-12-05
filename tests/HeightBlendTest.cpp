// SPDX-License-Identifier: GPL-3.0-or-later
// The height blend on made-up retail chunks: each texture's height from MTXP, MHID or its name; our programs bound
// beside the client's on every family, one draw up to four layers and parts past them; the raw alpha texture;
// the client's own draw wherever the height blend does not apply.
// This file holds the heights and main; the draws are HeightBlendDrawsTest.cpp, the stand-ins HeightBlendFixture.hpp.

#include "HeightBlendFixture.hpp"

#include "draw/Heights.hpp"
#include "draw/LayerPass.hpp"
#include "draw/Programs.hpp"
#include "bind/FileNames.hpp"

#include "wxl/offsets/CGxShader.hpp"
#include "wxl/offsets/free/S.hpp"

#include <cstdio>
#include <string>

namespace height_blend_test
{
    // --- the heights each texture gets ---

    void Heights()
    {
        MapFlags() = 0x84;
        Scene scene;
        const uint32_t none[8] = {};
        MakeScene(scene, 4, none, 0);
        Tables t = Retail();
        // Texture 2 says "no _h" (0, 1); 3 is a cube map; 5's id is named by no FileDataID table; 6's file is absent.
        t.mtxp[3][0] |= 0x1;
        t.mhid[5] = 7;
        t.mhid[6] = 106;
        g_present.erase("tileset\\byid\\106_h.blp");
        draw::ResetHeightCounters();
        g_loaded.clear(), g_closed.clear();
        bind::SplitArea* split = Split(scene, t, true);
        const auto* h = static_cast<const draw::TextureHeight*>(split->heights);
        bool ok = split->heightCount == 8 && g_loaded.size() == 4;
        for (uint32_t k : {0u, 1u, 4u, 7u})
            ok = ok && h[k].texture && h[k].scale == FloatOf(t.mtxp[k][1]) &&
                 h[k].offset == FloatOf(t.mtxp[k][2]);
        for (uint32_t k : {2u, 3u, 5u, 6u})
            ok = ok && !h[k].texture && h[k].scale == 0.0f && h[k].offset == FloatOf(t.mtxp[k][2]);
        ok = ok && g_loaded[0] == "tileset\\byid\\100_h.blp" && g_loaded[3] == "tileset\\byid\\107_h.blp";
        const auto n = draw::HeightNow();
        Check(ok && n.loaded == 4 && n.open == 4 && n.unnamed == 1 && n.missing == 1,
              "MHID: four _h textures loaded by FileDataID with their MTXP numbers; no _h for (0, 1), a cube map, an id no FileDataID table names, "
              "an absent file (scale 0, counted)");
        EndSplit(scene);
        Check(g_closed.size() == 4 && draw::HeightNow().open == 0, "the tile's _h textures closed when it goes");

        // By name (no MHID): "b_s.blp" looks for "b_h.blp" first, then "b_s_h.blp"; "b.blp" for "b_h.blp".
        Tables byName = Retail();
        g_present.insert("tileset\\a\\t0_h.blp");
        g_present.insert("tileset\\a\\t1_h.blp");
        g_present.insert("tileset\\a\\t3_s_h.blp");
        g_loaded.clear();
        draw::ResetHeightCounters();
        Split(scene, byName, false);
        Check(g_loaded.size() == 3 && g_loaded[0] == "tileset\\a\\t0_h.blp" && g_loaded[1] == "tileset\\a\\t1_h.blp" &&
                  g_loaded[2] == "tileset\\a\\t3_s_h.blp" && draw::HeightNow().missing == 4,
              "MTEX names: a diffuse's _h beside it (a specular diffuse's _s replaced, else kept), the others counted absent");
        EndSplit(scene);

        // A map not flagged for height texturing: nothing loaded.
        MapFlags() = 0x4;
        g_loaded.clear();
        bind::SplitArea* stockMap = Split(scene, byName, true);
        Check(g_loaded.empty() && !stockMap->heights, "a map without MPHD 0x80: no heights, no _h texture");
        EndSplit(scene);
    }
}

using namespace height_blend_test;

int main(int argc, char** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const char* exe = wxl::stock::ExePath(argc, argv);
    if (!exe) {
        std::printf("no Wow.exe (argument or WXL_WOW_EXE): skipped\n");
        return wxl::stock::kSkipped;
    }
    std::string why;
    if (!wxl::stock::Map(exe, why)) {
        Check(false, why.c_str());
        return test::Result();
    }
    draw::programs::Adopt(draw::programs::Build({})); // the library the module compiles at start
    drawfx::Install();
    using wxl::stock::Stub;
    Stub(off::CGxDevice::ShaderCreate, reinterpret_cast<const void*>(&ShaderCreate));
    Stub(off::SMemAlloc, reinterpret_cast<const void*>(&HeapAlloc));
    Stub(off::SMemFree, reinterpret_cast<const void*>(&HeapFree));
    Stub(off::SFileOpenFile, reinterpret_cast<const void*>(&OpenFile));
    Stub(off::SFileCloseFile, reinterpret_cast<const void*>(&CloseFile));
    Stub(off::CMap::LoadTexture, reinterpret_cast<const void*>(&LoadTexture));
    static WXL_FdidApi names{sizeof(WXL_FdidApi), WXL_FDID_API_VERSION, nullptr, nullptr, &NameOr};
    bind::UseNames(&names);
    draw::g_draw = {true, true, true};
    draw::g_height.on = true;
    bind::SetReleaseHook(&draw::ReleasePassTextures);
    Heights();
    OneDraw();
    Parts();
    RawAlphas();
    ClientsOwn();
    uint32_t filled = 0;
    for (uint32_t k = 0; k < g_poolUsed; ++k)
        filled += *reinterpret_cast<const uint32_t*>(reinterpret_cast<const uint8_t*>(&g_pool[k]) + off::CGxShader::fields::m_code_m_count) != 0;
    Check(g_folder.rfind("\\\\", 0) == 0 && g_folder.find("Shaders") == std::string::npos && filled > 0,
          ("the programs' folder names no container on disk, and their code is the embedded bytecode (" + std::to_string(filled) + " filled): " + g_folder).c_str());
    bind::UseNames(nullptr);
    return test::Result();
}
