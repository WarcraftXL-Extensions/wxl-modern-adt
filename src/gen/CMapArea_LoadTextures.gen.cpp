// SPDX-License-Identifier: GPL-3.0-or-later
// CMapArea::LoadTextures. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMapArea.hpp"
#include "wxl/offsets/SFile.hpp"
#include "wxl/offsets/TSFixedArray.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto TSFixedArray_CMapAreaTexture_ReallocData = reinterpret_cast<void(__fastcall*)(TSFixedArray_CMapAreaTexture*, void*, uint32_t)>(::wxl::offsets::TSFixedArray_CMapAreaTexture::ReallocData);
            inline const auto SFile_IsStreamingMode = reinterpret_cast<int32_t(__cdecl*)()>(::wxl::offsets::SFile::IsStreamingMode);
            inline const auto CMapArea_LoadTerrainTexture = reinterpret_cast<void(__fastcall*)(CMapArea*, void*, CMapAreaTexture *, int32_t)>(::wxl::offsets::CMapArea::LoadTerrainTexture);
        }
    }

    // TSBaseArray<CMapAreaTexture>::Count, inlined in Wow.exe: a function of its own here.
    static uint32_t __cdecl TSBaseArray_CMapAreaTexture_Count(TSBaseArray_CMapAreaTexture* self)
    {
        using T [[maybe_unused]] = CMapAreaTexture;
        return self->m_count;
    }

    // TSGrowableArray<CMapAreaTexture>::CalcChunkSize, inlined in Wow.exe: a function of its own here.
    static uint32_t __cdecl TSGrowableArray_CMapAreaTexture_CalcChunkSize(TSGrowableArray_CMapAreaTexture* self, uint32_t count)
    {
        using T [[maybe_unused]] = CMapAreaTexture;
        uint32_t maxchunk = 256 / sizeof(T) > 8 ? 256 / sizeof(T) : 8;

        if (count >= maxchunk) {
            self->m_chunk = maxchunk;
            return maxchunk;
        }

        uint32_t result = count;

        for (uint32_t bits = count & (count - 1); bits; bits &= bits - 1) {
            result = bits;
        }

        return result ? result : 1;
    }

    // TSGrowableArray<CMapAreaTexture>::New, inlined in Wow.exe: a function of its own here.
    static CMapAreaTexture * __cdecl TSGrowableArray_CMapAreaTexture_New(TSGrowableArray_CMapAreaTexture* self)
    {
        using T [[maybe_unused]] = CMapAreaTexture;
        uint32_t newcount = self->m_count + 1;

        if (newcount > self->m_alloc) {
            uint32_t chunk = self->m_chunk ? self->m_chunk : TSGrowableArray_CMapAreaTexture_CalcChunkSize(self, newcount);

            if (newcount % chunk) {
                newcount += chunk - newcount % chunk;
            }

            stock::TSFixedArray_CMapAreaTexture_ReallocData(self, nullptr, newcount);
        }

        T* element = &self->m_data[self->m_count++];

        return new (element) T;
    }

    // CMapArea::LoadTextures, Wow.exe 0x007D6D20 (thiscall).
    void __fastcall CMapArea_LoadTextures(CMapArea* self, void* /* edx */, char * fileNames, uint32_t fileNamesSize)
    {
        uint32_t offset = 0;
        int32_t streaming = stock::SFile_IsStreamingMode();

        self->m_textures.m_chunk = 16;

        if (!fileNamesSize) {
            return;
        }

        do {
            CMapAreaTexture* areaTexture = TSGrowableArray_CMapAreaTexture_New(&(self->m_textures));
            areaTexture->m_textureName = &fileNames[offset];
            areaTexture->m_texture = nullptr;

            if (!streaming) {
                stock::CMapArea_LoadTerrainTexture(self, nullptr, &self->m_textures.m_data[TSBaseArray_CMapAreaTexture_Count(&(self->m_textures)) - 1], TSBaseArray_CMapAreaTexture_Count(&(self->m_textures)) - 1);
            }

            while (fileNames[offset]) {
                offset++;
            }

            offset++;
        } while (offset < fileNamesSize);
    }
}
