// SPDX-License-Identifier: GPL-3.0-or-later
// The client's six per-cell hole tests patched in place: each window that loads the chunk's 4x4 word jumps to an
// adapter that loads the word the client's own test then reads (native/HolePatches.hpp).

#include "native/HolePatches.hpp"
#include "limits/Holes.hpp"

#include <cstring>

#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapChunk.hpp"

namespace wxl_modern_adt::native::holes
{
    namespace
    {
        namespace off = ::wxl::offsets;

        // The literals of the adapters below: m_header at chunk + 0x110 and m_holes at header + 0x3C (asserted by
        // client/Types.hpp), the 64 bits at header + 0x14, the flag 0x10000.
        static_assert(limits::kHighResHolesAt == 0x14);
        static_assert(limits::kHighResHoles == 0x10000, "bit 0 of the flags' third byte");

        // Each window: the client's `mov R, [chunk+0x110]` and `movzx R, word [R+0x3C]` before its test of a cell.
        const uintptr_t kCreateIndices = off::CMapChunk::CreateIndices + 0x33;        // 0x007C3B93
        const uintptr_t kIntersectRay = off::CMapChunk::Intersect + 0x1C;             // 0x007D874C
        const uintptr_t kIntersectBox = off::CMapChunk::Intersect_7D8840 + 0xA7;      // 0x007D88E7
        const uintptr_t kIntersectFrustum = off::CMapChunk::Intersect_7D8E00 + 0x9D;  // 0x007D8E9D
        const uintptr_t kGetTriSubchunk = off::CMap::GetTriSubchunk + 0x9E;           // 0x007A62FE
        const uintptr_t kGetHeightTerrain = off::CMap::GetHeightTerrain + 0x35;       // 0x007AD3E5

        // Where each adapter goes back to, through an indirect jmp: the instruction after its window.
        const uintptr_t kCreateIndicesBack = kCreateIndices + kWindow;
        const uintptr_t kIntersectRayBack = kIntersectRay + kWindow;
        const uintptr_t kIntersectBoxBack = kIntersectBox + kWindow;
        const uintptr_t kIntersectFrustumBack = kIntersectFrustum + kWindow;
        const uintptr_t kGetTriSubchunkBack = kGetTriSubchunk + kWindow;
        const uintptr_t kGetHeightTerrainBack = kGetHeightTerrain + kWindow;

// R = the hole word of cell (ROW, COL) of the chunk in CHUNK: the header's 4x4 word when its flags lack 0x10000, else
// 0xFFFFFFFF when bit ROW * 8 + COL of the 64 bits at header + 0x14 is set and 0 when not. S is a scratch register,
// saved and given back; it is none of R, ROW and COL. No branch, no call, no x87; the flags are left to the client's
// test that follows.
#define WXL_MODERN_ADT_HOLE_WORD(R, CHUNK, ROW, COL, S) \
    __asm mov R, dword ptr [CHUNK + 0x110] \
    __asm push S \
    __asm mov S, ROW \
    __asm shl S, 3 \
    __asm add S, COL \
    __asm bt dword ptr [R + 0x14], S \
    __asm sbb S, S \
    __asm test byte ptr [R + 2], 1 \
    __asm movzx R, word ptr [R + 0x3C] \
    __asm cmovnz R, S \
    __asm pop S

        // Each adapter names the client's registers at its window: the chunk, the cell's row and column, the register its
        // test reads, and a scratch one. Every other register keeps its value.

        // CreateIndices: chunk edi, row [ebp-8], column eax; word into edi, scratch esi.
        __declspec(naked) void CreateIndicesAdapter()
        {
            WXL_MODERN_ADT_HOLE_WORD(edi, edi, dword ptr [ebp - 8], eax, esi)
            __asm jmp dword ptr [kCreateIndicesBack]
        }

        // Intersect (ray): chunk edi, row ecx, column edx; word into ebx, scratch eax.
        __declspec(naked) void IntersectRayAdapter()
        {
            WXL_MODERN_ADT_HOLE_WORD(ebx, edi, ecx, edx, eax)
            __asm jmp dword ptr [kIntersectRayBack]
        }

