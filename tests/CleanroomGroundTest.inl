// SPDX-License-Identifier: GPL-3.0-or-later
// The ground clutter's clean-room checks. Beside Wow.exe's own CMapChunk::CreateDetailDoodads and CDetailDoodadData::Load
// (thiscall, by their addresses) on the same inputs and stand-ins: NaN heights, a seed whose cell offset passes 16 bits,
// a model already made, a model the scene cannot make, and what the loaded callback is given. Then what the native does
// differently, checked on its own: a doodad id the client's list lacks, and the slot fill of FillDoodadSlots.
// Included by GroundEffectsTest.cpp, after its helpers.

#include "wxl/offsets/World.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <limits>

namespace
{
    /// Two doodads the same, bit for bit, but for a NaN height: NaN on both sides, whatever its sign (x87 and SSE
    /// carry a NaN's sign differently through the plane's sum).
    bool SameDoodad(Add a, Add b)
    {
        if (std::isnan(a.position.z) && std::isnan(b.position.z))
            a.position.z = b.position.z = 0.0f;
        return a == b;
    }

    /// Wow.exe's and the native's doodads and statics on the same chunk: true when both are the same (SameDoodad).
    bool SameAsWow(Chunk& ch, std::vector<Add>* ours = nullptr)
    {
        const std::vector<Add> wow = Run(StockCreate(), ch.chunk);
        const std::vector<uint8_t> wowStatics = Statics();
        const std::vector<Add> mine = Run(&native::CMapChunk_CreateDetailDoodads, ch.chunk);
        if (ours)
            *ours = mine;
        return std::equal(wow.begin(), wow.end(), mine.begin(), mine.end(), SameDoodad) && wowStatics == Statics();
    }

    /// NaN heights (all, the inner vertices, scattered): the client's slope test is false on a NaN normal.
    void NanHeights()
    {
        std::mt19937 rng(4242);
        const float nan = std::numeric_limits<float>::quiet_NaN();
        Density(100);
        uint32_t same = 0, cases = 0, allNan = 0, allNanPlanted = 0, firstBad = ~0u;
        for (uint32_t c = 0; c < 30; ++c)
        {
            Chunk ch;
            ch.Make(rng, 1 + c % 4, c % 2 == 0, c % 3 != 0);
            ch.Header().m_holes = 0;
            ch.Header().m_predTex = 0;
            for (int k = 0; k < 145; ++k)
                if (c % 3 == 0 || (c % 3 == 1 && k % 17 >= 9) || (c % 3 == 2 && k % 5 == 0))
                    ch.heights[k] = nan;
            std::vector<Add> ours;
            const bool ok = SameAsWow(ch, &ours);
            ++cases, same += ok;
            if (!ok && firstBad == ~0u)
                firstBad = c;
            if (c % 3 == 0)
            {
                bool nanZ = !ours.empty();
                for (const Add& a : ours)
                    nanZ &= std::isnan(a.position.z);
                ++allNan, allNanPlanted += nanZ;
            }
        }
        std::printf("     NaN heights: %u chunks, %u the same as Wow.exe (first that differs: %d), %u of %u all-NaN chunks "
                    "planted with NaN heights\n", cases, same, static_cast<int>(firstBad), allNanPlanted, allNan);
        Check(same == cases, "NaN heights: the native's doodads and statics are Wow.exe's, bit for bit but a NaN height's sign");
        Check(allNanPlanted > 0, "NaN heights: doodads planted on a NaN plane, their height NaN (the slope test is false)");
    }

    /// A seed from a cell offset past 16 bits: x and y << 16 overlap as the client folds them.
    void WideSeed()
    {
        std::mt19937 rng(99);
        Density(64);
        const C2iVector offsets[] = {{0x10000, 0}, {0x1ABCD, 3}, {-1, 0}, {0x7FFFFFFF, 0x7FFF}, {0x12345678, -2}, {0x10005, 0}};
        uint32_t same = 0, planted = 0;
        for (const C2iVector& o : offsets)
        {
            Chunk ch;
            ch.Make(rng, 4, true, true);
            ch.chunk.m_cOffset = o;
            std::vector<Add> ours;
            same += SameAsWow(ch, &ours);
            planted += !ours.empty();
        }
        std::printf("     wide seeds: %u of %zu the same as Wow.exe, %u planted\n", same, std::size(offsets), planted);
        Check(same == std::size(offsets) && planted > 0, "seed from a cell offset past 16 bits: Wow.exe's doodads and statics");

        // Offsets (0x10005, 0) and (5, 1) fold to the same seed: the same clutter.
        Chunk ch;
        ch.Make(rng, 4, true, true);
        ch.chunk.m_cOffset = {0x10005, 0};
        const std::vector<Add> wide = Run(&native::CMapChunk_CreateDetailDoodads, ch.chunk);
        ch.chunk.m_cOffset = {5, 1};
        Check(!wide.empty() && wide == Run(&native::CMapChunk_CreateDetailDoodads, ch.chunk),
              "seed: x's bits past 16 overlap y's, (0x10005, 0) plants as (5, 1)");
    }

