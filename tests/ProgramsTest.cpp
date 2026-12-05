// SPDX-License-Identifier: GPL-3.0-or-later
// The extension's own programs: the families and the macros of their permutations, the container's form of a compiled
// program, then (skipped, 77, without d3dcompiler_47.dll once the parts that need no compiler have passed) every
// permutation of every family compiled through the SDK's helper, a whole vs_3_0 or ps_3_0 program reading its textures
// where its draw binds them, read back from the cache at a second start. The blend mesh programs then run in the program
// interpreter against the form they are written for and, given the client's programs, the terrain programs beside the
// client's (ProgramsTerrainTest.cpp, ProgramsLightsVertexTest.cpp).
//
//   wxl-modern-adt-programs [<the client's Shaders folder>]

#include "Check.hpp"
#include "ProgramsFixture.hpp"
#include "draw/ProgramBuild.hpp"
#include "draw/ProgramCode.hpp"
#include "draw/ProgramFamilies.hpp"

#include <wxl/d3d9/Programs.hpp>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <set>
#include <string>
#include <system_error>
#include <vector>

namespace
{
    namespace adt = wxl_modern_adt::draw::programs;
    namespace slots = wxl_modern_adt::draw::slots;
    namespace fs = std::filesystem;
    using test::Check;

    /// Each family's permutations, in the order of adt::Id.
    constexpr uint32_t kPermutations[] = {32, 32, 32, 96, 96, 20, 20, 20, 60, 60, 64, 1, 32, 4, 2, 1, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1};

    uint32_t Distinct(const adt::Family& family)
    {
        std::set<std::string> distinct;
        for (uint32_t p = 0; p < adt::Permutations(family); ++p)
            distinct.insert(adt::Macros(family, p));
        return static_cast<uint32_t>(distinct.size());
    }

    void Families()
    {
        const uint32_t count = adt::FamilyCount();
        Check(count == sizeof kPermutations / sizeof kPermutations[0] && count == static_cast<uint32_t>(adt::Id::Count),
              "26 families, one for each Id");
        std::set<std::string> names;
        bool unique = true, counts = true, ordered = true;
        uint32_t total = 0;
        for (uint32_t i = 0; i < count; ++i) {
            const adt::Family& family = adt::FamilyAt(i);
            unique = unique && names.insert(family.name).second;
            ordered = ordered && adt::IndexOf(family.id) == i;
            counts = counts && i < sizeof kPermutations / sizeof kPermutations[0] && adt::Permutations(family) == kPermutations[i];
            total += adt::Permutations(family);
        }
        Check(unique && ordered, "every family has its own name, in the order of Id");
        Check(counts && total == 583, "the permutations the draws ask for: 583 in all");

        // The client's single-pass indices decode as the client lays them out.
        bool decoded = true;
        for (uint32_t s = 0; s < slots::kShadows; ++s) {
            const auto shadow = static_cast<slots::Shadow>(s);
            const bool cascades = shadow >= slots::kTerrain3;
            for (uint32_t index = 0; index < adt::Permutations(adt::FamilyOf(adt::TerrainFamily(shadow, false))); ++index) {
                const adt::TerrainIndex t = adt::DecodeTerrain(shadow, index);
                const uint32_t back = (t.unlit ? (cascades ? 48u : 16u) : 0u) + (t.big ? (cascades ? 24u : 8u) : 0u) + (t.mode - 1) * 8 +
                                      (t.layers - 1) * 2 + (t.env ? 1u : 0u);
                decoded = decoded && back == index && t.layers >= 1 && t.layers <= 4 && t.mode >= 1 && t.mode <= (cascades ? 3u : 1u);
            }
        }
        Check(decoded, "a client single-pass index decodes to its layers, mode, big alpha, cube map and unlit layers");

        // Distinct programs: one per index beside the client's, one per part a chunk draws, one per vertex or blend form.
        bool distinct = true;
        for (uint32_t s = 0; s < slots::kShadows; ++s) {
            const auto shadow = static_cast<slots::Shadow>(s);
            const adt::Family& beside = adt::FamilyOf(adt::TerrainFamily(shadow, false));
            const adt::Family& parts = adt::FamilyOf(adt::TerrainFamily(shadow, true));
            uint32_t drawn = 0;
            for (uint32_t total = 5; total <= 8; ++total)
                drawn += slots::Parts(shadow, total) + 1;   // the first part with and without a cube map, then the others
            const uint32_t modes = shadow >= slots::kTerrain3 ? 3 : 1;
            distinct = distinct && Distinct(beside) == adt::Permutations(beside) && Distinct(parts) == drawn * modes;
        }
        distinct = distinct && Distinct(adt::FamilyOf(adt::Id::TerrainLightsVertex)) == 64 &&
                   Distinct(adt::FamilyOf(adt::Id::TerrainBlendMesh)) == 32 && Distinct(adt::FamilyOf(adt::Id::RetailWaterVertex)) == 4;
        Check(distinct, "each permutation a draw asks for has its own macros, a parts slot no chunk draws the first part's");

        // The fog passes' sources carry the height fog's shared file in place (the compiler has no include handler).
        bool inlined = true;
        for (uint32_t i = 0; i < count; ++i)
            for (uint32_t p = 0; p < adt::Permutations(adt::FamilyAt(i)); p += 7)
                inlined = inlined && adt::Source(i, p).find("#include") == std::string::npos;
        Check(inlined && adt::Source(adt::IndexOf(adt::Id::FogWall), 0).find("void RetailFog(") != std::string::npos,
              "no source includes a file: RetailFog.hlsli is in place");
    }

