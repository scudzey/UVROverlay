#include "ImGuiD3D11Surface.h"

#include <imgui.h>
#include <imgui_impl_dx11.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <filesystem>
#include <vector>

namespace uvr::vrmenu {

ImGuiD3D11Surface::ImGuiD3D11Surface(capture::D3DDeviceContext& d3d, uint32_t widthPx, uint32_t heightPx)
    : d3d_(d3d), width_(std::max(widthPx, 320u)), height_(std::max(heightPx, 240u)) {}

ImGuiD3D11Surface::~ImGuiD3D11Surface() {
    shutdown();
}

bool ImGuiD3D11Surface::initialize() {
    if (initialized_) {
        return true;
    }
    if (!d3d_.isInitialized()) {
        return false;
    }

    if (!createRenderTargets() || !createDashboardThumbnail()) {
        shutdown();
        return false;
    }

    context_ = ImGui::CreateContext();
    ImGui::SetCurrentContext(context_);

    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.DisplaySize = ImVec2(static_cast<float>(width_), static_cast<float>(height_));

    // Load crisp Segoe UI vector font on Windows for high VR legibility; fall back to default.
    const std::filesystem::path segoePath = "C:\\Windows\\Fonts\\segoeui.ttf";
    std::error_code ec;
    if (std::filesystem::exists(segoePath, ec)) {
        io.Fonts->AddFontFromFileTTF(segoePath.string().c_str(), 25.0f);
    } else {
        ImFontConfig cfg{};
        cfg.SizePixels = 26.0f;
        io.Fonts->AddFontDefault(&cfg);
    }

    applyVrDarkTheme();

    {
        auto ctxLock = d3d_.lockContext();
        if (!ImGui_ImplDX11_Init(d3d_.device(), d3d_.context())) {
            shutdown();
            return false;
        }
    }

    initialized_ = true;
    return true;
}

void ImGuiD3D11Surface::shutdown() {
    if (context_) {
        ImGui::SetCurrentContext(context_);
        if (initialized_) {
            auto ctxLock = d3d_.lockContext();
            ImGui_ImplDX11_Shutdown();
        }
        ImGui::DestroyContext(context_);
        context_ = nullptr;
    }
    for (auto& rtv : rtvs_) {
        rtv.Reset();
    }
    for (auto& tex : textures_) {
        tex.Reset();
    }
    thumbnailTexture_.Reset();
    writeSlot_ = 0;
    prevMouseDown_ = false;
    initialized_ = false;
}

bool ImGuiD3D11Surface::createRenderTargets() {
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width_;
    desc.Height = height_;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

    auto ctxLock = d3d_.lockContext();
    for (size_t i = 0; i < kRingSize; ++i) {
        if (FAILED(d3d_.device()->CreateTexture2D(&desc, nullptr, &textures_[i])) || !textures_[i]) {
            return false;
        }
        if (FAILED(d3d_.device()->CreateRenderTargetView(textures_[i].Get(), nullptr, &rtvs_[i])) || !rtvs_[i]) {
            return false;
        }
    }
    return true;
}

bool ImGuiD3D11Surface::createDashboardThumbnail() {
    // Generate a crisp 256x256 dark-slate + cyan dual-overlay icon for the SteamVR Dashboard tab.
    std::vector<uint32_t> pixels(static_cast<size_t>(kThumbSize) * kThumbSize, 0xFF141B29u);

    auto setPixel = [&](int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
        if (x < 0 || y < 0 || x >= static_cast<int>(kThumbSize) || y >= static_cast<int>(kThumbSize)) {
            return;
        }
        // DXGI_FORMAT_B8G8R8A8_UNORM little-endian layout: B, G, R, A.
        const uint32_t bgra = static_cast<uint32_t>(b) | (static_cast<uint32_t>(g) << 8) |
                              (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(a) << 24);
        pixels[static_cast<size_t>(y) * kThumbSize + static_cast<size_t>(x)] = bgra;
    };

    auto drawRect = [&](int x0, int y0, int x1, int y1, uint8_t r, uint8_t g, uint8_t b) {
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) {
                setPixel(x, y, r, g, b);
            }
        }
    };

    auto drawBorder = [&](int x0, int y0, int x1, int y1, int t, uint8_t r, uint8_t g, uint8_t b) {
        drawRect(x0, y0, x1, y0 + t, r, g, b);
        drawRect(x0, y1 - t, x1, y1, r, g, b);
        drawRect(x0, y0, x0 + t, y1, r, g, b);
        drawRect(x1 - t, y0, x1, y1, r, g, b);
    };

    // Outer cyan frame
    drawBorder(10, 10, 246, 246, 8, 56, 189, 248);

    // Back floating overlay card (slate-blue)
    drawRect(36, 48, 178, 152, 30, 58, 95);
    drawBorder(36, 48, 178, 152, 6, 96, 165, 250);
    drawRect(36, 48, 178, 70, 56, 189, 248);

    // Front overlapping overlay card (bright cyan/white accent)
    drawRect(78, 104, 220, 208, 22, 33, 52);
    drawBorder(78, 104, 220, 208, 6, 56, 232, 255);
    drawRect(78, 104, 220, 128, 34, 211, 238);
    // Content lines inside front overlay
    drawRect(98, 146, 196, 158, 226, 232, 240);
    drawRect(98, 170, 172, 182, 148, 163, 184);

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = kThumbSize;
    desc.Height = kThumbSize;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA initData{};
    initData.pSysMem = pixels.data();
    initData.SysMemPitch = kThumbSize * 4;

    auto ctxLock = d3d_.lockContext();
    return SUCCEEDED(d3d_.device()->CreateTexture2D(&desc, &initData, &thumbnailTexture_)) &&
           thumbnailTexture_ != nullptr;
}

