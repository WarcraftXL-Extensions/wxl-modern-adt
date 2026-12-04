// SPDX-License-Identifier: GPL-3.0-or-later
// The map lights of the retail maps as the consumers of this extension read them: the wxl.maplight service of the scene
// extension (wxl/MapLight.hpp). One reader a consumer; a consumer that finds no service draws with no map lights, and its
// reader says so once in the log.

#pragma once

#include "wxl/MapLight.hpp"
#include "wxl/Service.hpp"

namespace wxl_modern_adt::lights
{
    class MapLightUse
    {
    public:
        /// `consumer` names what draws without the lights, in the line told once when the service cannot be had.
        explicit MapLightUse(const char* consumer) : m_consumer(consumer) {}

        /// The service, or null while the scene extension has not published it (or publishes a table shorter than the SDK's).
        /// Looked up again at each call until found.
        const wxl::MapLight* Get();

    private:
        wxl::Service<wxl::MapLight> m_service;
        const char* m_consumer;
        bool m_told = false;
    };
}