    void Code()
    {
        // A small ps_3_0 program: a comment, a sampler declaration (s3), a projected read, the end.
        const uint32_t words[] = {
            0xFFFF0300u,
            0x0000FFFEu | (2u << 16), 0x11111111u, 0x22222222u,
            31u | (2u << 24), 0x90000000u, 0xA0000803u,
            66u | (1u << 16) | (3u << 24), 0x80000000u, 0x90E40000u, 0xA0E40003u,
            0x0000FFFFu,
        };
        adt::Blob blob;
        const bool done = adt::Finish(words, sizeof words / sizeof words[0], blob);
        Check(done && adt::Valid(blob), "a program in the container's form is whole");
        uint32_t read[16] = {};
        if (blob.code.size() <= sizeof read)
            std::memcpy(read, blob.code.data(), blob.code.size());
        Check(done && blob.code.size() == 9 * 4 && read[0] == 0xFFFF0300u && read[1] == (31u | (2u << 24)) && read[4] == (95u | (3u << 24)) &&
                  read[8] == 0x0000FFFFu,
              "the comment is dropped and the projected read made an explicit level read");
        Check(done && blob.samplers == (1u << 3), "the declared samplers are the mask");
        adt::Blob cut;
        Check(!adt::Finish(words, 6, cut) && !adt::Valid(cut), "a program cut short is refused");
        const uint32_t wrong[] = {0xFFFF0200u, 0x0000FFFFu};
        Check(!adt::Finish(wrong, 2, cut), "a version other than 3.0 is refused");
    }

    /// The first cache file of a folder, damaged.
    bool Damage(const fs::path& folder)
    {
        std::error_code error;
        for (const fs::directory_entry& entry : fs::directory_iterator(folder, error))
            if (entry.path().extension() == ".apc") {
                std::FILE* f = _wfopen(entry.path().c_str(), L"r+b");
                if (!f)
                    return false;
                std::fseek(f, 0, SEEK_END);
                const long size = std::ftell(f);
                std::fseek(f, size - 12, SEEK_SET);
                std::fputc(0x7F, f);
                std::fclose(f);
                return true;
            }
        return false;
    }

