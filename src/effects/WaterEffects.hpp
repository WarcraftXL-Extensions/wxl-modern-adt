// SPDX-License-Identifier: GPL-3.0-or-later
// A character's water effects from the retail rows (low_level): the footstep sprays from TerrainType and
// SpellVisualEffectName read through the typed tables of wxl.db2, the ripple textures by FileDataID; each effect told in
// the log with its liquid type and the rows it came from (see effects/Sprays.hpp for what is the client's, retail's or
// not confirmed).

#pragma once

namespace wxl_modern_adt::effects
{
    /// Hooks CEffect::AddSpecialByPosition, CGUnit_C::CreateRipple, World::CreateWaterRipple and
    /// CWaterRipple::Initialize.
    void Install();

    /// The tally of the effects made since the last one, in the log (on leaving the world).
    void Summary();
}
