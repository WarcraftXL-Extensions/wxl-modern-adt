// SPDX-License-Identifier: GPL-3.0-or-later
// The programs compiled at start, from the cache or from the embedded HLSL.

#include "draw/ProgramBuild.hpp"

#include "draw/ProgramCache.hpp"
#include "draw/ProgramFamilies.hpp"

// The HLSL of programs/ and shaders/, embedded at build time by wxl_embed_text.
#include "BlendMesh.hlsl.hpp"
#include "FogVolume.hlsl.hpp"
#include "FogWall.hlsl.hpp"
#include "RetailFog.hlsl.hpp"
#include "RetailFog.hlsli.hpp"
#include "RetailSurface.hlsl.hpp"
#include "RetailWater.hlsl.hpp"
#include "TerrainPixel.hlsl.hpp"
#include "TerrainVertex.hlsl.hpp"
#include "VolumeFogComposite.hlsl.hpp"
#include "VolumeFogMarch.hlsl.hpp"

#include <wxl/Log.hpp>
#include <wxl/Service.hpp>
#include <wxl/CoreServices.hpp>
#include <wxl/abi/Progress.h>
#include <wxl/d3d9/Programs.hpp>

#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace wxl_modern_adt::draw::programs
{
    namespace
    {
        wxl::Service<WXL_ProgressApi> g_progress;

        /// The core's progress window, open for the life of the object when the service is there (no cancel).
        class Window
        {
        public:
            Window(bool wanted, uint32_t total) : _total(total)
            {
                const WXL_ProgressApi* api = wanted ? g_progress.Get() : nullptr;
                if (!api || !api->Open || !api->Update || !api->Close)
                    return;
                WXL_ProgressDesc desc = {};
                desc.structSize = sizeof desc;
                desc.titleUtf8 = "Modern ADT";
                desc.messageUtf8 = "Compiling the terrain, water and fog shaders (once, then kept)";
                desc.total = total;
                WXL_ProgressHandle handle = {};
                if (api->Open(&desc, &handle) && handle.id) {
                    _api = api;
                    _handle = handle;
                }
            }
            ~Window()
            {
                if (_api)
                    _api->Close(_handle);
            }
            Window(const Window&) = delete;
            Window& operator=(const Window&) = delete;

            void Step(uint32_t done, const char* what)
            {
                if (_api)
                    _api->Update(_handle, done, _total, what);
            }

        private:
            const WXL_ProgressApi* _api = nullptr;
            WXL_ProgressHandle _handle = {};
            uint32_t _total;
        };

        /// One distinct program: what it is compiled from, where it goes.
        struct Job
        {
            uint32_t family, permutation;
            uint64_t key;
            uint32_t blob;
        };

        template <size_t N>
        constexpr std::string_view Text(const char (&text)[N])
        {
            return std::string_view(text, N - 1);
        }

        std::string_view TextOf(File file)
        {
            switch (file) {
            case File::TerrainPixel: return Text(kTerrainPixelHlsl);
            case File::TerrainVertex: return Text(kTerrainVertexHlsl);
            case File::BlendMesh: return Text(kBlendMeshHlsl);
            case File::RetailWater: return Text(kRetailWaterHlsl);
            case File::RetailSurface: return Text(kRetailSurfaceHlsl);
            case File::RetailFog: return Text(kRetailFogHlsl);
            case File::FogVolume: return Text(kFogVolumeHlsl);
            case File::FogWall: return Text(kFogWallHlsl);
            case File::VolumeFogMarch: return Text(kVolumeFogMarchHlsl);
            case File::VolumeFogComposite: return Text(kVolumeFogCompositeHlsl);
            }
            return {};
        }

        std::string Compose(const Family& family, uint32_t permutation)
        {
            // The compiler is given no include handler: the height fog's shared file goes where it is included.
            constexpr std::string_view kInclude = "#include \"RetailFog.hlsli\"";
            std::string source = Macros(family, permutation);
            const std::string_view text = TextOf(family.file);
            const size_t at = text.find(kInclude);
            if (at == std::string_view::npos) {
                source += text;
                return source;
            }
            source += text.substr(0, at);
            source += Text(kRetailFogHlsli);
            source += '\n';
            source += text.substr(at + kInclude.size());
            return source;
        }

        /// The cache name of a program: its source, entry and profile (the macros are part of the source text), and the
        /// form of the container's code.
        uint64_t KeyOf(const Family& family, const std::string& source)
        {
            constexpr std::string_view kForm = "wxl-modern-adt programs 1";
            uint64_t key = Hash(kForm);
            key = Hash(std::string_view("\0", 1), key);
            key = Hash(source, key);
            key = Hash(std::string_view("\0", 1), key);
            key = Hash(Entry(), key);
            key = Hash(std::string_view("\0", 1), key);
            return Hash(Profile(family), key);
        }

        /// What draws instead of a family that is not made (the log).
        const char* Instead(const Family& family)
        {
            return family.client ? "the client's own programs draw in its place" : "its pass stays off";
        }
    }

    std::string Source(uint32_t family, uint32_t permutation)
    {
        return Compose(FamilyAt(family), permutation);
    }

    Library Build(const Options& options, BuildStats* statsOut)
    {
        BuildStats stats;
        Library library;
        const uint32_t families = FamilyCount();
        stats.families = families;
        library.blobOf.assign(families, {});
        const std::filesystem::path folder = options.cache ? (options.folder.empty() ? cache::DefaultFolder() : options.folder)
                                                           : std::filesystem::path();

        // The distinct programs, each from the cache when it is there.
        std::vector<std::vector<uint32_t>> slots(families);
        std::unordered_map<uint64_t, uint32_t> byKey;
        std::vector<Job> pending;
        std::unordered_set<uint64_t> live;
        for (uint32_t f = 0; f < families; ++f) {
            const Family& family = FamilyAt(f);
            const uint32_t count = Permutations(family);
            slots[f].assign(count, 0);
            for (uint32_t p = 0; p < count; ++p) {
                const std::string source = Compose(family, p);
                const uint64_t key = KeyOf(family, source);
                live.insert(key);
                const auto known = byKey.find(key);
                if (known != byKey.end()) {
                    slots[f][p] = known->second;
                    continue;
                }
                const auto blob = static_cast<uint32_t>(library.blobs.size());
                byKey.emplace(key, blob);
                slots[f][p] = blob;
                library.blobs.emplace_back();
                ++stats.programs;
                if (!folder.empty() && cache::Load(folder, key, library.blobs.back()))
                    ++stats.cached;
                else
                    pending.push_back({f, p, key, blob});
            }
        }

        // The rest compiled, the core's window showing the work.
        std::vector<bool> failed(families, false);
        if (!pending.empty()) {
            stats.compiler = wxl::d3d9::CompilerAvailable();
            if (!stats.compiler) {
                wxl::Log::Warn("own programs: d3dcompiler_47.dll is not available, {} programs cannot be compiled: the terrain and "
                               "the water draw with the client's own programs, and the fog passes stay off",
                               pending.size());
                for (const Job& job : pending)
                    failed[job.family] = true;
                stats.failed = static_cast<uint32_t>(pending.size());
            } else {
                Window window(options.progress, static_cast<uint32_t>(pending.size()));
                uint32_t done = 0;
                for (const Job& job : pending) {
                    const Family& family = FamilyAt(job.family);
                    window.Step(done++, family.name);
                    if (failed[job.family]) {
                        ++stats.failed;
                        continue;
                    }
                    const std::string source = Compose(family, job.permutation);
                    wxl::d3d9::Program built = wxl::d3d9::CompileProgram(std::string_view(source), Entry(), Profile(family), {}, family.name);
                    std::vector<uint32_t> words;
                    if (built)
                        words.assign(built.bytecode.begin(), built.bytecode.end());
                    if (!built || !Finish(words.data(), words.size(), library.blobs[job.blob])) {
                        failed[job.family] = true;
                        ++stats.failed;
                        wxl::Log::Warn("own programs: {} ({}, permutation {}) did not compile: {}: {}", family.name, Profile(family),
                                       job.permutation, built ? "the code is not a whole shader model 3.0 program" : built.error,
                                       Instead(family));
                        continue;
                    }
                    ++stats.compiled;
                    if (!folder.empty())
                        cache::Store(folder, job.key, library.blobs[job.blob]);
                }
                window.Step(done, "done");
            }
        }

        // A family is made when every permutation has its program.
        std::vector<bool> unmade(library.blobs.size(), false);
        for (const Job& job : pending)
            if (failed[job.family])
                unmade[job.blob] = true;
        for (uint32_t f = 0; f < families; ++f) {
            bool whole = !failed[f];
            for (uint32_t blob : slots[f])
                whole = whole && !unmade[blob];
            if (whole) {
                library.blobOf[f] = std::move(slots[f]);
                ++stats.familiesReady;
            }
        }
        if (stats.failed == 0 && !folder.empty())
            cache::Prune(folder, live);

        wxl::Log::Info("own programs: {} of {} families ready ({} programs: {} from the cache, {} compiled{})", stats.familiesReady,
                       stats.families, stats.programs, stats.cached, stats.compiled, stats.failed ? ", some not made" : "");
        if (statsOut)
            *statsOut = stats;
        return library;
    }
}
