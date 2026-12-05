// SPDX-License-Identifier: GPL-3.0-or-later
// The layer readers' edges, native and Wow.exe's own (called by address) on the same inputs: CreateLayers on missing,
// empty and split chunks and past eight layers; what CreateShaderTexture hands the unpacker (the side from the alpha
// scale's five low bits, pairs, a second chunk naming a texture twice); the merge test with the layer pass on and the
// registers its entry point gives back; ground clutter models the client's doodad list does not hold. Included by
// AlphaLayersTest.cpp after its helpers, run after its own checks.

#include "bind/LayerSide.hpp"
#include "draw/LayerPass.hpp"

// ECX and EDX as the merge test left them, after a call through CallMergeKeeping.
static uint32_t g_ecxAfter = 0;
static uint32_t g_edxAfter = 0;

// Calls g_mergeTarget with the chunks in EAX and ECX and a known EDX, as Wow.exe's caller does, and notes ECX and EDX
// after it returns.
static __declspec(naked) bool __cdecl CallMergeKeeping(void*, void*, uint32_t)
{
    __asm {
        mov eax, [esp + 4]
        mov ecx, [esp + 8]
        mov edx, [esp + 12]
        call dword ptr [g_mergeTarget]
        mov dword ptr [g_ecxAfter], ecx
        mov dword ptr [g_edxAfter], edx
        ret
    }
}

namespace
{
    using namespace alpha;
    using test::Check;

    // --- CreateLayers: the client's CreateLayer stood in for (it reads the device) ---

    void __fastcall StandInCreateLayer(CMapRenderChunk* self, void*, CMapArea*, SMLayer* layer, int32_t skipHeld)
    {
        for (int k = 0; skipHeld && k < self->m_layersCount; ++k)
            if (self->m_layers[k].m_textureId == static_cast<int32_t>(layer->m_textureId))
                return;
        CMapRenderChunkLayer& made = self->m_layers[self->m_layersCount];
        made.m_textureId = static_cast<int32_t>(layer->m_textureId);
        made.m_layerIndex = static_cast<int16_t>(self->m_layersCount++);
    }

    CMapRenderChunk BareRender(CMapChunk* first, CMapChunk* second = nullptr)
    {
        CMapRenderChunk render;
        std::memset(&render, 0, sizeof render);
        render.m_mapChunks[0] = first;
        render.m_mapChunks[1] = second;
        return render;
    }

    /// Two render chunks byte for byte, their map chunk pointers left out.
    bool SameRender(CMapRenderChunk a, CMapRenderChunk b)
    {
        a.m_mapChunks[0] = a.m_mapChunks[1] = b.m_mapChunks[0] = b.m_mapChunks[1] = nullptr;
        return std::memcmp(&a, &b, sizeof a) == 0;
    }

    /// A copy of a one-file chunk with its own header and layers.
    struct MadeChunk
    {
        SMChunk header;
        CMapChunk chunk;
        MadeChunk(const CMapChunk& from, SMLayer* layers, uint32_t count) : header(*from.m_header), chunk(from)
        {
            header.m_nLayers = count;
            chunk.m_header = &header;
            chunk.m_layers = layers;
        }
    };

