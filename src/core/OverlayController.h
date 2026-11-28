#pragma once

#include "ICaptureBackend.h"
#include "IVROverlayBackend.h"
#include "InteractionController.h"
#include "OverlayModel.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace uvr {

using StateChangedCallback = std::function<void(OverlayId)>;

// Thread-safe domain orchestrator for UVROverlay.
// Owns overlay models, VR polling loop, and capture-to-VR texture routing.
class OverlayController {
public:
    OverlayController(IVROverlayBackend& vrBackend, ICaptureBackend& captureBackend);
    ~OverlayController();

    OverlayController(const OverlayController&) = delete;
    OverlayController& operator=(const OverlayController&) = delete;

    void start(std::chrono::milliseconds pollInterval = std::chrono::milliseconds(11));
    void stop();

    // Deterministic single-step tick for testing or external loop driving.
    void stepInteractionOnce();

    OverlayId addWindowOverlay(const WindowInfo& window);
    bool removeOverlay(OverlayId id);
    void removeAllOverlays();

    bool setPose(OverlayId id, const Pose& pose);
    bool setPosition(OverlayId id, const Vec3& position);
    bool setEulerDegrees(OverlayId id, const EulerDegrees& euler);
    bool setTrackingAnchor(OverlayId id, TrackingAnchor anchor);
    bool setWidthMeters(OverlayId id, float widthMeters);
    bool setAlpha(OverlayId id, float alpha);
    bool setCurvature(OverlayId id, float curvature);
    bool setRefreshRateFps(OverlayId id, int fps);
    bool setMoveLocked(OverlayId id, bool locked);
    bool setVisible(OverlayId id, bool visible);
    bool recenterOverlay(OverlayId id, float distanceMeters = 1.25f);

    // Suppresses world-space overlay grabbing while the user interacts with a floating VR menu.
    void setInputSuppressed(bool suppressed);
    bool isInputSuppressed() const;

    // Monotonic counter incremented on every overlay list or property change.
    uint64_t stateVersion() const;

    std::vector<OverlayState> getOverlaySnapshots() const;
    std::optional<OverlayState> getOverlaySnapshot(OverlayId id) const;

    void setStateChangedCallback(StateChangedCallback callback);

private:
    struct OverlayEntry {
        OverlayState state{};
        VROverlayHandle vrHandle = kInvalidVROverlayHandle;
    };

    OverlayEntry* findEntryLocked(OverlayId id);
    const OverlayEntry* findEntryLocked(OverlayId id) const;
    void pushParamsLocked(const OverlayEntry& entry);
    void handleCapturedFrame(WindowHandle window, const CapturedFrame& frame);
    void handleWindowClosed(WindowHandle window);
    void notifyStateChanged(OverlayId id);

    IVROverlayBackend& vrBackend_;
    ICaptureBackend& captureBackend_;
    InteractionController interaction_;

    mutable std::mutex mutex_;
    std::vector<OverlayEntry> entries_;
    OverlayId nextId_ = 1;
    StateChangedCallback onStateChanged_;

    std::mutex stopMutex_;
    std::condition_variable_any stopCv_;
    std::jthread pollThread_;
    std::atomic<bool> running_{false};
    std::atomic<bool> inputSuppressed_{false};
    std::atomic<uint64_t> stateVersion_{0};
};

} // namespace uvr
