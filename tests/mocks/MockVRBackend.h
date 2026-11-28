#pragma once

#include "IVROverlayBackend.h"

#include <map>
#include <mutex>
#include <vector>

namespace uvr::test {

class MockVRBackend final : public IVROverlayBackend {
public:
    bool initialize(std::string& /*outError*/) override {
        initialized_ = true;
        return true;
    }

    void shutdown() override { initialized_ = false; }

    bool isInitialized() const override { return initialized_; }

    int32_t getRecommendedAdapterIndex() const override { return adapterIndex_; }

    VROverlayHandle createOverlay(std::string_view key, std::string_view name) override {
        std::scoped_lock lock(mutex_);
        const VROverlayHandle h = nextHandle_++;
        createdKeys_[h] = std::string(key);
        createdNames_[h] = std::string(name);
        return h;
    }

    DashboardOverlayHandles createDashboardOverlay(std::string_view key, std::string_view friendlyName,
                                                   uint32_t /*widthPx*/, uint32_t /*heightPx*/) override {
        std::scoped_lock lock(mutex_);
        const VROverlayHandle mainH = nextHandle_++;
        const VROverlayHandle thumbH = nextHandle_++;
        createdKeys_[mainH] = std::string(key);
        createdNames_[mainH] = std::string(friendlyName);
        return DashboardOverlayHandles{mainH, thumbH};
    }

    bool isDashboardVisible() const override {
        std::scoped_lock lock(mutex_);
        return dashboardVisible_;
    }

    std::vector<OverlayPointerEvent> pollOverlayEvents(VROverlayHandle /*handle*/,
                                                       uint32_t /*surfaceHeightPx*/) override {
        std::scoped_lock lock(mutex_);
        auto events = std::move(queuedEvents_);
        queuedEvents_.clear();
        return events;
    }

    std::optional<RaycastHit> raycastOverlay(VROverlayHandle handle, const Pose& /*rayOriginPose*/) override {
        std::scoped_lock lock(mutex_);
        if (auto it = raycastHits_.find(handle); it != raycastHits_.end()) {
            return it->second;
        }
        return std::nullopt;
    }

    void destroyOverlay(VROverlayHandle handle) override {
        std::scoped_lock lock(mutex_);
        destroyedHandles_.push_back(handle);
        params_.erase(handle);
        worldPoses_.erase(handle);
    }

    void setOverlayParams(VROverlayHandle handle, const OverlayRenderParams& params) override {
        std::scoped_lock lock(mutex_);
        params_[handle] = params;
        // Maintain simulated world pose for World/anchored overlays in tests.
        if (params.anchor == TrackingAnchor::World) {
            worldPoses_[handle] = params.pose;
        } else if (auto it = anchorWorldPoses_.find(params.anchor); it != anchorWorldPoses_.end()) {
            worldPoses_[handle] = composePose(it->second, params.pose);
        } else {
            worldPoses_[handle] = params.pose;
        }
    }

    void submitTexture(VROverlayHandle handle, const TextureSubmission& texture) override {
        std::scoped_lock lock(mutex_);
        lastTextures_[handle] = texture;
        ++textureSubmitCount_;
    }

    std::optional<Pose> getOverlayWorldPose(VROverlayHandle handle) override {
        std::scoped_lock lock(mutex_);
        if (auto it = worldPoses_.find(handle); it != worldPoses_.end()) {
            return it->second;
        }
        return std::nullopt;
    }

    std::optional<Pose> getAnchorWorldPose(TrackingAnchor anchor) override {
        std::scoped_lock lock(mutex_);
        if (anchor == TrackingAnchor::World) {
            return Pose{};
        }
        if (auto it = anchorWorldPoses_.find(anchor); it != anchorWorldPoses_.end()) {
            return it->second;
        }
        return Pose{};
    }

    void pollInput(ControllerActionState& outLeft, ControllerActionState& outRight) override {
        std::scoped_lock lock(mutex_);
        ++pollInputCount_;
        outLeft = leftInput_;
        outRight = rightInput_;
    }

    void triggerHaptic(HandSide hand, float durationSec, float frequencyHz, float amplitude) override {
        std::scoped_lock lock(mutex_);
        haptics_.push_back({hand, durationSec, frequencyHz, amplitude});
    }

    struct RecordedHaptic {
        HandSide hand;
        float durationSec;
        float frequencyHz;
        float amplitude;
    };

    mutable std::mutex mutex_;
    bool initialized_ = true;
    int32_t adapterIndex_ = 0;
    VROverlayHandle nextHandle_ = 100;
    ControllerActionState leftInput_{};
    ControllerActionState rightInput_{};
    std::map<TrackingAnchor, Pose> anchorWorldPoses_;
    std::map<VROverlayHandle, std::string> createdKeys_;
    std::map<VROverlayHandle, std::string> createdNames_;
    std::map<VROverlayHandle, OverlayRenderParams> params_;
    std::map<VROverlayHandle, Pose> worldPoses_;
    std::map<VROverlayHandle, TextureSubmission> lastTextures_;
    std::vector<VROverlayHandle> destroyedHandles_;
    std::vector<RecordedHaptic> haptics_;
    int textureSubmitCount_ = 0;
    int pollInputCount_ = 0;
    bool dashboardVisible_ = false;
    std::vector<OverlayPointerEvent> queuedEvents_;
    std::map<VROverlayHandle, RaycastHit> raycastHits_;
};

} // namespace uvr::test