    // --- a doodad's model, beside Wow.exe's CDetailDoodadData::Load ---

    struct LoadSeen
    {
        void* scene = nullptr;
        std::string path;
        uint32_t flags = ~0u;
        int creates = 0;
        void* callbackModel = nullptr;
        void* callback = nullptr;
        void* callbackData = nullptr;
        int callbacks = 0;
    };
    LoadSeen g_seen;
    CM2Model* g_made = nullptr;

    CM2Model* __fastcall CreateModelSeen(void* scene, void*, const char* path, uint32_t flags)
    {
        g_seen.scene = scene, g_seen.path = path, g_seen.flags = flags, ++g_seen.creates;
        return g_made;
    }
    void __fastcall LoadedCallbackSeen(void* model, void*, void* callback, void* data)
    {
        g_seen.callbackModel = model, g_seen.callback = callback, g_seen.callbackData = data, ++g_seen.callbacks;
    }

    struct LoadOutcome
    {
        int32_t result;
        CM2Model* model;
        CTexture* texture;
        LoadSeen seen;
    };

    using LoadFn = int32_t(__fastcall*)(CDetailDoodadData*, void*);

    /// One call of `load` on `data` as given (`calls` times), what it returns, leaves and hands to the client.
    LoadOutcome LoadWith(LoadFn load, CDetailDoodadData& data, int calls = 1)
    {
        g_seen = {};
        int32_t result = 0;
        for (int i = 0; i < calls; ++i)
            result = load(&data, nullptr);
        return {result, data.m_model, data.m_texture, g_seen};
    }

    bool SameCall(const LoadOutcome& a, const LoadOutcome& b)
    {
        return a.result == b.result && a.model == b.model && a.texture == b.texture && a.seen.scene == b.seen.scene &&
               a.seen.path == b.seen.path && a.seen.flags == b.seen.flags && a.seen.creates == b.seen.creates &&
               a.seen.callbackModel == b.seen.callbackModel && a.seen.callbackData == b.seen.callbackData &&
               a.seen.callbacks == b.seen.callbacks;
    }

    void ModelLoads()
    {
        using wxl::stock::Stub;
        Stub(off::CM2Scene::CreateModel, reinterpret_cast<const void*>(&CreateModelSeen));
        Stub(off::CM2Model::SetLoadedCallback, reinterpret_cast<const void*>(&LoadedCallbackSeen));
        void*& scene = *reinterpret_cast<void**>(off::World::s_m2Scene);
        void* const keptScene = scene;
        alignas(8) static uint8_t fakeScene[16];
        scene = fakeScene;
        const auto wow = reinterpret_cast<LoadFn>(off::CDetailDoodadData::Load);
        GroundEffectDoodadRec record{1, "ElwFlo01.mdl", 0};
        static CM2Model made{}, already{};
        CTexture* const texture = reinterpret_cast<CTexture*>(&record);

        // A model already made: 1, nothing called, nothing written.
        CDetailDoodadData data{&record, &already, texture};
        const LoadOutcome wowAlready = LoadWith(wow, data);
        data = {&record, &already, texture};
        const LoadOutcome ourAlready = LoadWith(&native::CDetailDoodadData_Load, data);
        Check(SameCall(wowAlready, ourAlready) && ourAlready.result == 1 && ourAlready.model == &already &&
                  ourAlready.texture == texture && !ourAlready.seen.creates && !ourAlready.seen.callbacks,
              "model already made: 1, no call, the doodad untouched, as Wow.exe");

        // The scene makes none: 0, the model left null, no callback; a second call tries again.
        g_made = nullptr;
        data = {&record, nullptr, texture};
        const LoadOutcome wowNone = LoadWith(wow, data, 2);
        data = {&record, nullptr, texture};
        const LoadOutcome ourNone = LoadWith(&native::CDetailDoodadData_Load, data, 2);
        std::printf("     no model: Wow.exe asked \"%s\" (flags %u) %d time(s), native \"%s\" (flags %u) %d time(s)\n",
                    wowNone.seen.path.c_str(), wowNone.seen.flags, wowNone.seen.creates, ourNone.seen.path.c_str(),
                    ourNone.seen.flags, ourNone.seen.creates);
        Check(SameCall(wowNone, ourNone) && ourNone.result == 0 && !ourNone.model && ourNone.seen.creates == 2 &&
                  ourNone.seen.scene == fakeScene && ourNone.seen.flags == 0 && !ourNone.seen.callbacks,
              "model the scene cannot make: 0, left null, the same path, flags and scene as Wow.exe, tried again");

        // A model made: its loaded callback set on it with the doodad as its data.
        g_made = &made;
        data = {&record, nullptr, texture};
        const LoadOutcome wowMade = LoadWith(wow, data);
        Check(wowMade.seen.callbackData == &data, "Wow.exe's loaded callback: the model's data is the doodad");
        data = {&record, nullptr, texture};
        const LoadOutcome ourMade = LoadWith(&native::CDetailDoodadData_Load, data);
        Check(SameCall(wowMade, ourMade) && ourMade.result == 1 && ourMade.model == &made && ourMade.seen.callbacks == 1 &&
                  ourMade.seen.callbackModel == &made && ourMade.seen.callbackData == &data,
              "model made: 1, kept, its loaded callback set on it with the doodad as data, as Wow.exe");
        Check(ourMade.seen.callback == reinterpret_cast<void*>(&bind::DetailModelLoaded) && wowMade.seen.callback != ourMade.seen.callback,
              "model made: the native's own loaded callback (bind::DetailModelLoaded) in place of the client's");

        scene = keptScene;
        wxl::stock::Unstub(off::CM2Scene::CreateModel);
        wxl::stock::Unstub(off::CM2Model::SetLoadedCallback);
    }

