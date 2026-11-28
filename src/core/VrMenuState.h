#pragma once

#include "IVROverlayBackend.h"
#include "MathTypes.h"
#include "OverlayModel.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace uvr {

enum class VrMenuMode : uint8_t {
    Hidden = 0,
    Dashboard,
    Floating,
};

struct VrMenuFrameInput {
    bool dashboardVisible = false;
    std::vector<OverlayPointerEvent> dashboardEvents;
    ControllerActionState leftHand{};
    ControllerActionState rightHand{};
    std::optional<Pose> hmdWorldPose;
    std::optional<RaycastHit> leftFloatingHit;
    std::optional<RaycastHit> rightFloatingHit;
    uint64_t controllerStateVersion = 0;
};

struct VrMenuFrameOutput {
    VrMenuMode activeMode = VrMenuMode::Hidden;
    bool shouldRender = false;
    bool suppressWorldInteraction = false;
    bool floatingOverlayVisible = false;
    Pose floatingOverlayPose{};

    bool pointerActive = false;
    Vec2 pointerPx{};
    bool mouseDown = false;
    Vec2 scrollDelta{};
    std::optional<HandSide> hoverHapticHand;
};

// Pure C++20 state machine for the In-VR menu (Dashboard + Floating quick-toggle).
// Headless unit-testable with zero ImGui, D3D11, or OpenVR dependencies.
class VrMenuState {
public:
    static constexpr uint32_t kDefaultWidthPx = 1280;
    static constexpr uint32_t kDefaultHeightPx = 800;
    static constexpr float kFloatingSpawnDistanceMeters = 0.90f;
    static constexpr float kClickLockRadiusPx = 14.0f;

    explicit VrMenuState(uint32_t widthPx = kDefaultWidthPx, uint32_t heightPx = kDefaultHeightPx);

    VrMenuFrameOutput step(const VrMenuFrameInput& input);

    void toggleFloating(const std::optional<Pose>& hmdWorldPose);
    void setFloatingOpen(bool open, const std::optional<Pose>& hmdWorldPose);
    bool isFloatingOpen() const { return floatingOpen_; }
    bool isDashboardTabOpen() const { return dashboardTabOpen_; }
    Pose floatingPose() const { return floatingPose_; }

    OverlayId selectedOverlayId() const { return selectedOverlayId_; }
    void setSelectedOverlayId(OverlayId id);

    bool isWindowPickerOpen() const { return windowPickerOpen_; }
    void setWindowPickerOpen(bool open);

    void markDirty() { dirty_ = true; }
    uint32_t widthPx() const { return widthPx_; }
    uint32_t heightPx() const { return heightPx_; }

private:
    uint32_t widthPx_ = kDefaultWidthPx;
    uint32_t heightPx_ = kDefaultHeightPx;

    bool dashboardTabOpen_ = false;
    bool floatingOpen_ = false;
    Pose floatingPose_{Vec3{0.0f, 1.4f, -0.9f}, Quat{}};

    OverlayId selectedOverlayId_ = kInvalidOverlayId;
    bool windowPickerOpen_ = false;

    bool prevLeftToggle_ = false;
    bool prevRightToggle_ = false;
    bool prevFloatingHover_ = false;
    bool mouseDown_ = false;
    bool clickLocked_ = false;
    Vec2 pressAnchorPx_{};
    Vec2 pointerPx_{};
    bool pointerActive_ = false;

    Vec2 applyPointerSmoothing(const Vec2& rawPx, bool firstHover);
    Vec2 applyClickStability(const Vec2& smoothedPx, bool newMouseDown);

    uint64_t lastStateVersion_ = 0;
    bool dirty_ = true;
};

} // namespace uvr
