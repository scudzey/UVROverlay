#include "D3DDeviceContext.h"
#include "ImGuiD3D11Surface.h"
#include "OverlayController.h"
#include "VrMenuPresenter.h"
#include "VrMenuState.h"
#include "mocks/MockCaptureBackend.h"
#include "mocks/MockVRBackend.h"

#include <gtest/gtest.h>

#include <d3d11.h>
#include <wrl/client.h>

#include <cstdint>
#include <string>
#include <vector>

namespace uvr::vrmenu {
namespace {

class StubWindowEnumerator final : public IWindowEnumerator {
public:
    std::vector<WindowInfo> enumerateWindows() const override {
        return {
            WindowInfo{1001, L"Visual Studio Code", L"Code.exe"},
            WindowInfo{1002, L"Windows Terminal", L"WindowsTerminal.exe"},
        };
    }
};

uint64_t countNonBlackPixels(capture::D3DDeviceContext& d3d, ID3D11Texture2D* srcTexture) {
    D3D11_TEXTURE2D_DESC desc{};
    srcTexture->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.MiscFlags = 0;

    Microsoft::WRL::ComPtr<ID3D11Texture2D> staging;
    if (FAILED(d3d.device()->CreateTexture2D(&desc, nullptr, &staging)) || !staging) {
        return 0;
    }

    auto lock = d3d.lockContext();
    d3d.context()->CopyResource(staging.Get(), srcTexture);

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(d3d.context()->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) {
        return 0;
    }

    uint64_t nonBlack = 0;
    const auto* base = static_cast<const uint8_t*>(mapped.pData);
    for (UINT y = 0; y < desc.Height; ++y) {
        const uint8_t* row = base + static_cast<size_t>(y) * mapped.RowPitch;
        for (UINT x = 0; x < desc.Width; ++x) {
            const uint8_t r = row[x * 4 + 0];
            const uint8_t g = row[x * 4 + 1];
            const uint8_t b = row[x * 4 + 2];
            if (r > 5 || g > 5 || b > 5) {
                ++nonBlack;
            }
        }
    }

    d3d.context()->Unmap(staging.Get(), 0);
    return nonBlack;
}

TEST(VrMenuRenderTest, WarpSurfaceRendersNonBlankPingPongFramesAndDashboardThumbnail) {
    capture::D3DDeviceContext d3d;
    std::string err;
    ASSERT_TRUE(d3d.initializeWarp(err)) << err;
    ASSERT_TRUE(d3d.isInitialized());

    ImGuiD3D11Surface surface(d3d, 1280, 800);
    ASSERT_TRUE(surface.initialize());
    ASSERT_TRUE(surface.isInitialized());
    EXPECT_NE(surface.thumbnailTexture(), nullptr);

    test::MockVRBackend vr;
    test::MockCaptureBackend capture;
    OverlayController controller(vr, capture);
    const OverlayId id = controller.addWindowOverlay(WindowInfo{1001, L"Visual Studio Code", L"Code.exe"});
    ASSERT_NE(id, kInvalidOverlayId);

    StubWindowEnumerator enumerator;
    VrMenuPresenter presenter(controller, enumerator);
    VrMenuState menuState(1280, 800);
    VrMenuUiCallbacks callbacks{};

    SurfacePointerInput pointer{};
    pointer.active = true;
    pointer.posPx = Vec2{640.0f, 400.0f};
    pointer.drawLaserCursor = true;

    std::vector<ID3D11Texture2D*> renderedTextures;
    for (int i = 0; i < 4; ++i) {
        ID3D11Texture2D* tex = surface.renderFrame(
            pointer, 1.0f / 60.0f, [&]() { presenter.draw(menuState, VrMenuMode::Floating, callbacks); });
        ASSERT_NE(tex, nullptr);
        renderedTextures.push_back(tex);
    }

    // Verify 2-slot double-buffered ping-pong alternation.
    EXPECT_NE(renderedTextures[0], renderedTextures[1]);
    EXPECT_EQ(renderedTextures[0], renderedTextures[2]);
    EXPECT_EQ(renderedTextures[1], renderedTextures[3]);

    // Verify ImGui actually rasterized visible UI pixels onto the WARP D3D11 render target.
    const uint64_t nonBlack = countNonBlackPixels(d3d, renderedTextures.back());
    EXPECT_GT(nonBlack, 50000u);

    surface.shutdown();
    d3d.shutdown();
}

} // namespace
} // namespace uvr::vrmenu
