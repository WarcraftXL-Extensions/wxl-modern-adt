// SPDX-License-Identifier: GPL-3.0-or-later
// CMapArea::ProcessIffChunks. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMapArea.hpp"
#include "wxl/offsets/Liquid.hpp"
#include "wxl/offsets/free/S.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto SMemAlloc = reinterpret_cast<void *(__stdcall*)(size_t, const char *, int32_t, uint32_t)>(::wxl::offsets::SMemAlloc);
            inline const auto Liquid_CAreaData_ctor = reinterpret_cast<void(__fastcall*)(Liquid::CAreaData*, void*, const void *)>(::wxl::offsets::Liquid::CAreaData::ctor);
            inline const auto Liquid_CAreaData_SetData = reinterpret_cast<void(__fastcall*)(Liquid::CAreaData*, void*, const void *)>(::wxl::offsets::Liquid::CAreaData::SetData);
            inline const auto CMapArea_LoadTextures = reinterpret_cast<void(__fastcall*)(CMapArea*, void*, char *, uint32_t)>(::wxl::offsets::CMapArea::LoadTextures);
        }
    }

    // CMapArea::ProcessIffChunks, Wow.exe 0x007D6EF0 (thiscall).
    void __fastcall CMapArea_ProcessIffChunks(CMapArea* self, void* /* edx */)
    {
        SIffChunk* version = static_cast<SIffChunk*>(self->m_fileBuffer);
        uint8_t* header = reinterpret_cast<uint8_t*>(&version->m_data) + version->m_size + offsetof(SIffChunk, m_data);

        self->m_header = reinterpret_cast<SMAreaHeader*>(header);
        self->m_chunkInfo = reinterpret_cast<SMChunkInfo*>(&reinterpret_cast<SIffChunk*>(header + self->m_header->m_mcin)->m_data);
        char* textureNames = reinterpret_cast<char*>(&reinterpret_cast<SIffChunk*>(header + self->m_header->m_mtex)->m_data);
        self->m_doodadDef = reinterpret_cast<SMDoodadDef*>(&reinterpret_cast<SIffChunk*>(header + self->m_header->m_mddf)->m_data);
        self->m_mapObjDef = reinterpret_cast<SMMapObjDef*>(&reinterpret_cast<SIffChunk*>(header + self->m_header->m_modf)->m_data);
        self->m_m2FileNames = reinterpret_cast<char*>(&reinterpret_cast<SIffChunk*>(header + self->m_header->m_mmdx)->m_data);
        self->m_wmoFileNames = reinterpret_cast<char*>(&reinterpret_cast<SIffChunk*>(header + self->m_header->m_mwmo)->m_data);
        self->m_modelFilenamesOffsets = reinterpret_cast<uint32_t*>(&reinterpret_cast<SIffChunk*>(header + self->m_header->m_mmid)->m_data);
        self->m_wmoFilenamesOffsets = reinterpret_cast<uint32_t*>(&reinterpret_cast<SIffChunk*>(header + self->m_header->m_mwid)->m_data);

        if (self->m_header->m_flags & 0x1) {
            self->m_flyingBbox = reinterpret_cast<int16_t*>(&reinterpret_cast<SIffChunk*>(header + self->m_header->m_mfbo)->m_data);
        }

        if (self->m_header->m_mh2o && reinterpret_cast<SIffChunk*>(header + self->m_header->m_mh2o)->m_size) {
            void* mem = stock::SMemAlloc(sizeof(Liquid::CAreaData), ".\\MapArea.cpp", 0, 0);
            Liquid::CAreaData* liquid = mem ? (stock::Liquid_CAreaData_ctor(static_cast<Liquid::CAreaData*>(mem), nullptr, nullptr), static_cast<Liquid::CAreaData*>(mem)) : nullptr;
            self->m_liquid = liquid;
            stock::Liquid_CAreaData_SetData(liquid, nullptr, &reinterpret_cast<SIffChunk*>(header + self->m_header->m_mh2o)->m_data);
        }

        if (self->m_header->m_mtxf) {
            self->m_textureFlags = reinterpret_cast<int32_t*>(&reinterpret_cast<SIffChunk*>(header + self->m_header->m_mtxf)->m_data);
        }

        stock::CMapArea_LoadTextures(self, nullptr, textureNames, reinterpret_cast<SIffChunk*>(header + self->m_header->m_mtex)->m_size);

        self->m_doodadDefCount = reinterpret_cast<SIffChunk*>(header + self->m_header->m_mddf)->m_size / sizeof(SMDoodadDef);
        self->m_mapObjDefCount = reinterpret_cast<SIffChunk*>(header + self->m_header->m_modf)->m_size / sizeof(SMMapObjDef);
    }
}
