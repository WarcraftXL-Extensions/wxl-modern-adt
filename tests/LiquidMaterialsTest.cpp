// SPDX-License-Identifier: GPL-3.0-or-later
// The liquid material and settings banks and the viewer's liquid beside Wow.exe's own: the client's table byte for
// byte, a newer client's rows each drawn by a material the client has, nothing written past the settings.

#include "Check.hpp"
#include "LiquidTables.hpp"
#include "StockImage.hpp"
#include "bind/LiquidFrames.hpp"
#include "bind/LiquidMaterials.hpp"
#include "native/Natives.hpp"

#include "wxl/offsets/CGxDevice.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CWorld.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/DayNight.hpp"
#include "wxl/offsets/Particulate.hpp"
#include "wxl/offsets/TSGrowableArray.hpp"
#include "wxl/offsets/free/H.hpp"
#include "wxl/offsets/free/S.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

namespace
{
    namespace stock = wxl::stock;
    namespace off = wxl::offsets;
    namespace native = wxl_modern_adt::native;
    namespace bind = wxl_modern_adt::bind;
    using namespace wxl_modern_adt::client;
    using test::Check;

    template <class T>
    T& At(uintptr_t address) { return *reinterpret_cast<T*>(address); }

    // --- what the banks call, stood in for: the device's caps, the material makers, the array, the messages ---

    uint8_t g_device[0x400];
    uint8_t g_made[7][8];   // one object a maker: water, no specular, fixed function water, magma, its fixed, procedural, its fixed
    template <int N>
    Liquid::IMaterial* __cdecl Make() { return reinterpret_cast<Liquid::IMaterial*>(g_made[N]); }
    Liquid::IMaterial* g_bank[64];
    void __fastcall GrowToFit(TSGrowableArray_Liquid_IMaterial_ptr* a, void*, uint32_t index, int32_t zero)
    {
        if (index >= a->m_count && index < 64)
        {
            for (uint32_t i = a->m_count; zero && i <= index; ++i)
                g_bank[i] = nullptr;
            a->m_count = index + 1;
        }
    }
    int g_messages = 0, g_destroyed = 0, g_textured = 0;
    int32_t __cdecl Message(int32_t, uint32_t, const char*, ...) { return ++g_messages; }
    void __fastcall Destroy(void*, void*) { ++g_destroyed; }
    void __fastcall InitTexture(void*, void*) { ++g_textured; }

    void Device(bool shaders, bool specular)
    {
        At<int32_t>(reinterpret_cast<uintptr_t>(g_device) + 0x214 + 0xB4) = shaders ? 1 : 0;   // caps: vertex shaders
        At<int32_t>(reinterpret_cast<uintptr_t>(g_device) + 0x214 + 0xC4) = 3;                 // caps: pixel shaders
        At<void*>(off::g_theGxDevicePtr) = g_device;
        At<int32_t>(off::Liquid::s_shadersEnabled) = 1;
        At<int32_t>(off::Liquid::s_specularEnabled) = specular;
        At<int32_t>(off::Liquid::s_materialBankRefCount) = 1;
    }

    // --- one run of a material bank over types: what each call gave, what the bank keeps, the messages ---

    using GetMaterialFn = Liquid::IMaterial*(__cdecl*)(uint32_t);
    struct BankRun
    {
        std::vector<void*> got, kept;
        int messages = 0;
        bool operator==(const BankRun&) const = default;
    };
    BankRun Bank(GetMaterialFn fn, const std::vector<uint32_t>& types)
    {
        auto& bank = At<TSGrowableArray_Liquid_IMaterial_ptr>(off::Liquid::CMaterialBank::s_materials);
        bank.m_alloc = 64, bank.m_count = 0, bank.m_data = g_bank, bank.m_chunk = 0;
        g_messages = 0;
        BankRun run;
        for (uint32_t t : types)
            run.got.push_back(fn(t));
        run.kept.assign(g_bank, g_bank + bank.m_count);
        run.messages = g_messages;
        return run;
    }
    const auto kStockBank = reinterpret_cast<GetMaterialFn>(off::Liquid::CMaterialBank::GetMaterial);

    // --- one settings fill: its bytes (and a guard after them), the result, the calls ---

