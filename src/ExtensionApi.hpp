// wxl-adt: the extension-wide service table pointer and hook-install convenience, shared by every
// translation unit in this DLL.
// Copyright (C) 2026 WarcraftXL
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program. If not, see <https://www.gnu.org/licenses/>.

#pragma once

#include "wxl/FdidApi.h"
#include "wxl/PluginApi.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>

/// The core hands the service table to WXL_Load once and it "lives for the process lifetime" (see
/// PluginApi.h), so every detour installed later reaches it through this one process-lifetime pointer
/// rather than threading an `api` parameter through every call in the chain -- including callbacks the
/// engine itself invokes by address (async completions), which have no parameter list of ours to extend.
namespace wxl_adt
{
    extern const WXL_Api* g_api;

    /// wxl-db2's FileDataID resolver. Fetched lazily rather than at load: extensions load in
    /// alphabetical folder order (wxl-adt before wxl-db2), so wxl-db2 may not have published it yet
    /// when this extension's own WXL_Load runs. By the time any real tile load asks for a path, every
    /// extension has finished loading, so a cache-on-first-use is both correct and free afterwards.
    extern const WXL_FdidApi* g_fdid;

    inline const WXL_FdidApi* Fdid()
    {
        if (!g_fdid)
            g_fdid = static_cast<const WXL_FdidApi*>(g_api->GetInterface("wxl.fdid", WXL_FDID_API_VERSION));
        return g_fdid;
    }

    /// True builds the whole native ADT pipeline in; false is the single point that would leave the
    /// client on its stock 3.3.5 ADT parser (ex wxl::features::modernADTSupport).
    inline constexpr bool kEnabled = true;

    /// Model FileDataID (MDDF/MODF) -> backslash path, or null when unresolved (including "wxl-db2
    /// not loaded", the same fallback every call site already takes for an unresolved id).
    inline const char* ResolveModel(uint32_t fileDataId)
    {
        const WXL_FdidApi* fdid = Fdid();
        return fdid ? fdid->ResolveModel(fileDataId) : nullptr;
    }

    /// Texture FileDataID (MDID/MHID) -> backslash path, or null when unresolved.
    inline const char* ResolveTexture(uint32_t fileDataId)
    {
        const WXL_FdidApi* fdid = Fdid();
        return fdid ? fdid->ResolveTexture(fileDataId) : nullptr;
    }

    /**
     * @brief Typed detour install over WXL_Api::HookAttach: detour and original share one function
     *        type, deduced, so wiring a hook to the wrong original no longer compiles. Mirrors
     *        wxl::hook::Install's own convenience overload, which this extension cannot link against.
     */
    template <class Fn>
    inline int HookAttach(const char* name, uintptr_t target, Fn* detour, Fn** original,
                          int priority = WXL_HOOK_DEFAULT_PRIORITY)
    {
        return g_api->HookAttach(name, target, reinterpret_cast<void*>(detour),
                                 reinterpret_cast<void**>(original), priority);
    }

    // The two always-on installers (unconditional, not gated by kEnabled -- see their own files),
    // called from WXL_Load in Module.cpp.
    bool InstallChunkBuild();  // ChunkBuild.cpp
    bool InstallHeightBlend(); // HeightBlend.cpp

    /// Env-var + this module's own config file (ex wxl::config::Raw/Truthy, which reads
    /// WarcraftXL.cfg -- core-only, an extension has no such object file to link). Every extension
    /// keeps its own <name>.cfg next to its DLL rather than share one file, so a config edit for one
    /// module can never collide with another's key names. Same "KEY=value", '#'/';' comment, trimmed
    /// format as WarcraftXL.cfg; env var always wins, matching the core's own precedence.
    inline bool ConfigTruthy(const char* raw, bool fallback)
    {
        if (!raw || !raw[0]) return fallback;
        switch (raw[0])
        {
        case '0': case 'n': case 'N': case 'f': case 'F': return false;
        default: return true;
        }
    }

    inline const std::unordered_map<std::string, std::string>& ConfigFile()
    {
        static const std::unordered_map<std::string, std::string> entries = [] {
            std::unordered_map<std::string, std::string> map;
            FILE* f = nullptr;
            if (fopen_s(&f, "Extensions\\wxl-adt\\wxl-adt.cfg", "rb") != 0 || !f) return map;
            char line[512];
            while (fgets(line, sizeof line, f))
            {
                char* text = line;
                while (*text == ' ' || *text == '\t') ++text;
                if (*text == '#' || *text == ';' || *text == '\0') continue;
                char* eq = std::strchr(text, '=');
                if (!eq) continue;
                char* keyEnd = eq;
                while (keyEnd > text && (keyEnd[-1] == ' ' || keyEnd[-1] == '\t')) --keyEnd;
                char* value = eq + 1;
                while (*value == ' ' || *value == '\t') ++value;
                char* valueEnd = value + std::strlen(value);
                while (valueEnd > value && (valueEnd[-1] == '\n' || valueEnd[-1] == '\r'
                                         || valueEnd[-1] == ' '  || valueEnd[-1] == '\t')) --valueEnd;
                if (keyEnd > text)
                    map.emplace(std::string(text, keyEnd), std::string(value, valueEnd));
            }
            fclose(f);
            return map;
        }();
        return entries;
    }

    inline bool ConfigRaw(const char* name, char* buf, size_t cap)
    {
        if (!name || !buf || !cap) return false;
        size_t written = 0;
        if (getenv_s(&written, buf, cap, name) == 0 && written > 0) return true;

        const auto& cfg = ConfigFile();
        const auto it = cfg.find(name);
        if (it == cfg.end() || it->second.empty() || it->second.size() + 1 > cap) return false;
        std::memcpy(buf, it->second.c_str(), it->second.size() + 1);
        return true;
    }
}

// common/Log.hpp's WLOG_* macros need common/Log.cpp linked in, which is core/host/patcher-only (see
// its own doc comment) -- an extension has no such object file, so these route the same call-site
// syntax through WXL_Api::Log instead. Not namespaced: WLOG_* is meant to read as a bare keyword at
// every call site, exactly like the core's own.
#define WLOG_TRACE(...) ::wxl_adt::g_api->Log(WXL_LOG_TRACE, "wxl-adt", __VA_ARGS__)
#define WLOG_DEBUG(...) ::wxl_adt::g_api->Log(WXL_LOG_DEBUG, "wxl-adt", __VA_ARGS__)
#define WLOG_INFO(...)  ::wxl_adt::g_api->Log(WXL_LOG_INFO,  "wxl-adt", __VA_ARGS__)
#define WLOG_WARN(...)  ::wxl_adt::g_api->Log(WXL_LOG_WARN,  "wxl-adt", __VA_ARGS__)
#define WLOG_ERROR(...) ::wxl_adt::g_api->Log(WXL_LOG_ERROR, "wxl-adt", __VA_ARGS__)
