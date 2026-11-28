#include "MathTypes.h"

#include <gtest/gtest.h>

#include <cmath>

namespace uvr {
namespace {

constexpr float kEps = 1e-4f;

void expectPoseNear(const Pose& a, const Pose& b, float eps = kEps) {
    EXPECT_NEAR(a.position.x, b.position.x, eps);
    EXPECT_NEAR(a.position.y, b.position.y, eps);
    EXPECT_NEAR(a.position.z, b.position.z, eps);
    const float dot = std::abs(
        a.orientation.w * b.orientation.w +
        a.orientation.x * b.orientation.x +
        a.orientation.y * b.orientation.y +
        a.orientation.z * b.orientation.z);
    EXPECT_NEAR(dot, 1.0f, eps);
}

TEST(MathTypesTest, PoseMat34RoundTripPreservesTransform) {
    const Pose original{
        Vec3{0.42f, -1.15f, -0.85f},
        eulerDegreesToQuat(EulerDegrees{25.0f, -60.0f, 15.0f}),
    };

    const Mat34 mat = poseToMat34(original);
    const Pose roundTrip = mat34ToPose(mat);
    expectPoseNear(original, roundTrip);
}

TEST(MathTypesTest, InvertAndComposeYieldIdentity) {
    const Pose p{
        Vec3{1.2f, 0.5f, -2.3f},
        eulerDegreesToQuat(EulerDegrees{-35.0f, 110.0f, 45.0f}),
    };
    const Pose inv = invertPose(p);
    const Pose identity = composePose(p, inv);
    expectPoseNear(identity, Pose{});
}

TEST(MathTypesTest, RelativePoseReconstructsChildWorldPose) {
    const Pose hmdWorld{
        Vec3{0.1f, 1.65f, 0.3f},
        eulerDegreesToQuat(EulerDegrees{10.0f, -45.0f, 5.0f}),
    };
    const Pose overlayWorld{
        Vec3{-0.4f, 1.50f, -0.9f},
        eulerDegreesToQuat(EulerDegrees{-15.0f, 20.0f, -8.0f}),
    };

    const Pose local = relativePose(hmdWorld, overlayWorld);
    const Pose reconstructed = composePose(hmdWorld, local);
    expectPoseNear(overlayWorld, reconstructed);
}

TEST(MathTypesTest, QuaternionContinuityAcrossNinetyAndOneEightyDegrees) {
    // Regression test for the legacy Eigen::eulerAngles(0, 1, 2) jitter bug:
    // stepping smoothly through 90 and 180 degrees via Mat34 <-> Pose must never jump.
    Pose prev{Vec3{0.0f, 1.0f, -1.0f}, eulerDegreesToQuat(EulerDegrees{0.0f, -180.0f, 0.0f})};
    for (int deg = -175; deg <= 180; deg += 5) {
        const Pose cur{
            Vec3{0.0f, 1.0f, -1.0f},
            eulerDegreesToQuat(EulerDegrees{0.0f, static_cast<float>(deg), 0.0f}),
        };
        const Pose viaMatrix = mat34ToPose(poseToMat34(cur));
        expectPoseNear(cur, viaMatrix);

        const Vec3 prevForward = transformPoint(prev, Vec3{0.0f, 0.0f, -1.0f});
        const Vec3 curForward = transformPoint(viaMatrix, Vec3{0.0f, 0.0f, -1.0f});
        const float stepDist = std::hypot(
            curForward.x - prevForward.x,
            curForward.y - prevForward.y,
            curForward.z - prevForward.z);
        EXPECT_LT(stepDist, 0.12f) << "Discontinuity detected at yaw=" << deg;
        prev = viaMatrix;
    }
}

TEST(MathTypesTest, WorldToLocalPointMatchesInverseTransform) {
    const Pose frame{
        Vec3{1.0f, 2.0f, -3.0f},
        eulerDegreesToQuat(EulerDegrees{0.0f, 90.0f, 0.0f}),
    };
    const Vec3 local{0.25f, -0.5f, 0.1f};
    const Vec3 world = transformPoint(frame, local);
    const Vec3 backToLocal = worldToLocalPoint(frame, world);

    EXPECT_NEAR(backToLocal.x, local.x, kEps);
    EXPECT_NEAR(backToLocal.y, local.y, kEps);
    EXPECT_NEAR(backToLocal.z, local.z, kEps);
}

} // namespace
} // namespace uvr
