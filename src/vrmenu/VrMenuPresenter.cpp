#include "VrMenuPresenter.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace uvr::vrmenu {
namespace {

std::string wideToUtf8(const std::wstring& ws) {
    std::string out;
    out.reserve(ws.size());
    for (wchar_t ch : ws) {
        const uint32_t cp = static_cast<uint32_t>(ch);
        if (cp < 0x80u) {
            out.push_back(static_cast<char>(cp));
        } else if (cp < 0x800u) {
            out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else {
            out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        }
    }
    return out;
}

const char* anchorLabel(TrackingAnchor anchor) {
    switch (anchor) {
    case TrackingAnchor::World:
        return "World";
    case TrackingAnchor::Hmd:
        return "HMD";
    case TrackingAnchor::LeftHand:
        return "Left Hand";
    case TrackingAnchor::RightHand:
        return "Right Hand";
    }
    return "HMD";
}

bool drawAccentButton(const char* label, bool active, const ImVec2& size = ImVec2(0.0f, 46.0f)) {
    if (active) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.11f, 0.56f, 0.80f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.16f, 0.65f, 0.90f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.20f, 0.72f, 0.96f, 1.00f));
    }
    const bool clicked = ImGui::Button(label, size);
    if (active) {
        ImGui::PopStyleColor(3);
    }
    return clicked;
}

} // namespace

VrMenuPresenter::VrMenuPresenter(OverlayController& controller, const IWindowEnumerator& windowEnumerator)
    : controller_(controller), windowEnumerator_(windowEnumerator) {}

void VrMenuPresenter::refreshAvailableWindows() {
    cachedWindows_ = windowEnumerator_.enumerateWindows();
}

void VrMenuPresenter::draw(VrMenuState& menuState, VrMenuMode activeMode, const VrMenuUiCallbacks& callbacks) {
    const auto overlays = controller_.getOverlaySnapshots();

    // Keep selectedOverlayId valid if an overlay was removed or closed.
    const OverlayState* selected = nullptr;
    for (const auto& ovl : overlays) {
        if (ovl.id == menuState.selectedOverlayId()) {
            selected = &ovl;
            break;
        }
    }
    if (!selected && !overlays.empty()) {
        menuState.setSelectedOverlayId(overlays.front().id);
        selected = &overlays.front();
    } else if (overlays.empty()) {
        menuState.setSelectedOverlayId(kInvalidOverlayId);
    }

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(static_cast<float>(menuState.widthPx()), static_cast<float>(menuState.heightPx())),
                             ImGuiCond_Always);

    constexpr ImGuiWindowFlags kRootFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                            ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings |
                                            ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::Begin("UVROverlayVRMenu", nullptr, kRootFlags);

    drawHeader(menuState, activeMode, overlays.size(), callbacks);
    ImGui::Separator();
    ImGui::Spacing();

    const float availH = ImGui::GetContentRegionAvail().y;
    ImGui::BeginChild("LeftPane", ImVec2(370.0f, availH), true);
    drawOverlayListPane(menuState, overlays);
    ImGui::EndChild();

    ImGui::SameLine();

    ImGui::BeginChild("RightPane", ImVec2(0.0f, availH), true);
    if (menuState.isWindowPickerOpen()) {
        drawWindowPickerPane(menuState);
    } else if (selected) {
        drawInspectorPane(menuState, *selected);
    } else {
        ImGui::Spacing();
        ImGui::TextDisabled("No active window overlays.");
        ImGui::Spacing();
        ImGui::TextWrapped("Click '+ Add Window' on the left to capture any desktop window into VR.");
        ImGui::Spacing();
        if (drawAccentButton("+ Add Window", true, ImVec2(240.0f, 54.0f))) {
            refreshAvailableWindows();
            menuState.setWindowPickerOpen(true);
        }
    }
    ImGui::EndChild();

    ImGui::End();
}

