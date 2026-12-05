// SPDX-License-Identifier: GPL-3.0-or-later
// The liquid material and settings banks, native and Wow.exe's own (cdecl, by their addresses), on what the other
// checks leave out: the database interface each row read passes in ECX (stand-in interfaces that note ECX and the
// id taken from the stack), a signalling NaN in a row's floats, and the animation frames trimmed through the settings
// fill (thirty frames loaded, sixteen files there). Included by LiquidMaterialsTest.cpp, after its helpers.

#include "wxl/offsets/free/H.hpp"

#include <algorithm>
#include <iterator>

namespace
{
    namespace cleanroom_materials
    {
        // --- row reads: ECX and the id each GetRecord call gets ---

        struct Read
        {
            const void* ecx;
            int32_t id;
            char table;   ///< 'T' LiquidType, 'M' LiquidMaterial
            bool operator==(const Read&) const = default;
        };
        std::vector<Read> g_reads;

        LiquidTypeRec* __fastcall NoteType(void* ecx, void*, int32_t id)
        {
            g_reads.push_back({ecx, id, 'T'});
            return liquid_tables::Get<LiquidTypeRec>(liquid_tables::TypeDb(), id);
        }
        LiquidMaterialRec* __fastcall NoteMaterial(void* ecx, void*, int32_t id)
        {
            g_reads.push_back({ecx, id, 'M'});
            return liquid_tables::Get<LiquidMaterialRec>(liquid_tables::MaterialDb(), id);
        }
        void* const kNoteTypeTable[2] = {reinterpret_cast<void*>(&liquid_tables::Deleting), reinterpret_cast<void*>(&NoteType)};
        void* const kNoteMaterialTable[2] = {reinterpret_cast<void*>(&liquid_tables::Deleting), reinterpret_cast<void*>(&NoteMaterial)};
        IDatabase_LiquidTypeRec g_noteTypeDb{kNoteTypeTable};
        IDatabase_LiquidMaterialRec g_noteMaterialDb{kNoteMaterialTable};

        void PointNoting()
        {
            At<IDatabase_LiquidTypeRec*>(off::Liquid::s_liquidTypeDB) = &g_noteTypeDb;
            At<IDatabase_LiquidMaterialRec*>(off::Liquid::s_liquidMaterialDB) = &g_noteMaterialDb;
        }

        std::vector<Read> Only(const std::vector<Read>& reads, char table)
        {
            std::vector<Read> out;
            std::copy_if(reads.begin(), reads.end(), std::back_inserter(out), [table](const Read& r) { return r.table == table; });
            return out;
        }

        /// Every read passed its own table's interface in ECX.
        bool InterfaceInEcx(const std::vector<Read>& reads)
        {
            return std::all_of(reads.begin(), reads.end(), [](const Read& r) {
                return r.ecx == (r.table == 'T' ? static_cast<const void*>(&g_noteTypeDb) : static_cast<const void*>(&g_noteMaterialDb));
            });
        }