    using UpdateFn = bool(__cdecl*)(Liquid::CMaterialSettings*, uint32_t);
    constexpr size_t kSettings = sizeof(Liquid::CMaterialSettings), kGuard = 64;
    struct SettingsRun
    {
        std::vector<uint8_t> bytes;
        bool ok = false;
        int destroyed = 0, textured = 0;
        bool operator==(const SettingsRun&) const = default;
        const Liquid::CMaterialSettings& S() const { return *reinterpret_cast<const Liquid::CMaterialSettings*>(bytes.data()); }
    };
    SettingsRun Settings(UpdateFn fn, uint32_t type)
    {
        alignas(8) static uint8_t buffer[kSettings + kGuard];
        std::memset(buffer, 0xCD, sizeof buffer);
        g_destroyed = g_textured = 0;
        SettingsRun run;
        run.ok = fn(reinterpret_cast<Liquid::CMaterialSettings*>(buffer), type);
        run.bytes.assign(buffer, buffer + sizeof buffer);
        run.destroyed = g_destroyed, run.textured = g_textured;
        return run;
    }
    const auto kStockUpdate = reinterpret_cast<UpdateFn>(off::Liquid::CSettingsBank::UpdateRecord);

    bool GuardKept(const SettingsRun& r)
    {
        for (size_t i = kSettings; i < r.bytes.size(); ++i)
            if (r.bytes[i] != 0xCD)
                return false;
        return true;
    }

    std::vector<uint32_t> StockIds()
    {
        std::vector<uint32_t> ids = {0, 16, 18, 22, 182, 999};
        for (const auto& r : liquid_rows::kStockTypes)
            ids.push_back(r.id), ids.push_back(r.id);
        return ids;
    }

    void StockBanks()
    {
        liquid_tables::FillStock();
        const std::vector<uint32_t> ids = StockIds();
        const bool configs[3][2] = {{true, true}, {true, false}, {false, false}};
        for (const auto& c : configs)
        {
            Device(c[0], c[1]);
            const BankRun want = Bank(kStockBank, ids), got = Bank(&native::Liquid_CMaterialBank_GetMaterial, ids);
            Check(want == got, c[0] ? (c[1] ? "material bank, the client's table (shaders, specular): Wow.exe's materials"
                                            : "material bank, the client's table (shaders, no specular): Wow.exe's materials")
                                    : "material bank, the client's table (fixed function): Wow.exe's materials");
        }
        At<int32_t>(off::Liquid::s_materialBankRefCount) = 0;
        Check(Bank(kStockBank, {1, 2}) == Bank(&native::Liquid_CMaterialBank_GetMaterial, {1, 2}),
              "material bank closed: no material, as Wow.exe");

        Device(true, true);
        const BankRun made = Bank(kStockBank, ids);
        Check(made.kept.size() == 4 && made.kept[1] == g_made[0] && made.kept[2] == g_made[3] && made.kept[3] == g_made[5],
              "Wow.exe's bank over the client's table: water, magma and procedural water under 1, 2, 3");

        bool same = true, choice = true;
        for (uint32_t id : ids)
            same = same && Settings(kStockUpdate, id) == Settings(&native::Liquid_CSettingsBank_UpdateRecord, id);
        const SettingsRun proc = Settings(kStockUpdate, 100), water = Settings(kStockUpdate, 1);
        Check(proc.ok && proc.S().m_textureNames[5][0] && water.S().m_transparent == static_cast<int32_t>(0xCDCDCD01),
              "Wow.exe's fill: six names for procedural water, transparency stored as one byte (ours alike)");
        for (const auto& r : liquid_rows::kStockTypes)
        {
            const LiquidTypeRec* t = liquid_tables::Type(r.id);
            const auto m = bind::ChooseMaterial(r.id, t, liquid_tables::Get<LiquidMaterialRec>(liquid_tables::MaterialDb(), r.material));
            choice = choice && !m.fallback && m.material == static_cast<uint32_t>(r.material);
        }
        Check(same, "settings of every type of the client's table (and missing ones): Wow.exe's bytes, result and calls");
        Check(choice, "every type of the client's table is drawn by its own material");
    }

    // --- a newer client's rows: what draws each type, the settings it gets ---

    struct Want
    {
        uint32_t type, material;
        bool own;   ///< its own row (else the client's water, type 1)
    };
    const Want kNewer[] = {{1, bind::kWater, true},     {2, bind::kWater, true},      {3, bind::kMagma, true},
                           {4, bind::kMagma, true},     {100, bind::kWater, false},   {302, bind::kMagma, true},
                           {350, bind::kWater, true},   {406, bind::kWater, false},   {890, bind::kWater, false},
                           {869, bind::kMagma, true},   {940, bind::kMagma, true},   {943, bind::kWater, false},
                           {947, bind::kWater, true},   {952, bind::kMagma, true},   {1055, bind::kWater, true},
                           {2000, bind::kWater, true},  {2001, bind::kWater, false}};