void VrMenuPresenter::drawHeader(VrMenuState& menuState, VrMenuMode activeMode, size_t overlayCount,
                                 const VrMenuUiCallbacks& callbacks) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(ImVec4(0.22f, 0.80f, 0.98f, 1.0f), "UVROverlay");
    ImGui::SameLine();
    ImGui::TextDisabled("  |  %zu active overlay%s  |  Mode: %s", overlayCount, overlayCount == 1 ? "" : "s",
                        activeMode == VrMenuMode::Dashboard ? "SteamVR Dashboard" : "Floating In-Game");

    const float buttonW = 240.0f;
    ImGui::SameLine(std::max(500.0f, ImGui::GetWindowWidth() - buttonW - 28.0f));
    if (activeMode == VrMenuMode::Dashboard) {
        const char* label = menuState.isFloatingOpen() ? "Floating: Pinned" : "Pin Floating In-Game";
        if (drawAccentButton(label, menuState.isFloatingOpen(), ImVec2(buttonW, 44.0f))) {
            if (callbacks.onToggleFloatingRequested) {
                callbacks.onToggleFloatingRequested();
            }
            menuState.markDirty();
        }
    } else {
        if (ImGui::Button("Close Floating Menu", ImVec2(buttonW, 44.0f))) {
            if (callbacks.onCloseFloatingRequested) {
                callbacks.onCloseFloatingRequested();
            }
            menuState.markDirty();
        }
    }
}

