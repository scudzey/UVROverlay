#include "VrMenuState.h"

#include <algorithm>
#include <cmath>

namespace uvr {

VrMenuState::VrMenuState(uint32_t widthPx, uint32_t heightPx)
    : widthPx_(std::max(widthPx, 1u)), heightPx_(std::max(heightPx, 1u)) {}

void VrMenuState::toggleFloating(const std::optional<Pose>& hmdWorldPose) {
    setFloatingOpen(!floatingOpen_, hmdWorldPose);
}

void VrMenuState::setFloatingOpen(bool open, const std::optional<Pose>& hmdWorldPose) {
    if (floatingOpen_ == open) {
        return;
    }
    floatingOpen_ = open;
    if (floatingOpen_) {
        if (hmdWorldPose.has_value()) {
            floatingPose_ = computePanelPoseInFrontOfViewer(*hmdWorldPose, kFloatingSpawnDistanceMeters);
        }
        dirty_ = true;
    } else {
        prevFloatingHover_ = false;
        mouseDown_ = false;
        clickLocked_ = false;
        pointerActive_ = false;
    }
}

void VrMenuState::setSelectedOverlayId(OverlayId id) {
    if (selectedOverlayId_ != id) {
        selectedOverlayId_ = id;
        dirty_ = true;
    }
}

void VrMenuState::setWindowPickerOpen(bool open) {
    if (windowPickerOpen_ != open) {
        windowPickerOpen_ = open;
        dirty_ = true;
    }
}

Vec2 VrMenuState::applyPointerSmoothing(const Vec2& rawPx, bool firstHover) {
    if (firstHover || !pointerActive_) {
        return rawPx;
    }
    const float dx = rawPx.x - pointerPx_.x;
    const float dy = rawPx.y - pointerPx_.y;
    const float dist = std::hypot(dx, dy);

    // Adaptive smoothing: strongly dampens small hand tremor (<35px), tracks brisk sweeps smoothly.
    const float alpha = (dist < 35.0f) ? 0.25f : 0.70f;
    return Vec2{
        pointerPx_.x + dx * alpha,
        pointerPx_.y + dy * alpha,
    };
}

Vec2 VrMenuState::applyClickStability(const Vec2& smoothedPx, bool newMouseDown) {
    if (newMouseDown && !mouseDown_) {
        // Trigger/button just pressed: anchor pointer to prevent micro-tremor slipping off buttons.
        pressAnchorPx_ = smoothedPx;
        clickLocked_ = true;
        return pressAnchorPx_;
    }
    if (!newMouseDown) {
        clickLocked_ = false;
        return smoothedPx;
    }
    if (clickLocked_) {
        const float drift = std::hypot(smoothedPx.x - pressAnchorPx_.x, smoothedPx.y - pressAnchorPx_.y);
        if (drift <= kClickLockRadiusPx) {
            return pressAnchorPx_;
        }
        // User intentionally dragged past click deadzone (e.g., slider drag).
        clickLocked_ = false;
    }
    return smoothedPx;
}

VrMenuFrameOutput VrMenuState::step(const VrMenuFrameInput& input) {
    VrMenuFrameOutput out;

    // 1. Track Dashboard tab visibility events & pointer events from SteamVR Dashboard.
    bool hadDashboardInput = false;
    for (const auto& ev : input.dashboardEvents) {
        switch (ev.type) {
        case OverlayPointerEventType::Shown:
            if (!dashboardTabOpen_) {
                dashboardTabOpen_ = true;
                dirty_ = true;
            }
            break;
        case OverlayPointerEventType::Hidden:
            if (dashboardTabOpen_) {
                dashboardTabOpen_ = false;
                mouseDown_ = false;
                clickLocked_ = false;
                pointerActive_ = false;
            }
            break;
        case OverlayPointerEventType::Move: {
            const Vec2 smoothed = applyPointerSmoothing(ev.posPx, !pointerActive_);
            const Vec2 stabilized = applyClickStability(smoothed, mouseDown_);
            if (!pointerActive_ || std::hypot(stabilized.x - pointerPx_.x, stabilized.y - pointerPx_.y) > 1.5f) {
                pointerPx_ = stabilized;
                hadDashboardInput = true;
            }
            pointerActive_ = true;
            break;
        }
        case OverlayPointerEventType::ButtonDown:
            if (ev.button == 0) {
                const Vec2 smoothed = applyPointerSmoothing(ev.posPx, !pointerActive_);
                pointerPx_ = applyClickStability(smoothed, true);
                pointerActive_ = true;
                mouseDown_ = true;
                hadDashboardInput = true;
            }
            break;
        case OverlayPointerEventType::ButtonUp:
            if (ev.button == 0) {
                const Vec2 smoothed = applyPointerSmoothing(ev.posPx, !pointerActive_);
                pointerPx_ = applyClickStability(smoothed, false);
                pointerActive_ = true;
                mouseDown_ = false;
                hadDashboardInput = true;
            }
            break;
        case OverlayPointerEventType::Scroll:
            out.scrollDelta.x += ev.scrollDelta.x * 0.5f;
            out.scrollDelta.y += ev.scrollDelta.y * 0.5f;
            hadDashboardInput = true;
            break;
        }
    }

    if (!input.dashboardVisible && dashboardTabOpen_) {
        dashboardTabOpen_ = false;
        mouseDown_ = false;
        clickLocked_ = false;
        pointerActive_ = false;
    }

    // 2. Edge-triggered Floating Menu toggle via IVRInput ToggleMenu action (when Dashboard is closed).
    const bool leftToggleEdge = input.leftHand.toggleMenuPressed && !prevLeftToggle_;
    const bool rightToggleEdge = input.rightHand.toggleMenuPressed && !prevRightToggle_;
    prevLeftToggle_ = input.leftHand.toggleMenuPressed;
    prevRightToggle_ = input.rightHand.toggleMenuPressed;

    if (!input.dashboardVisible && (leftToggleEdge || rightToggleEdge)) {
        toggleFloating(input.hmdWorldPose);
    }

    // 3. Determine active mode (SteamVR Dashboard takes precedence when open).
    if (input.dashboardVisible && dashboardTabOpen_) {
        out.activeMode = VrMenuMode::Dashboard;
        out.floatingOverlayVisible = false;
    } else if (floatingOpen_ && !input.dashboardVisible) {
        out.activeMode = VrMenuMode::Floating;
        out.floatingOverlayVisible = true;
        out.floatingOverlayPose = floatingPose_;
    } else {
        out.activeMode = VrMenuMode::Hidden;
        out.floatingOverlayVisible = false;
        prevFloatingHover_ = false;
        return out;
    }

    // 4. Process Floating mode laser raycast (closest hitting hand wins).
    bool hadFloatingInput = false;
    if (out.activeMode == VrMenuMode::Floating) {
        std::optional<HandSide> activeHand;
        RaycastHit bestHit{};

        if (input.leftHand.poseValid && input.leftFloatingHit.has_value()) {
            activeHand = HandSide::Left;
            bestHit = *input.leftFloatingHit;
        }
        if (input.rightHand.poseValid && input.rightFloatingHit.has_value()) {
            if (!activeHand.has_value() || input.rightFloatingHit->distanceMeters < bestHit.distanceMeters) {
                activeHand = HandSide::Right;
                bestHit = *input.rightFloatingHit;
            }
        }

        if (activeHand.has_value()) {
            const auto& handInput = (*activeHand == HandSide::Left) ? input.leftHand : input.rightHand;
            const Vec2 rawPx{
                std::clamp(bestHit.uv.x, 0.0f, 1.0f) * static_cast<float>(widthPx_),
                (1.0f - std::clamp(bestHit.uv.y, 0.0f, 1.0f)) * static_cast<float>(heightPx_),
            };

            const bool firstHover = !prevFloatingHover_;
            const Vec2 smoothed = applyPointerSmoothing(rawPx, firstHover);
            const Vec2 stabilized = applyClickStability(smoothed, handInput.grabHeld);

            if (firstHover) {
                out.hoverHapticHand = *activeHand;
                hadFloatingInput = true;
            }
            if (!pointerActive_ || std::hypot(stabilized.x - pointerPx_.x, stabilized.y - pointerPx_.y) > 1.5f) {
                hadFloatingInput = true;
            }
            if (mouseDown_ != handInput.grabHeld) {
                hadFloatingInput = true;
            }

            pointerActive_ = true;
            pointerPx_ = stabilized;
            mouseDown_ = handInput.grabHeld;
            prevFloatingHover_ = true;
            out.suppressWorldInteraction = true;

            constexpr float kScrollDeadzone = 0.45f;
            if (std::abs(handInput.adjustAxis.y) > kScrollDeadzone) {
                const float sign = (handInput.adjustAxis.y >= 0.0f) ? 1.0f : -1.0f;
                out.scrollDelta.y = sign * (std::abs(handInput.adjustAxis.y) - kScrollDeadzone) * 0.40f;
                hadFloatingInput = true;
            }
        } else {
            if (prevFloatingHover_ || mouseDown_ || pointerActive_) {
                hadFloatingInput = true;
            }
            prevFloatingHover_ = false;
            mouseDown_ = false;
            clickLocked_ = false;
            pointerActive_ = false;
        }
    }

    // 5. Dirty-driven render decision (0 GPU draws when visible & completely idle!).
    const bool stateChanged = (input.controllerStateVersion != lastStateVersion_);
    if (stateChanged) {
        lastStateVersion_ = input.controllerStateVersion;
        dirty_ = true;
    }
    if (hadDashboardInput || hadFloatingInput) {
        dirty_ = true;
    }

    out.pointerActive = pointerActive_;
    out.pointerPx = pointerPx_;
    out.mouseDown = mouseDown_;
    out.shouldRender = dirty_;
    dirty_ = false;
    return out;
}

} // namespace uvr
