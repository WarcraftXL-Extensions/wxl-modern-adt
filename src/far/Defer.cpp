// SPDX-License-Identifier: GPL-3.0-or-later
// Doodads made when the client could draw them.

#include "far/Defer.hpp"

#include "far/Area.hpp"

namespace wxl_modern_adt::distance
{
    void* ChunkList::NextLinkAfter(uint32_t position) const
    {
        for (size_t at = position + 1; at < refs.size(); ++at)
            if (state[at] == kMade && links[at])
                return links[at];
        return nullptr;
    }

    ChunkList& Registry::Add(void* chunk, void* area)
    {
        ChunkList& list = m_lists[chunk];
        list = {};
        list.chunk = chunk;
        list.area = area;
        return list;
    }

    ChunkList* Registry::Find(void* chunk)
    {
        const auto at = m_lists.find(chunk);
        return at == m_lists.end() ? nullptr : &at->second;
    }

    void Registry::Forget(void* chunk, Counters& counters)
    {
        const auto at = m_lists.find(chunk);
        if (at == m_lists.end())
            return;
        counters.waiting -= at->second.waiting;
        m_lists.erase(at);
    }

    void Registry::Clear(Counters& counters)
    {
        for (auto& [chunk, list] : m_lists)
            counters.waiting -= list.waiting;
        m_lists.clear();
    }

    void Registry::Prune()
    {
        if (keep)
            return;
        for (auto at = m_lists.begin(); at != m_lists.end();)
            at = at->second.waiting ? std::next(at) : m_lists.erase(at);
    }

    void Guard::Made(uint64_t model, uint32_t uniqueId, uint8_t estimate, bool waited)
    {
        if (estimate == kUnknownLevel || m_flagged.count(model))
            return;
        m_pending.push_back({model, uniqueId, estimate, waited});
    }

    void Guard::Clear()
    {
        m_pending.clear();
        m_cursor = 0;
        m_flagged.clear();
    }

    uint32_t Pass(Registry& registry, const View& view, const Rules& rules, uint32_t budget, bool loading, const Guard& guard,
                  PassHooks& hooks, Counters& counters)
    {
        uint32_t made = 0;
        const bool bounded = budget != 0 && !loading;
        registry.Each([&](ChunkList& list) {
            if (!list.waiting || (bounded && made >= budget))
                return;
            float box[6];
            hooks.ChunkBox(list, box);
            const float distance = BoxDistance(box, view);
            const float extent = BoxExtent(box);
            const bool anyFlagged = guard.AnyFlagged();
            for (uint32_t position = 0; position < list.refs.size() && list.waiting; ++position)
            {
                if (list.state[position] != ChunkList::kWaiting)
                    continue;
                const bool due = Due(list.level[position], distance, extent, view, rules);
                const bool flagged = !due && anyFlagged && guard.Flagged(hooks.Model(list, position));
                if (!due && !flagged)
                {
                    if (list.ordered)
                        break;
                    continue;
                }
                if (bounded && made >= budget)
                    return;
                void* link = hooks.Make(list, position);
                list.state[position] = link ? ChunkList::kMade : ChunkList::kSkipped;
                list.links[position] = link;
                --list.waiting;
                --counters.waiting;
                ++made;
                ++counters.promoted;
                counters.promotedLoading += loading ? 1 : 0;
                counters.byGuard += flagged ? 1 : 0;
            }
        });
        registry.Prune();
        return made;
    }

    uint32_t FreePass(Registry& registry, const View& view, const Rules& rules, float seconds, uint32_t budget, const Guard& guard,
                      PassHooks& hooks, Counters& counters)
    {
        uint32_t freed = 0;
        registry.Each([&](ChunkList& list) {
            if (budget && freed >= budget)
                return;
            float box[6];
            hooks.ChunkBox(list, box);
            const float distance = BoxDistance(box, view);
            const float extent = BoxExtent(box);
            bool eligible[5];
            for (int level = 0; level < 5; ++level)
            {
                const bool beyond = distance >= rules.freeKeep && !Due(level, distance - rules.freeMargin, extent, view, rules);
                list.farFor[level] = beyond ? list.farFor[level] + seconds : 0.0f;
                eligible[level] = beyond && list.farFor[level] >= rules.freeAfter;
            }
            const bool anyFlagged = guard.AnyFlagged();
            for (uint32_t k = static_cast<uint32_t>(list.refs.size()); k-- > 0;)
            {
                if (list.state[k] != ChunkList::kMade)
                    continue;
                const uint8_t level = list.level[k];
                const bool can = level < 5 && eligible[level] && list.links[k] &&
                                 !(anyFlagged && guard.Flagged(hooks.Model(list, k))) && (!budget || freed < budget);
                if (!can || !hooks.Free(list, k))
                {
                    if (list.ordered)
                        break;
                    continue;
                }
                list.state[k] = ChunkList::kWaiting;
                list.links[k] = nullptr;
                ++list.waiting;
                ++counters.waiting;
                ++counters.freed;
                ++freed;
            }
        });
        counters.waitingPeak = counters.waiting > counters.waitingPeak ? counters.waiting : counters.waitingPeak;
        return freed;
    }
}