        void ReadsThroughEcx()
        {
            liquid_tables::FillStock();
            PointNoting();
            Device(true, true);
            // 999 is missing: read, reported, then the water's row read.
            const std::vector<uint32_t> types = {1, 3, 999, 100};
            const std::vector<Read> wantTypes = {{&g_noteTypeDb, 1, 'T'},
                                                 {&g_noteTypeDb, 3, 'T'},
                                                 {&g_noteTypeDb, 999, 'T'},
                                                 {&g_noteTypeDb, 1, 'T'},
                                                 {&g_noteTypeDb, 100, 'T'}};
            g_reads.clear();
            Bank(kStockBank, types);
            const std::vector<Read> theirs = g_reads;
            g_reads.clear();
            Bank(&native::Liquid_CMaterialBank_GetMaterial, types);
            const std::vector<Read> ours = g_reads;
            bool materials = true;
            for (const Read& r : Only(ours, 'M'))
                materials = materials && (r.id == 1 || r.id == 2 || r.id == 3);
            Check(InterfaceInEcx(theirs) && Only(theirs, 'T') == wantTypes && Only(theirs, 'M').empty(),
                  "material bank, Wow.exe's: each LiquidType read passes its interface in ECX and the id on the stack");
            Check(InterfaceInEcx(ours) && Only(ours, 'T') == wantTypes && Only(ours, 'M').size() == types.size() && materials,
                  "material bank, ours: the same LiquidType reads, and one LiquidMaterial read a type, each through ECX");

            g_reads.clear();
            const SettingsRun stockFill = Settings(kStockUpdate, 2);
            const std::vector<Read> theirFill = g_reads;
            g_reads.clear();
            const SettingsRun ourFill = Settings(&native::Liquid_CSettingsBank_UpdateRecord, 2);
            const std::vector<Read> ourReads = g_reads;
            const std::vector<Read> wantFill = {{&g_noteTypeDb, 2, 'T'}, {&g_noteMaterialDb, 1, 'M'}};
            Check(stockFill == ourFill && InterfaceInEcx(theirFill) && !Only(theirFill, 'T').empty() && Only(theirFill, 'T')[0].id == 2,
                  "settings fill, Wow.exe's: its row reads pass each table's interface in ECX, the type's id first");
            Check(InterfaceInEcx(ourReads) && ourReads == wantFill,
                  "settings fill, ours: the type's row, then its material's, each through its interface in ECX");
            liquid_tables::Point();
        }

        // --- a signalling NaN among a row's floats ---

        constexpr uint32_t kSignalling = 0x7FA00001u, kQuietBit = 0x00400000u;
        constexpr uint32_t kNaNSlots[] = {0, 7, 17};

        uint32_t BitsAt(const SettingsRun& r, uint32_t slot)
        {
            uint32_t bits;
            std::memcpy(&bits, &r.S().m_floats[slot], sizeof bits);
            return bits;
        }

        void SignallingNaN()
        {
            LiquidTypeRec row = liquid_tables::Record(liquid_rows::kStockTypes[0]);
            row.m_id = 3000;
            liquid_tables::Fill(liquid_rows::kStockTypes, std::size(liquid_rows::kStockTypes), liquid_rows::kStockMaterials,
                                std::size(liquid_rows::kStockMaterials), {row});
            // Written as bytes into the stored row: no float copy on the way.
            LiquidTypeRec* stored = liquid_tables::Get<LiquidTypeRec>(liquid_tables::TypeDb(), 3000);
            for (uint32_t slot : kNaNSlots)
                std::memcpy(&stored->m_float[slot], &kSignalling, sizeof kSignalling);
            const SettingsRun theirs = Settings(kStockUpdate, 3000), ours = Settings(&native::Liquid_CSettingsBank_UpdateRecord, 3000);
            bool quiet = ours.ok && theirs.ok;
            for (uint32_t slot : kNaNSlots)
                quiet = quiet && BitsAt(ours, slot) == (kSignalling | kQuietBit);
            Check(quiet && theirs == ours, "a signalling NaN in a row's floats: quieted as Wow.exe's x87 copy does, every byte "
                                           "the same as Wow.exe's");
        }

        // --- frames trimmed through the fill: thirty loaded, sixteen files there ---

        constexpr const char* kFrameName = "xtextures\\cleanroom\\frames.%d.blp";
        constexpr uint32_t kFilesThere = 16;
        CTexture* g_frames[6][30];
        CTexture* g_pending[6][30];
        std::vector<const void*> g_closed;
        int g_loads = 0;

        CTexture* Frame(uint32_t list, uint32_t slot, uint32_t i)
        {
            return reinterpret_cast<CTexture*>(uintptr_t{0x10000000} + list * 0x100000 + slot * 0x1000 + i * 0x10);
        }

