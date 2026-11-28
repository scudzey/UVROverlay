#pragma once

#include "MathTypes.h"
#include "OverlayModel.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace uvr {

using VROverlayHandle = uint64_t;
constexpr VROverlayHandle kInvalidVROverlayHandle = 0;

enum class HandSide : uint8_t {
    Left = 0,
    Right = 1,
};

struct OverlayRenderParams {
    Pose pose{};
    TrackingAnchor anchor = TrackingAnchor::Hmd;
    float widthMeters = 1.0f;
    float alpha = 1.0f;
    float curvature = 0.0f;
    uint32_t sortOrder = 0;
    bool visible = true;
};

struct TextureSubmission {
    void* nativeTexture = nullptr;
    uint32_t width = 0;
    uint32_t height = 0;
};

struct ControllerActionState {
    bool poseValid = false;
    Pose worldPose{};
    bool grabHeld = false;
    bool cycleAnchorPressed = false;
    Vec2 adjustAxis{};
    bool adjustPressed = false;
    bool toggleMenuPressed = false;
};

struct DashboardOverlayHandles {
    VROverlayHandle main = kInvalidVROverlayHandle;
    VROverlayHandle thumbnail = kInvalidVROverlayHandle;
};

enum class OverlayPointerEventType : uint8_t {
    Move = 0,
    ButtonDown,
    ButtonUp,
    Scroll,
    Shown,
    Hidden,
};

struct OverlayPointerEvent {
    OverlayPointerEventType type = OverlayPointerEventType::Move;
    Vec2 posPx{};       // Top-left origin pixel coordinates for Move/Button events
    int button = 0;     // 0 = primary/left button
    Vec2 scrollDelta{}; // Horizontal / vertical scroll delta
};

struct RaycastHit {
    Vec2 uv{}; // Normalized overlay coordinates (u in [0,1] left->right, v in [0,1] bottom->top)
    float distanceMeters = 0.0f;
};

// Pure abstract VR overlay backend boundary. Zero OpenVR/OpenXR/Win32 headers.
class IVROverlayBackend {
public:
    virtual ~IVROverlayBackend() = default;

    virtual bool initialize(std::string& outError) = 0;
    virtual void shutdown() = 0;
    virtual bool isInitialized() const = 0;

    // Returns the DXGI adapter index driving the HMD, or -1 if unspecified.
    virtual int32_t getRecommendedAdapterIndex() const = 0;

    virtual VROverlayHandle createOverlay(std::string_view key, std::string_view name) = 0;
    virtual DashboardOverlayHandles createDashboardOverlay(
        std::string_view key,
        std::string_view friendlyName,
        uint32_t widthPx,
        uint32_t heightPx) = 0;
    virtual void destroyOverlay(VROverlayHandle handle) = 0;
    virtual void setOverlayParams(VROverlayHandle handle, const OverlayRenderParams& params) = 0;
    virtual void submitTexture(VROverlayHandle handle, const TextureSubmission& texture) = 0;

    virtual bool isDashboardVisible() const = 0;
    virtual std::vector<OverlayPointerEvent> pollOverlayEvents(
        VROverlayHandle handle,
        uint32_t surfaceHeightPx) = 0;
    virtual std::optional<RaycastHit> raycastOverlay(
        VROverlayHandle handle,
        const Pose& rayOriginPose) = 0;

    virtual std::optional<Pose> getOverlayWorldPose(VROverlayHandle handle) = 0;
    virtual std::optional<Pose> getAnchorWorldPose(TrackingAnchor anchor) = 0;

    virtual void pollInput(ControllerActionState& outLeft, ControllerActionState& outRight) = 0;
    virtual void triggerHaptic(HandSide hand, float durationSec, float frequencyHz, float amplitude) = 0;
};

} // namespace uvr
