#pragma once

#include "ICaptureBackend.h"
#include "OverlayController.h"
#include "VrMenuState.h"

#include <functional>
#include <vector>

namespace uvr::vrmenu {

struct VrMenuUiCallbacks {
    std::function<void()> onToggleFloatingRequested;
    std::function<void()> onCloseFloatingRequested;
};

// Draws the VR-first dark Dear ImGui UI with full overlay management parity.
class VrMenuPresenter {
public:
    VrMenuPresenter(OverlayController& controller, const IWindowEnumerator& windowEnumerator);

    void draw(VrMenuState& menuState, VrMenuMode activeMode, const VrMenuUiCallbacks& callbacks);

private:
    void refreshAvailableWindows();
    void drawHeader(VrMenuState& menuState, VrMenuMode activeMode, size_t overlayCount,
                    const VrMenuUiCallbacks& callbacks);
    void drawOverlayListPane(VrMenuState& menuState, const std::vector<OverlayState>& overlays);
    void drawWindowPickerPane(VrMenuState& menuState);
    void drawInspectorPane(VrMenuState& menuState, const OverlayState& overlay);

    OverlayController& controller_;
    const IWindowEnumerator& windowEnumerator_;
    std::vector<WindowInfo> cachedWindows_;
    bool showFineTransform_ = false;
};

} // namespace uvr::vrmenu