    LiquidTypeRec Made(int32_t id, int32_t material, const char* tex0, const char* tex1)
    {
        LiquidTypeRec r = liquid_tables::Record(liquid_rows::kStockTypes[0]);
        r.m_id = id, r.m_materialID = material, r.m_texture[0] = tex0, r.m_texture[1] = tex1;
        return r;
    }

    void NewerBanks()
    {
        static const std::string longName = std::string(300, 'x') + ".%d.blp";
        liquid_tables::Fill(liquid_rows::kNewerTypes, std::size(liquid_rows::kNewerTypes), liquid_rows::kNewerMaterials,
                            std::size(liquid_rows::kNewerMaterials),
                            {Made(2000, 1, longName.c_str(), "proceduralRiverDepthTex"), Made(2001, 77, "a.%d.blp", "procedural")});
        Device(true, true);
        Liquid::IMaterial* const made[4] = {nullptr, reinterpret_cast<Liquid::IMaterial*>(g_made[0]),
                                            reinterpret_cast<Liquid::IMaterial*>(g_made[3]),
                                            reinterpret_cast<Liquid::IMaterial*>(g_made[5])};
        const BankRun client = Bank(kStockBank, {302, 943, 952});
        Check(!client.got[0] && !client.got[1] && !client.got[2],
              "Wow.exe's bank gives a newer material (2.0 magma, fog, swamp) no material: its instances would draw none");

        std::vector<uint32_t> ids;
        for (const Want& w : kNewer)
            ids.push_back(w.type);
        const BankRun got = Bank(&native::Liquid_CMaterialBank_GetMaterial, ids);
        bool materials = got.kept.size() <= 4 && got.messages == 0, settings = true, guard = true;
        for (size_t i = 0; i < std::size(kNewer); ++i)
        {
            const Want& w = kNewer[i];
            materials = materials && got.got[i] == made[w.material];
            const SettingsRun s = Settings(&native::Liquid_CSettingsBank_UpdateRecord, w.type);
            const LiquidTypeRec* row = liquid_tables::Type(w.own ? w.type : 1);
            bool names = true;
            const auto chosen = bind::ChooseMaterial(w.type, row, liquid_tables::Get<LiquidMaterialRec>(liquid_tables::MaterialDb(), row->m_materialID));
            for (uint32_t k = 0; k < 6; ++k)
            {
                const char* want = bind::SlotName(chosen, row, k);
                names = names && !std::strncmp(s.S().m_textureNames[k], want, 127) && std::strlen(s.S().m_textureNames[k]) < 128;
            }
            int32_t ints[4];
            float floats[18];
            bind::SettingsValues(chosen, row, ints, floats);
            settings = settings && s.ok && names && !std::memcmp(s.S().m_floats, floats, sizeof floats) &&
                       !std::memcmp(s.S().m_ints, ints, sizeof ints) && s.textured == 1;
            guard = guard && GuardKept(s);
        }
        Check(materials, "a newer client's rows: each type drawn by the client material its material and textures fit, "
                         "the bank holding the client's three only");
        Check(settings, "a newer client's rows: settings from the row the material draws, only the names it reads");
        Check(guard, "a newer client's rows: nothing written past the settings");

        const SettingsRun ocean = Settings(&native::Liquid_CSettingsBank_UpdateRecord, 947);
        Check(!std::strcmp(ocean.S().m_textureNames[0], "XTextures\\ocean\\ocean_h.%d.blp") &&
                  !std::strcmp(ocean.S().m_textureNames[1], "proceduralOceanDepthTex") && !ocean.S().m_textureNames[2][0] &&
                  ocean.S().m_ints[0] == 1 && ocean.S().m_ints[1] == 1250 && (ocean.S().m_transparent & 0xFF) == 1,
              "type 947 (a newer ocean): the client's water over its own ocean textures, ocean depths, transparent");
        // Vertex format 3 (surface liquids): swamp water over the client's water with its animated river texture and the
        // procedural depths; fel tar over the client's magma with its shallow colour texture, the other names empty.
        const SettingsRun swamp = Settings(&native::Liquid_CSettingsBank_UpdateRecord, 952);
        Check(!std::strcmp(swamp.S().m_textureNames[0], "xtextures\\swamp\\swampalgae_shallow01.blp") && !swamp.S().m_textureNames[1][0] &&
                  (swamp.S().m_transparent & 0xFF) == 1,
              "type 952 (swamp water, vertex format 3): the client's magma over its own algae texture, in the transparent list "
              "(LiquidMaterial 14's flags: drawn after the opaque models)");
        const SettingsRun tar = Settings(&native::Liquid_CSettingsBank_UpdateRecord, 869);
        Check(!std::strcmp(tar.S().m_textureNames[0], "xtextures\\fel\\felshore.blp") && !tar.S().m_textureNames[1][0] &&
                  (tar.S().m_transparent & 0xFF) == 0,
              "type 869 (fel, vertex format 3): the client's magma over its shore colour texture, opaque");
        // The numbers follow the client's material: water scales 1 and a 1250 ms period, magma a slow scroll (never the row's
        // scale and angle read as a speed).
        Check(std::abs(swamp.S().m_floats[0]) < 0.05f && std::abs(swamp.S().m_floats[1]) < 0.05f && swamp.S().m_floats[0] != 0.0f,
              "type 952 (vertex format 3): a slow drift, not the row's scales read as a scroll");
        Check(std::abs(tar.S().m_floats[0]) < 0.1f && std::abs(tar.S().m_floats[1]) < 0.1f,
              "type 869 (vertex format 3): a magma scroll of the row's speed, not its scale and angle");
        {
            // Frames: counted from 1 while the numbered file is there (sixteen of a river's thirty), the client's thirty else.
            static int s_there = 16;
            auto there = [](const char* path) {
                int n = 0;
                return std::sscanf(path, "xtextures\river\fast_a.%d.blp", &n) == 1 && n >= 1 && n <= s_there;
            };
            Check(bind::FrameCount("xtextures\river\fast_a.%d.blp", there) == 16, "frames: sixteen files, a cycle of sixteen");
            s_there = 0;
            Check(bind::FrameCount("xtextures\river\fast_a.%d.blp", there) == 30, "frames: none found, the client's thirty kept");
            s_there = 30;
            Check(bind::FrameCount("xtextures\river\fast_a.%d.blp", there) == 30 && bind::FrameCount("xtextures\fel\felshallow.blp", there) == 30,
                  "frames: thirty files, or a name without a number: thirty");
        }
        const SettingsRun cut = Settings(&native::Liquid_CSettingsBank_UpdateRecord, 2000);
        Check(std::strlen(cut.S().m_textureNames[0]) == 127 && !std::strcmp(cut.S().m_textureNames[1], "proceduralRiverDepthTex"),
              "a 307-character texture name cut to 127 within its buffer, the next name whole");
        Check(!Settings(kStockUpdate, 2001).ok && Settings(&native::Liquid_CSettingsBank_UpdateRecord, 2001).ok,
              "a type whose material the table lacks: Wow.exe's fill fails (its bank then logs), ours takes the water's");
        const auto& counts = bind::MaterialCountsNow();
        Check(counts.fallbacks == 5 && counts.cutNames == 1, "fallbacks and cut names counted once a type");
    }

