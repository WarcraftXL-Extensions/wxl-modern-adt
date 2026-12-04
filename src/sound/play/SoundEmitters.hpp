// SPDX-License-Identifier: GPL-3.0-or-later
// Retail sound emitters made with the client's map chunks, as the client makes a chunk's own (low_level).

#pragma once

#include <cstdint>

namespace wxl_modern_adt::sound
{
    /// SI2::PlaySoundKit's shape (Wow.exe 0x004C6A40, cdecl): kit, position, object, properties, advanced id, sound id out,
    /// check distance, keep playing; 0 when played (or handed to the advanced sounds), else the client's reason.
    using PlayKitFn = int32_t(__cdecl*)(int32_t kitId, const void* position, void* object, void* properties, uint32_t advancedId,
                                        uint32_t* soundId, int32_t checkDistance, int32_t keepPlaying);

    /// The one place an emitter's kit is played: the client's own SI2::PlaySoundKit by default, which finds the kit through
    /// SI2::GetSoundKitDef (an id its tables lack returns 5). The retail sound reader (wxl-db2) serving the SoundKit ids the
    /// client lacks plugs in here when it plays through its own entry point; null puts the client's back.
    void SetKitPlayer(PlayKitFn play);

    /// Hooks CMapChunk::CreateSoundEmitters and CMapChunk::Purge when `on`; `lines` plays line emitters from their point
    /// nearest the listener (else they are left out, counted).
    void Install(bool on, bool lines);

    /// Each frame: the lines follow the listener, the tiles made since the last frame are told in the log.
    void Update();

    /// The map's tally in the log, on leaving the world (not on stopping: the statics may be gone by then).
    void Summary();
}