        // Intersect (box): chunk esi, row [ebp-0x18], column [ebp-0x10]; word into edx, scratch ecx.
        __declspec(naked) void IntersectBoxAdapter()
        {
            WXL_MODERN_ADT_HOLE_WORD(edx, esi, dword ptr [ebp - 0x18], dword ptr [ebp - 0x10], ecx)
            __asm jmp dword ptr [kIntersectBoxBack]
        }

        // Intersect (frustum): chunk esi, row [ebp-0x10], column edx; word into edi, scratch ecx.
        __declspec(naked) void IntersectFrustumAdapter()
        {
            WXL_MODERN_ADT_HOLE_WORD(edi, esi, dword ptr [ebp - 0x10], edx, ecx)
            __asm jmp dword ptr [kIntersectFrustumBack]
        }

        // GetTriSubchunk: chunk ebx, row edi, column edx; word into ebx, scratch ecx.
        __declspec(naked) void GetTriSubchunkAdapter()
        {
            WXL_MODERN_ADT_HOLE_WORD(ebx, ebx, edi, edx, ecx)
            __asm jmp dword ptr [kGetTriSubchunkBack]
        }

        // GetHeightTerrain: chunk esi, row edx, column edi; word into ecx, scratch eax.
        __declspec(naked) void GetHeightTerrainAdapter()
        {
            WXL_MODERN_ADT_HOLE_WORD(ecx, esi, edx, edi, eax)
            __asm jmp dword ptr [kGetHeightTerrainBack]
        }

#undef WXL_MODERN_ADT_HOLE_WORD

        /// A window and its detour: jmp rel32 to the adapter, then nops up to the window's end.
        Site Make(const char* name, uintptr_t address, const std::array<uint8_t, kWindow>& expected, void (*adapter)())
        {
            Site site{name, address, expected, {}};
            const uint32_t rel = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(adapter) - (address + 5));
            site.detour.fill(0x90);
            site.detour[0] = 0xE9;
            std::memcpy(&site.detour[1], &rel, sizeof rel);
            return site;
        }
    }

    std::array<Site, kSiteCount> Sites()
    {
        return {{
            Make("CMapChunk::CreateIndices (holes)", kCreateIndices,
                 {0x8B, 0xBF, 0x10, 0x01, 0x00, 0x00, 0x0F, 0xB7, 0x7F, 0x3C}, &CreateIndicesAdapter),
            Make("CMapChunk::Intersect (ray, holes)", kIntersectRay,
                 {0x8B, 0x9F, 0x10, 0x01, 0x00, 0x00, 0x0F, 0xB7, 0x5B, 0x3C}, &IntersectRayAdapter),
            Make("CMapChunk::Intersect (box, holes)", kIntersectBox,
                 {0x8B, 0x96, 0x10, 0x01, 0x00, 0x00, 0x0F, 0xB7, 0x52, 0x3C}, &IntersectBoxAdapter),
            Make("CMapChunk::Intersect (frustum, holes)", kIntersectFrustum,
                 {0x8B, 0xBE, 0x10, 0x01, 0x00, 0x00, 0x0F, 0xB7, 0x7F, 0x3C}, &IntersectFrustumAdapter),
            Make("CMap::GetTriSubchunk (holes)", kGetTriSubchunk,
                 {0x8B, 0x9B, 0x10, 0x01, 0x00, 0x00, 0x0F, 0xB7, 0x5B, 0x3C}, &GetTriSubchunkAdapter),
            Make("CMap::GetHeightTerrain (holes)", kGetHeightTerrain,
                 {0x8B, 0x8E, 0x10, 0x01, 0x00, 0x00, 0x0F, 0xB7, 0x49, 0x3C}, &GetHeightTerrainAdapter),
        }};
    }

    void Summarize(client::SMChunk* header)
    {
        if (header->m_flags & limits::kHighResHoles)
            header->m_holes = limits::LowResSummary(limits::HighResHoles(header));
    }
}
