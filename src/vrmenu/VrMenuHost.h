#pragma once

#include "ICaptureBackend.h"
#include "IVROverlayBackend.h"
#include "OverlayController.h"

#include <memory>

namespace uvr::capture {
class D3DDeviceContext;
}

namespace uvr::vrmenu {

// Hosts the In-VR menu in both the SteamVR Dashboard tab and an in-game floating overlay.
// Uses PIMPL so <imgui.h> and <d3d11.h> never leak to callers.
class VrMenuHost {
public:
    VrMenuHost(
        capture::D3DDeviceContext& d3d,
        IVROverlayBackend& vrBackend,
        OverlayController& controller,
        const IWindowEnumerator& windowEnumerator);
    ~VrMenuHost();

    VrMenuHost(const VrMenuHost&) = delete;
    VrMenuHost& operator=(const VrMenuHost&) = delete;

    bool start();
    void stop();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace uvr::vrmenu