        /// As the client's InitTexture for an animated name: thirty frames a slot, loaded and pending.
        void __fastcall LoadThirty(Liquid::CMaterialSettings* s, void*)
        {
            ++g_loads;
            for (uint32_t slot = 0; slot < 6; ++slot)
            {
                const bool animated = std::strstr(s->m_textureNames[slot], "%d") != nullptr;
                for (uint32_t i = 0; i < 30; ++i)
                    g_frames[slot][i] = Frame(0, slot, i), g_pending[slot][i] = Frame(1, slot, i);
                s->m_textures[slot] = {};
                s->m_pendingTextures[slot] = {};
                if (!animated)
                    continue;
                s->m_textures[slot].m_alloc = s->m_textures[slot].m_count = 30;
                s->m_textures[slot].m_data = g_frames[slot];
                s->m_pendingTextures[slot].m_alloc = s->m_pendingTextures[slot].m_count = 30;
                s->m_pendingTextures[slot].m_data = g_pending[slot];
            }
        }

        int32_t g_file = 0;
        int32_t __stdcall OpenFrame(const char* name, void** file)
        {
            *file = nullptr;
            for (uint32_t n = 1; n <= kFilesThere; ++n)
            {
                char want[128];
                std::snprintf(want, sizeof want, kFrameName, n);
                if (!std::strcmp(name, want))
                    return *file = &g_file, 1;
            }
            return 0;
        }
        int32_t __stdcall CloseFrame(void*) { return 1; }
        void __cdecl CloseTexture(void* texture) { g_closed.push_back(texture); }

        void Swap(uintptr_t at, const void* with)
        {
            stock::Unstub(at);
            stock::Stub(at, with);
        }

        void FramesTrimmed()
        {
            LiquidTypeRec row = liquid_tables::Record(liquid_rows::kStockTypes[0]);
            row.m_id = 3001;
            row.m_texture[0] = kFrameName;
            row.m_texture[1] = "proceduralRiverDepthTex";
            liquid_tables::Fill(liquid_rows::kStockTypes, std::size(liquid_rows::kStockTypes), liquid_rows::kStockMaterials,
                                std::size(liquid_rows::kStockMaterials), {row});
            Swap(off::Liquid::CMaterialSettings::InitTexture, reinterpret_cast<const void*>(&LoadThirty));
            stock::Stub(off::SFileOpenFile, reinterpret_cast<const void*>(&OpenFrame));
            stock::Stub(off::SFileCloseFile, reinterpret_cast<const void*>(&CloseFrame));
            stock::Stub(off::HandleClose, reinterpret_cast<const void*>(&CloseTexture));
            g_closed.clear(), g_loads = 0;
            const SettingsRun run = Settings(&native::Liquid_CSettingsBank_UpdateRecord, 3001);
            stock::Unstub(off::HandleClose);
            stock::Unstub(off::SFileCloseFile);
            stock::Unstub(off::SFileOpenFile);
            Swap(off::Liquid::CMaterialSettings::InitTexture, reinterpret_cast<const void*>(&InitTexture));

            const Liquid::CMaterialSettings& s = run.S();
            std::vector<const void*> want;
            for (uint32_t list = 0; list < 2; ++list)
                for (uint32_t i = kFilesThere; i < 30; ++i)
                    want.push_back(Frame(list, 0, i));
            std::vector<const void*> closed = g_closed;
            std::sort(want.begin(), want.end());
            std::sort(closed.begin(), closed.end());
            Check(run.ok && g_loads == 1 && !std::strcmp(s.m_textureNames[0], kFrameName) && s.m_textures[0].m_count == kFilesThere &&
                      s.m_pendingTextures[0].m_count == kFilesThere && s.m_textures[0].m_data == g_frames[0] && closed == want,
                  "settings fill: thirty frames loaded, sixteen files there: frames 17 to 30 closed and dropped from both lists");
            Check(s.m_textures[1].m_count == 0 && s.m_pendingTextures[1].m_count == 0 && GuardKept(run),
                  "settings fill: a name without a number keeps its frames; nothing written past the settings");
        }
    }

    void CleanroomLiquidMaterials()
    {
        cleanroom_materials::ReadsThroughEcx();
        cleanroom_materials::SignallingNaN();
        cleanroom_materials::FramesTrimmed();
        liquid_tables::FillStock();
    }
}
