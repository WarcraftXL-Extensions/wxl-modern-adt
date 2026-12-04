// SPDX-License-Identifier: GPL-3.0-or-later
// A split tile's three reads through the client's async file layer, and their end when the area goes.

#pragma once

#include "client/Types.hpp"

namespace wxl_modern_adt::native
{
    /// Starts the reads of the tile's _tex0 and _obj0, when it has them, beside its root's (already queued as
    /// area->m_asyncObject). A one-file tile is left to the client's single read.
    void ReadTileParts(client::CMapArea* area, const char* rootName);

    /// The root's read is in. False for a one-file tile (the client's own callback goes on); true for a split one,
    /// processed once all three files are in. While any read is in flight, area->m_asyncObject is one of them, so
    /// the client's waits, priorities and purge checks see the tile loading.
    bool RootRead(client::CMapArea* area);

    /// An area the client purges: every read of it still in flight ends (its buffer freed now, or by the client's
    /// cancel callback when the read is current), before the client's Purge. Nothing is processed after.
    void CancelTileParts(client::CMapArea* area);

    /// An area the client has freed: the _tex0/_obj0 buffers and the side block go.
    void ReleaseTileParts(const void* area);

    /// A tile that cannot be read (`why`), once its reads are in: its other files and its state go, an empty tile is
    /// laid in the area's buffer in its place (bind/EmptyTile.hpp) and the area's fields point into it, so the client
    /// reads no file's bytes as a chunk index. Told as an error (the first ones, then counted: SplitSummary).
    void RefuseTile(client::CMapArea* area, const char* why);

    /// A map left: the split tiles held at once on it and the tiles refused, in one line (nothing when no split tile
    /// was held since the last one).
    void SplitSummary();
}
