#include "OverlayController.h"
#include "VrMenuState.h"
#include "mocks/MockCaptureBackend.h"
#include "mocks/MockVRBackend.h"

#include <gtest/gtest.h>

#include <array>
#include <cmath>

namespace uvr {
namespace {

TEST(UserJourneyTest, CompleteWindowLifecycleFromSpawnThroughVrControlsToWindowClose) {
    test::MockVRBackend vr;
    test::MockCaptureBackend capture;
    vr.anchorWorldPoses_[TrackingAnchor::Hmd] = Pose{Vec3{0.0f, 1.6f, 0.0f}, Quat{}};
    vr.anchorWorldPoses_[TrackingAnchor::LeftHand] = Pose{Vec3{-0.35f, 1.2f, -0.4f}, Quat{}};
    vr.anchorWorldPoses_[TrackingAnchor::RightHand] = Pose{Vec3{0.35f, 1.2f, -0.4f}, Quat{}};

    OverlayController controller(vr, capture);

    // 1. Add a window overlay: spawns in World space offset away from center controls.
    const OverlayId id = controller.addWindowOverlay(WindowInfo{101, L"Browser", L"msedge.exe"});
    ASSERT_NE(id, kInvalidOverlayId);
    ASSERT_EQ(capture.sessions_.size(), 1u);

    auto spawned = controller.getOverlaySnapshot(id);
    ASSERT_TRUE(spawned.has_value());
    EXPECT_EQ(spawned->anchor, TrackingAnchor::World);
    EXPECT_GT(spawned->pose.position.x, 0.3f);
    EXPECT_LT(spawned->pose.position.z, -1.0f);

    // 2. Captured 1920x1080 frame updates aspect ratio and submits texture.
    int dummyTex = 0;
    capture.emitFrame(101, CapturedFrame{&dummyTex, 1920, 1080});
    EXPECT_EQ(vr.textureSubmitCount_, 1);
    auto afterFrame = controller.getOverlaySnapshot(id);
    ASSERT_TRUE(afterFrame.has_value());
    EXPECT_NEAR(afterFrame->aspectRatio, 16.0f / 9.0f, 1e-3f);

    // 3. Hover right hand onto the overlay -> triggers single hover haptic.
    const Vec3 overlayPos = afterFrame->pose.position;
    vr.rightInput_.poseValid = true;
    vr.rightInput_.worldPose = Pose{overlayPos, Quat{}};
    vr.rightInput_.grabHeld = false;
    controller.stepInteractionOnce();
    ASSERT_EQ(vr.haptics_.size(), 1u);
    EXPECT_EQ(vr.haptics_[0].hand, HandSide::Right);

    // 4. Grab and drag the overlay in world space.
    vr.rightInput_.grabHeld = true;
    controller.stepInteractionOnce();
    vr.rightInput_.worldPose.position.x += 0.25f;
    vr.rightInput_.worldPose.position.y += 0.15f;
    vr.rightInput_.worldPose.position.z -= 0.10f;
    controller.stepInteractionOnce();

    auto afterDrag = controller.getOverlaySnapshot(id);
    ASSERT_TRUE(afterDrag.has_value());
    EXPECT_NEAR(afterDrag->pose.position.x, overlayPos.x + 0.25f, 1e-3f);
    EXPECT_NEAR(afterDrag->pose.position.y, overlayPos.y + 0.15f, 1e-3f);
    EXPECT_NEAR(afterDrag->pose.position.z, overlayPos.z - 0.10f, 1e-3f);

    // 5. Release grab, then cycle tracking anchor while hovering.
    vr.rightInput_.grabHeld = false;
    controller.stepInteractionOnce();

    vr.rightInput_.worldPose.position = afterDrag->pose.position;
    vr.rightInput_.cycleAnchorPressed = true;
    controller.stepInteractionOnce();
    vr.rightInput_.cycleAnchorPressed = false;
    controller.stepInteractionOnce();

    auto afterCycle = controller.getOverlaySnapshot(id);
    ASSERT_TRUE(afterCycle.has_value());
    EXPECT_EQ(afterCycle->anchor, TrackingAnchor::Hmd);

    // 6. Move hand onto the HMD-anchored overlay and adjust width (top-right) & alpha (bottom-left).
    const Pose hmdAnchoredWorld = composePose(vr.anchorWorldPoses_[TrackingAnchor::Hmd], afterCycle->pose);
    vr.rightInput_.worldPose = hmdAnchoredWorld;
    const float widthBefore = afterCycle->widthMeters;
    const float alphaBefore = afterCycle->alpha;
    vr.rightInput_.adjustAxis = Vec2{0.8f, 0.8f};
    vr.rightInput_.adjustPressed = true;
    controller.stepInteractionOnce();
    vr.rightInput_.adjustPressed = false;
    controller.stepInteractionOnce();

    vr.rightInput_.adjustAxis = Vec2{-0.8f, -0.8f};
    vr.rightInput_.adjustPressed = true;
    controller.stepInteractionOnce();
    vr.rightInput_.adjustPressed = false;
    controller.stepInteractionOnce();

    auto afterAdjust = controller.getOverlaySnapshot(id);
    ASSERT_TRUE(afterAdjust.has_value());
    EXPECT_GT(afterAdjust->widthMeters, widthBefore);
    EXPECT_LT(afterAdjust->alpha, alphaBefore);

    // 7. Target window closes externally -> automatic teardown of overlay and capture.
    capture.emitClosed(101);
    EXPECT_FALSE(controller.getOverlaySnapshot(id).has_value());
    EXPECT_TRUE(capture.sessions_.empty());
    EXPECT_EQ(vr.destroyedHandles_.size(), 1u);
}

TEST(UserJourneyTest, FloatingMenuRaycastGimbalSafeRotationAndRecenterJourney) {
    test::MockVRBackend vr;
    test::MockCaptureBackend capture;
    const Pose hmdPose{Vec3{0.0f, 1.65f, 0.0f}, Quat{}};
    vr.anchorWorldPoses_[TrackingAnchor::Hmd] = hmdPose;

    OverlayController controller(vr, capture);
    VrMenuState menu(1280, 800);

    const OverlayId id = controller.addWindowOverlay(WindowInfo{202, L"IDE", L"devenv.exe"});
    ASSERT_NE(id, kInvalidOverlayId);

    // 1. Toggle floating VR menu open via rising edge on right controller.
    VrMenuFrameInput menuIn{};
    menuIn.hmdWorldPose = hmdPose;
    menuIn.rightHand.toggleMenuPressed = true;
    auto openOut = menu.step(menuIn);
    ASSERT_EQ(openOut.activeMode, VrMenuMode::Floating);
    EXPECT_TRUE(openOut.shouldRender);

    // 2. Raycast onto floating menu while holding trigger -> suppresses world overlay grab.
    menuIn.rightHand.toggleMenuPressed = false;
    menuIn.rightHand.poseValid = true;
    menuIn.rightHand.grabHeld = true;
    menuIn.rightFloatingHit = RaycastHit{Vec2{0.5f, 0.5f}, 0.9f};
    auto aimOut = menu.step(menuIn);
    EXPECT_TRUE(aimOut.suppressWorldInteraction);
    controller.setInputSuppressed(aimOut.suppressWorldInteraction);

    const auto snapBeforeSuppressedGrab = controller.getOverlaySnapshot(id);
    ASSERT_TRUE(snapBeforeSuppressedGrab.has_value());
    const auto poseBeforeSuppressedGrab = snapBeforeSuppressedGrab->pose;
    vr.rightInput_.poseValid = true;
    vr.rightInput_.worldPose = poseBeforeSuppressedGrab;
    vr.rightInput_.grabHeld = true;
    controller.stepInteractionOnce();
    vr.rightInput_.worldPose.position.x += 0.5f;
    controller.stepInteractionOnce();
    const auto snapAfterSuppressedGrab = controller.getOverlaySnapshot(id);
    ASSERT_TRUE(snapAfterSuppressedGrab.has_value());
    EXPECT_NEAR(snapAfterSuppressedGrab->pose.position.x, poseBeforeSuppressedGrab.position.x, 1e-4f);

    controller.setInputSuppressed(false);

    // 3. Sweep yaw across +/-90 and +/-180 degrees with non-zero pitch/roll -> no gimbal flip.
    constexpr std::array<float, 9> kYawSweep = {-175.0f, -120.0f, -90.0f, -45.0f, 0.0f, 45.0f, 90.0f, 120.0f, 175.0f};
    for (float yaw : kYawSweep) {
        ASSERT_TRUE(controller.setEulerDegrees(id, EulerDegrees{25.0f, yaw, -15.0f}));
        const auto snap = controller.getOverlaySnapshot(id);
        ASSERT_TRUE(snap.has_value());
        const EulerDegrees readBack = quatToEulerDegrees(snap->pose.orientation);
        EXPECT_NEAR(readBack.pitchX, 25.0f, 0.25f) << "pitch flipped at yaw=" << yaw;
        EXPECT_NEAR(readBack.yawY, yaw, 0.25f) << "yaw mismatch at yaw=" << yaw;
        EXPECT_NEAR(readBack.rollZ, -15.0f, 0.25f) << "roll flipped at yaw=" << yaw;
    }

    // 4. Recenter overlay 1.4 m directly in front of HMD.
    ASSERT_TRUE(controller.recenterOverlay(id, 1.4f));
    const auto recentered = controller.getOverlaySnapshot(id);
    ASSERT_TRUE(recentered.has_value());
    EXPECT_EQ(recentered->anchor, TrackingAnchor::World);
    EXPECT_NEAR(recentered->pose.position.x, 0.0f, 1e-3f);
    EXPECT_NEAR(recentered->pose.position.y, 1.65f, 1e-3f);
    EXPECT_NEAR(recentered->pose.position.z, -1.4f, 1e-3f);

    // 5. Dismiss floating menu -> idle ticks do not render.
    menuIn.rightFloatingHit = std::nullopt;
    menuIn.rightHand.grabHeld = false;
    menuIn.rightHand.toggleMenuPressed = true;
    auto closeOut = menu.step(menuIn);
    EXPECT_EQ(closeOut.activeMode, VrMenuMode::Hidden);
    EXPECT_FALSE(closeOut.shouldRender);
}

} // namespace
} // namespace uvr
