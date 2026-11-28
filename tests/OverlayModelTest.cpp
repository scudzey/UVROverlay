#include "OverlayModel.h"

#include <gtest/gtest.h>

namespace uvr {
namespace {

TEST(OverlayModelTest, WidthClampPreventsNegativeOrZeroRegression) {
    // Regression test for legacy WindowOverlay::setScale negative-clamp bug.
    EXPECT_FLOAT_EQ(clampWidthMeters(-2.0f), 0.05f);
    EXPECT_FLOAT_EQ(clampWidthMeters(0.0f), 0.05f);
    EXPECT_FLOAT_EQ(clampWidthMeters(1.25f), 1.25f);
    EXPECT_FLOAT_EQ(clampWidthMeters(12.0f), 5.0f);
}

TEST(OverlayModelTest, AlphaAndCurvatureClampWithinUnitRange) {
    EXPECT_FLOAT_EQ(clampAlpha(-0.5f), 0.0f);
    EXPECT_FLOAT_EQ(clampAlpha(0.65f), 0.65f);
    EXPECT_FLOAT_EQ(clampAlpha(2.0f), 1.0f);

    EXPECT_FLOAT_EQ(clampCurvature(-0.1f), 0.0f);
    EXPECT_FLOAT_EQ(clampCurvature(0.3f), 0.3f);
    EXPECT_FLOAT_EQ(clampCurvature(1.5f), 1.0f);
}

TEST(OverlayModelTest, RefreshRateNormalizesToNearestSupportedFps) {
    EXPECT_EQ(normalizeRefreshRateFps(0), 1);
    EXPECT_EQ(normalizeRefreshRateFps(12), 10);
    EXPECT_EQ(normalizeRefreshRateFps(29), 30);
    EXPECT_EQ(normalizeRefreshRateFps(144), 60);
}

TEST(OverlayModelTest, TrackingAnchorCyclesThroughAllFourModes) {
    EXPECT_EQ(nextTrackingAnchor(TrackingAnchor::World), TrackingAnchor::Hmd);
    EXPECT_EQ(nextTrackingAnchor(TrackingAnchor::Hmd), TrackingAnchor::LeftHand);
    EXPECT_EQ(nextTrackingAnchor(TrackingAnchor::LeftHand), TrackingAnchor::RightHand);
    EXPECT_EQ(nextTrackingAnchor(TrackingAnchor::RightHand), TrackingAnchor::World);
}

} // namespace
} // namespace uvr
