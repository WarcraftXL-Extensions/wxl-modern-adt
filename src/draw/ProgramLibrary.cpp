// SPDX-License-Identifier: GPL-3.0-or-later
// The programs kept from the start.

#include "draw/ProgramLibrary.hpp"

#include <initializer_list>
#include <utility>

namespace wxl_modern_adt::draw::programs
{
    namespace
    {
        Library g_library;

        bool AllReady(std::initializer_list<Id> ids)
        {
            for (Id id : ids)
                if (!g_library.Ready(IndexOf(id)))
                    return false;
            return true;
        }
    }

    void Keep(Library&& library) { g_library = std::move(library); }

    const Library& Kept() { return g_library; }

    bool Active() { return g_library.Any(); }

    bool Ready(Feature feature)
    {
        switch (feature) {
        case Feature::RetailWater: return AllReady({Id::RetailWaterVertex, Id::RetailWater});
        case Feature::RetailSurface: return AllReady({Id::RetailSurfaceVertex, Id::RetailSurface});
        case Feature::TerrainLights: return AllReady({Id::TerrainLightsVertex});
        case Feature::RetailFog: return AllReady({Id::RetailFogVertex, Id::RetailFog, Id::FogVolumeVertex, Id::FogVolume});
        case Feature::FogWall: return AllReady({Id::FogWallVertex, Id::FogWall});
        case Feature::VolumeFog: return AllReady({Id::VolumeFogVertex, Id::VolumeFogMarch, Id::VolumeFogComposite});
        }
        return false;
    }

    std::span<const uint8_t> Code(Id id)
    {
        const uint32_t index = IndexOf(id);
        if (index >= FamilyCount() || FamilyAt(index).client || !g_library.Ready(index))
            return {};
        const std::vector<uint8_t>& code = g_library.blobs[g_library.blobOf[index][0]].code;
        return {code.data(), code.size()};
    }
}
