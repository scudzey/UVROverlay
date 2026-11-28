#include "OverlayController.h"

#include <algorithm>
#include <string>

namespace uvr {

OverlayController::OverlayController(IVROverlayBackend& vrBackend, ICaptureBackend& captureBackend)
    : vrBackend_(vrBackend), captureBackend_(captureBackend) {}

OverlayController::~OverlayController() {
    stop();
    removeAllOverlays();
}

void OverlayController::start(std::chrono::milliseconds pollInterval) {
    if (running_.exchange(true)) {
        return;
    }
    pollThread_ = std::jthread([this, pollInterval](std::stop_token stoken) {
        constexpr auto kIdlePollInterval = std::chrono::milliseconds(100);
        std::unique_lock<std::mutex> lock(stopMutex_);
        while (!stoken.stop_requested()) {
            lock.unlock();
            stepInteractionOnce();
            bool hasVisibleOverlay = false;
            {
                std::scoped_lock stateLock(mutex_);
                hasVisibleOverlay = std::any_of(entries_.begin(), entries_.end(), [](const OverlayEntry& e) {
                    return e.state.visible && e.vrHandle != kInvalidVROverlayHandle;
                });
            }
            lock.lock();
            const auto sleepDuration = hasVisibleOverlay ? pollInterval : kIdlePollInterval;
            stopCv_.wait_for(lock, stoken, sleepDuration, [] { return false; });
        }
    });
}

void OverlayController::stop() {
    if (!running_.exchange(false)) {
        return;
    }
    if (pollThread_.joinable()) {
        pollThread_.request_stop();
        stopCv_.notify_all();
        pollThread_.join();
    }
}

void OverlayController::stepInteractionOnce() {
    if (!vrBackend_.isInitialized() || inputSuppressed_.load()) {
        return;
    }

    // Snapshot visible overlays first; skip SteamVR IVRInput polling completely when idle.
    std::vector<OverlayInteractionTarget> targets;
    {
        std::scoped_lock lock(mutex_);
        targets.reserve(entries_.size());
        for (const auto& entry : entries_) {
            if (!entry.state.visible || entry.vrHandle == kInvalidVROverlayHandle) {
                continue;
            }
            if (const auto worldPose = vrBackend_.getOverlayWorldPose(entry.vrHandle)) {
                targets.push_back(OverlayInteractionTarget{entry.state.id, entry.state, *worldPose});
            }
        }
    }

    if (targets.empty()) {
        return;
    }

    ControllerActionState leftHand{};
    ControllerActionState rightHand{};
    vrBackend_.pollInput(leftHand, rightHand);

    const auto result = interaction_.update(
        leftHand,
        rightHand,
        targets,
        [this](TrackingAnchor anchor) { return vrBackend_.getAnchorWorldPose(anchor); });

    for (const auto& haptic : result.haptics) {
        vrBackend_.triggerHaptic(haptic.hand, haptic.durationSec, haptic.frequencyHz, haptic.amplitude);
    }

    std::vector<OverlayId> changedIds;
    {
        std::scoped_lock lock(mutex_);
        for (const auto& m : result.mutations) {
            auto* entry = findEntryLocked(m.id);
            if (!entry) {
                continue;
            }
            if (m.newAnchor.has_value()) {
                entry->state.anchor = *m.newAnchor;
            }
            if (m.newPose.has_value()) {
                entry->state.pose = *m.newPose;
                entry->state.pose.orientation = normalize(entry->state.pose.orientation);
            }
            if (m.newWidthMeters.has_value()) {
                entry->state.widthMeters = clampWidthMeters(*m.newWidthMeters);
            }
            if (m.newAlpha.has_value()) {
                entry->state.alpha = clampAlpha(*m.newAlpha);
            }
            pushParamsLocked(*entry);
            changedIds.push_back(entry->state.id);
        }
    }

    for (OverlayId id : changedIds) {
        notifyStateChanged(id);
    }
}

OverlayId OverlayController::addWindowOverlay(const WindowInfo& window) {
    if (window.handle == kInvalidWindowHandle) {
        return kInvalidOverlayId;
    }

    OverlayId assignedId = kInvalidOverlayId;
    VROverlayHandle vrHandle = kInvalidVROverlayHandle;
    int initialFps = 60;

    // Query HMD pose outside mutex so newly added overlays spawn comfortably in World space
    // slightly to the right and behind the floating VR menu — never blocking the user's face/controls.
    const auto hmdWorld = vrBackend_.getAnchorWorldPose(TrackingAnchor::Hmd);

    {
        std::scoped_lock lock(mutex_);
        assignedId = nextId_++;
        const std::string key = "uvr.overlay." + std::to_string(assignedId);
        const std::string name = "UVROverlay #" + std::to_string(assignedId);

        vrHandle = vrBackend_.createOverlay(key, name);
        if (vrHandle == kInvalidVROverlayHandle) {
            return kInvalidOverlayId;
        }

        const size_t existingCount = entries_.size();
        OverlayEntry entry;
        entry.vrHandle = vrHandle;
        entry.state.id = assignedId;
        entry.state.windowHandle = window.handle;
        entry.state.title = window.title;
        entry.state.executableName = window.executableName;
        entry.state.anchor = TrackingAnchor::World;
        entry.state.widthMeters = defaultSpawnWidthMeters(entry.state.anchor);
        if (hmdWorld.has_value()) {
            // Spawn at 1.65 m ahead and offset right (+0.65 m, fanning slightly for additional windows)
            // so both the SteamVR Dashboard and the Floating Menu stay completely unobstructed.
            const float lateralOffset = 0.65f + static_cast<float>(existingCount % 3) * 0.25f;
            const float verticalOffset = 0.05f - static_cast<float>(existingCount / 3) * 0.15f;
            entry.state.pose = computePanelPoseInFrontOfViewer(*hmdWorld, 1.65f, lateralOffset, verticalOffset);
        } else {
            entry.state.pose = defaultSpawnPose(entry.state.anchor);
        }
        entry.state.alpha = 1.0f;
        entry.state.curvature = 0.0f;
        entry.state.refreshRateFps = 60;
        entry.state.visible = true;
        entry.state.moveLocked = false;
        initialFps = entry.state.refreshRateFps;

        pushParamsLocked(entry);
        entries_.push_back(std::move(entry));
    }

    const bool captureStarted = captureBackend_.startCapture(
        window.handle,
        initialFps,
        [this](WindowHandle h, const CapturedFrame& frame) { handleCapturedFrame(h, frame); },
        [this](WindowHandle h) { handleWindowClosed(h); });

    if (!captureStarted) {
        removeOverlay(assignedId);
        return kInvalidOverlayId;
    }

    // Wake polling thread promptly if it was in low-power idle backoff.
    stopCv_.notify_all();
    notifyStateChanged(assignedId);
    return assignedId;
}

bool OverlayController::removeOverlay(OverlayId id) {
    WindowHandle windowToStop = kInvalidWindowHandle;
    VROverlayHandle vrToDestroy = kInvalidVROverlayHandle;
    bool shouldStopWindowCapture = false;

    {
        std::scoped_lock lock(mutex_);
        auto it = std::find_if(entries_.begin(), entries_.end(), [id](const OverlayEntry& e) {
            return e.state.id == id;
        });
        if (it == entries_.end()) {
            return false;
        }
        windowToStop = it->state.windowHandle;
        vrToDestroy = it->vrHandle;
        entries_.erase(it);

        // Only stop capture if no other overlay is capturing the same HWND.
        shouldStopWindowCapture = std::none_of(
            entries_.begin(),
            entries_.end(),
            [windowToStop](const OverlayEntry& e) { return e.state.windowHandle == windowToStop; });
    }

    if (shouldStopWindowCapture && windowToStop != kInvalidWindowHandle) {
        captureBackend_.stopCapture(windowToStop);
    }
    if (vrToDestroy != kInvalidVROverlayHandle) {
        vrBackend_.destroyOverlay(vrToDestroy);
    }

    notifyStateChanged(id);
    return true;
}

void OverlayController::removeAllOverlays() {
    std::vector<VROverlayHandle> handles;
    {
        std::scoped_lock lock(mutex_);
        handles.reserve(entries_.size());
        for (const auto& entry : entries_) {
            if (entry.vrHandle != kInvalidVROverlayHandle) {
                handles.push_back(entry.vrHandle);
            }
        }
        entries_.clear();
    }

    captureBackend_.stopAll();
    for (VROverlayHandle h : handles) {
        vrBackend_.destroyOverlay(h);
    }
}

bool OverlayController::setPose(OverlayId id, const Pose& pose) {
    {
        std::scoped_lock lock(mutex_);
        auto* entry = findEntryLocked(id);
        if (!entry || entry->state.moveLocked) {
            return false;
        }
        entry->state.pose = pose;
        entry->state.pose.orientation = normalize(entry->state.pose.orientation);
        pushParamsLocked(*entry);
    }
    notifyStateChanged(id);
    return true;
}

bool OverlayController::setPosition(OverlayId id, const Vec3& position) {
    {
        std::scoped_lock lock(mutex_);
        auto* entry = findEntryLocked(id);
        if (!entry || entry->state.moveLocked) {
            return false;
        }
        entry->state.pose.position = position;
        pushParamsLocked(*entry);
    }
    notifyStateChanged(id);
    return true;
}

bool OverlayController::setEulerDegrees(OverlayId id, const EulerDegrees& euler) {
    {
        std::scoped_lock lock(mutex_);
        auto* entry = findEntryLocked(id);
        if (!entry || entry->state.moveLocked) {
            return false;
        }
        entry->state.pose.orientation = eulerDegreesToQuat(euler);
        pushParamsLocked(*entry);
    }
    notifyStateChanged(id);
    return true;
}

bool OverlayController::setTrackingAnchor(OverlayId id, TrackingAnchor anchor) {
    VROverlayHandle handle = kInvalidVROverlayHandle;
    {
        std::scoped_lock lock(mutex_);
        auto* entry = findEntryLocked(id);
        if (!entry) {
            return false;
        }
        handle = entry->vrHandle;
    }

    std::optional<Pose> preservedWorldPose;
    if (anchor == TrackingAnchor::World && handle != kInvalidVROverlayHandle) {
        preservedWorldPose = vrBackend_.getOverlayWorldPose(handle);
    }

    {
        std::scoped_lock lock(mutex_);
        auto* entry = findEntryLocked(id);
        if (!entry) {
            return false;
        }
        entry->state.anchor = anchor;
        if (anchor == TrackingAnchor::World && preservedWorldPose.has_value()) {
            entry->state.pose = *preservedWorldPose;
        } else {
            entry->state.pose = defaultSpawnPose(anchor);
            entry->state.widthMeters = defaultSpawnWidthMeters(anchor);
        }
        pushParamsLocked(*entry);
    }
    notifyStateChanged(id);
    return true;
}

bool OverlayController::setWidthMeters(OverlayId id, float widthMeters) {
    {
        std::scoped_lock lock(mutex_);
        auto* entry = findEntryLocked(id);
        if (!entry) {
            return false;
        }
        entry->state.widthMeters = clampWidthMeters(widthMeters);
        pushParamsLocked(*entry);
    }
    notifyStateChanged(id);
    return true;
}

bool OverlayController::setAlpha(OverlayId id, float alpha) {
    {
        std::scoped_lock lock(mutex_);
        auto* entry = findEntryLocked(id);
        if (!entry) {
            return false;
        }
        entry->state.alpha = clampAlpha(alpha);
        pushParamsLocked(*entry);
    }
    notifyStateChanged(id);
    return true;
}

bool OverlayController::setCurvature(OverlayId id, float curvature) {
    {
        std::scoped_lock lock(mutex_);
        auto* entry = findEntryLocked(id);
        if (!entry) {
            return false;
        }
        entry->state.curvature = clampCurvature(curvature);
        pushParamsLocked(*entry);
    }
    notifyStateChanged(id);
    return true;
}

bool OverlayController::setRefreshRateFps(OverlayId id, int fps) {
    WindowHandle window = kInvalidWindowHandle;
    int normalized = normalizeRefreshRateFps(fps);
    {
        std::scoped_lock lock(mutex_);
        auto* entry = findEntryLocked(id);
        if (!entry) {
            return false;
        }
        entry->state.refreshRateFps = normalized;
        window = entry->state.windowHandle;
    }
    if (window != kInvalidWindowHandle) {
        captureBackend_.setTargetFps(window, normalized);
    }
    notifyStateChanged(id);
    return true;
}

bool OverlayController::setMoveLocked(OverlayId id, bool locked) {
    {
        std::scoped_lock lock(mutex_);
        auto* entry = findEntryLocked(id);
        if (!entry) {
            return false;
        }
        entry->state.moveLocked = locked;
    }
    notifyStateChanged(id);
    return true;
}

bool OverlayController::setVisible(OverlayId id, bool visible) {
    {
        std::scoped_lock lock(mutex_);
        auto* entry = findEntryLocked(id);
        if (!entry) {
            return false;
        }
        entry->state.visible = visible;
        pushParamsLocked(*entry);
    }
    if (visible) {
        stopCv_.notify_all();
    }
    notifyStateChanged(id);
    return true;
}

bool OverlayController::recenterOverlay(OverlayId id, float distanceMeters) {
    TrackingAnchor anchor = TrackingAnchor::Hmd;
    {
        std::scoped_lock lock(mutex_);
        const auto* entry = findEntryLocked(id);
        if (!entry) {
            return false;
        }
        anchor = entry->state.anchor;
    }

    Pose targetPose = defaultSpawnPose(anchor);
    if (anchor == TrackingAnchor::World) {
        if (const auto hmdWorld = vrBackend_.getAnchorWorldPose(TrackingAnchor::Hmd)) {
            targetPose = computePanelPoseInFrontOfViewer(*hmdWorld, distanceMeters);
        }
    }

    {
        std::scoped_lock lock(mutex_);
        auto* entry = findEntryLocked(id);
        if (!entry) {
            return false;
        }
        entry->state.pose = targetPose;
        pushParamsLocked(*entry);
    }
    notifyStateChanged(id);
    return true;
}

void OverlayController::setInputSuppressed(bool suppressed) {
    inputSuppressed_.store(suppressed);
    if (suppressed) {
        interaction_.reset();
    }
}

bool OverlayController::isInputSuppressed() const {
    return inputSuppressed_.load();
}

uint64_t OverlayController::stateVersion() const {
    return stateVersion_.load();
}

std::vector<OverlayState> OverlayController::getOverlaySnapshots() const {
    std::scoped_lock lock(mutex_);
    std::vector<OverlayState> out;
    out.reserve(entries_.size());
    for (const auto& entry : entries_) {
        out.push_back(entry.state);
    }
    return out;
}

std::optional<OverlayState> OverlayController::getOverlaySnapshot(OverlayId id) const {
    std::scoped_lock lock(mutex_);
    if (const auto* entry = findEntryLocked(id)) {
        return entry->state;
    }
    return std::nullopt;
}

void OverlayController::setStateChangedCallback(StateChangedCallback callback) {
    std::scoped_lock lock(mutex_);
    onStateChanged_ = std::move(callback);
}

OverlayController::OverlayEntry* OverlayController::findEntryLocked(OverlayId id) {
    for (auto& entry : entries_) {
        if (entry.state.id == id) {
            return &entry;
        }
    }
    return nullptr;
}

const OverlayController::OverlayEntry* OverlayController::findEntryLocked(OverlayId id) const {
    for (const auto& entry : entries_) {
        if (entry.state.id == id) {
            return &entry;
        }
    }
    return nullptr;
}

void OverlayController::pushParamsLocked(const OverlayEntry& entry) {
    if (entry.vrHandle == kInvalidVROverlayHandle) {
        return;
    }
    OverlayRenderParams params;
    params.pose = entry.state.pose;
    params.anchor = entry.state.anchor;
    params.widthMeters = entry.state.widthMeters;
    params.alpha = entry.state.alpha;
    params.curvature = entry.state.curvature;
    params.visible = entry.state.visible;
    vrBackend_.setOverlayParams(entry.vrHandle, params);
}

void OverlayController::handleCapturedFrame(WindowHandle window, const CapturedFrame& frame) {
    if (!frame.nativeTexture || frame.width == 0 || frame.height == 0) {
        return;
    }

    std::vector<VROverlayHandle> targets;
    const float aspect = static_cast<float>(frame.width) / static_cast<float>(frame.height);
    {
        std::scoped_lock lock(mutex_);
        for (auto& entry : entries_) {
            if (entry.state.windowHandle == window && entry.vrHandle != kInvalidVROverlayHandle) {
                entry.state.aspectRatio = aspect;
                targets.push_back(entry.vrHandle);
            }
        }
    }

    TextureSubmission submission{frame.nativeTexture, frame.width, frame.height};
    for (VROverlayHandle h : targets) {
        vrBackend_.submitTexture(h, submission);
    }
}

void OverlayController::handleWindowClosed(WindowHandle window) {
    std::vector<OverlayId> idsToRemove;
    {
        std::scoped_lock lock(mutex_);
        for (const auto& entry : entries_) {
            if (entry.state.windowHandle == window) {
                idsToRemove.push_back(entry.state.id);
            }
        }
    }
    for (OverlayId id : idsToRemove) {
        removeOverlay(id);
    }
}

void OverlayController::notifyStateChanged(OverlayId id) {
    stateVersion_.fetch_add(1);
    StateChangedCallback cb;
    {
        std::scoped_lock lock(mutex_);
        cb = onStateChanged_;
    }
    if (cb) {
        cb(id);
    }
}

} // namespace uvr
