#pragma once

#include "D3DDeviceContext.h"
#include "ICaptureBackend.h"

#include <map>
#include <memory>
#include <mutex>

namespace uvr::capture {

// Windows.Graphics.Capture (WGC) implementation of ICaptureBackend.
// Captures arbitrary DWM/hardware-accelerated windows directly on the GPU with zero CPU readback.
class WgcCaptureBackend final : public ICaptureBackend {
public:
    explicit WgcCaptureBackend(D3DDeviceContext& d3d);
    ~WgcCaptureBackend() override;

    WgcCaptureBackend(const WgcCaptureBackend&) = delete;
    WgcCaptureBackend& operator=(const WgcCaptureBackend&) = delete;

    bool startCapture(
        WindowHandle window,
        int targetFps,
        FrameCallback onFrame,
        ClosedCallback onClosed) override;
    void stopCapture(WindowHandle window) override;
    void setTargetFps(WindowHandle window, int targetFps) override;
    void stopAll() override;

private:
    struct CaptureSession;

    D3DDeviceContext& d3d_;
    std::mutex sessionsMutex_;
    std::map<WindowHandle, std::shared_ptr<CaptureSession>> sessions_;
};

} // namespace uvr::capture