    void CreateLayersEdges()
    {
        stock::Stub(off::CMapRenderChunk::CreateLayer, reinterpret_cast<const void*>(&StandInCreateLayer));
        const RenderFn stockLayers = Stock(off::CMapRenderChunk::CreateLayers);
        const RenderFn nativeLayers = &native::CMapRenderChunk_CreateLayers;

        MadeChunk empty(g_one.chunks[3], g_one.chunks[3].m_layers, 0);
        MadeChunk noMcly(g_one.chunks[3], nullptr, 0);
        bool none = true, emptySame = true, emptySlot = true, splitSame = true;
        int compared = 0;
        for (uint32_t bigAlpha : {0u, 0x4u})
        {
            g_mapFlags = bigAlpha;
            bind::ReleaseAll();
            CMapRenderChunk stockNone = BareRender(nullptr), nativeNone = BareRender(nullptr);
            stockLayers(&stockNone, nullptr);
            nativeLayers(&nativeNone, nullptr);
            none = none && SameRender(stockNone, nativeNone) && nativeNone.m_renderFlags == 0x20 && bind::ExtraLayersInUse() == 0;

            for (CMapChunk* chunk : {&empty.chunk, &noMcly.chunk})
            {
                bind::ReleaseAll();
                CMapRenderChunk stockEmpty = BareRender(chunk), nativeEmpty = BareRender(chunk);
                stockLayers(&stockEmpty, nullptr);
                nativeLayers(&nativeEmpty, nullptr);
                emptySame = emptySame && SameRender(stockEmpty, nativeEmpty) && nativeEmpty.m_layersCount == 0;
                emptySlot = emptySlot && bind::FindSlot(&nativeEmpty) && !bind::FindExtraLayers(&nativeEmpty);
            }

            // The split tile through the native function, the same tile in one file through Wow.exe's.
            for (uint32_t i = 0; i < 256; ++i)
            {
                if (bind::LayerCount(&g_one.chunks[i]) > bind::kClientLayers)
                    continue;
                bind::ReleaseAll();
                CMapRenderChunk stockOne = BareRender(&g_one.chunks[i]), nativeSplit = BareRender(&g_split.chunks[i]);
                stockLayers(&stockOne, nullptr);
                nativeLayers(&nativeSplit, nullptr);
                splitSame = splitSame && SameRender(stockOne, nativeSplit) && !bind::FindExtraLayers(&nativeSplit);
                compared += stockOne.m_layersCount > 0;
            }
        }
        g_mapFlags = 0;
        Check(none, "CreateLayers, no map chunk: Wow.exe's render chunk, only 0x20 set, no slot taken");
        Check(emptySame && emptySlot, "CreateLayers, a chunk with no layer or no MCLY: Wow.exe's render chunk; a slot taken, empty");
        Check(splitSame && compared > 100, "CreateLayers, split chunks of up to 4 layers: Wow.exe's render chunk for the same tile in one file");

        // An MCLY missing while the header counts layers: nothing read through null.
        bind::ReleaseAll();
        MadeChunk counted(g_one.chunks[3], nullptr, 3);
        CMapRenderChunk missing = BareRender(&counted.chunk);
        nativeLayers(&missing, nullptr);
        Check(missing.m_layersCount == 0 && missing.m_renderFlags == 0x20 && bind::FindSlot(&missing) && !bind::FindExtraLayers(&missing),
              "CreateLayers, no MCLY though the header counts 3: no layer, the slot taken, 0x20 set");

        // Ten layers: four made, four kept, the last two counted as lost.
        bind::ReleaseAll();
        SMLayer ten[10] = {};
        for (uint32_t k = 0; k < 10; ++k)
            ten[k].m_textureId = 100 + k;
        MadeChunk tenLayers(g_one.chunks[8], ten, 10);
        const uint32_t droppedBefore = bind::ExtraLayersDropped();
        CMapRenderChunk render = BareRender(&tenLayers.chunk);
        nativeLayers(&render, nullptr);
        const bind::ExtraLayers* extra = bind::FindExtraLayers(&render);
        Check(render.m_layersCount == 4 && render.m_layers[3].m_textureId == 103 && extra && extra->count == 4 &&
                  extra->layer[0] == &ten[4] && extra->layer[3] == &ten[7] && extra->mapChunk[3] == 0 &&
                  bind::ExtraLayersDropped() - droppedBefore == 2 && (render.m_renderFlags & 0x20),
              "CreateLayers, 10 layers: 4 made, layers 4 to 7 kept, 2 counted as lost");
        bind::ReleaseAll();
        stock::Unstub(off::CMapRenderChunk::CreateLayer);
    }

    // --- CreateShaderTexture: what it hands the client's unpacker (stub) ---

    struct UnpackCall
    {
        void* texels;
        int32_t offset, pitch;
        uint32_t side;
        Cursor cursors[4];
        int32_t start;
        uint8_t* shadow;
        int32_t format, flags;
    };
    std::vector<UnpackCall> g_unpacks;

    void __fastcall RecordUnpack(CMapRenderChunk*, void*, void* texels, int32_t offset, int32_t pitch, uint32_t side,
                                 CMapRenderChunk_SLayerAlpha* cursors, int32_t start, uint8_t* shadow, int32_t format, int32_t flags)
    {
        UnpackCall call{texels, offset, pitch, side, {}, start, shadow, format, flags};
        for (int k = 0; k < 4; ++k)
            call.cursors[k] = {cursors[k].m_flags, cursors[k].m_alphaData};
        g_unpacks.push_back(call);
    }

