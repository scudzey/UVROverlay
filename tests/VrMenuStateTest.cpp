#include "OverlayController.h"
#include "VrMenuState.h"
#include "mocks/MockCaptureBackend.h"
#include "mocks/MockVRBackend.h"

#include <gtest/gtest.h>

#include <cmath>

namespace uvr {
namespace {

TEST(VrMenuStateTest, ComputePanelPoseInFrontOfViewerStaysUprightAndFacesViewer) {
    // Viewer at (1, 1.7, 2) looking toward +X (-90 deg yaw) with 25 deg pitch & 30 deg roll.
    const Pose viewer{
        Vec3{1.0f, 1.7f, 2.0f},
        eulerDegreesToQuat(EulerDegrees{25.0f, -90.0f, 30.0f}),
    };

    const Pose panel = computePanelPoseInFrontOfViewer(viewer, 1.0f);
    // Horizontal forward for -90 deg yaw around Y is (+1, 0, 0).
    EXPECT_NEAR(panel.position.x, 2.0f, 1e-3f);
    EXPECT_NEAR(panel.position.y, 1.7f, 1e-3f);
    EXPECT_NEAR(panel.position.z, 2.0f, 1e-3f);

    // Panel local +Z must face back toward viewer (-X direction).
    const Vec3 normalTip = transformPoint(panel, Vec3{0.0f, 0.0f, 1.0f});
    EXPECT_NEAR(normalTip.x - panel.position.x, -1.0f, 1e-3f);
    EXPECT_NEAR(normalTip.y - panel.position.y, 0.0f, 1e-3f);
    EXPECT_NEAR(normalTip.z - panel.position.z, 0.0f, 1e-3f);
}

TEST(VrMenuStateTest, HiddenMenuNeverRendersAndFloatingToggleIsEdgeTriggered) {
    VrMenuState state(1280, 800);
    VrMenuFrameInput in{};
    in.hmdWorldPose = Pose{Vec3{0.0f, 1.6f, 0.0f}, Quat{}};

    auto out0 = state.step(in);
    EXPECT_EQ(out0.activeMode, VrMenuMode::Hidden);
    EXPECT_FALSE(out0.shouldRender);
    EXPECT_FALSE(out0.floatingOverlayVisible);

    // Rising edge on right hand toggles floating menu open in front of HMD.
    in.rightHand.toggleMenuPressed = true;
    auto out1 = state.step(in);
    EXPECT_EQ(out1.activeMode, VrMenuMode::Floating);
    EXPECT_TRUE(out1.shouldRender);
    EXPECT_TRUE(out1.floatingOverlayVisible);
    EXPECT_NEAR(out1.floatingOverlayPose.position.z, -VrMenuState::kFloatingSpawnDistanceMeters, 1e-3f);

    // Holding button on next frame must keep menu open and skip redundant render when idle.
    auto out2 = state.step(in);
    EXPECT_EQ(out2.activeMode, VrMenuMode::Floating);
    EXPECT_FALSE(out2.shouldRender);

    // Release then press again dismisses floating menu.
    in.rightHand.toggleMenuPressed = false;
    state.step(in);
    in.rightHand.toggleMenuPressed = true;
    auto out3 = state.step(in);
    EXPECT_EQ(out3.activeMode, VrMenuMode::Hidden);
    EXPECT_FALSE(out3.floatingOverlayVisible);
    EXPECT_FALSE(out3.shouldRender);
}

TEST(VrMenuStateTest, FloatingRaycastPicksCloserHandMapsUvFlipsYAndSuppressesWorldGrab) {
    VrMenuState state(1280, 800);
    state.setFloatingOpen(true, Pose{Vec3{0.0f, 1.5f, 0.0f}, Quat{}});

    VrMenuFrameInput in{};
    in.leftHand.poseValid = true;
    in.leftHand.grabHeld = false;
    in.rightHand.poseValid = true;
    in.rightHand.grabHeld = true;
    in.leftFloatingHit = RaycastHit{Vec2{0.25f, 0.25f}, 1.2f};
    in.rightFloatingHit = RaycastHit{Vec2{0.50f, 0.75f}, 0.8f}; // Closer hand wins!

    auto out = state.step(in);
    EXPECT_EQ(out.activeMode, VrMenuMode::Floating);
    EXPECT_TRUE(out.shouldRender);
    EXPECT_TRUE(out.pointerActive);
    EXPECT_TRUE(out.mouseDown);
    EXPECT_TRUE(out.suppressWorldInteraction);
    ASSERT_TRUE(out.hoverHapticHand.has_value());
    EXPECT_EQ(*out.hoverHapticHand, HandSide::Right);
    EXPECT_NEAR(out.pointerPx.x, 640.0f, 1e-2f);
    // OpenVR v=0.75 (near top) -> ImGui y = (1 - 0.75) * 800 = 200 px.
    EXPECT_NEAR(out.pointerPx.y, 200.0f, 1e-2f);

    // Staying hovered with no pointer movement does not spam haptics or re-render.
    auto out2 = state.step(in);
    EXPECT_FALSE(out2.hoverHapticHand.has_value());
    EXPECT_FALSE(out2.shouldRender);
}

TEST(VrMenuStateTest, DashboardEventsDriveVisibilityAndDirtyRenders) {
    VrMenuState state(1280, 800);
    VrMenuFrameInput in{};
    in.dashboardVisible = true;
    in.dashboardEvents.push_back(OverlayPointerEvent{OverlayPointerEventType::Shown});

    auto out1 = state.step(in);
    EXPECT_EQ(out1.activeMode, VrMenuMode::Dashboard);
    EXPECT_TRUE(out1.shouldRender);

    // Idle dashboard frame with no events or controller state version bump skips render.
    in.dashboardEvents.clear();
    auto out2 = state.step(in);
    EXPECT_EQ(out2.activeMode, VrMenuMode::Dashboard);
    EXPECT_FALSE(out2.shouldRender);

    // Desktop edit bumps controllerStateVersion -> triggers re-render in VR!
    in.controllerStateVersion = 1;
    auto out3 = state.step(in);
    EXPECT_TRUE(out3.shouldRender);
}

TEST(VrMenuStateTest, OverlayControllerRecenterMovesWorldOverlayInFrontOfHmd) {
    test::MockVRBackend vr;
    test::MockCaptureBackend capture;
    vr.anchorWorldPoses_[TrackingAnchor::Hmd] = Pose{Vec3{0.0f, 1.6f, 0.0f}, Quat{}};
    OverlayController controller(vr, capture);

    const OverlayId id = controller.addWindowOverlay(WindowInfo{101, L"Browser", L"chrome.exe"});
    ASSERT_NE(id, kInvalidOverlayId);
    EXPECT_TRUE(controller.setTrackingAnchor(id, TrackingAnchor::World));
    EXPECT_TRUE(controller.setPosition(id, Vec3{4.0f, 3.0f, 5.0f}));

    const uint64_t verBefore = controller.stateVersion();
    EXPECT_TRUE(controller.recenterOverlay(id, 1.0f));
    EXPECT_GT(controller.stateVersion(), verBefore);

    const auto snap = controller.getOverlaySnapshot(id);
    ASSERT_TRUE(snap.has_value());
    EXPECT_NEAR(snap->pose.position.x, 0.0f, 1e-3f);
    EXPECT_NEAR(snap->pose.position.y, 1.6f, 1e-3f);
    EXPECT_NEAR(snap->pose.position.z, -1.0f, 1e-3f);
}

TEST(VrMenuStateTest, NewWindowOverlaySpawnsInWorldSpaceOffsetAwayFromControls) {
    test::MockVRBackend vr;
    test::MockCaptureBackend capture;
    vr.anchorWorldPoses_[TrackingAnchor::Hmd] = Pose{Vec3{0.0f, 1.6f, 0.0f}, Quat{}};
    OverlayController controller(vr, capture);

    const OverlayId id = controller.addWindowOverlay(WindowInfo{202, L"Notepad", L"notepad.exe"});
    ASSERT_NE(id, kInvalidOverlayId);

    const auto snap = controller.getOverlaySnapshot(id);
    ASSERT_TRUE(snap.has_value());
    EXPECT_EQ(snap->anchor, TrackingAnchor::World);
    // Must spawn further back than floating menu (0.90m) and laterally offset to the right.
    EXPECT_LT(snap->pose.position.z, -1.40f);
    EXPECT_GT(snap->pose.position.x, 0.40f);
}

TEST(VrMenuStateTest, ClickStabilityDeadzoneAbsorbsSmallHandJitterAndAllowsDeliberateDrag) {
    VrMenuState state(1280, 800);
    state.setFloatingOpen(true, Pose{Vec3{0.0f, 1.5f, 0.0f}, Quat{}});

    VrMenuFrameInput in{};
    in.rightHand.poseValid = true;
    in.rightHand.grabHeld = true;
    in.rightFloatingHit = RaycastHit{Vec2{0.50f, 0.50f}, 0.9f}; // (640, 400)

    auto pressOut = state.step(in);
    EXPECT_NEAR(pressOut.pointerPx.x, 640.0f, 1e-2f);
    EXPECT_NEAR(pressOut.pointerPx.y, 400.0f, 1e-2f);

    // Small 8 px hand jitter while trigger held must stay locked at (640, 400).
    in.rightFloatingHit = RaycastHit{Vec2{(640.0f + 8.0f) / 1280.0f, 0.50f}, 0.9f};
    auto jitterOut = state.step(in);
    EXPECT_NEAR(jitterOut.pointerPx.x, 640.0f, 1e-2f);
    EXPECT_NEAR(jitterOut.pointerPx.y, 400.0f, 1e-2f);

    // Deliberate 80 px drag unlocks smoothly past the 14 px click-lock radius.
    in.rightFloatingHit = RaycastHit{Vec2{(640.0f + 80.0f) / 1280.0f, 0.50f}, 0.9f};
    auto dragOut = state.step(in);
    EXPECT_GT(dragOut.pointerPx.x, 660.0f);
}

} // namespace
} // namespace uvr
