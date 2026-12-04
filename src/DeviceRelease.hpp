// SPDX-License-Identifier: GPL-3.0-or-later
// The extension's default-pool objects (the fogs', the retail water's, the colour grading's), released before the client
// releases its device resources (CGxDeviceD3d::IReleaseD3dResources) and at OnDeviceLost: a Reset fails
// (D3DERR_INVALIDCALL) while one lives. Each release tells the log what was alive and what still is.

#pragma once

namespace wxl_modern_adt
{
    /// Releases them all; `when` names the caller in the log line.
    void ReleaseDefault(const char* when);
}
