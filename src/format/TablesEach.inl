// SPDX-License-Identifier: GPL-3.0-or-later
// EachHandler: the tables walked in a fixed order.

#pragma once

namespace wxl_modern_adt::format
{
    template <class Fn>
    void EachHandler(Fn&& fn)
    {
        for (auto table : {v18::RootHandlers(), v18::Tex0Handlers(), v18::Obj0Handlers(), v18::Obj1Handlers(),
                           v18::LodHandlers(), v18::WdtHandlers(), v18::WdlHandlers(), extra::WdtOccV18Handlers(),
                           extra::WdtLgtV18Handlers(), extra::WdtLgtV20Handlers(), extra::WdtFogsV2Handlers(),
                           extra::WdtMpvV3Handlers(), extra::WdtPreloadV1Handlers(), extra::TexV0Handlers(),
                           extra::TexV1Handlers(), extra::DatV26Handlers()})
            for (const Handler& h : table)
                fn(h);
    }
}
