#pragma once

#include "MathTypes.h"

#include <array>
#include <cstdint>
#include <string>

namespace uvr {

using OverlayId = uint64_t;
constexpr OverlayId kInvalidOverlayId = 0;

using WindowHandle = uint64_t;
constexpr WindowHandle kInvalidWindowHandle = 0;

enum class TrackingAnchor : uint8_t {
    World = 0,
    Hmd = 1,
    LeftHand = 2,
    RightHand = 3,
};

constexpr std::array<int, 7> kSupportedRefreshRatesFps = {1, 5, 10, 24, 30, 50, 60};

struct WindowInfo {
    WindowHandle handle = kInvalidWindowHandle;
    std::wstring title;
    std::wstring executableName;
};

struct OverlayState {
    OverlayId id = kInvalidOverlayId;
    WindowHandle windowHandle = kInvalidWindowHandle;
    std::wstring title;
    std::wstring executableName;

    Pose pose{};
    TrackingAnchor anchor = TrackingAnchor::Hmd;

    float widthMeters = 1.0f;
    float aspectRatio = 16.0f / 9.0f; // width / height
    float alpha = 1.0f;
    float curvature = 0.0f;
    int refreshRateFps = 60;
    bool visible = true;
    bool moveLocked = false;
};

float clampWidthMeters(float widthMeters);
float clampAlpha(float alpha);
float clampCurvature(float curvature);
int normalizeRefreshRateFps(int fps);

Pose defaultSpawnPose(TrackingAnchor anchor);
float defaultSpawnWidthMeters(TrackingAnchor anchor);
TrackingAnchor nextTrackingAnchor(TrackingAnchor current);

} // namespace uvr
