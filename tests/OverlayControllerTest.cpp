#include "OverlayController.h"
#include "mocks/MockCaptureBackend.h"
#include "mocks/MockVRBackend.h"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <thread>

namespace uvr {
namespace {

TEST(OverlayControllerTest, AddUpdateSubmitFrameAndRemoveLifecycle) {
    test::MockVRBackend vr;
    test::MockCaptureBackend capture;
    OverlayController controller(vr, capture);

    std::atomic<int> notifications{0};
    controller.setStateChangedCallback([&](OverlayId) { ++notifications; });

    const OverlayId id = controller.addWindowOverlay(WindowInfo{42, L"Notepad", L"notepad.exe"});
    ASSERT_NE(id, kInvalidOverlayId);
    EXPECT_EQ(capture.sessions_.size(), 1u);
    EXPECT_GE(notifications.load(), 1);

    // Simulate a captured 1920x1080 frame arriving from WGC.
    int dummyTexture = 0;
    capture.emitFrame(42, CapturedFrame{&dummyTexture, 1920, 1080});
    EXPECT_EQ(vr.textureSubmitCount_, 1);

    auto snap = controller.getOverlaySnapshot(id);
    ASSERT_TRUE(snap.has_value());
    EXPECT_NEAR(snap->aspectRatio, 1920.0f / 1080.0f, 1e-4f);

    // Move lock blocks pose mutations.
    EXPECT_TRUE(controller.setMoveLocked(id, true));
    EXPECT_FALSE(controller.setPosition(id, Vec3{1.0f, 2.0f, 3.0f}));
    EXPECT_TRUE(controller.setMoveLocked(id, false));
    EXPECT_TRUE(controller.setPosition(id, Vec3{0.25f, 0.1f, -0.9f}));

    EXPECT_TRUE(controller.removeOverlay(id));
    EXPECT_TRUE(capture.sessions_.empty());
    EXPECT_EQ(vr.destroyedHandles_.size(), 1u);
    EXPECT_FALSE(controller.getOverlaySnapshot(id).has_value());
}

TEST(OverlayControllerTest, StartStopAndDestructionNeverDeadlocks) {
    // Regression test for legacy WindowOverlay destructor deadlock.
    test::MockVRBackend vr;
    test::MockCaptureBackend capture;
    {
        OverlayController controller(vr, capture);
        controller.addWindowOverlay(WindowInfo{99, L"Chrome", L"chrome.exe"});
        controller.start(std::chrono::milliseconds(5));
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
        controller.stop();
    }
    EXPECT_TRUE(capture.sessions_.empty());
    EXPECT_EQ(vr.destroyedHandles_.size(), 1u);
}

TEST(OverlayControllerTest, ClosedWindowAutomaticallyRemovesOverlay) {
    test::MockVRBackend vr;
    test::MockCaptureBackend capture;
    OverlayController controller(vr, capture);

    const OverlayId id = controller.addWindowOverlay(WindowInfo{77, L"Discord", L"discord.exe"});
    ASSERT_NE(id, kInvalidOverlayId);

    capture.emitClosed(77);
    EXPECT_FALSE(controller.getOverlaySnapshot(id).has_value());
    EXPECT_EQ(vr.destroyedHandles_.size(), 1u);
}

TEST(OverlayControllerTest, IdleStepSkipsVrInputPollingWhenNoVisibleOverlays) {
    test::MockVRBackend vr;
    test::MockCaptureBackend capture;
    OverlayController controller(vr, capture);

    controller.stepInteractionOnce();
    EXPECT_EQ(vr.pollInputCount_, 0);

    const OverlayId id = controller.addWindowOverlay(WindowInfo{55, L"Terminal", L"wt.exe"});
    ASSERT_NE(id, kInvalidOverlayId);

    controller.stepInteractionOnce();
    EXPECT_EQ(vr.pollInputCount_, 1);

    EXPECT_TRUE(controller.setVisible(id, false));
    controller.stepInteractionOnce();
    EXPECT_EQ(vr.pollInputCount_, 1);
}

} // namespace
} // namespace uvr
