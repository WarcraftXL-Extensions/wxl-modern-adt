// SPDX-License-Identifier: GPL-3.0-or-later
// The guard's check (a template: the client's lookup comes in from the caller).

#pragma once

namespace wxl_modern_adt::distance
{
    template <class Level, class Flag>
    uint32_t Guard::Check(uint32_t budget, Level&& level, Flag&& flag, Counters& counters)
    {
        uint32_t done = 0;
        if (m_cursor >= m_pending.size())
            m_cursor = 0;
        while (done < budget && !m_pending.empty())
        {
            if (m_cursor >= m_pending.size())
                break;
            const Entry entry = m_pending[m_cursor];
            const int client = level(entry.uniqueId);
            ++done;
            if (client == -1)
            {
                ++m_cursor;
                continue;
            }
            m_pending[m_cursor] = m_pending.back();
            m_pending.pop_back();
            if (client < 0 || client <= entry.estimate || entry.estimate == 0xFF)
                continue;
            counters.late += entry.waited ? 1 : 0;
            if (m_flagged.insert(entry.model).second)
            {
                ++counters.guardModels;
                flag(entry.model);
            }
        }
        return done;
    }
}
