#include "InteractionController.h"

#include <algorithm>
#include <cmath>

namespace uvr {
namespace {

bool isAttachedToHand(TrackingAnchor anchor, HandSide side) {
    return (side == HandSide::Left && anchor == TrackingAnchor::LeftHand) ||
           (side == HandSide::Right && anchor == TrackingAnchor::RightHand);
}

const OverlayInteractionTarget* findTarget(const std::vector<OverlayInteractionTarget>& targets, OverlayId id) {
    for (const auto& t : targets) {
        if (t.id == id) {
            return &t;
        }
    }
    return nullptr;
}

} // namespace

bool InteractionController::isPointInsideOverlay(const Pose& overlayWorldPose, float widthMeters, float aspectRatio,
                                                 const Vec3& worldPoint, float depthHalfExtentMeters) {
    const float safeWidth = std::max(widthMeters, 0.05f);
    const float safeAspect = aspectRatio > 0.05f ? aspectRatio : (16.0f / 9.0f);
    const float halfW = safeWidth * 0.5f;
    const float halfH = halfW / safeAspect;

    const Vec3 local = worldToLocalPoint(overlayWorldPose, worldPoint);
    return std::abs(local.x) <= halfW && std::abs(local.y) <= halfH && std::abs(local.z) <= depthHalfExtentMeters;
}

void InteractionController::reset() {
    leftState_ = HandState{};
    rightState_ = HandState{};
}

InteractionResult InteractionController::update(const ControllerActionState& leftHand,
                                                const ControllerActionState& rightHand,
                                                const std::vector<OverlayInteractionTarget>& targets,
                                                const AnchorPoseLookup& lookupAnchorWorldPose) {
    InteractionResult result;
    updateHand(HandSide::Left, leftHand, leftState_, rightState_, targets, lookupAnchorWorldPose, result);
    updateHand(HandSide::Right, rightHand, rightState_, leftState_, targets, lookupAnchorWorldPose, result);
    return result;
}

void InteractionController::updateHand(HandSide side, const ControllerActionState& input, HandState& hand,
                                       const HandState& otherHand, const std::vector<OverlayInteractionTarget>& targets,
                                       const AnchorPoseLookup& lookupAnchorWorldPose, InteractionResult& outResult) {
    if (!input.poseValid) {
        hand.hoveredId = kInvalidOverlayId;
        hand.grabbedId = kInvalidOverlayId;
        hand.prevCyclePressed = false;
        hand.prevAdjustPressed = false;
        return;
    }

    // Release active grab if trigger released, target vanished, or target became move-locked.
    if (hand.grabbedId != kInvalidOverlayId) {
        const auto* grabbedTarget = findTarget(targets, hand.grabbedId);
        if (!input.grabHeld || !grabbedTarget || !grabbedTarget->state.visible || grabbedTarget->state.moveLocked ||
            isAttachedToHand(grabbedTarget->state.anchor, side)) {
            hand.grabbedId = kInvalidOverlayId;
        }
    }

    // Find closest hovered overlay if not currently grabbing.
    const OverlayInteractionTarget* hovered = nullptr;
    if (hand.grabbedId != kInvalidOverlayId) {
        hovered = findTarget(targets, hand.grabbedId);
    } else {
        float bestDistSq = 1e9f;
        for (const auto& t : targets) {
            if (!t.state.visible || isAttachedToHand(t.state.anchor, side)) {
                continue;
            }
            if (isPointInsideOverlay(t.worldPose, t.state.widthMeters, t.state.aspectRatio, input.worldPose.position)) {
                const float dx = input.worldPose.position.x - t.worldPose.position.x;
                const float dy = input.worldPose.position.y - t.worldPose.position.y;
                const float dz = input.worldPose.position.z - t.worldPose.position.z;
                const float distSq = dx * dx + dy * dy + dz * dz;
                if (distSq < bestDistSq) {
                    bestDistSq = distSq;
                    hovered = &t;
                }
            }
        }
    }

    const OverlayId newHoveredId = hovered ? hovered->id : kInvalidOverlayId;
    if (newHoveredId != kInvalidOverlayId && newHoveredId != hand.hoveredId) {
        outResult.haptics.push_back(HapticRequest{side, 0.025f, 160.0f, 0.45f});
    }
    hand.hoveredId = newHoveredId;

    if (!hovered) {
        hand.prevCyclePressed = input.cycleAnchorPressed;
        hand.prevAdjustPressed = input.adjustPressed;
        return;
    }

    OverlayMutation mutation;
    mutation.id = hovered->id;
    bool mutated = false;

    // 1. Grab handling (preserves initial controller-to-overlay relative offset).
    if (input.grabHeld && !hovered->state.moveLocked && otherHand.grabbedId != hovered->id) {
        if (hand.grabbedId == kInvalidOverlayId) {
            hand.grabbedId = hovered->id;
            hand.grabOffsetInHand = relativePose(input.worldPose, hovered->worldPose);
        }

        const Pose desiredWorldPose = composePose(input.worldPose, hand.grabOffsetInHand);
        if (hovered->state.anchor == TrackingAnchor::World) {
            mutation.newPose = desiredWorldPose;
            mutated = true;
        } else if (lookupAnchorWorldPose) {
            if (const auto anchorWorld = lookupAnchorWorldPose(hovered->state.anchor)) {
                mutation.newPose = relativePose(*anchorWorld, desiredWorldPose);
                mutated = true;
            }
        }
    }

    // 2. Edge-triggered tracking anchor cycling.
    if (input.cycleAnchorPressed && !hand.prevCyclePressed) {
        const TrackingAnchor next = nextTrackingAnchor(hovered->state.anchor);
        mutation.newAnchor = next;
        if (next == TrackingAnchor::World) {
            // Preserve exact world pose when transitioning to spatial tracking.
            mutation.newPose = hovered->worldPose;
        } else {
            mutation.newPose = defaultSpawnPose(next);
            mutation.newWidthMeters = defaultSpawnWidthMeters(next);
        }
        hand.grabbedId = kInvalidOverlayId;
        mutated = true;
    }

    // 3. Edge-triggered quadrant adjust (top = scale, bottom = opacity).
    if (input.adjustPressed && !hand.prevAdjustPressed) {
        constexpr float kDeadzone = 0.45f;
        constexpr float kWidthStep = 0.05f;
        constexpr float kAlphaStep = 0.05f;
        if (input.adjustAxis.y > kDeadzone) {
            if (input.adjustAxis.x < -kDeadzone) {
                mutation.newWidthMeters = clampWidthMeters(hovered->state.widthMeters - kWidthStep);
                mutated = true;
            } else if (input.adjustAxis.x > kDeadzone) {
                mutation.newWidthMeters = clampWidthMeters(hovered->state.widthMeters + kWidthStep);
                mutated = true;
            }
        } else if (input.adjustAxis.y < -kDeadzone) {
            if (input.adjustAxis.x < -kDeadzone) {
                mutation.newAlpha = clampAlpha(hovered->state.alpha - kAlphaStep);
                mutated = true;
            } else if (input.adjustAxis.x > kDeadzone) {
                mutation.newAlpha = clampAlpha(hovered->state.alpha + kAlphaStep);
                mutated = true;
            }
        }
    }

    hand.prevCyclePressed = input.cycleAnchorPressed;
    hand.prevAdjustPressed = input.adjustPressed;

    if (mutated) {
        outResult.mutations.push_back(mutation);
    }
}

} // namespace uvr
