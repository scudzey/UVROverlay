#include "MainWindow.h"
#include "OverlayController.h"
#include "OverlayViewModel.h"
#include "mocks/MockCaptureBackend.h"
#include "mocks/MockVRBackend.h"

#include <QApplication>
#include <QCoreApplication>

#include <gtest/gtest.h>

#include <array>
#include <atomic>
#include <thread>
#include <vector>

namespace uvr::ui {
namespace {

class StubWindowEnumerator final : public IWindowEnumerator {
public:
    std::vector<WindowInfo> enumerateWindows() const override { return {WindowInfo{501, L"Calculator", L"calc.exe"}}; }
};

QApplication& ensureQtApp() {
    static int argc = 1;
    static char appName[] = "uvr_ui_tests";
    static char* argv[] = {appName, nullptr};
    static QApplication app(argc, argv);
    return app;
}

TEST(OverlayViewModelTest, QueuedSignalDeliveryFromBackgroundThreadAndGimbalSafeRotation) {
    ensureQtApp();

    test::MockVRBackend vr;
    test::MockCaptureBackend capture;
    OverlayController controller(vr, capture);
    StubWindowEnumerator enumerator;
    OverlayViewModel viewModel(controller, enumerator);

    std::atomic<int> receivedSignals{0};
    quint64 lastOverlayId = 0;
    QObject::connect(&viewModel, &OverlayViewModel::overlayChanged, [&](quint64 id) {
        ++receivedSignals;
        lastOverlayId = id;
    });

    const OverlayId id = viewModel.addWindowOverlay(WindowInfo{501, L"Calculator", L"calc.exe"});
    ASSERT_NE(id, kInvalidOverlayId);
    QCoreApplication::processEvents();
    EXPECT_GE(receivedSignals.load(), 1);
    EXPECT_EQ(lastOverlayId, static_cast<quint64>(id));

    // Mutate from a worker thread and verify signal is marshaled safely to GUI thread.
    const int beforeBg = receivedSignals.load();
    std::thread worker([&]() { controller.setAlpha(id, 0.65f); });
    worker.join();
    QCoreApplication::processEvents();
    EXPECT_GT(receivedSignals.load(), beforeBg);

    // Sweep Yaw through +/-90 and +/-180 degrees via ViewModel without gimbal flips.
    constexpr std::array<float, 5> kYaws = {-170.0f, -90.0f, 0.0f, 90.0f, 170.0f};
    for (float yaw : kYaws) {
        viewModel.setEulerDegrees(id, EulerDegrees{20.0f, yaw, -10.0f});
        const auto snap = viewModel.overlay(id);
        ASSERT_TRUE(snap.has_value());
        const EulerDegrees euler = quatToEulerDegrees(snap->pose.orientation);
        EXPECT_NEAR(euler.pitchX, 20.0f, 0.25f);
        EXPECT_NEAR(euler.yawY, yaw, 0.25f);
        EXPECT_NEAR(euler.rollZ, -10.0f, 0.25f);
    }

    viewModel.removeOverlay(id);
    QCoreApplication::processEvents();
    EXPECT_TRUE(viewModel.overlays().empty());
}

TEST(OverlayViewModelTest, MainWindowSynchronizesOverlayLifecycleHeadless) {
    ensureQtApp();

    test::MockVRBackend vr;
    test::MockCaptureBackend capture;
    OverlayController controller(vr, capture);
    StubWindowEnumerator enumerator;
    OverlayViewModel viewModel(controller, enumerator);
    MainWindow window(viewModel);

    const OverlayId id = viewModel.addWindowOverlay(WindowInfo{601, L"Notepad", L"notepad.exe"});
    ASSERT_NE(id, kInvalidOverlayId);
    QCoreApplication::processEvents();

    viewModel.setWidthMeters(id, 1.4f);
    viewModel.setAlpha(id, 0.8f);
    viewModel.setCurvature(id, 0.25f);
    QCoreApplication::processEvents();

    const auto snap = viewModel.overlay(id);
    ASSERT_TRUE(snap.has_value());
    EXPECT_NEAR(snap->widthMeters, 1.4f, 1e-4f);
    EXPECT_NEAR(snap->alpha, 0.8f, 1e-4f);
    EXPECT_NEAR(snap->curvature, 0.25f, 1e-4f);

    viewModel.removeOverlay(id);
    QCoreApplication::processEvents();
    EXPECT_FALSE(viewModel.overlay(id).has_value());
}

TEST(OverlayViewModelTest, DestructionDuringConcurrentControllerMutationsNeverRaces) {
    ensureQtApp();

    test::MockVRBackend vr;
    test::MockCaptureBackend capture;
    OverlayController controller(vr, capture);
    StubWindowEnumerator enumerator;

    const OverlayId id = controller.addWindowOverlay(WindowInfo{701, L"Stress", L"stress.exe"});
    ASSERT_NE(id, kInvalidOverlayId);

    std::atomic<bool> stopWriter{false};
    std::thread writer([&]() {
        int i = 0;
        while (!stopWriter.load(std::memory_order_relaxed)) {
            controller.setAlpha(id, 0.2f + 0.01f * static_cast<float>(i % 70));
            ++i;
        }
    });

    for (int round = 0; round < 10; ++round) {
        OverlayViewModel viewModel(controller, enumerator);
        QCoreApplication::processEvents();
    }

    stopWriter.store(true, std::memory_order_relaxed);
    writer.join();
    QCoreApplication::processEvents();
}

} // namespace
} // namespace uvr::ui