    adt::Library Compiled()
    {
        // A source that cannot compile fails with its reason.
        const wxl::d3d9::Program broken = wxl::d3d9::CompileProgram("float4 main( : COLOR { return 0; }", "main", "ps_3_0", {}, "broken");
        Check(!broken && !broken.error.empty(), "a program that does not compile is refused by the helper, with its reason");

        std::error_code error;
        adt::Options options;
        options.folder = fs::temp_directory_path() / "wxl-modern-adt-programs-test";
        options.progress = false;
        fs::remove_all(options.folder, error);
        adt::BuildStats first;
        adt::Library library = adt::Build(options, &first);
        Check(first.compiler && first.failed == 0 && first.compiled == first.programs && first.cached == 0 && first.familiesReady == first.families,
              ("every permutation of every family compiles (" + std::to_string(first.programs) + " distinct programs)").c_str());

        bool whole = true, versions = true, bound = true;
        std::string firstUnbound;
        for (uint32_t i = 0; i < adt::FamilyCount(); ++i) {
            const adt::Family& family = adt::FamilyAt(i);
            whole = whole && library.Ready(i) && library.blobOf[i].size() == adt::Permutations(family);
            if (!library.Ready(i))
                continue;
            for (uint32_t p = 0; p < adt::Permutations(family); ++p) {
                const adt::Blob& blob = library.blobs[library.blobOf[i][p]];
                whole = whole && adt::Valid(blob);
                uint32_t version = 0;
                if (blob.code.size() >= 4)
                    std::memcpy(&version, blob.code.data(), 4);
                versions = versions && version == (family.vertex ? 0xFFFE0300u : 0xFFFF0300u);
                const uint32_t samplers = adt::BoundSamplers(family, p);
                if (samplers && (blob.samplers & ~samplers)) {
                    bound = false;
                    if (firstUnbound.empty())
                        firstUnbound = std::string(family.name) + ":" + std::to_string(p);
                }
            }
        }
        Check(whole, "each family holds a whole shader model 3.0 program for every permutation");
        Check(versions, "the vertex families begin with the vs_3_0 version token (0xFFFE0300), the pixel ones with ps_3_0's (0xFFFF0300)");
        Check(bound, ("the terrain and blend mesh programs read only the samplers their draws bind" +
                      (firstUnbound.empty() ? std::string() : ", not " + firstUnbound)).c_str());

        // The cache: a second start reads every program back, a damaged file is compiled again.
        adt::BuildStats second;
        const adt::Library again = adt::Build(options, &second);
        Check(second.compiled == 0 && second.cached == first.programs && again.blobs.size() == library.blobs.size(),
              "a second start reads every program from the cache and compiles none");
        bool same = again.blobs.size() == library.blobs.size();
        for (size_t k = 0; same && k < again.blobs.size(); ++k)
            same = again.blobs[k].code == library.blobs[k].code && again.blobs[k].samplers == library.blobs[k].samplers;
        Check(same, "the programs read back are the compiled ones");
        Check(Damage(options.folder), "a cache file is damaged");
        adt::BuildStats third;
        adt::Build(options, &third);
        Check(third.compiled == 1 && third.cached + 1 == first.programs && third.failed == 0,
              "a damaged cache file is compiled again, the others are read");
        options.cache = false;
        adt::BuildStats uncached;
        adt::Build(options, &uncached);
        Check(uncached.cached == 0 && uncached.compiled == first.programs, "without the cache every program compiles");
        fs::remove_all(options.folder, error);
        return library;
    }

    const adt::Library* g_compiled = nullptr;

    /// Our programs of a family by name, as a container holds them (the interpreter's tests).
    ::programs::Container Ours(const char* name)
    {
        ::programs::Container out;
        for (uint32_t i = 0; i < adt::FamilyCount(); ++i) {
            if (std::strcmp(adt::FamilyAt(i).name, name) != 0)
                continue;
            if (!g_compiled || !g_compiled->Ready(i)) {
                out.error = "not made";
                return out;
            }
            for (uint32_t index : g_compiled->blobOf[i]) {
                const adt::Blob& blob = g_compiled->blobs[index];
                ::programs::Container::Program program;
                program.samplers = blob.samplers;
                program.code.resize(blob.code.size() / 4);
                std::memcpy(program.code.data(), blob.code.data(), program.code.size() * 4);
                out.programs.push_back(std::move(program));
            }
            return out;
        }
        out.error = std::string("no family ") + name;
        return out;
    }
}

int main(int argc, char** argv)
{
    Families();
    Code();
    if (test::g_failures)
        return test::Result();
    if (!wxl::d3d9::CompilerAvailable()) {
        std::printf("no shader compiler (d3dcompiler_47.dll): skipped\n");
        return 77;
    }
    const adt::Library library = Compiled();
    g_compiled = &library;

    programs_test::BlendMeshPrograms(&Ours);
    const std::string stock = argc > 1 ? argv[1] : "";
    if (!stock.empty() && !programs_test::ReadFile(stock + "/Pixel/ps_3_0/Terrain1.bls").empty()) {
        programs_test::TerrainFamilies(&Ours, stock);
        programs_test::TerrainLightsVertex(&Ours, stock);
    } else {
        std::printf("no client programs (WXL_STOCK_SHADERS: a folder of Pixel/ps_3_0/Terrain*.bls): the terrain programs are not run "
                    "beside the client's\n");
    }
    std::printf("interpreter: %d checks, %d failures\n", programs_test::g_checks, programs_test::g_failures);
    const int result = test::Result();
    return result || programs_test::g_failures ? 1 : 0;
}
