// SPDX-License-Identifier: GPL-3.0-or-later
// The client functions the texture blob load calls or replaces, as Wow.exe 12340 has them: addresses, argument
// registers and who cleans the stack (the bytes read in the stock image, checked against wow_x86's disassembly).

#include "StockImage.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace
{
    using wxl::stock::Check;

    bool Bytes(uintptr_t at, const std::vector<uint8_t>& want)
    {
        return std::memcmp(reinterpret_cast<const void*>(at), want.data(), want.size()) == 0;
    }

    void Conventions()
    {
        // CTextureBlob::Load (cdecl, one argument: the name at [ebp+8]; ends `pop ebp; ret`) - the function replaced.
        Check(Bytes(0x004C0F50, {0x55, 0x8B, 0xEC, 0x53, 0x8B, 0x5D, 0x08}) && Bytes(0x004C1025, {0x5D, 0xC3}),
              "CTextureBlob::Load 0x004C0F50: cdecl (name), returns 1 / 0");
        // TextureBlob::FindByName: cdecl, the blob or null.
        Check(Bytes(0x004C0210, {0x55, 0x8B, 0xEC, 0x53}) && Bytes(0x004C025E, {0x5D, 0xC3}),
              "TextureBlob::FindByName 0x004C0210: cdecl (name)");
        // TextureCreateOpenFile: cdecl (name, flag), the file handle or null.
        Check(Bytes(0x004B5340, {0x55, 0x8B, 0xEC}) && Bytes(0x004B5389, {0x5D, 0xC3}),
              "TextureCreateOpenFile 0x004B5340: cdecl (name, 0)");
        // TextureBlob::Alloc: the list in ecx, three arguments on the stack, `ret 0xC`.
        Check(Bytes(0x004BFFC3, {0x8B, 0x45, 0x10}) && Bytes(0x004BFFCC, {0x8B, 0xF9}) && Bytes(0x004C0030, {0x5E, 0x5D, 0xC2, 0x0C, 0x00}),
              "TextureBlob::Alloc 0x004BFFC0: thiscall (list; link, extra bytes, flags), callee cleans");
        // TextureBlob_LoadAllEntries: the blob in ecx (mov esi, ecx), no stack arguments.
        Check(Bytes(0x004C0F20, {0x53, 0x56, 0x57, 0x8B, 0xF1}) && Bytes(0x004C0F4B, {0x5F, 0x5E, 0x5B, 0xC3}),
              "TextureBlob_LoadAllEntries 0x004C0F20: the blob in ecx");
        // The blob's fields the load sets, as Alloc zeroes them: the block, the table, its count, the names, the data.
        Check(Bytes(0x004BFFF8, {0x89, 0x88, 0x04, 0x01, 0x00, 0x00}) && Bytes(0x004BFFFE, {0x89, 0x88, 0x08, 0x01, 0x00, 0x00}) &&
                  Bytes(0x004C0004, {0x89, 0x88, 0x0C, 0x01, 0x00, 0x00}) && Bytes(0x004C000A, {0x89, 0x88, 0x10, 0x01, 0x00, 0x00}) &&
                  Bytes(0x004C0010, {0x89, 0x88, 0x14, 0x01, 0x00, 0x00}),
              "CTextureBlob fields: block 0x104, table 0x108, count 0x10C, names 0x110, data 0x114");
        // The blob list the load links into: Load passes it in ecx (mov ecx, 0x00AC3754).
        Check(Bytes(0x004C0F89, {0xB9, 0x54, 0x37, 0xAC, 0x00}), "the blob list at 0x00AC3754");
    }
}

int main(int argc, char** argv)
{
    const char* exe = wxl::stock::ExePath(argc, argv);
    if (!exe)
    {
        std::printf("no Wow.exe (argument or WXL_WOW_EXE): skipped\n");
        return wxl::stock::kSkipped;
    }
    std::string why;
    if (!wxl::stock::Map(exe, why))
    {
        std::printf("cannot lay %s: %s\n", exe, why.c_str());
        return 1;
    }
    Conventions();
    return wxl::stock::Result();
}
