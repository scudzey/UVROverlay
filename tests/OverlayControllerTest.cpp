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

TEST(OverlayControllerTest, ConcurrentMutationsAndBackgroundTickStressNeverDeadlocks) {
    test::MockVRBackend vr;
    test::MockCaptureBackend capture;
    vr.anchorWorldPoses_[TrackingAnchor::Hmd] = Pose{Vec3{0.0f, 1.6f, 0.0f}, Quat{}};

    std::atomic<int> callbackCount{0};
    {
        OverlayController controller(vr, capture);
        controller.setStateChangedCallback([&](OverlayId) { ++callbackCount; });

        const OverlayId idA = controller.addWindowOverlay(WindowInfo{301, L"Window A", L"a.exe"});
        const OverlayId idB = controller.addWindowOverlay(WindowInfo{302, L"Window B", L"b.exe"});
        ASSERT_NE(idA, kInvalidOverlayId);
        ASSERT_NE(idB, kInvalidOverlayId);

        controller.start(std::chrono::milliseconds(2));

        std::thread writerA([&]() {
            for (int i = 0; i < 150; ++i) {
                const float t = static_cast<float>(i) * 0.01f;
                controller.setPosition(idA, Vec3{t, 1.5f, -1.2f});
                controller.setEulerDegrees(idA, EulerDegrees{10.0f, -90.0f + static_cast<float>(i), 0.0f});
                controller.setWidthMeters(idA, 0.5f + t * 0.2f);
                controller.setAlpha(idA, 0.5f + 0.002f * static_cast<float>(i));
                if (i % 30 == 0) {
                    controller.recenterOverlay(idA, 1.3f);
                }
            }
        });

        std::thread writerB([&]() {
            for (int i = 0; i < 150; ++i) {
                controller.setVisible(idB, (i % 5) != 0);
                controller.setMoveLocked(idB, (i % 7) == 0);
                controller.setRefreshRateFps(idB, (i % 2 == 0) ? 30 : 60);
                const auto snap = controller.getOverlaySnapshot(idB);
                (void)snap;
            }
        });

        std::thread frameFeeder([&]() {
            int dummyTex = 0;
            for (int i = 0; i < 150; ++i) {
                capture.emitFrame(301, CapturedFrame{&dummyTex, 1280, 720});
                capture.emitFrame(302, CapturedFrame{&dummyTex, 1920, 1080});
            }
        });

        const OverlayId transientId = controller.addWindowOverlay(WindowInfo{303, L"Transient", L"t.exe"});
        ASSERT_NE(transientId, kInvalidOverlayId);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        EXPECT_TRUE(controller.removeOverlay(transientId));

        writerA.join();
        writerB.join();
        frameFeeder.join();
        controller.stop();
    }

    EXPECT_GT(callbackCount.load(), 100);
    EXPECT_TRUE(capture.sessions_.empty());
    EXPECT_EQ(vr.destroyedHandles_.size(), 3u);
}

} // namespace
} // namespace uvr
