#include "OverlayModel.h"

#include <algorithm>
#include <cmath>

namespace uvr {

float clampWidthMeters(float widthMeters) {
    return std::clamp(widthMeters, 0.05f, 5.0f);
}

float clampAlpha(float alpha) {
    return std::clamp(alpha, 0.0f, 1.0f);
}

float clampCurvature(float curvature) {
    return std::clamp(curvature, 0.0f, 1.0f);
}

int normalizeRefreshRateFps(int fps) {
    int best = kSupportedRefreshRatesFps.back();
    int bestDiff = std::abs(fps - best);
    for (int candidate : kSupportedRefreshRatesFps) {
        const int diff = std::abs(fps - candidate);
        if (diff < bestDiff) {
            best = candidate;
            bestDiff = diff;
        }
    }
    return best;
}

Pose defaultSpawnPose(TrackingAnchor anchor) {
    switch (anchor) {
    case TrackingAnchor::World:
        return Pose{Vec3{0.55f, 1.45f, -1.65f}, Quat{}};
    case TrackingAnchor::Hmd:
        return Pose{Vec3{0.0f, 0.0f, -1.35f}, Quat{}};
    case TrackingAnchor::LeftHand:
    case TrackingAnchor::RightHand:
        return Pose{Vec3{0.0f, 0.08f, 0.0f}, eulerDegreesToQuat(EulerDegrees{-80.0f, 0.0f, 0.0f})};
    }
    return Pose{};
}

float defaultSpawnWidthMeters(TrackingAnchor anchor) {
    switch (anchor) {
    case TrackingAnchor::LeftHand:
    case TrackingAnchor::RightHand:
        return 0.30f;
    case TrackingAnchor::Hmd:
        return 0.85f;
    case TrackingAnchor::World:
    default:
        return 0.90f;
    }
}

TrackingAnchor nextTrackingAnchor(TrackingAnchor current) {
    switch (current) {
    case TrackingAnchor::World:
        return TrackingAnchor::Hmd;
    case TrackingAnchor::Hmd:
        return TrackingAnchor::LeftHand;
    case TrackingAnchor::LeftHand:
        return TrackingAnchor::RightHand;
    case TrackingAnchor::RightHand:
        return TrackingAnchor::World;
    }
    return TrackingAnchor::Hmd;
}

} // namespace uvr
