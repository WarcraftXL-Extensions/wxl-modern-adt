// SPDX-License-Identifier: GPL-3.0-or-later
// A map's texture blob laid for the client (bind/TextureBlob.hpp), and the client's own hash and unload logic
// (LookupTextureBlob 0x004C0E60, RemoveHashedTextures 0x004C0330, RebuildHashLinks 0x004C1030) run over it.
// Optional: argv[1], a real <map>.tex of a newer client.

#include "Check.hpp"
#include "bind/TextureBlob.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

namespace
{
    using namespace wxl_modern_adt::bind::blob;
    using test::Check;

    using Bytes = std::vector<uint8_t>;

    void Chunk(Bytes& out, const char* tag, const Bytes& data)
    {
        out.insert(out.end(), tag, tag + 4);
        const uint32_t size = static_cast<uint32_t>(data.size());
        const uint8_t* p = reinterpret_cast<const uint8_t*>(&size);
        out.insert(out.end(), p, p + 4);
        out.insert(out.end(), data.begin(), data.end());
    }

    struct Tex
    {
        uint32_t first;
        uint32_t chunk;
        uint8_t sx, sy, levels, flags;
    };

    /// A blob file: TXVR, TXBT, [TXFN], TXMD chunks (one per texture, `chunk` offsets from the end of TXFN / TXBT).
    Bytes File(const std::vector<Tex>& textures, const std::string& names)
    {
        Bytes file, version(4, 0), table;
        if (names.empty())
            version[0] = 1;
        for (const Tex& t : textures)
        {
            const uint32_t w[2] = {t.first, t.chunk};
            const uint8_t* p = reinterpret_cast<const uint8_t*>(w);
            table.insert(table.end(), p, p + 8);
            table.insert(table.end(), {t.sx, t.sy, t.levels, t.flags});
        }
        Chunk(file, "RVXT", version);
        Chunk(file, "TBXT", table);
        if (!names.empty())
            Chunk(file, "NFXT", Bytes(names.begin(), names.end()));
        for (size_t i = 0; i < textures.size(); ++i)
            Chunk(file, "DMXT", Bytes(64, static_cast<uint8_t>(i + 1)));
        return file;
    }

    // --- the client's logic over a laid blob -------------------------------------------------------------------------

    std::string Upper(const char* s)
    {
        std::string out(s, strnlen(s, 0x104));
        for (char& c : out)
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return out;
    }

    struct Loaded
    {
        Layout layout;
        std::vector<uint8_t> flags;   // entry byte +10's 0x80 bit
    };

    struct Client
    {
        std::multimap<std::string, std::pair<const Loaded*, uint32_t>> hash;
        int nullNodes = 0, unreadable = 0;

        /// The entry's name where the client reads it: names + the first dword, which must lie in the block.
        const char* Name(const Loaded& b, uint32_t i)
        {
            uint32_t offset;
            std::memcpy(&offset, b.layout.block.data() + b.layout.entries + 12 * i, 4);
            const size_t at = static_cast<size_t>(b.layout.names) + offset;
            if (at >= b.layout.block.size())
                return nullptr;
            return reinterpret_cast<const char*>(b.layout.block.data() + at);
        }

        void Lookup(Loaded& b, uint32_t i)
        {
            const char* name = Name(b, i);
            if (!name)
            {
                ++unreadable;
                return;
            }
            const std::string key = Upper(name);
            if (hash.count(key))
            {
                b.flags[i] |= 0x80;
                return;
            }
            hash.emplace(key, std::make_pair(&b, i));
        }
        void Load(Loaded& b, const Layout& l)
        {
            b.layout = l;
            b.flags.assign(l.count, 0);
            for (uint32_t i = 0; i < l.count; ++i)
                Lookup(b, i);
        }
        void Remove(Loaded& b)
        {
            for (uint32_t i = 0; i < b.layout.count; ++i)
            {
                if (!(b.flags[i] & 0x80))
                {
                    const char* name = Name(b, i);
                    const auto it = name ? hash.find(Upper(name)) : hash.end();
                    if (it == hash.end())
                        ++nullNodes;   // the client's IntrusiveList_UnlinkTwoLinks(null): the access violation
                    else
                        hash.erase(it);
                }
                b.flags[i] &= 0x7F;
            }
        }
        /// CTextureBlob::Unload of `gone` among `all`: remove it, then every blob's nodes again and every entry looked up.
        void Unload(std::vector<Loaded*>& all, Loaded& gone)
        {
            Remove(gone);
            all.erase(std::find(all.begin(), all.end(), &gone));
            for (Loaded* b : all)
                Remove(*b);
            for (Loaded* b : all)
                for (uint32_t i = 0; i < b->layout.count; ++i)
                    Lookup(*b, i);
        }
    };

    std::string Name(uint32_t id) { return "tileset\\t" + std::to_string(id % 7); }   // ids share names: duplicates

    uint32_t Size(const Bytes& b) { return static_cast<uint32_t>(b.size()); }