    // --- the native alone ---

    /// Doodad ids the client's list does not hold (past its count, a null entry): left out, the others planted.
    void AbsentDoodads()
    {
        std::mt19937 rng(17);
        Density(256);
        const Tables saved = g_tables;
        for (GroundEffectTextureRec& e : g_tables.effects)
            e.m_doodadID[0] = 40, e.m_doodadID[1] = 6, e.m_doodadWeight[0] = 4, e.m_doodadWeight[1] = 4;
        g_tables.list[6] = nullptr;
        bool planted = false, absent = true;
        for (int c = 0; c < 8; ++c)
        {
            Chunk ch;
            ch.Make(rng, 4, true, false);
            for (const Add& a : Run(&native::CMapChunk_CreateDetailDoodads, ch.chunk))
                planted = true, absent &= a.id != 40 && a.id != 6;
        }
        g_tables = saved;
        g_tables.Install();
        Check(planted && absent, "doodad ids past the client's list or of a null entry: left out, the other doodads planted");
    }

    /// The slots a record's weights fill: how many of each of its four doodads.
    std::array<int, 4> SlotCounts(const int32_t (&weights)[4], int32_t (&slots)[16])
    {
        GroundEffectTextureRec record{};
        for (int i = 0; i < 4; ++i)
            record.m_doodadID[i] = 11 + i, record.m_doodadWeight[i] = weights[i];
        std::fill(std::begin(slots), std::end(slots), -1);
        bind::FillDoodadSlots(&record, slots);
        std::array<int, 4> counts{};
        for (int32_t id : slots)
            if (id >= 11 && id <= 14)
                ++counts[id - 11];
        return counts;
    }

    void Slots()
    {
        int32_t slots[16];
        const int32_t few[4] = {-5, 3, 0, 0};
        Check(SlotCounts(few, slots) == std::array<int, 4>{3, 6, 3, 4} && slots[0] == 12 && slots[13] == 12 && slots[10] == 12 &&
                  slots[7] == 14 && slots[4] == 11,
              "slots, weights -5/3/0/0: a negative weight as none, its 3 writes 13 slots apart, then the four in turn");
        const int32_t hundred[4] = {50, 30, 20, 0};
        Check(SlotCounts(hundred, slots) == std::array<int, 4>{8, 5, 3, 0},
              "slots, weights 50/30/20/0: 8/5/3/0, the unit lost to rounding to the largest remainder");
        const int32_t tie[4] = {10, 10, 10, 0};
        Check(SlotCounts(tie, slots) == std::array<int, 4>{6, 5, 5, 0} && slots[0] == 11 && slots[13] == 11 && slots[1] == 11,
              "slots, weights 10/10/10/0: 6/5/5/0, the first index taking the unit on a tie");
        const int32_t quarters[4] = {25, 25, 25, 25};
        Check(SlotCounts(quarters, slots) == std::array<int, 4>{4, 4, 4, 4}, "slots, weights 25 each: 4 slots each");
        const int32_t huge[4] = {std::numeric_limits<int32_t>::max(), std::numeric_limits<int32_t>::max(), 1, 0};
        Check(SlotCounts(huge, slots) == std::array<int, 4>{8, 8, 0, 0}, "slots, weights near 2^31: 8/8/0/0, no overflow");
    }

    void CleanroomGround()
    {
        native::g_groundEffects.holes = true;
        NanHeights();
        WideSeed();
        ModelLoads();
        AbsentDoodads();
        Slots();
    }
}
