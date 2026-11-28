#pragma once

#include "OverlayModel.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace uvr {

struct CapturedFrame {
    void* nativeTexture = nullptr;
    uint32_t width = 0;
    uint32_t height = 0;
};

using FrameCallback = std::function<void(WindowHandle, const CapturedFrame&)>;
using ClosedCallback = std::function<void(WindowHandle)>;

// Pure abstract window capture boundary (e.g., Windows.Graphics.Capture).
class ICaptureBackend {
public:
    virtual ~ICaptureBackend() = default;

    virtual bool startCapture(
        WindowHandle window,
        int targetFps,
        FrameCallback onFrame,
        ClosedCallback onClosed) = 0;
    virtual void stopCapture(WindowHandle window) = 0;
    virtual void setTargetFps(WindowHandle window, int targetFps) = 0;
    virtual void stopAll() = 0;
};

// Pure abstract window enumeration boundary (Win32 EnumWindows).
class IWindowEnumerator {
public:
    virtual ~IWindowEnumerator() = default;

    virtual std::vector<WindowInfo> enumerateWindows() const = 0;
};

} // namespace uvr