    // --- the viewer's liquid: particles only where the client's particulate can place them ---

    alignas(8) uint8_t g_particulate[sizeof(Particulate)];
    uint32_t g_viewerType = 0;
    std::string g_trace;
    bool __cdecl QueryLiquid(C3Vector*, int32_t* type, float* level, int32_t*, int32_t)
    {
        *type = static_cast<int32_t>(g_viewerType), *level = 7.5f;
        return g_viewerType != 0;
    }
    void __fastcall InitParticles(void*, void*, uint32_t type) { g_trace += " init " + std::to_string(type); }
    void __fastcall SetScale(void*, void*, float scale)
    {
        uint32_t bits;
        std::memcpy(&bits, &scale, 4);
        g_trace += " scale " + std::to_string(bits);
    }
    void __cdecl ResetFog(bool) { g_trace += " reset"; }
    void __cdecl Invalidate() { g_trace += " invalidate"; }

    std::string Viewer(void(__cdecl* fn)(), const std::vector<uint32_t>& types)
    {
        std::memset(g_particulate, 0, sizeof g_particulate);
        At<void*>(off::CWorld::particulate) = g_particulate;
        At<uint32_t>(off::CWorld::enables) = 0x2000000;
        At<void*>(off::CWorldScene::s_viewerMapObjDef) = nullptr;
        At<C3Vector>(off::CWorldScene::s_camPos) = {1.0f, 2.0f, 3.25f};
        At<uint32_t>(off::s_liquidTypeId) = 0;
        g_trace.clear();
        for (uint32_t t : types)
        {
            g_viewerType = t;
            fn();
            float depth = At<float>(off::s_viewerLiquidDepth);
            g_trace += " | " + std::to_string(t) + " on " + std::to_string(reinterpret_cast<Particulate*>(g_particulate)->m_enabled) +
                       " depth " + std::to_string(depth) + " id " + std::to_string(At<uint32_t>(off::s_liquidTypeId));
        }
        return g_trace;
    }
    const auto kStockViewer = reinterpret_cast<void(__cdecl*)()>(off::CWorldScene::UpdateViewerLiquid);

