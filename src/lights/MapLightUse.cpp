// SPDX-License-Identifier: GPL-3.0-or-later
// The consumers' reader of the wxl.maplight service (see MapLightUse.hpp).

#include "lights/MapLightUse.hpp"

#include "wxl/Log.hpp"
#include "wxl/abi/MapLight.h"

namespace wxl_modern_adt::lights
{
    const wxl::MapLight* MapLightUse::Get()
    {
        const wxl::MapLight* lights = m_service.Get();
        if (lights && lights->Table()->structSize < sizeof(WXL_MapLightApi)) {
            if (!m_told) {
                m_told = true;
                wxl::Log::Info("{}: no map lights: the wxl.maplight table of the scene extension (wxl-modern-scene) holds {} bytes, "
                               "the SDK's {}",
                               m_consumer, lights->Table()->structSize, sizeof(WXL_MapLightApi));
            }
            return nullptr;
        }
        if (!lights && !m_told) {
            m_told = true;
            wxl::Log::Info("{}: no map lights: the wxl.maplight service is not published (the scene extension, wxl-modern-scene, is "
                           "not installed or is too old)",
                           m_consumer);
        }
        return lights;
    }
}
