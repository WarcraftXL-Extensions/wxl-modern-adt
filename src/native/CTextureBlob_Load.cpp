// SPDX-License-Identifier: GPL-3.0-or-later
// CTextureBlob::Load wrapped (a map's <map>.tex): a newer client's blob, its textures named by FileDataID, laid in the
// client's layout and listed before the client's load, which then finds it; the client's own blobs loaded by the client
// (bind/TextureBlob.hpp says what differs). A file that cannot be laid is left to the textures' own files.

#include "bind/FileNames.hpp"
#include "bind/TextureBlob.hpp"
#include "native/Natives.hpp"
#include "native/Originals.hpp"

#include "wxl/Log.hpp"
#include "wxl/offsets/CTextureBlob.hpp"
#include "wxl/offsets/TSList.hpp"
#include "wxl/offsets/free/S.hpp"
#include "wxl/offsets/free/T.hpp"

#include <cstring>
#include <string>
#include <vector>

namespace wxl_modern_adt::native
{
    namespace
    {
        namespace off = ::wxl::offsets;

        namespace stock
        {
            // CTextureBlob::FindByName (0x004C0210): cdecl, the blob of that name or null.
            inline const auto FindByName = reinterpret_cast<void*(__cdecl*)(const char*)>(off::CTextureBlob::FindBlob);
            // TextureCreateOpenFile (0x004B5340): cdecl, the file's handle or null.
            inline const auto OpenFile = reinterpret_cast<void*(__cdecl*)(const char*, int32_t)>(off::TextureCreateOpenFile);
            // TextureBlob::Alloc (0x004BFFC0): thiscall on the blob list (0x00AC3754), (link mode, extra bytes, flags), callee cleans.
            inline const auto Alloc = reinterpret_cast<void*(__fastcall*)(void*, void*, uint32_t, uint32_t, uint32_t)>(off::TSList_T_TGetLink::NewNode_4BFFC0);
            // CTextureBlob::HashTextures (0x004C0F20): every entry of the blob read into its hash, the blob in ecx.
            inline const auto HashTextures = reinterpret_cast<void(__fastcall*)(void*)>(off::CTextureBlob::HashTextures);
            inline const auto SFileGetFileSize = reinterpret_cast<off::SFileGetFileSizeFn>(off::SFileGetFileSize);
            inline const auto SFileReadFile = reinterpret_cast<off::SFileReadFileFn>(off::SFileReadFile);
            inline const auto SFileCloseFile = reinterpret_cast<off::SFileCloseFileFn>(off::SFileCloseFile);
            inline const auto SMemAlloc = reinterpret_cast<off::SMemAllocFn>(off::SMemAlloc);
            inline constexpr uintptr_t kBlobList = off::s_textureBlobList;
        }

        // CTextureBlob fields: the name (0x100 bytes), the file's block, the table, its count, the names, the data.
        namespace field = off::CTextureBlob::fields;
        constexpr size_t kBlock = field::m_fileData, kEntries = field::m_textures, kCount = field::m_textureCount,
                         kNames = field::m_names, kData = field::m_levelData;
        constexpr size_t kNameBytes = 0x100;

        void Set(void* blob, size_t at, uint32_t value) { std::memcpy(static_cast<uint8_t*>(blob) + at, &value, 4); }

        /// The texture's path without its extension, as the blob's hash keys textures ("tileset\x\y", no ".blp").
        std::string TextureName(uint32_t fileDataId, uint32_t& named)
        {
            char path[bind::kNameSize];
            if (bind::NameOf(fileDataId, "blp", path))
                ++named;
            std::string name(path);
            const size_t dot = name.rfind('.');
            if (dot != std::string::npos && name.find_first_of("\/", dot) == std::string::npos)
                name.resize(dot);
            return name;
        }
    }

    namespace
    {
        /// The blob file `name` read and laid. False when it cannot be opened, cannot be laid (told) or its blob cannot
        /// be had; true when the client may load it: a newer blob is then in the client's list, its own left to it.
        bool LayForClient(const char* name)
        {
            void* file = stock::OpenFile(name, 0);
            if (!file)
                return false;
            std::vector<uint8_t> bytes(stock::SFileGetFileSize(file, nullptr));
            if (!bytes.empty())
                stock::SFileReadFile(file, bytes.data(), static_cast<uint32_t>(bytes.size()), nullptr, nullptr, 0);
            stock::SFileCloseFile(file);

            // Laid before the client's list is touched: a file that cannot be laid leaves no blob behind.
            bind::blob::Layout laid;
            uint32_t named = 0;
            const bool own = bind::blob::NamesItself(bytes.data(), static_cast<uint32_t>(bytes.size()));
            const auto result = bind::blob::Lay(bytes.data(), static_cast<uint32_t>(bytes.size()),
                                                [&](uint32_t id) { return TextureName(id, named); }, laid);
            if (result != bind::blob::Result::Ok)
            {
                wxl::Log::Warn("texture blob {}: not laid (a cut file, or no texture table): left to the textures' own files", name);
                return false;
            }
            if (own)
                return true;

            void* memory = stock::SMemAlloc(laid.block.size(), ".\TextureBlob.cpp", 0x53, 0);
            if (!memory)
                return false;
            std::memcpy(memory, laid.block.data(), laid.block.size());

            void* blob = stock::Alloc(reinterpret_cast<void*>(stock::kBlobList), nullptr, 2, 0, 0);
            if (!blob)
                return false;
            std::strncpy(static_cast<char*>(blob), name, kNameBytes - 1);
            static_cast<char*>(blob)[kNameBytes - 1] = 0;
            const uint32_t base = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(memory));
            Set(blob, kBlock, base);
            Set(blob, kEntries, base + laid.entries);
            Set(blob, kCount, laid.count);
            Set(blob, kNames, base + laid.names);
            Set(blob, kData, base + laid.data);
            stock::HashTextures(blob);
            wxl::Log::Info("texture blob {}: {} textures named by FileDataID ({} found in the FileDataID tables)", name, laid.count, named);
            return true;
        }
    }

    // CTextureBlob::Load, Wow.exe 0x004C0F50 (cdecl).
    int32_t __cdecl CTextureBlob_Load(const char* name)
    {
        // A blob already listed (one laid here included) is the client's to find.
        if (!stock::FindByName(name) && !LayForClient(name))
            return 0;
        return g_original.blobLoad(name);
    }
}