void ImGuiD3D11Surface::applyVrDarkTheme() {
    ImGui::StyleColorsDark();
    ImGuiStyle& s = ImGui::GetStyle();

    s.WindowPadding = ImVec2(20.0f, 18.0f);
    s.FramePadding = ImVec2(14.0f, 10.0f);
    s.ItemSpacing = ImVec2(12.0f, 12.0f);
    s.ItemInnerSpacing = ImVec2(10.0f, 8.0f);
    s.ScrollbarSize = 24.0f;
    s.GrabMinSize = 26.0f;

    s.WindowRounding = 0.0f;
    s.ChildRounding = 10.0f;
    s.FrameRounding = 8.0f;
    s.GrabRounding = 8.0f;
    s.ScrollbarRounding = 10.0f;
    s.WindowBorderSize = 0.0f;
    s.ChildBorderSize = 1.0f;

    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0.06f, 0.08f, 0.12f, 1.00f);
    c[ImGuiCol_ChildBg] = ImVec4(0.09f, 0.12f, 0.18f, 1.00f);
    c[ImGuiCol_Border] = ImVec4(0.20f, 0.28f, 0.40f, 0.85f);
    c[ImGuiCol_Text] = ImVec4(0.94f, 0.96f, 0.99f, 1.00f);
    c[ImGuiCol_TextDisabled] = ImVec4(0.56f, 0.64f, 0.74f, 1.00f);

    c[ImGuiCol_FrameBg] = ImVec4(0.14f, 0.19f, 0.28f, 1.00f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.19f, 0.27f, 0.39f, 1.00f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.22f, 0.33f, 0.48f, 1.00f);

    c[ImGuiCol_Button] = ImVec4(0.15f, 0.22f, 0.33f, 1.00f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.16f, 0.46f, 0.68f, 1.00f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.13f, 0.60f, 0.86f, 1.00f);

    c[ImGuiCol_Header] = ImVec4(0.14f, 0.38f, 0.56f, 0.90f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.18f, 0.50f, 0.72f, 1.00f);
    c[ImGuiCol_HeaderActive] = ImVec4(0.14f, 0.62f, 0.88f, 1.00f);

    c[ImGuiCol_SliderGrab] = ImVec4(0.22f, 0.74f, 0.97f, 1.00f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.45f, 0.86f, 1.00f, 1.00f);
    c[ImGuiCol_CheckMark] = ImVec4(0.22f, 0.82f, 0.97f, 1.00f);
    c[ImGuiCol_Separator] = ImVec4(0.20f, 0.28f, 0.40f, 0.80f);
}

ID3D11Texture2D* ImGuiD3D11Surface::renderFrame(const SurfacePointerInput& pointer, float deltaTimeSec,
                                                const std::function<void()>& drawUi) {
    if (!initialized_ || !context_) {
        return nullptr;
    }

    ImGui::SetCurrentContext(context_);
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(static_cast<float>(width_), static_cast<float>(height_));
    io.DeltaTime = std::clamp(deltaTimeSec, 1.0f / 240.0f, 0.25f);

    if (pointer.active) {
        io.AddMousePosEvent(pointer.posPx.x, pointer.posPx.y);
    } else {
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    }
    if (pointer.mouseDown != prevMouseDown_) {
        io.AddMouseButtonEvent(0, pointer.mouseDown);
        prevMouseDown_ = pointer.mouseDown;
    }
    if (std::abs(pointer.scrollDelta.x) > 1e-4f || std::abs(pointer.scrollDelta.y) > 1e-4f) {
        io.AddMouseWheelEvent(pointer.scrollDelta.x, pointer.scrollDelta.y);
    }

    ImGui_ImplDX11_NewFrame();
    ImGui::NewFrame();

    if (drawUi) {
        drawUi();
    }

    if (pointer.drawLaserCursor && pointer.active) {
        ImDrawList* fg = ImGui::GetForegroundDrawList();
        const ImVec2 pt(pointer.posPx.x, pointer.posPx.y);
        const ImU32 fill = pointer.mouseDown ? IM_COL32(56, 232, 255, 255) : IM_COL32(255, 255, 255, 235);
        fg->AddCircleFilled(pt, pointer.mouseDown ? 9.0f : 7.0f, fill, 24);
        fg->AddCircle(pt, 13.0f, IM_COL32(56, 189, 248, 220), 24, 2.5f);
    }

    ImGui::Render();

    auto ctxLock = d3d_.lockContext();
    const size_t slot = writeSlot_;
    writeSlot_ = (writeSlot_ + 1) % kRingSize;

    ID3D11RenderTargetView* rtv = rtvs_[slot].Get();
    constexpr float kClearColor[4] = {0.06f, 0.08f, 0.12f, 1.0f};
    d3d_.context()->OMSetRenderTargets(1, &rtv, nullptr);

    D3D11_VIEWPORT vp{};
    vp.TopLeftX = 0.0f;
    vp.TopLeftY = 0.0f;
    vp.Width = static_cast<float>(width_);
    vp.Height = static_cast<float>(height_);
    vp.MinDepth = 0.0f;
    vp.MaxDepth = 1.0f;
    d3d_.context()->RSSetViewports(1, &vp);
    d3d_.context()->ClearRenderTargetView(rtv, kClearColor);

    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

    ID3D11RenderTargetView* nullRtv = nullptr;
    d3d_.context()->OMSetRenderTargets(1, &nullRtv, nullptr);
    d3d_.context()->Flush();
    return textures_[slot].Get();
}

} // namespace uvr::vrmenu
