#include "OpenVRMath.h"

#include <gtest/gtest.h>

#include <cmath>

namespace uvr::openvr {
namespace {

TEST(OpenVRMathTest, PoseRoundTripsThroughHmdMatrix34) {
    const Pose original{
        Vec3{-0.35f, 1.20f, -1.45f},
        eulerDegreesToQuat(EulerDegrees{18.0f, -72.0f, 33.0f}),
    };

    const vr::HmdMatrix34_t m = toOpenVRMatrix(original);
    const Pose restored = fromOpenVRMatrix(m);

    EXPECT_NEAR(restored.position.x, original.position.x, 1e-4f);
    EXPECT_NEAR(restored.position.y, original.position.y, 1e-4f);
    EXPECT_NEAR(restored.position.z, original.position.z, 1e-4f);
    const float dot = std::abs(
        restored.orientation.w * original.orientation.w +
        restored.orientation.x * original.orientation.x +
        restored.orientation.y * original.orientation.y +
        restored.orientation.z * original.orientation.z);
    EXPECT_NEAR(dot, 1.0f, 1e-4f);
}

} // namespace
} // namespace uvr::openvr