    std::vector<UnpackCall> Unpacks(RenderFn build, CMapRenderChunk render)
    {
        g_unpacks.clear();
        build(&render, nullptr);
        return g_unpacks;
    }

    /// Both lists of calls the same; the cursors' flags compared below `flagged` only (the client leaves the others
    /// unwritten).
    bool SameUnpacks(const std::vector<UnpackCall>& a, const std::vector<UnpackCall>& b, uint32_t flagged)
    {
        if (a.size() != b.size() || a.empty())
            return false;
        for (size_t c = 0; c < a.size(); ++c)
        {
            const UnpackCall& x = a[c];
            const UnpackCall& y = b[c];
            if (x.texels != y.texels || x.offset != y.offset || x.pitch != y.pitch || x.side != y.side || x.start != y.start ||
                x.shadow != y.shadow || x.format != y.format || x.flags != y.flags)
                return false;
            for (uint32_t k = 0; k < 4; ++k)
                if (x.cursors[k].alpha != y.cursors[k].alpha || (k < flagged && x.cursors[k].flags != y.cursors[k].flags))
                    return false;
        }
        return true;
    }

    uint32_t Flagged(CMapChunk* first) { return bind::LayerCount(first) < 4 ? bind::LayerCount(first) : 4; }

    void ShaderTextureCalls()
    {
        stock::Stub(off::CMapRenderChunk::UnpackAlphaShadowBits, reinterpret_cast<const void*>(&RecordUnpack));
        const RenderFn stockShader = Stock(off::CMapRenderChunk::CreateShaderTexture);
        const RenderFn nativeShader = &native::CMapRenderChunk_CreateShaderTexture;
        auto& enables = *reinterpret_cast<uint32_t*>(off::CWorld::enables);
        uint8_t& mamp = g_one.area->m_header->m_mampValue;
        const uint8_t mampBefore = mamp;
        const uint32_t enablesBefore = enables;

        bool singles = true, pairs = true, sides = true;
        int pairCount = 0;
        for (uint32_t bigAlpha : {0u, 0x4u})
            for (bool shadows : {true, false})
                for (uint8_t scale : {uint8_t{0}, uint8_t{1}, uint8_t{7}, uint8_t{33}})
                    for (int16_t reduced : {int16_t{0}, int16_t{0x8}})
                    {
                        g_mapFlags = bigAlpha;
                        enables = shadows ? enablesBefore | Enable_Shadow : enablesBefore & ~static_cast<uint32_t>(Enable_Shadow);
                        mamp = scale;
                        const uint32_t side = 64u >> (scale & 31);
                        for (uint32_t i = 0; i < 256; ++i)
                        {
                            CMapChunk* first = &g_one.chunks[i];
                            if (bind::LayerCount(first) > 4)
                                continue;
                            CMapRenderChunk single = RenderOf(first);
                            single.m_renderFlags = reduced;
                            const std::vector<UnpackCall> native = Unpacks(nativeShader, single);
                            singles = singles && SameUnpacks(Unpacks(stockShader, single), native, Flagged(first));
                            sides = sides && native.size() == 1 && native[0].side == side;
                            if (i == 255 || bind::LayerCount(&g_one.chunks[i + 1]) > 4)
                                continue;
                            for (uint8_t pairFlags : {uint8_t{0x1}, uint8_t{0x2}})
                            {
                                CMapRenderChunk pair = RenderOf(first, &g_one.chunks[i + 1], pairFlags);
                                pair.m_renderFlags = reduced;
                                pairs = pairs && SameUnpacks(Unpacks(stockShader, pair), Unpacks(nativeShader, pair), Flagged(first));
                                ++pairCount;
                            }
                        }
                    }
        Check(singles, "CreateShaderTexture, chunks of up to 4 layers: Wow.exe's unpacker arguments (shadows on and off, both alpha kinds, "
                       "alpha scales 0, 1, 7 and 33, reduced or not)");
        Check(pairs && pairCount > 0, "CreateShaderTexture, pairs of up to 4 layers (below and beside): Wow.exe's two unpacker calls");
        Check(sides, "CreateShaderTexture: the side is 64 shifted by the alpha scale's five low bits (7 gives 0, 33 gives 32)");

        // A second chunk naming a texture of the first twice, the later entry without an alpha map.
        g_mapFlags = 0x4;
        enables = enablesBefore;
        mamp = mampBefore;
        CMapChunk* first = &g_one.chunks[3];
        SMLayer twice[4] = {
            {first->m_layers[1].m_textureId, 0x100, 0, 0},
            {first->m_layers[2].m_textureId, 0x100, 64, 0},
            {first->m_layers[1].m_textureId, 0, 0, 0},
            {first->m_layers[2].m_textureId, 0x140, 128, 0},
        };
        MadeChunk repeating(g_one.chunks[4], twice, 4);
        bool repeated = bind::LayerCount(first) == 3;
        // The starting slot: the first of the render chunk's layers holding the second chunk's first texture.
        int32_t start = 0;
        while (first->m_layers[start].m_textureId != twice[0].m_textureId)
            ++start;
        for (uint8_t pairFlags : {uint8_t{0x1}, uint8_t{0x2}})
        {
            CMapRenderChunk pair = RenderOf(first, &repeating.chunk, pairFlags);
            const std::vector<UnpackCall> native = Unpacks(nativeShader, pair);
            repeated = repeated && SameUnpacks(Unpacks(stockShader, pair), native, 3) && native.size() == 2 && native[1].start == start;
        }
        Check(repeated, "CreateShaderTexture, a second chunk naming a texture twice: Wow.exe's cursors and starting slot");

        g_mapFlags = 0;
        enables = enablesBefore;
        mamp = mampBefore;
        stock::Unstub(off::CMapRenderChunk::UnpackAlphaShadowBits);
    }

