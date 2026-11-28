#pragma once

#include "MathTypes.h"
#include "OverlayModel.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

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
    virtual void destroyOverlay(VROverlayHandle handle) = 0;
    virtual void setOverlayParams(VROverlayHandle handle, const OverlayRenderParams& params) = 0;
    virtual void submitTexture(VROverlayHandle handle, const TextureSubmission& texture) = 0;

    virtual std::optional<Pose> getOverlayWorldPose(VROverlayHandle handle) = 0;
    virtual std::optional<Pose> getAnchorWorldPose(TrackingAnchor anchor) = 0;

    virtual void pollInput(ControllerActionState& outLeft, ControllerActionState& outRight) = 0;
    virtual void triggerHaptic(HandSide hand, float durationSec, float frequencyHz, float amplitude) = 0;
};

} // namespace uvr