    void Own()
    {
        const std::string names("tileset\\a\0tileset\\b\0TILESET\\A\0", 30);
        const Bytes file = File({{0, 0, 64, 64, 6, 0}, {10, 72, 32, 32, 5, 1}, {20, 144, 16, 16, 4, 2}}, names);
        Layout l;
        Check(Lay(file.data(), Size(file), Name, l) == Result::Ok && NamesItself(file.data(), Size(file)),
              "a blob with TXFN: laid as the client lays it");
        Check(l.block == file && l.count == 3 && l.names == 12 + 8 + 36 + 8 && l.data == l.names + 30,
              "its block is the file, its names in TXFN, its data after TXFN");
        Client c;
        Loaded b;
        c.Load(b, l);
        Check(c.hash.size() == 2 && (b.flags[2] & 0x80), "its duplicate name (any case) shares the first's node, as the client hashes");
        c.Remove(b);
        Check(c.hash.empty() && !c.nullNodes, "unload finds every node it hashed");
    }

    void Newer()
    {
        std::vector<Tex> t;
        for (uint32_t i = 0; i < 40; ++i)
            t.push_back({1000 + i, i * 72, 64, 64, 6, 0});
        t.push_back({5000, 999999, 64, 64, 6, 0});   // its data past the file
        const Bytes file = File(t, "");
        Layout l;
        uint32_t asked = 0;
        const auto nameOf = [&](uint32_t id) { ++asked; return Name(id); };
        Check(!NamesItself(file.data(), Size(file)) && Lay(file.data(), Size(file), nameOf, l) == Result::Ok,
              "a newer blob (no TXFN, FileDataIDs): laid");
        Check(l.count == 41 && asked == 40 && l.data == 12 + 8 + 41 * 12,
              "its data starts at the end of TXBT; the entry whose data is past the file is not named");
        Check(std::memcmp(l.block.data() + l.data + 72, "DMXT", 4) == 0, "the second texture's data chunk is where the entry's offset says");

        Client c;
        Loaded b;
        c.Load(b, l);
        Check(!c.unreadable, "every name lies in the block the client frees");
        Check(c.hash.size() == 8 && c.hash.count("TILESET\\T3") == 1,
              "the hash holds the 7 distinct names (and the unnamed entry's empty one)");
        c.Remove(b);
        Check(c.hash.empty() && !c.nullNodes, "unload finds every node it hashed (the crash: a null node)");

        // The client's own reading of that file, TXFN or not: each first dword an offset in the third chunk's data.
        Layout wrong;
        wrong.block = file;
        wrong.entries = 12 + 8;
        wrong.count = 41;
        wrong.names = 12 + 8 + 41 * 12 + 8;
        Client d;
        Loaded w;
        d.Load(w, wrong);
        Check(d.unreadable > 0, "read as the client reads it, the ids name nothing the file holds (the bug this lays away)");
    }

    /// The textures from `from` on, their data offsets counted again in their own file.
    std::vector<Tex> Shifted(const std::vector<Tex>& all, size_t from)
    {
        std::vector<Tex> out(all.begin() + from, all.end());
        for (size_t i = 0; i < out.size(); ++i)
            out[i].chunk = static_cast<uint32_t>(i * 72);
        return out;
    }

    void Several()
    {
        std::vector<Tex> t;
        for (uint32_t i = 0; i < 20; ++i)
            t.push_back({i, i * 72, 64, 64, 6, 0});
        const Bytes a = File(t, ""), bfile = File(Shifted(t, 5), "");
        Layout la, lb;
        Lay(a.data(), Size(a), Name, la);
        Lay(bfile.data(), Size(bfile), Name, lb);
        Client c;
        Loaded A, B;
        std::vector<Loaded*> all;
        c.Load(A, la), all.push_back(&A);
        c.Load(B, lb), all.push_back(&B);
        c.Unload(all, A);
        const size_t afterA = c.hash.size();
        c.Unload(all, B);
        Check(afterA == 7 && c.hash.empty() && !c.nullNodes && !c.unreadable,
              "two blobs sharing names: unloading one hands the names to the other, unloading both empties the hash");
    }

    void Cut()
    {
        const Bytes file = File({{0, 0, 64, 64, 6, 0}, {1, 72, 64, 64, 6, 0}}, "");
        Layout l;
        bool all = true;
        for (size_t n : {size_t(0), size_t(5), size_t(11), size_t(15), size_t(25), size_t(30)})
            all &= Lay(file.data(), static_cast<uint32_t>(n), Name, l) != Result::Ok;
        Check(all, "a blob cut in its header, its table or before its data is refused (the client would read past it)");
    }

    void Real(const char* path)
    {
        std::ifstream in(path, std::ios::binary);
        const Bytes file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        Layout l;
        const auto r = Lay(file.data(), Size(file), Name, l);
        Client c;
        Loaded b;
        Check(r == Result::Ok, "the real blob laid");
        c.Load(b, l);
        const size_t hashed = c.hash.size();
        c.Remove(b);
        std::printf("     %s: %u textures, %zu names hashed, %d unreadable, %d null nodes at unload\n", path, l.count, hashed,
                    c.unreadable, c.nullNodes);
        Check(!c.unreadable && !c.nullNodes && c.hash.empty(), "the real blob: every name readable, unload finds every node");
    }
}

int main(int argc, char** argv)
{
    Own();
    Newer();
    Several();
    Cut();
    if (argc > 1 && *argv[1])
        Real(argv[1]);
    return test::Result();
}