    void ViewerLiquid()
    {
        liquid_tables::FillStock();
        const std::vector<uint32_t> walk = {0, 1, 1, 3, 0, 2, 4, 6, 0, 100, 21, 0};
        Check(Viewer(kStockViewer, walk) == Viewer(&native::CWorldScene_UpdateViewerLiquid, walk),
              "viewer's liquid over the client's table: Wow.exe's particles, depths, fog resets");
        liquid_tables::Fill(liquid_rows::kNewerTypes, std::size(liquid_rows::kNewerTypes), liquid_rows::kNewerMaterials,
                            std::size(liquid_rows::kNewerMaterials));
        const std::string client = Viewer(kStockViewer, {0, 947, 952, 0}), ours = Viewer(&native::CWorldScene_UpdateViewerLiquid, {0, 947, 952, 0});
        Check(client.find(" init 952") != std::string::npos && ours.find(" init 952") == std::string::npos &&
                  ours.find("952 on 0") != std::string::npos && ours.find(" init 947") != std::string::npos,
              "type 952 (particles in slot row 5, past the client's 5): Wow.exe turns them on, ours leaves them off");
        Check((liquid_tables::Type(952)->m_flags & 0x8) && (liquid_tables::Type(947)->m_flags & 0x8),
              "the rows' particle flags as they were after the viewer's liquid");
        Check(Viewer(kStockViewer, {0, 947, 3, 0}) == Viewer(&native::CWorldScene_UpdateViewerLiquid, {0, 947, 3, 0}),
              "a newer client's ocean and magma: Wow.exe's particles");
        Check(bind::MaterialCountsNow().particlesOff == 1, "particles left off counted once a type");
    }
}

#include "CleanroomLiquidMaterialsTest.inl"

int main(int argc, char** argv)
{
    const char* exe = stock::ExePath(argc, argv);
    if (!exe)
    {
        std::printf("no Wow.exe (argument or WXL_WOW_EXE): skipped\n");
        return stock::kSkipped;
    }
    std::string why;
    if (!stock::Map(exe, why))
    {
        Check(false, why.c_str());
        return test::Result();
    }
    stock::Stub(off::SysMsgPrintf, reinterpret_cast<const void*>(&Message));
    stock::Stub(off::Liquid::CMaterialWater::Create, reinterpret_cast<const void*>(&Make<0>));
    stock::Stub(off::Liquid::CMaterialWaterNoSpec::Create, reinterpret_cast<const void*>(&Make<1>));
    stock::Stub(off::Liquid::CMaterialWaterFFP::Create, reinterpret_cast<const void*>(&Make<2>));
    stock::Stub(off::Liquid::CMaterialMagma::Create, reinterpret_cast<const void*>(&Make<3>));
    stock::Stub(off::Liquid::CMaterialMagmaFFP::Create, reinterpret_cast<const void*>(&Make<4>));
    stock::Stub(off::Liquid::CMaterialProcWater::Create, reinterpret_cast<const void*>(&Make<5>));
    stock::Stub(off::Liquid::CMaterialProcWaterFFP::Create, reinterpret_cast<const void*>(&Make<6>));
    stock::Stub(off::TSGrowableArray_Liquid_IMaterial::GrowToFit, reinterpret_cast<const void*>(&GrowToFit));
    stock::Stub(off::Liquid::CMaterialSettings::Destroy, reinterpret_cast<const void*>(&Destroy));
    stock::Stub(off::Liquid::CMaterialSettings::InitTexture, reinterpret_cast<const void*>(&InitTexture));
    stock::Stub(off::CMap::QueryLiquidStatus, reinterpret_cast<const void*>(&QueryLiquid));
    stock::Stub(off::Particulate::InitParticles, reinterpret_cast<const void*>(&InitParticles));
    stock::Stub(off::Particulate::SetScale, reinterpret_cast<const void*>(&SetScale));
    stock::Stub(off::DayNight::ResetFogAccumulators, reinterpret_cast<const void*>(&ResetFog));
    stock::Stub(off::Liquid::InvalidateProceduralTextures, reinterpret_cast<const void*>(&Invalidate));
    StockBanks();
    NewerBanks();
    ViewerLiquid();
    CleanroomLiquidMaterials();
    return test::Result();
}
