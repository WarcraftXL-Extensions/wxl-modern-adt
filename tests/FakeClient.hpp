// SPDX-License-Identifier: GPL-3.0-or-later
// The client's file and async read layers stood in for: in-memory files, a read queue the test runs by hand.

#pragma once

#include "FakeNames.hpp"
#include "StockImage.hpp"
#include "bind/FileNames.hpp"
#include "client/Types.hpp"
#include "native/Originals.hpp"

#include "wxl/offsets/AsyncFile.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapArea.hpp"
#include "wxl/offsets/free/A.hpp"
#include "wxl/offsets/free/S.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <string>
#include <vector>

namespace fake
{
    using namespace wxl_modern_adt::client;
    namespace off = wxl::offsets;

    inline std::map<std::string, std::vector<uint8_t>> g_files;

    struct Open
    {
        std::vector<uint8_t>* bytes;
        size_t at;
    };
    inline Open g_open[64];
    inline int g_opened = 0;

    inline int32_t __stdcall OpenFile(const char* name, void** file)
    {
        *file = nullptr;
        auto it = g_files.find(name);
        if (it == g_files.end())
            return 0;
        for (Open& o : g_open)
            if (!o.bytes)
                return o = {&it->second, 0}, *file = &o, ++g_opened, 1;
        return 0;
    }
    inline int32_t __cdecl SafeOpen(const char* name, void** file) { return OpenFile(name, file); }
    inline uint32_t __stdcall FileSize(void* file, uint32_t* high)
    {
        if (high)
            *high = 0;
        return static_cast<uint32_t>(static_cast<Open*>(file)->bytes->size());
    }
    inline int32_t __stdcall ReadFile(void* file, void* to, uint32_t size, uint32_t* read, void*, uint32_t)
    {
        Open& o = *static_cast<Open*>(file);
        const size_t n = std::min<size_t>(size, o.bytes->size() - o.at);
        std::memcpy(to, o.bytes->data() + o.at, n);
        o.at += n;
        if (read)
            *read = static_cast<uint32_t>(n);
        return n == size;
    }
    inline int32_t __stdcall CloseFile(void* file)
    {
        if (file)
            static_cast<Open*>(file)->bytes = nullptr, --g_opened;
        return 1;
    }

    // --- area buffers ---
    inline int g_buffers = 0;
    inline void* __cdecl AllocBuffer(int32_t size) { return ++g_buffers, std::malloc(size ? size : 1); }
    inline void __cdecl FreeBuffer(void* buffer, int32_t) { if (buffer) --g_buffers, std::free(buffer); }

    // --- async reads: queued, made current, read and called back when the test says ---
    inline std::deque<CAsyncObject*> g_queue;
    inline int g_objects = 0;

    inline CAsyncObject* __cdecl AllocObject()
    {
        ++g_objects;
        return static_cast<CAsyncObject*>(std::calloc(1, sizeof(CAsyncObject)));
    }
    inline void __cdecl ReadObject(CAsyncObject* object, int32_t) { g_queue.push_back(object); }
    inline void Unqueue(CAsyncObject* object) { g_queue.erase(std::remove(g_queue.begin(), g_queue.end(), object), g_queue.end()); }
    inline void __cdecl DestroyObject(CAsyncObject* object)
    {
        Unqueue(object);
        CloseFile(object->m_file);
        --g_objects;
        std::free(object);
    }
    inline int32_t __cdecl Cancel(CAsyncObject* object, void* callback)
    {
        if (object->m_isCurrent)
        {
            object->m_userArg = object;
            object->m_userPostloadCallback = object->m_userPostUnloadCallback = callback;
            return 0;
        }
        DestroyObject(object);
        return 1;
    }

    /// The next queued read made current (the read thread took it), or null.
    inline CAsyncObject* Start()
    {
        if (g_queue.empty())
            return nullptr;
        CAsyncObject* object = g_queue.front();
        g_queue.pop_front();
        object->m_isCurrent = 1;
        return object;
    }

    /// A current read done and called back, as the poll handler does.
    inline void Finish(CAsyncObject* object)
    {
        ReadFile(object->m_file, object->m_buffer, object->m_size, nullptr, nullptr, 0);
        object->m_isCurrent = 0;
        object->m_isRead = object->m_isProcessed = 1;
        reinterpret_cast<void(__cdecl*)(void*)>(object->m_userPostloadCallback)(object->m_userArg);
    }

    /// Every queued read, in order, to the end.
    inline void Drain()
    {
        while (CAsyncObject* object = Start())
            Finish(object);
    }

    /// The area callback stood in at the client's entry (Install).
    inline const void* g_areaCallback = nullptr;

    /// The client's own area callback behind its stand-in, for the native wrap (native/Originals.hpp): the stock kit
    /// gives no trampoline, so the entry is unstubbed for the call and stood in for again after.
    inline void __cdecl ClientAreaCallback(void* area)
    {
        wxl::stock::Unstub(off::CMapArea::AsyncCallback);
        reinterpret_cast<void(__cdecl*)(void*)>(off::CMapArea::AsyncCallback)(area);
        wxl::stock::Stub(off::CMapArea::AsyncCallback, g_areaCallback);
    }

    /// Stands the fakes in for the client's own (Wow.exe laid out by the stock kit); `callback` takes the
    /// area callback's calls (the native one: the game reaches it through the hook), the client's own reached
    /// behind it by the wrap.
    inline void Install(const void* callback)
    {
        using wxl::stock::Stub;
        Stub(off::SFileOpenFile, reinterpret_cast<const void*>(&OpenFile));
        Stub(off::CMap::SafeOpen, reinterpret_cast<const void*>(&SafeOpen));
        Stub(off::SFileGetFileSize, reinterpret_cast<const void*>(&FileSize));
        Stub(off::SFileReadFile, reinterpret_cast<const void*>(&ReadFile));
        Stub(off::SFileCloseFile, reinterpret_cast<const void*>(&CloseFile));
        Stub(off::CMapArea::AllocAsyncLoadBuffer, reinterpret_cast<const void*>(&AllocBuffer));
        Stub(off::CMapArea::FreeAsyncLoadBuffer, reinterpret_cast<const void*>(&FreeBuffer));
        Stub(off::AsyncFileReadAllocObject, reinterpret_cast<const void*>(&AllocObject));
        Stub(off::AsyncFileReadObject, reinterpret_cast<const void*>(&ReadObject));
        Stub(off::AsyncFileReadDestroyObject, reinterpret_cast<const void*>(&DestroyObject));
        Stub(off::AsyncFile::Cancel, reinterpret_cast<const void*>(&Cancel));
        Stub(off::CMapArea::AsyncCallback, callback);
        g_areaCallback = callback;
        wxl_modern_adt::native::g_original.areaCallback = &ClientAreaCallback;
        // Names by FileDataID from the listfile among the fake files.
        wxl_modern_adt::bind::UseNames(fake_names::Table(g_files));
    }
}