    // --- CanMergeChunkLayers: the layer pass's bound, the registers given back ---

    /// The answer and both m_bLoaded (cleared before the call).
    bool MergeLoaded(uintptr_t target, CMapChunk* a, CMapChunk* b, bool& loaded)
    {
        a->m_bLoaded = b->m_bLoaded = 0;
        const bool answer = Merge(target, a, b);
        loaded = a->m_bLoaded == 1 && b->m_bLoaded == 1;
        return answer;
    }

    void MergeWithPass()
    {
        const uintptr_t nativeEntry = reinterpret_cast<uintptr_t>(&native::CMapChunk_CanMergeChunkLayers_entry);
        const bool passBefore = draw::g_draw.layerPass;
        draw::g_draw.layerPass = true;
        bool refused = true, same = true;
        int refusals = 0, compared = 0;
        for (uint32_t bigAlpha : {0u, 0x4u})
        {
            g_mapFlags = bigAlpha;
            for (uint32_t i = 0; i + 1 < 256; ++i)
            {
                CMapChunk* a = &g_one.chunks[i];
                CMapChunk* b = &g_one.chunks[i + 1];
                bool nativeLoaded = false, stockLoaded = false;
                if (bind::LayerCount(a) > 4 || bind::LayerCount(b) > 4)
                {
                    bool loadedBack = false, splitLoaded = false;
                    refused = refused && !MergeLoaded(nativeEntry, a, b, nativeLoaded) && !MergeLoaded(nativeEntry, b, a, loadedBack) &&
                              !MergeLoaded(nativeEntry, &g_split.chunks[i], &g_split.chunks[i + 1], splitLoaded) && nativeLoaded &&
                              loadedBack && splitLoaded;
                    ++refusals;
                    continue;
                }
                const bool native = MergeLoaded(nativeEntry, a, b, nativeLoaded);
                same = same && MergeLoaded(off::CMapChunk::CanMergeChunkLayers, a, b, stockLoaded) == native && nativeLoaded && stockLoaded;
                ++compared;
            }
        }
        // Five layers beside a chunk of none, and beside itself (merged with the pass off, aligned layers).
        CMapChunk* five = &g_one.chunks[5];
        bool loaded = false;
        g_mapFlags = 0;
        const bool fiveAlone = bind::LayerCount(five) == 5 && bind::LayerCount(&g_one.chunks[9]) == 0 &&
                               !MergeLoaded(nativeEntry, five, &g_one.chunks[9], loaded) && !MergeLoaded(nativeEntry, five, five, loaded);
        draw::g_draw.layerPass = false;
        const bool fiveItself = MergeLoaded(nativeEntry, five, five, loaded) == MergeLoaded(off::CMapChunk::CanMergeChunkLayers, five, five, loaded);
        Check(refused && fiveAlone && refusals > 0, "merge test, layer pass on: a chunk of more than 4 layers never merged, m_bLoaded set");
        Check(same && compared > 0, "merge test, layer pass on, up to 4 layers each side: Wow.exe's own answers and m_bLoaded");
        Check(fiveItself, "merge test, layer pass off: 5 layers follow Wow.exe's rules");

        // ECX and EDX after the call: ours as the caller set them; Wow.exe's own uses both as scratch, so only its
        // answer is compared.
        bool kept = true, sameAnswer = true;
        for (bool pass : {false, true})
            for (uint32_t bigAlpha : {0u, 0x4u})
            {
                draw::g_draw.layerPass = pass;
                g_mapFlags = bigAlpha;
                for (uint32_t i : {0u, 2u, 3u, 4u, 5u, 8u, 17u})
                {
                    CMapChunk* a = &g_one.chunks[i];
                    CMapChunk* b = &g_one.chunks[i + 1];
                    const uint32_t edx = 0x5A5A0000u | i;
                    g_mergeTarget = nativeEntry;
                    const bool native = CallMergeKeeping(a, b, edx);
                    const uint32_t nativeEcx = g_ecxAfter, nativeEdx = g_edxAfter;
                    kept = kept && nativeEcx == static_cast<uint32_t>(reinterpret_cast<uintptr_t>(b)) && nativeEdx == edx;
                    if (pass && (bind::LayerCount(a) > 4 || bind::LayerCount(b) > 4))
                        continue;
                    g_mergeTarget = off::CMapChunk::CanMergeChunkLayers;
                    sameAnswer = sameAnswer && CallMergeKeeping(a, b, edx) == native;
                }
            }
        Check(kept, "merge test entry point: ECX and EDX given back as the caller set them");
        Check(sameAnswer, "merge test entry point: Wow.exe's own answer (its ECX and EDX are scratch, ours given back)");
        g_mapFlags = 0;
        draw::g_draw.layerPass = passBefore;
    }

