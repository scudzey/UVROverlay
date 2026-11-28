#pragma once

#include "ICaptureBackend.h"

namespace uvr::capture {

// Win32 top-level window enumerator filtering invisible, tool, and DWM-cloaked windows.
class WindowEnumerator final : public IWindowEnumerator {
public:
    std::vector<WindowInfo> enumerateWindows() const override;
};

} // namespace uvr::capture
