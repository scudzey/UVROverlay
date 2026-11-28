#pragma once

#include "IVROverlayBackend.h"
#include "MathTypes.h"
#include "OverlayModel.h"

#include <functional>
#include <optional>
#include <vector>

namespace uvr {

struct OverlayInteractionTarget {
    OverlayId id = kInvalidOverlayId;
    OverlayState state{};
    Pose worldPose{};
};

struct OverlayMutation {
    OverlayId id = kInvalidOverlayId;
    std::optional<Pose> newPose;
    std::optional<TrackingAnchor> newAnchor;
    std::optional<float> newWidthMeters;
    std::optional<float> newAlpha;
};

struct HapticRequest {
    HandSide hand = HandSide::Left;
    float durationSec = 0.025f;
    float frequencyHz = 160.0f;
    float amplitude = 0.4f;
};

struct InteractionResult {
    std::vector<OverlayMutation> mutations;
    std::vector<HapticRequest> haptics;
};

using AnchorPoseLookup = std::function<std::optional<Pose>(TrackingAnchor)>;

// Pure, deterministic VR controller interaction engine (hit-testing, grabbing, adjustments).
class InteractionController {
public:
    static bool isPointInsideOverlay(const Pose& overlayWorldPose, float widthMeters, float aspectRatio,
                                     const Vec3& worldPoint, float depthHalfExtentMeters = 0.10f);

    InteractionResult update(const ControllerActionState& leftHand, const ControllerActionState& rightHand,
                             const std::vector<OverlayInteractionTarget>& targets,
                             const AnchorPoseLookup& lookupAnchorWorldPose);

    void reset();

private:
    struct HandState {
        OverlayId hoveredId = kInvalidOverlayId;
        OverlayId grabbedId = kInvalidOverlayId;
        Pose grabOffsetInHand{};
        bool prevCyclePressed = false;
        bool prevAdjustPressed = false;
    };

    void updateHand(HandSide side, const ControllerActionState& input, HandState& hand, const HandState& otherHand,
                    const std::vector<OverlayInteractionTarget>& targets, const AnchorPoseLookup& lookupAnchorWorldPose,
                    InteractionResult& outResult);

    HandState leftState_{};
    HandState rightState_{};
};

} // namespace uvr
