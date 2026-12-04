// SPDX-License-Identifier: GPL-3.0-or-later
// CMapArea::LoadTerrainTexture reading a split tile's texture flags at MTXP's 16-byte stride.

// baseline: gen/CMapArea_LoadTerrainTexture.gen.cpp 0xb71a2e91e431c08f

#include "gen/Types.gen.hpp"
#include "bind/SplitArea.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CGxDevice.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/S.hpp"
#include "wxl/offsets/free/T.hpp"

#ifndef STORM_MAX_STR
#define STORM_MAX_STR 0x7FFFFFFF
#endif

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace stock
        {
            inline const auto CGxDevice_Caps = reinterpret_cast<CGxCaps &(__fastcall*)(CGxDevice*, void*)>(::wxl::offsets::BSN::BSNEncodedObject_Battlenet_Presence_FieldVal_Protocol::GetEncoder);
            inline const auto CMap_LoadTexture = reinterpret_cast<CTexture *(__cdecl*)(const char *)>(::wxl::offsets::CMap::LoadTexture);
            inline const auto TextureCreateSolid = reinterpret_cast<CTexture *(__cdecl*)(const CImVector &)>(::wxl::offsets::TextureCreateSolid);
            inline const auto SStrCopy = reinterpret_cast<size_t(__stdcall*)(char *, const char *, size_t)>(::wxl::offsets::SStrCopy);
            inline const auto SStrChrR = reinterpret_cast<char *(__cdecl*)(const char *, char)>(::wxl::offsets::SStrChrR);
            inline auto& g_theGxDevicePtr = *reinterpret_cast<CGxDevice **>(::wxl::offsets::g_theGxDevicePtr);
            inline auto& CMap_enableSpecularTerrain = *reinterpret_cast<bool*>(::wxl::offsets::CMap::enableSpecularTerrain);
        }
    }

    // CImVector::CImVector, inlined in Wow.exe: a function of its own here.
    static void __cdecl CImVector_ctor(CImVector* self)
    {
        self->b = 0;
        self->g = 0;
        self->r = 0;
        self->a = 0;
    }

    /// A texture's flags: a split tile's MTXP entry (16 bytes, flags first) or MTXF entry, within the table; a
    /// one-file tile's MTXF entry as the client reads it.
    static uint32_t TextureFlags(const CMapArea* self, int32_t textureId)
    {
        if (const bind::SplitArea* split = bind::FindSplit(self)) {
            const uint32_t id = static_cast<uint32_t>(textureId);
            return split->textureFlags && id < split->textureFlagCount ? split->textureFlags[id * split->textureFlagStride] : 0;
        }

        return static_cast<uint32_t>(self->m_textureFlags[textureId]);
    }

    // CMapArea::LoadTerrainTexture, Wow.exe 0x007D6980 (thiscall).
    void __fastcall CMapArea_LoadTerrainTexture(CMapArea* self, void* /* edx */, CMapAreaTexture * areaTexture, int32_t textureId)
    {
        bool shaders = stock::CGxDevice_Caps(stock::g_theGxDevicePtr, nullptr).m_texTarget[1] && stock::CGxDevice_Caps(stock::g_theGxDevicePtr, nullptr).m_shaderTargets[0] && stock::CGxDevice_Caps(stock::g_theGxDevicePtr, nullptr).m_shaderTargets[4];

        uint8_t flags = 0;

        if (self->m_textureFlags) {
            flags = static_cast<uint8_t>(TextureFlags(self, textureId));
        }

        if ((flags & 0x1) || !stock::CMap_enableSpecularTerrain) {
            if (!(flags & 0x1) || shaders) {
                areaTexture->m_texture = stock::CMap_LoadTexture(areaTexture->m_textureName);
            } else {
                CImVector color = [&] { CImVector wxl_t; CImVector_ctor(&wxl_t); return wxl_t; }();
                color.b = 0x00;
                color.g = 0x00;
                color.r = 0x00;
                color.a = 0xFF;
                areaTexture->m_texture = stock::TextureCreateSolid(color);
            }
        } else {
            char fileName[256];
            stock::SStrCopy(fileName, areaTexture->m_textureName, STORM_MAX_STR);
            char* ext = stock::SStrChrR(fileName, '.');
            stock::SStrCopy(ext, "_s.blp", STORM_MAX_STR);
            areaTexture->m_texture = stock::CMap_LoadTexture(fileName);
        }
    }
}
