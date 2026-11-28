#pragma once

#include "IVROverlayBackend.h"

#include <filesystem>
#include <memory>
#include <string>

namespace uvr::openvr {

// OpenVR 2.x (IVROverlay_028 + IVRInput) implementation of IVROverlayBackend.
// Uses PIMPL so <openvr.h> never leaks to callers or the composition root.
class OpenVRBackend final : public IVROverlayBackend {
public:
    explicit OpenVRBackend(std::filesystem::path actionManifestPath = "assets/input/actions.json");
    ~OpenVRBackend() override;

    OpenVRBackend(const OpenVRBackend&) = delete;
    OpenVRBackend& operator=(const OpenVRBackend&) = delete;

    bool initialize(std::string& outError) override;
    void shutdown() override;
    bool isInitialized() const override;

    int32_t getRecommendedAdapterIndex() const override;

    VROverlayHandle createOverlay(std::string_view key, std::string_view name) override;
    DashboardOverlayHandles createDashboardOverlay(
        std::string_view key,
        std::string_view friendlyName,
        uint32_t widthPx,
        uint32_t heightPx) override;
    void destroyOverlay(VROverlayHandle handle) override;
    void setOverlayParams(VROverlayHandle handle, const OverlayRenderParams& params) override;
    void submitTexture(VROverlayHandle handle, const TextureSubmission& texture) override;

    bool isDashboardVisible() const override;
    std::vector<OverlayPointerEvent> pollOverlayEvents(
        VROverlayHandle handle,
        uint32_t surfaceHeightPx) override;
    std::optional<RaycastHit> raycastOverlay(
        VROverlayHandle handle,
        const Pose& rayOriginPose) override;

    std::optional<Pose> getOverlayWorldPose(VROverlayHandle handle) override;
    std::optional<Pose> getAnchorWorldPose(TrackingAnchor anchor) override;

    void pollInput(ControllerActionState& outLeft, ControllerActionState& outRight) override;
    void triggerHaptic(HandSide hand, float durationSec, float frequencyHz, float amplitude) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace uvr::openvr
