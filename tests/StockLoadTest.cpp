// SPDX-License-Identifier: GPL-3.0-or-later
// The generated tile parse functions against Wow.exe's own, on a tile of the client's own layout made up here.

#include "Check.hpp"
#include "StockImage.hpp"
#include "gen/Types.gen.hpp"

#include "wxl/offsets/CMapArea.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/formats/Chunks.hpp"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace wxl_modern_adt::gen
{
    void __fastcall CMapArea_ProcessIffChunks(CMapArea* self, void* edx);
    void __fastcall CMapChunk_ProcessIffChunks(CMapChunk* self, void* edx, bool a3);
    int16_t __fastcall CMapChunk_CreateIndices(CMapChunk* self, void* edx, char* buf, int32_t baseVertex);
}

namespace
{
    namespace stock = wxl::stock;
    namespace off = wxl::offsets;
    using namespace wxl_modern_adt::gen;
    using test::Check;
    using wxl::formats::Tag;

    struct TexturesCall
    {
        const char* names = nullptr;
        uint32_t size = 0;
        int calls = 0;
        bool operator==(const TexturesCall&) const = default;
    };
    TexturesCall g_textures;

    void __fastcall StubLoadTextures(CMapArea*, void*, char* names, uint32_t size)
    {
        g_textures.names = names, g_textures.size = size, ++g_textures.calls;
    }

    size_t Put(std::vector<uint8_t>& out, const char (&tag)[5], const std::vector<uint8_t>& data)
    {
        const size_t at = out.size();
        const uint32_t head[2] = {Tag(tag), static_cast<uint32_t>(data.size())};
        out.insert(out.end(), reinterpret_cast<const uint8_t*>(head), reinterpret_cast<const uint8_t*>(head) + 8);
        out.insert(out.end(), data.begin(), data.end());
        return at;
    }

    /// A tile as the client's own files lay it out: MVER, MHDR whose offsets name the chunks after it.
    std::vector<uint8_t> MakeTile(bool flyingBounds)
    {
        std::vector<uint8_t> file;
        Put(file, "MVER", {18, 0, 0, 0});
        const size_t mhdr = Put(file, "MHDR", std::vector<uint8_t>(64));
        const size_t data = mhdr + 8;
        auto slot = [&](int index, size_t at) {
            const uint32_t value = static_cast<uint32_t>(at - data);
            std::memcpy(&file[data + 4 * index], &value, 4);
        };
        slot(1, Put(file, "MCIN", std::vector<uint8_t>(256 * 16, 3)));
        slot(2, Put(file, "MTEX", {'a', '.', 'b', 'l', 'p', 0, 'b', 0}));
        slot(3, Put(file, "MMDX", {'m', 0}));
        slot(4, Put(file, "MMID", {0, 0, 0, 0}));
        slot(5, Put(file, "MWMO", {'w', 0}));
        slot(6, Put(file, "MWID", {0, 0, 0, 0}));
        slot(7, Put(file, "MDDF", std::vector<uint8_t>(36 * 3, 1)));
        slot(8, Put(file, "MODF", std::vector<uint8_t>(64 * 2, 2)));
        slot(11, Put(file, "MTXF", std::vector<uint8_t>(8, 0)));
        if (flyingBounds)
        {
            const uint32_t flags = 1;
            std::memcpy(&file[data], &flags, 4);
            slot(9, Put(file, "MFBO", std::vector<uint8_t>(36, 9)));
        }
        return file;
    }

    void Areas(bool flyingBounds, const char* what)
    {
        std::vector<uint8_t> file = MakeTile(flyingBounds);
        CMapArea a{}, b{};
        a.m_fileBuffer = b.m_fileBuffer = file.data();
        a.m_fileSize = b.m_fileSize = static_cast<int32_t>(file.size());
        g_textures = {};
        reinterpret_cast<void(__fastcall*)(CMapArea*, void*)>(off::CMapArea::ProcessIffChunks)(&a, nullptr);
        const TexturesCall stockCall = g_textures;
        g_textures = {};
        CMapArea_ProcessIffChunks(&b, nullptr);
        Check(std::memcmp(&a, &b, sizeof a) == 0 && stockCall == g_textures && stockCall.calls == 1 && stockCall.size == 8,
              what);
    }

