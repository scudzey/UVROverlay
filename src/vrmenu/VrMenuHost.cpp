#include "VrMenuHost.h"

#include "D3DDeviceContext.h"
#include "ImGuiD3D11Surface.h"
#include "VrMenuPresenter.h"
#include "VrMenuState.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace uvr::vrmenu {

struct VrMenuHost::Impl {
    Impl(capture::D3DDeviceContext& d3dIn, IVROverlayBackend& vrIn, OverlayController& controllerIn,
         const IWindowEnumerator& enumeratorIn)
        : d3d(d3dIn), vrBackend(vrIn), controller(controllerIn),
          surface(d3dIn, VrMenuState::kDefaultWidthPx, VrMenuState::kDefaultHeightPx),
          presenter(controllerIn, enumeratorIn), state(VrMenuState::kDefaultWidthPx, VrMenuState::kDefaultHeightPx) {}

    void stepOnce(float dtSec) {
        if (!vrBackend.isInitialized() || !surface.isInitialized()) {
            return;
        }

        VrMenuFrameInput input{};
        input.dashboardVisible = vrBackend.isDashboardVisible();
        input.controllerStateVersion = controller.stateVersion();

        if (dashboardHandles.main != kInvalidVROverlayHandle) {
            input.dashboardEvents = vrBackend.pollOverlayEvents(dashboardHandles.main, surface.height());
        }

        vrBackend.pollInput(input.leftHand, input.rightHand);
        input.hmdWorldPose = vrBackend.getAnchorWorldPose(TrackingAnchor::Hmd);

        if (state.isFloatingOpen() && !input.dashboardVisible && floatingHandle != kInvalidVROverlayHandle) {
            if (input.leftHand.poseValid) {
                input.leftFloatingHit = vrBackend.raycastOverlay(floatingHandle, input.leftHand.worldPose);
            }
            if (input.rightHand.poseValid) {
                input.rightFloatingHit = vrBackend.raycastOverlay(floatingHandle, input.rightHand.worldPose);
            }
        }

        const VrMenuFrameOutput out = state.step(input);

        controller.setInputSuppressed(out.suppressWorldInteraction);

        if (out.hoverHapticHand.has_value()) {
            vrBackend.triggerHaptic(*out.hoverHapticHand, 0.02f, 160.0f, 0.35f);
        }

        // Sync floating overlay visibility and pose when changed.
        if (floatingHandle != kInvalidVROverlayHandle) {
            if (out.floatingOverlayVisible != lastFloatingVisible ||
                (out.floatingOverlayVisible && !floatingPoseInitialized)) {
                OverlayRenderParams params{};
                params.anchor = TrackingAnchor::World;
                params.pose = out.floatingOverlayPose;
                params.widthMeters = 1.15f;
                params.alpha = 0.96f;
                params.curvature = 0.12f;
                params.sortOrder = 100;
                params.visible = out.floatingOverlayVisible;
                vrBackend.setOverlayParams(floatingHandle, params);
                lastFloatingVisible = out.floatingOverlayVisible;
                floatingPoseInitialized = out.floatingOverlayVisible;
            }
        }

        // Zero-idle-GPU guarantee: skip all ImGui/D3D11 work when hidden or not dirty.
        if (out.activeMode == VrMenuMode::Hidden || !out.shouldRender) {
            lastMode = out.activeMode;
            return;
        }

        SurfacePointerInput ptr{};
        ptr.active = out.pointerActive;
        ptr.posPx = out.pointerPx;
        ptr.mouseDown = out.mouseDown;
        ptr.scrollDelta = out.scrollDelta;
        ptr.drawLaserCursor = (out.activeMode == VrMenuMode::Floating);

        VrMenuUiCallbacks uiCbs{};
        uiCbs.onToggleFloatingRequested = [this, hmd = input.hmdWorldPose]() {
            state.toggleFloating(hmd);
            floatingPoseInitialized = false;
        };
        uiCbs.onCloseFloatingRequested = [this]() {
            state.setFloatingOpen(false, std::nullopt);
            floatingPoseInitialized = false;
        };

        ID3D11Texture2D* renderedTex =
            surface.renderFrame(ptr, dtSec, [&]() { presenter.draw(state, out.activeMode, uiCbs); });

        if (renderedTex) {
            const TextureSubmission sub{renderedTex, surface.width(), surface.height()};
            if (out.activeMode == VrMenuMode::Dashboard && dashboardHandles.main != kInvalidVROverlayHandle) {
                vrBackend.submitTexture(dashboardHandles.main, sub);
            } else if (out.activeMode == VrMenuMode::Floating && floatingHandle != kInvalidVROverlayHandle) {
                vrBackend.submitTexture(floatingHandle, sub);
            }
        }

        lastMode = out.activeMode;
    }

