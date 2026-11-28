#pragma once

#include "D3DDeviceContext.h"
#include "MathTypes.h"

#include <array>
#include <cstdint>
#include <functional>

#include <d3d11_1.h>
#include <wrl/client.h>

struct ImGuiContext;

namespace uvr::vrmenu {

struct SurfacePointerInput {
    bool active = false;
    Vec2 posPx{};
    bool mouseDown = false;
    Vec2 scrollDelta{};
    bool drawLaserCursor = false;
};

// Offscreen double-buffered D3D11 render target + isolated Dear ImGui context for the In-VR menu.
class ImGuiD3D11Surface {
public:
    ImGuiD3D11Surface(capture::D3DDeviceContext& d3d, uint32_t widthPx = 1280, uint32_t heightPx = 800);
    ~ImGuiD3D11Surface();

    ImGuiD3D11Surface(const ImGuiD3D11Surface&) = delete;
    ImGuiD3D11Surface& operator=(const ImGuiD3D11Surface&) = delete;

    bool initialize();
    void shutdown();
    bool isInitialized() const { return initialized_; }

    uint32_t width() const { return width_; }
    uint32_t height() const { return height_; }

    ID3D11Texture2D* thumbnailTexture() const { return thumbnailTexture_.Get(); }
    uint32_t thumbnailSize() const { return kThumbSize; }

    // Renders one Dear ImGui frame into the next ping-pong D3D11 texture and returns it.
    ID3D11Texture2D* renderFrame(const SurfacePointerInput& pointer, float deltaTimeSec,
                                 const std::function<void()>& drawUi);

private:
    static constexpr size_t kRingSize = 2;
    static constexpr uint32_t kThumbSize = 256;

    bool createRenderTargets();
    bool createDashboardThumbnail();
    void applyVrDarkTheme();

    capture::D3DDeviceContext& d3d_;
    uint32_t width_ = 1280;
    uint32_t height_ = 800;
    bool initialized_ = false;

    ImGuiContext* context_ = nullptr;
    std::array<Microsoft::WRL::ComPtr<ID3D11Texture2D>, kRingSize> textures_;
    std::array<Microsoft::WRL::ComPtr<ID3D11RenderTargetView>, kRingSize> rtvs_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> thumbnailTexture_;
    size_t writeSlot_ = 0;

    bool prevMouseDown_ = false;
};

} // namespace uvr::vrmenu