    // --- LoadDetailDoodadModels: doodads the client's list does not hold ---

    void ModelsOutsideTheList()
    {
        StubGroundEffects();
        auto& list = *reinterpret_cast<TSGrowableArray_CDetailDoodadData_ptr*>(off::CDetailDoodad::s_doodadList);
        // Doodad 150 past the list's count, doodad 6's entry null, -3 past it as unsigned.
        GroundEffectTextureRec record{20, {5, 150, 6, -3}, {}, 0, 0};
        g_effectsById[20] = &record;
        list.m_count = 100;
        g_doodadList[6] = nullptr;
        SMLayer layers[3] = {{1, 0, 0, 20}, {2, 0, 0, 0xFFFFFFFFu}, {3, 0, 0, 20}};
        MadeChunk chunk(g_one.chunks[3], layers, 3);

        g_models.clear();
        const int32_t ready = native::CMapChunk_LoadDetailDoodadModels(&chunk.chunk, nullptr);
        Check(ready == 1 && g_models == std::vector<uint32_t>{5, 5},
              "ground clutter models: doodads past the list or with a null entry skipped, no load asked for them");

        // A model not loaded yet: the answer 0, the other loads still asked for, in order.
        record.m_doodadID[0] = 3;
        record.m_doodadID[1] = 0;
        record.m_doodadID[2] = 7;
        record.m_doodadID[3] = 0;
        g_models.clear();
        const int32_t waiting = native::CMapChunk_LoadDetailDoodadModels(&chunk.chunk, nullptr);
        Check(waiting == 0 && g_models == std::vector<uint32_t>{3, 7, 3, 7},
              "ground clutter models: one not loaded gives 0, every load still asked for (twice for a doodad named twice)");

        g_effectsById[20] = nullptr;
        list.m_count = 320;
        g_doodadList[6] = &g_doodadData;
    }

    void CleanroomLayers()
    {
        CreateLayersEdges();
        ShaderTextureCalls();
        MergeWithPass();
        ModelsOutsideTheList();
    }
}
