// SPDX-License-Identifier: GPL-3.0-or-later
// The compiled programs' cache on disk: a program written and read back as it was, another key a miss, a damaged, cut or
// foreign file a miss that is deleted, a program that is not whole never written, the files no longer wanted pruned. No
// compiler needed: the programs are made up.

#include "Check.hpp"
#include "draw/ProgramCache.hpp"
#include "draw/ProgramCode.hpp"

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <system_error>
#include <vector>

namespace
{
    using namespace wxl_modern_adt::draw::programs;
    using test::Check;
    namespace fs = std::filesystem;

    constexpr uint64_t kKey = 0x1234567890ABCDEFull;

    /// Overwrites one byte of a file at `at` (from its end when negative); false when the file cannot be opened.
    bool Poke(const fs::path& file, long at, int value)
    {
        std::FILE* f = _wfopen(file.c_str(), L"r+b");
        if (!f)
            return false;
        std::fseek(f, 0, SEEK_END);
        const long size = std::ftell(f);
        std::fseek(f, at < 0 ? size + at : at, SEEK_SET);
        std::fputc(value, f);
        std::fclose(f);
        return true;
    }

    /// Cuts a file to its first `size` bytes.
    void Cut(const fs::path& file, uintmax_t size)
    {
        std::error_code error;
        fs::resize_file(file, size, error);
    }
}

int main()
{
    std::error_code error;
    const fs::path folder = fs::temp_directory_path() / "wxl-modern-adt-program-cache-test";
    fs::remove_all(folder, error);

    // A vs_3_0 program of two tokens: the version and the end.
    Blob blob;
    blob.code.assign({0x00, 0x03, 0xFE, 0xFF, 0xFF, 0xFF, 0x00, 0x00});
    blob.samplers = 0x1F0F;
    Check(Valid(blob) && cache::Store(folder, kKey, blob), "a program is kept in the cache");
    const fs::path file = folder / "1234567890abcdef.apc";
    Check(fs::exists(file, error), "the cache file is named by its key");
    Blob back;
    Check(cache::Load(folder, kKey, back) && back.code == blob.code && back.samplers == blob.samplers, "and read back as it was");
    Check(!cache::Load(folder, 0x1111111111111111ull, back), "another key is a miss");

    // A damaged program (its code changed, its hash not): a miss, and the file goes.
    Check(Poke(file, 30, 0x55), "a byte of the code is changed");
    Check(!cache::Load(folder, kKey, back) && back.code.empty() && !fs::exists(file, error), "a damaged file is a miss and is deleted");

    // A file cut short, and one of another form (its magic changed): misses, deleted.
    cache::Store(folder, kKey, blob);
    Cut(file, 20);
    Check(!cache::Load(folder, kKey, back) && !fs::exists(file, error), "a file cut short is a miss and is deleted");
    cache::Store(folder, kKey, blob);
    Check(Poke(file, 0, 0x00) && !cache::Load(folder, kKey, back) && !fs::exists(file, error), "a file of another form is a miss and is deleted");
    // A file kept under another key's name: a miss.
    cache::Store(folder, kKey, blob);
    std::error_code renamed;
    fs::rename(file, folder / "0000000000000001.apc", renamed);
    Check(!renamed && !cache::Load(folder, 1, back), "a file whose key is not its name's is a miss");

    // A program that is not whole is never kept.
    Blob broken;
    broken.code.assign({0x00, 0x03, 0xFF, 0xFF, 0x01, 0x00, 0x00, 0x00});
    Check(!Valid(broken) && !cache::Store(folder, 2, broken) && !fs::exists(folder / "0000000000000002.apc", error),
          "a program without its end token is not kept");

    // The files of programs no longer wanted go; the others stay.
    cache::Store(folder, 3, blob);
    cache::Store(folder, 4, blob);
    Check(cache::Prune(folder, {3}) == 1 && cache::Load(folder, 3, back) && !cache::Load(folder, 4, back),
          "the files whose program is no longer wanted are pruned");
    Check(cache::Prune(fs::path(), {}) == 0 && !cache::Load(fs::path(), 3, back), "no folder: nothing read, nothing pruned");

    fs::remove_all(folder, error);
    return test::Result();
}