    capture::D3DDeviceContext& d3d;
    IVROverlayBackend& vrBackend;
    OverlayController& controller;

    ImGuiD3D11Surface surface;
    VrMenuPresenter presenter;
    VrMenuState state;

    DashboardOverlayHandles dashboardHandles{};
    VROverlayHandle floatingHandle = kInvalidVROverlayHandle;
    bool lastFloatingVisible = false;
    bool floatingPoseInitialized = false;
    VrMenuMode lastMode = VrMenuMode::Hidden;

    std::mutex stopMutex;
    std::condition_variable_any stopCv;
    std::jthread thread;
    std::atomic<bool> running{false};
};

VrMenuHost::VrMenuHost(capture::D3DDeviceContext& d3d, IVROverlayBackend& vrBackend, OverlayController& controller,
                       const IWindowEnumerator& windowEnumerator)
    : impl_(std::make_unique<Impl>(d3d, vrBackend, controller, windowEnumerator)) {}

VrMenuHost::~VrMenuHost() {
    stop();
}

bool VrMenuHost::start() {
    if (impl_->running.exchange(true)) {
        return true;
    }
    if (!impl_->surface.initialize()) {
        impl_->running.store(false);
        return false;
    }

    // 1. Register SteamVR Dashboard tab + programmatic thumbnail icon.
    impl_->dashboardHandles = impl_->vrBackend.createDashboardOverlay("uvr.menu.dashboard", "UVROverlay",
                                                                      impl_->surface.width(), impl_->surface.height());

    if (impl_->dashboardHandles.thumbnail != kInvalidVROverlayHandle && impl_->surface.thumbnailTexture()) {
        impl_->vrBackend.submitTexture(impl_->dashboardHandles.thumbnail, TextureSubmission{
                                                                              impl_->surface.thumbnailTexture(),
                                                                              impl_->surface.thumbnailSize(),
                                                                              impl_->surface.thumbnailSize(),
                                                                          });
    }

    // 2. Create floating in-game quick-toggle overlay (hidden by default).
    impl_->floatingHandle = impl_->vrBackend.createOverlay("uvr.menu.floating", "UVROverlay Floating Menu");
    if (impl_->floatingHandle != kInvalidVROverlayHandle) {
        OverlayRenderParams hiddenParams{};
        hiddenParams.visible = false;
        impl_->vrBackend.setOverlayParams(impl_->floatingHandle, hiddenParams);
    }

    impl_->thread = std::jthread([this](std::stop_token stoken) {
        constexpr auto kActiveInterval = std::chrono::milliseconds(16); // ~60 Hz while menu is open
        constexpr auto kIdleInterval = std::chrono::milliseconds(50);   // 20 Hz ToggleMenu check while closed (0 GPU)

        auto lastTick = std::chrono::steady_clock::now();
        std::unique_lock<std::mutex> lock(impl_->stopMutex);
        while (!stoken.stop_requested()) {
            const auto now = std::chrono::steady_clock::now();
            const float dt = std::chrono::duration<float>(now - lastTick).count();
            lastTick = now;

            lock.unlock();
            impl_->stepOnce(dt);
            const auto sleepFor = (impl_->lastMode == VrMenuMode::Hidden) ? kIdleInterval : kActiveInterval;
            lock.lock();
            impl_->stopCv.wait_for(lock, stoken, sleepFor, [] { return false; });
        }
    });

    return true;
}

void VrMenuHost::stop() {
    if (!impl_->running.exchange(false)) {
        return;
    }
    if (impl_->thread.joinable()) {
        impl_->thread.request_stop();
        impl_->stopCv.notify_all();
        impl_->thread.join();
    }

    impl_->controller.setInputSuppressed(false);

    if (impl_->floatingHandle != kInvalidVROverlayHandle) {
        impl_->vrBackend.destroyOverlay(impl_->floatingHandle);
        impl_->floatingHandle = kInvalidVROverlayHandle;
    }
    if (impl_->dashboardHandles.main != kInvalidVROverlayHandle) {
        impl_->vrBackend.destroyOverlay(impl_->dashboardHandles.main);
        impl_->dashboardHandles.main = kInvalidVROverlayHandle;
    }
    if (impl_->dashboardHandles.thumbnail != kInvalidVROverlayHandle) {
        impl_->vrBackend.destroyOverlay(impl_->dashboardHandles.thumbnail);
        impl_->dashboardHandles.thumbnail = kInvalidVROverlayHandle;
    }

    impl_->surface.shutdown();
}

} // namespace uvr::vrmenu