    /// A chunk as the client's own files lay it out: the 128-byte header, then its sub-chunks.
    std::vector<uint8_t> MakeChunk()
    {
        std::vector<uint8_t> mcnk(0x80, 0);
        const uint32_t sizeLiquid = 24, sizeAlpha = 72, sounds = 1;
        std::memcpy(&mcnk[0x58], &sounds, 4);   // nSndEmitters
        std::memcpy(&mcnk[0x60], &sizeLiquid, 4); // sizeLiquid
        std::memcpy(&mcnk[0x28], &sizeAlpha, 4);  // sizeAlpha
        Put(mcnk, "MCVT", std::vector<uint8_t>(580, 1));
        Put(mcnk, "MCNR", std::vector<uint8_t>(435, 2));
        Put(mcnk, "MCLY", std::vector<uint8_t>(32, 3));
        Put(mcnk, "MCRF", std::vector<uint8_t>(8, 4));
        Put(mcnk, "MCSH", std::vector<uint8_t>(512, 5));
        Put(mcnk, "MCAL", std::vector<uint8_t>(64, 6));
        Put(mcnk, "MCLQ", std::vector<uint8_t>(16, 7));
        Put(mcnk, "MCSE", std::vector<uint8_t>(28, 8));
        Put(mcnk, "MCCV", std::vector<uint8_t>(580, 9));
        std::vector<uint8_t> out;
        Put(out, "MCNK", mcnk);
        return out;
    }

    void Chunks(bool rewrite, const char* what)
    {
        std::vector<uint8_t> fa = MakeChunk(), fb = MakeChunk();
        CMapChunk a{}, b{};
        a.m_chunkInfoBeginPtr = fa.data();
        b.m_chunkInfoBeginPtr = fb.data();
        reinterpret_cast<void(__fastcall*)(CMapChunk*, void*, bool)>(off::CMapChunk::ProcessIffChunks)(&a, nullptr, rewrite);
        CMapChunk_ProcessIffChunks(&b, nullptr, rewrite);
        // Pointers into each buffer, compared as offsets from it.
        bool same = fa == fb;
        const auto* pa = reinterpret_cast<const uintptr_t*>(&a);
        const auto* pb = reinterpret_cast<const uintptr_t*>(&b);
        const auto ba = reinterpret_cast<uintptr_t>(fa.data()), bb = reinterpret_cast<uintptr_t>(fb.data());
        for (size_t i = 0; i < sizeof a / sizeof(uintptr_t); ++i)
        {
            const bool inA = pa[i] >= ba && pa[i] < ba + fa.size();
            same = same && (inA ? pb[i] - bb == pa[i] - ba : pa[i] == pb[i]);
        }
        Check(same, what);
    }

    /// The triangle list of a chunk's 8x8 cells, its 4x4 holes left out: for every mask, the same as Wow.exe's.
    void Indices()
    {
        SMChunk header{};
        CMapChunk chunk{};
        chunk.m_header = &header;
        bool same = true;
        for (uint32_t holes = 0; holes < 0x10000 && same; holes += 0x101)
        {
            header.m_holes = static_cast<uint16_t>(holes);
            uint16_t a[8 * 8 * 12] = {}, b[8 * 8 * 12] = {};
            const int16_t na = reinterpret_cast<int16_t(__fastcall*)(CMapChunk*, void*, char*, int32_t)>(
                off::CMapChunk::CreateIndices)(&chunk, nullptr, reinterpret_cast<char*>(a), 1000);
            const int16_t nb = CMapChunk_CreateIndices(&chunk, nullptr, reinterpret_cast<char*>(b), 1000);
            same = na == nb && std::memcmp(a, b, sizeof a) == 0;
        }
        Check(same, "CMapChunk::CreateIndices: the same triangles and count for 256 hole masks");
    }
}

int main(int argc, char** argv)
{
    const char* exe = stock::ExePath(argc, argv);
    if (!exe)
    {
        std::printf("no Wow.exe (argument or WXL_WOW_EXE): skipped\n");
        return stock::kSkipped;
    }
    std::string why;
    if (!stock::Map(exe, why))
    {
        Check(false, why.c_str());
        return test::Result();
    }
    stock::Stub(off::CMapArea::LoadTextures, reinterpret_cast<const void*>(&StubLoadTextures));
    Areas(false, "CMapArea::ProcessIffChunks: the same area fields and texture call (no flying bounds)");
    Areas(true, "CMapArea::ProcessIffChunks: the same with MFBO");
    Chunks(false, "CMapChunk::ProcessIffChunks: the same chunk pointers, buffer untouched");
    Chunks(true, "CMapChunk::ProcessIffChunks: the same with the client's size rewrites");
    Indices();
    return test::Result();
}
