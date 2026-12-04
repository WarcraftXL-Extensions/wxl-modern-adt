// SPDX-License-Identifier: GPL-3.0-or-later
// The frames of a liquid's animated textures: the client loops thirty names, a newer type has fewer files.

#include "bind/LiquidFrames.hpp"

#include "bind/FileCheck.hpp"

#include "wxl/Log.hpp"
#include "wxl/offsets/free/H.hpp"

#include <cstdio>
#include <cstring>

namespace wxl_modern_adt::bind
{
    namespace
    {
        bool ClientFileThere(const char* path)
        {
            bool firstMiss = false;
            return FileThere(path, firstMiss);
        }

        void Close(client::CTexture* texture)
        {
            reinterpret_cast<wxl::offsets::HandleCloseFn>(wxl::offsets::HandleClose)(texture);
        }

        void Shrink(client::TSGrowableArray_CTexture_ptr& list, uint32_t keep)
        {
            if (list.m_count > kClientFrames || list.m_count <= keep || !list.m_data)
                return;
            for (uint32_t i = keep; i < list.m_count; ++i)
                if (list.m_data[i])
                    Close(list.m_data[i]);
            list.m_count = keep;
        }
    }

    uint32_t FrameCount(const char* name, bool (*exists)(const char* path))
    {
        if (!name || !std::strstr(name, "%d"))
            return kClientFrames;
        uint32_t frames = 0;
        for (uint32_t frame = 1; frame <= kClientFrames; ++frame)
        {
            char path[128];
            std::snprintf(path, sizeof path, name, frame);
            if (!exists(path))
                break;
            ++frames;
        }
        return frames ? frames : kClientFrames;
    }

    void TrimFrames(client::Liquid::CMaterialSettings* settings)
    {
        static uint32_t s_told[6] = {};
        for (uint32_t slot = 0; slot < 6; ++slot)
        {
            const char* name = settings->m_textureNames[slot];
            if (!std::strstr(name, "%d"))
                continue;
            client::TSGrowableArray_CTexture_ptr& frames = settings->m_textures[slot];
            if (frames.m_count == 0 || frames.m_count > kClientFrames)
                continue;
            const uint32_t keep = FrameCount(name, &ClientFileThere);
            if (keep >= frames.m_count)
                continue;
            Shrink(frames, keep);
            Shrink(settings->m_pendingTextures[slot], keep);
            if (s_told[slot]++ < 8)
                wxl::Log::Info("liquid frames missing: {}: {} of the client's {} frames missing, the cycle runs over the {} that exist", name, kClientFrames - keep, kClientFrames, keep);
        }
    }
}
