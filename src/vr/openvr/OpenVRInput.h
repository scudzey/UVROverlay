#pragma once

#include "IVROverlayBackend.h"

#include <chrono>
#include <filesystem>
#include <string>

#include <openvr.h>

namespace uvr::openvr {

class OpenVRInput {
public:
    bool initialize(const std::filesystem::path& actionManifestPath, std::string& outError);
    bool isInitialized() const { return initialized_; }

    void poll(
        vr::ETrackingUniverseOrigin origin,
        ControllerActionState& outLeft,
        ControllerActionState& outRight);

    void triggerHaptic(HandSide hand, float durationSec, float frequencyHz, float amplitude);

private:
    void pollHand(
        vr::VRInputValueHandle_t handSource,
        vr::ETrackingUniverseOrigin origin,
        ControllerActionState& outState);

    bool initialized_ = false;
    vr::VRActionSetHandle_t actionSet_ = vr::k_ulInvalidActionSetHandle;
    vr::VRInputValueHandle_t leftHandSource_ = vr::k_ulInvalidInputValueHandle;
    vr::VRInputValueHandle_t rightHandSource_ = vr::k_ulInvalidInputValueHandle;

    vr::VRActionHandle_t handPoseAction_ = vr::k_ulInvalidActionHandle;
    vr::VRActionHandle_t grabAction_ = vr::k_ulInvalidActionHandle;
    vr::VRActionHandle_t cycleAnchorAction_ = vr::k_ulInvalidActionHandle;
    vr::VRActionHandle_t adjustAxisAction_ = vr::k_ulInvalidActionHandle;
    vr::VRActionHandle_t adjustCommitAction_ = vr::k_ulInvalidActionHandle;
    vr::VRActionHandle_t toggleMenuAction_ = vr::k_ulInvalidActionHandle;
    vr::VRActionHandle_t hapticAction_ = vr::k_ulInvalidActionHandle;

    // Coherent action-state cache prevents dual-thread UpdateActionState() races.
    std::chrono::steady_clock::time_point lastPollTime_{};
    ControllerActionState cachedLeft_{};
    ControllerActionState cachedRight_{};
};

} // namespace uvr::openvr
