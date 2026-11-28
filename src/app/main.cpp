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

#include <Windows.h>
#include <winrt/base.h>

#include <filesystem>
#include <string>

namespace {

std::filesystem::path getExecutableDirectory() {
    wchar_t pathBuf[MAX_PATH]{};
    const DWORD len = GetModuleFileNameW(nullptr, pathBuf, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return std::filesystem::current_path();
    }
    return std::filesystem::path(pathBuf).parent_path();
}

} // namespace

int main(int argc, char* argv[]) {
    winrt::init_apartment(winrt::apartment_type::single_threaded);

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("UVROverlay"));
    app.setApplicationVersion(QStringLiteral(UVR_APP_VERSION));

    const auto manifestPath = getExecutableDirectory() / "assets" / "input" / "actions.json";

    uvr::openvr::OpenVRBackend vrBackend(manifestPath);
    std::string vrErr;
    if (!vrBackend.initialize(vrErr)) {
        QMessageBox::critical(
            nullptr,
            QStringLiteral("SteamVR / OpenVR Error"),
            QStringLiteral("Failed to initialize OpenVR overlay runtime:\n%1\n\nPlease ensure SteamVR is running.")
                .arg(QString::fromStdString(vrErr)));
        return 1;
    }

    uvr::capture::D3DDeviceContext d3d;
    std::string d3dErr;
    if (!d3d.initialize(vrBackend.getRecommendedAdapterIndex(), d3dErr)) {
        QMessageBox::critical(
            nullptr,
            QStringLiteral("Direct3D 11 Error"),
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
