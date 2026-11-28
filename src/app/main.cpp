#include "D3DDeviceContext.h"
#include "MainWindow.h"
#include "OpenVRBackend.h"
#include "OverlayController.h"
#include "OverlayViewModel.h"
#include "VrMenuHost.h"
#include "WgcCaptureBackend.h"
#include "WindowEnumerator.h"

#include <QApplication>
#include <QMessageBox>
#include <QString>
#include <QWidget>

#include <Windows.h>
#include <winrt/base.h>

#include <filesystem>
#include <string>
#include <string_view>

namespace {

std::filesystem::path getExecutableDirectory() {
    wchar_t pathBuf[MAX_PATH]{};
    const DWORD len = GetModuleFileNameW(nullptr, pathBuf, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return std::filesystem::current_path();
    }
    return std::filesystem::path(pathBuf).parent_path();
}

bool hasCliFlag(int argc, char* argv[], std::string_view flag) {
    for (int i = 1; i < argc; ++i) {
        if (argv[i] && std::string_view(argv[i]) == flag) {
            return true;
        }
    }
    return false;
}

int runSmokeTest(const std::filesystem::path& manifestPath) {
    if (!std::filesystem::exists(manifestPath)) {
        return 2;
    }

    uvr::capture::D3DDeviceContext d3d;
    std::string d3dErr;
    if (!d3d.initializeWarp(d3dErr)) {
        return 3;
    }
    d3d.shutdown();

    // Instantiate a real QWidget to verify Qt6Widgets + Windows platform plugin loaded cleanly.
    QWidget probe;
    probe.setWindowTitle(QStringLiteral("UVROverlay Smoke Probe"));
    return probe.windowTitle().isEmpty() ? 4 : 0;
}

} // namespace

int main(int argc, char* argv[]) {
    winrt::init_apartment(winrt::apartment_type::single_threaded);

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("UVROverlay"));
    app.setApplicationVersion(QStringLiteral(UVR_APP_VERSION));

    const auto manifestPath = getExecutableDirectory() / "assets" / "input" / "actions.json";

    if (hasCliFlag(argc, argv, "--version")) {
        return 0;
    }

    if (hasCliFlag(argc, argv, "--smoke-test")) {
        return runSmokeTest(manifestPath);
    }

    uvr::openvr::OpenVRBackend vrBackend(manifestPath);
    std::string vrErr;
    if (!vrBackend.initialize(vrErr)) {
        QMessageBox::critical(
            nullptr, QStringLiteral("SteamVR / OpenVR Error"),
            QStringLiteral("Failed to initialize OpenVR overlay runtime:\n%1\n\nPlease ensure SteamVR is running.")
                .arg(QString::fromStdString(vrErr)));
        return 1;
    }

    uvr::capture::D3DDeviceContext d3d;
    std::string d3dErr;
    if (!d3d.initialize(vrBackend.getRecommendedAdapterIndex(), d3dErr)) {
        QMessageBox::critical(
            nullptr, QStringLiteral("Direct3D 11 Error"),
            QStringLiteral("Failed to initialize Direct3D 11 device:\n%1").arg(QString::fromStdString(d3dErr)));
        vrBackend.shutdown();
        return 1;
    }

    uvr::capture::WgcCaptureBackend captureBackend(d3d);
    uvr::capture::WindowEnumerator windowEnumerator;
    uvr::OverlayController controller(vrBackend, captureBackend);
    uvr::vrmenu::VrMenuHost vrMenu(d3d, vrBackend, controller, windowEnumerator);
    uvr::ui::OverlayViewModel viewModel(controller, windowEnumerator);
    uvr::ui::MainWindow mainWindow(viewModel);

    controller.start();
    vrMenu.start();
    mainWindow.show();

    const int exitCode = app.exec();

    // Deterministic, deadlock-free shutdown order.
    vrMenu.stop();
    controller.stop();
    controller.removeAllOverlays();
    captureBackend.stopAll();
    vrBackend.shutdown();
    d3d.shutdown();
    return exitCode;
}
