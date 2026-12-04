// SPDX-License-Identifier: GPL-3.0-or-later
// The settings of the retail sound emitters. Read at start: a change takes effect on the next launch.

#pragma once

#include <wxl/Annotate.hpp>

struct WXL_SETTINGS("ModernAdt") ModernAdtSoundSettings
{
    /// The sound emitters of retail maps (SoundEmitters.db2 through the wxl.db2 service): each made with the chunk that holds
    /// it and ended with it, played as the client plays a chunk's own (its kit's distances); phased or conditional ones
    /// left out. Off: only the files' own emitters (MCSE).
    WXL_SETTING() bool SoundEmitters = true;
    /// Line emitters (SoundEmitterPillPoints) played from their point nearest the listener, moved as it moves (a chosen
    /// behaviour: the client has only points). Off: left out, counted in the log.
    WXL_SETTING() bool SoundEmitterLines = true;
};