void VrMenuPresenter::drawOverlayListPane(VrMenuState& menuState, const std::vector<OverlayState>& overlays) {
    ImGui::Text("Active Overlays");
    ImGui::Spacing();

    const float halfW = (ImGui::GetContentRegionAvail().x - 12.0f) * 0.5f;
    if (drawAccentButton("+ Add Window", menuState.isWindowPickerOpen(), ImVec2(halfW, 48.0f))) {
        refreshAvailableWindows();
        menuState.setWindowPickerOpen(true);
    }
    ImGui::SameLine();

    const bool canRemove = (menuState.selectedOverlayId() != kInvalidOverlayId);
    ImGui::BeginDisabled(!canRemove);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.17f, 0.22f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.70f, 0.22f, 0.28f, 1.0f));
    if (ImGui::Button("- Remove", ImVec2(halfW, 48.0f))) {
        controller_.removeOverlay(menuState.selectedOverlayId());
        menuState.markDirty();
    }
    ImGui::PopStyleColor(2);
    ImGui::EndDisabled();

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::BeginChild("OverlayScroll", ImVec2(0.0f, 0.0f), false);
    for (const auto& ovl : overlays) {
        ImGui::PushID(static_cast<int>(ovl.id));
        const bool isSelected = (ovl.id == menuState.selectedOverlayId() && !menuState.isWindowPickerOpen());
        const std::string title = wideToUtf8(ovl.title);
        std::string label = (ovl.visible ? "[ON]  " : "[OFF] ") + (title.empty() ? "Untitled Window" : title);
        if (label.size() > 28) {
            label = label.substr(0, 25) + "...";
        }

        if (ImGui::Selectable(label.c_str(), isSelected, 0, ImVec2(0.0f, 48.0f))) {
            menuState.setSelectedOverlayId(ovl.id);
            menuState.setWindowPickerOpen(false);
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
}

void VrMenuPresenter::drawWindowPickerPane(VrMenuState& menuState) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(ImVec4(0.22f, 0.80f, 0.98f, 1.0f), "Select a Desktop Window to Capture");
    ImGui::SameLine(std::max(380.0f, ImGui::GetContentRegionAvail().x - 240.0f));
    if (ImGui::Button("Refresh", ImVec2(120.0f, 42.0f))) {
        refreshAvailableWindows();
        menuState.markDirty();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(110.0f, 42.0f))) {
        menuState.setWindowPickerOpen(false);
    }

    ImGui::Separator();
    ImGui::Spacing();

    ImGui::BeginChild("WindowPickerScroll", ImVec2(0.0f, 0.0f), false);
    if (cachedWindows_.empty()) {
        ImGui::TextDisabled("No capturable desktop windows found. Click Refresh.");
    }
    for (size_t i = 0; i < cachedWindows_.size(); ++i) {
        const auto& win = cachedWindows_[i];
        ImGui::PushID(static_cast<int>(i));
        std::string row = wideToUtf8(win.title);
        if (!win.executableName.empty()) {
            row += "  [" + wideToUtf8(win.executableName) + "]";
        }
        if (ImGui::Button(row.c_str(), ImVec2(ImGui::GetContentRegionAvail().x - 8.0f, 52.0f))) {
            const OverlayId created = controller_.addWindowOverlay(win);
            if (created != kInvalidOverlayId) {
                menuState.setSelectedOverlayId(created);
                menuState.setWindowPickerOpen(false);
            }
            menuState.markDirty();
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
}

void VrMenuPresenter::drawInspectorPane(VrMenuState& menuState, const OverlayState& overlay) {
    const std::string title = wideToUtf8(overlay.title);
    const std::string exe = wideToUtf8(overlay.executableName);
    ImGui::TextWrapped("%s", title.empty() ? "Untitled Window" : title.c_str());
    if (!exe.empty()) {
        ImGui::TextDisabled("%s  |  Anchor: %s", exe.c_str(), anchorLabel(overlay.anchor));
    }
    ImGui::Spacing();

    // Quick Action Bar: Show/Hide, Recenter, Lock Movement
    const float btnW = (ImGui::GetContentRegionAvail().x - 24.0f) / 3.0f;
    if (drawAccentButton(overlay.visible ? "Visible: ON" : "Visible: OFF", overlay.visible, ImVec2(btnW, 48.0f))) {
        controller_.setVisible(overlay.id, !overlay.visible);
        menuState.markDirty();
    }
    ImGui::SameLine();
    if (ImGui::Button("Recenter in Front", ImVec2(btnW, 48.0f))) {
        controller_.recenterOverlay(overlay.id);
        menuState.markDirty();
    }
    ImGui::SameLine();
    if (drawAccentButton(overlay.moveLocked ? "Movement: LOCKED" : "Lock Movement", overlay.moveLocked,
                         ImVec2(btnW, 48.0f))) {
        controller_.setMoveLocked(overlay.id, !overlay.moveLocked);
        menuState.markDirty();
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // Tracking Anchor Segmented Buttons
    ImGui::Text("Tracking Anchor");
    const float anchorW = (ImGui::GetContentRegionAvail().x - 36.0f) * 0.25f;
    constexpr TrackingAnchor kAnchors[4] = {
        TrackingAnchor::World,
        TrackingAnchor::Hmd,
        TrackingAnchor::LeftHand,
        TrackingAnchor::RightHand,
    };
    for (int i = 0; i < 4; ++i) {
        if (i > 0) {
            ImGui::SameLine();
        }
        if (drawAccentButton(anchorLabel(kAnchors[i]), overlay.anchor == kAnchors[i], ImVec2(anchorW, 46.0f))) {
            controller_.setTrackingAnchor(overlay.id, kAnchors[i]);
            menuState.markDirty();
        }
    }

    ImGui::Spacing();

    // Width (m) slider with +/- step buttons
    {
        float width = overlay.widthMeters;
        ImGui::Text("Width (meters)");
        if (ImGui::Button("-##w", ImVec2(52.0f, 44.0f))) {
            controller_.setWidthMeters(overlay.id, width - 0.10f);
            menuState.markDirty();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 64.0f);
        if (ImGui::SliderFloat("##widthSlider", &width, 0.10f, 4.00f, "%.2f m", ImGuiSliderFlags_NoInput)) {
            controller_.setWidthMeters(overlay.id, width);
            menuState.markDirty();
        }
        ImGui::SameLine();
        if (ImGui::Button("+##w", ImVec2(52.0f, 44.0f))) {
            controller_.setWidthMeters(overlay.id, width + 0.10f);
            menuState.markDirty();
        }
    }

    // Opacity (%) slider with +/- step buttons
    {
        int opacityPct = static_cast<int>(std::lround(overlay.alpha * 100.0f));
        ImGui::Text("Opacity");
        if (ImGui::Button("-##a", ImVec2(52.0f, 44.0f))) {
            controller_.setAlpha(overlay.id, static_cast<float>(opacityPct - 5) / 100.0f);
            menuState.markDirty();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 64.0f);
        if (ImGui::SliderInt("##opacitySlider", &opacityPct, 5, 100, "%d%%", ImGuiSliderFlags_NoInput)) {
            controller_.setAlpha(overlay.id, static_cast<float>(opacityPct) / 100.0f);
            menuState.markDirty();
        }
        ImGui::SameLine();
        if (ImGui::Button("+##a", ImVec2(52.0f, 44.0f))) {
            controller_.setAlpha(overlay.id, static_cast<float>(opacityPct + 5) / 100.0f);
            menuState.markDirty();
        }
    }

    // Curvature (%) slider with +/- step buttons
    {
        int curvPct = static_cast<int>(std::lround(overlay.curvature * 100.0f));
        ImGui::Text("Curvature");
        if (ImGui::Button("-##c", ImVec2(52.0f, 44.0f))) {
            controller_.setCurvature(overlay.id, static_cast<float>(curvPct - 5) / 100.0f);
            menuState.markDirty();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 64.0f);
        if (ImGui::SliderInt("##curvSlider", &curvPct, 0, 100, "%d%%", ImGuiSliderFlags_NoInput)) {
            controller_.setCurvature(overlay.id, static_cast<float>(curvPct) / 100.0f);
            menuState.markDirty();
        }
        ImGui::SameLine();
        if (ImGui::Button("+##c", ImVec2(52.0f, 44.0f))) {
            controller_.setCurvature(overlay.id, static_cast<float>(curvPct + 5) / 100.0f);
            menuState.markDirty();
        }
    }

    ImGui::Spacing();

    // Refresh Rate Pills
    ImGui::Text("Capture Refresh Rate");
    const float fpsW = (ImGui::GetContentRegionAvail().x - 12.0f * 6.0f) / 7.0f;
    for (size_t i = 0; i < kSupportedRefreshRatesFps.size(); ++i) {
        if (i > 0) {
            ImGui::SameLine();
        }
        const int fps = kSupportedRefreshRatesFps[i];
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%d", fps);
        if (drawAccentButton(buf, overlay.refreshRateFps == fps, ImVec2(fpsW, 44.0f))) {
            controller_.setRefreshRateFps(overlay.id, fps);
            menuState.markDirty();
        }
    }

    ImGui::Spacing();
    if (ImGui::Button(showFineTransform_ ? "Hide Fine Position / Rotation" : "Fine Position / Rotation...",
                      ImVec2(ImGui::GetContentRegionAvail().x, 42.0f))) {
        showFineTransform_ = !showFineTransform_;
        menuState.markDirty();
    }

    if (showFineTransform_) {
        ImGui::Spacing();
        ImGui::BeginDisabled(overlay.moveLocked);
        Vec3 pos = overlay.pose.position;
        const float axisW = (ImGui::GetContentRegionAvail().x - 24.0f) / 3.0f;

        ImGui::SetNextItemWidth(axisW);
        if (ImGui::SliderFloat("##posX", &pos.x, -3.0f, 3.0f, "X: %.2fm", ImGuiSliderFlags_NoInput)) {
            controller_.setPosition(overlay.id, pos);
            menuState.markDirty();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(axisW);
        if (ImGui::SliderFloat("##posY", &pos.y, -2.0f, 3.0f, "Y: %.2fm", ImGuiSliderFlags_NoInput)) {
            controller_.setPosition(overlay.id, pos);
            menuState.markDirty();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(axisW);
        if (ImGui::SliderFloat("##posZ", &pos.z, -4.0f, 1.0f, "Z: %.2fm", ImGuiSliderFlags_NoInput)) {
            controller_.setPosition(overlay.id, pos);
            menuState.markDirty();
        }

        EulerDegrees euler = quatToEulerDegrees(overlay.pose.orientation);
        ImGui::SetNextItemWidth(axisW);
        if (ImGui::SliderFloat("##rotX", &euler.pitchX, -89.0f, 89.0f, "Pitch: %.0f", ImGuiSliderFlags_NoInput)) {
            controller_.setEulerDegrees(overlay.id, euler);
            menuState.markDirty();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(axisW);
        if (ImGui::SliderFloat("##rotY", &euler.yawY, -180.0f, 180.0f, "Yaw: %.0f", ImGuiSliderFlags_NoInput)) {
            controller_.setEulerDegrees(overlay.id, euler);
            menuState.markDirty();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(axisW);
        if (ImGui::SliderFloat("##rotZ", &euler.rollZ, -180.0f, 180.0f, "Roll: %.0f", ImGuiSliderFlags_NoInput)) {
            controller_.setEulerDegrees(overlay.id, euler);
            menuState.markDirty();
        }
        ImGui::EndDisabled();
    }
}

} // namespace uvr::vrmenu
