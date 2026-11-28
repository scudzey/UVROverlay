#include "OpenVRInput.h"

#include "OpenVRMath.h"

#include <algorithm>

namespace uvr::openvr {

bool OpenVRInput::initialize(const std::filesystem::path& actionManifestPath, std::string& outError) {
    initialized_ = false;
    vr::IVRInput* input = vr::VRInput();
    if (!input) {
        outError = "OpenVR IVRInput interface is unavailable.";
        return false;
    }

    std::error_code ec;
    const auto absPath = std::filesystem::weakly_canonical(actionManifestPath, ec);
    if (ec || !std::filesystem::exists(absPath)) {
        outError = "OpenVR action manifest not found: " + actionManifestPath.string();
        return false;
    }

    const std::string utf8Path = absPath.string();
    const vr::EVRInputError manifestErr = input->SetActionManifestPath(utf8Path.c_str());
    if (manifestErr != vr::VRInputError_None) {
        outError = "SetActionManifestPath failed with EVRInputError=" + std::to_string(static_cast<int>(manifestErr));
        return false;
    }

    input->GetActionSetHandle("/actions/overlay", &actionSet_);
    input->GetInputSourceHandle("/user/hand/left", &leftHandSource_);
    input->GetInputSourceHandle("/user/hand/right", &rightHandSource_);

    input->GetActionHandle("/actions/overlay/in/HandPose", &handPoseAction_);
    input->GetActionHandle("/actions/overlay/in/GrabOverlay", &grabAction_);
    input->GetActionHandle("/actions/overlay/in/CycleTracking", &cycleAnchorAction_);
    input->GetActionHandle("/actions/overlay/in/AdjustOverlay", &adjustAxisAction_);
    input->GetActionHandle("/actions/overlay/in/AdjustCommit", &adjustCommitAction_);
    input->GetActionHandle("/actions/overlay/in/ToggleMenu", &toggleMenuAction_);
    input->GetActionHandle("/actions/overlay/out/Haptic", &hapticAction_);

    initialized_ = (actionSet_ != vr::k_ulInvalidActionSetHandle);
    if (!initialized_) {
        outError = "Failed to acquire /actions/overlay action set handle.";
    }
    return initialized_;
}

void OpenVRInput::poll(vr::ETrackingUniverseOrigin origin, ControllerActionState& outLeft,
                       ControllerActionState& outRight) {
    outLeft = ControllerActionState{};
    outRight = ControllerActionState{};

    if (!initialized_ || !vr::VRInput()) {
        return;
    }

    // Throttle UpdateActionState() to at most once every 8 ms so OverlayController and VrMenuHost
    // share a coherent action snapshot instead of racing OpenVR's internal bChanged state.
    const auto now = std::chrono::steady_clock::now();
    if (lastPollTime_.time_since_epoch().count() != 0 && (now - lastPollTime_) < std::chrono::milliseconds(8)) {
        outLeft = cachedLeft_;
        outRight = cachedRight_;
        return;
    }

    vr::VRActiveActionSet_t activeSet{};
    activeSet.ulActionSet = actionSet_;
    activeSet.ulRestrictedToDevice = vr::k_ulInvalidInputValueHandle;
    activeSet.nPriority = 0;

    if (vr::VRInput()->UpdateActionState(&activeSet, sizeof(activeSet), 1) != vr::VRInputError_None) {
        return;
    }

    pollHand(leftHandSource_, origin, cachedLeft_);
    pollHand(rightHandSource_, origin, cachedRight_);
    lastPollTime_ = now;
    outLeft = cachedLeft_;
    outRight = cachedRight_;
}

void OpenVRInput::pollHand(vr::VRInputValueHandle_t handSource, vr::ETrackingUniverseOrigin origin,
                           ControllerActionState& outState) {
    vr::IVRInput* input = vr::VRInput();
    if (!input || handSource == vr::k_ulInvalidInputValueHandle) {
        return;
    }

    if (handPoseAction_ != vr::k_ulInvalidActionHandle) {
        vr::InputPoseActionData_t poseData{};
        if (input->GetPoseActionDataForNextFrame(handPoseAction_, origin, &poseData, sizeof(poseData), handSource) ==
                vr::VRInputError_None &&
            poseData.bActive && poseData.pose.bPoseIsValid) {
            outState.poseValid = true;
            outState.worldPose = fromOpenVRMatrix(poseData.pose.mDeviceToAbsoluteTracking);
        }
    }

    if (grabAction_ != vr::k_ulInvalidActionHandle) {
        vr::InputDigitalActionData_t grabData{};
        if (input->GetDigitalActionData(grabAction_, &grabData, sizeof(grabData), handSource) ==
                vr::VRInputError_None &&
            grabData.bActive) {
            outState.grabHeld = grabData.bState;
        }
    }

    if (cycleAnchorAction_ != vr::k_ulInvalidActionHandle) {
        vr::InputDigitalActionData_t cycleData{};
        if (input->GetDigitalActionData(cycleAnchorAction_, &cycleData, sizeof(cycleData), handSource) ==
                vr::VRInputError_None &&
            cycleData.bActive) {
            outState.cycleAnchorPressed = cycleData.bState;
        }
    }

    if (adjustAxisAction_ != vr::k_ulInvalidActionHandle) {
        vr::InputAnalogActionData_t axisData{};
        if (input->GetAnalogActionData(adjustAxisAction_, &axisData, sizeof(axisData), handSource) ==
                vr::VRInputError_None &&
            axisData.bActive) {
            outState.adjustAxis = Vec2{axisData.x, axisData.y};
        }
    }

    if (adjustCommitAction_ != vr::k_ulInvalidActionHandle) {
        vr::InputDigitalActionData_t commitData{};
        if (input->GetDigitalActionData(adjustCommitAction_, &commitData, sizeof(commitData), handSource) ==
                vr::VRInputError_None &&
            commitData.bActive) {
            outState.adjustPressed = commitData.bState;
        }
    }

    if (toggleMenuAction_ != vr::k_ulInvalidActionHandle) {
        vr::InputDigitalActionData_t menuData{};
        if (input->GetDigitalActionData(toggleMenuAction_, &menuData, sizeof(menuData), handSource) ==
                vr::VRInputError_None &&
            menuData.bActive) {
            outState.toggleMenuPressed = menuData.bState;
        }
    }
}

void OpenVRInput::triggerHaptic(HandSide hand, float durationSec, float frequencyHz, float amplitude) {
    if (!initialized_ || !vr::VRInput() || hapticAction_ == vr::k_ulInvalidActionHandle) {
        return;
    }

    const vr::VRInputValueHandle_t target = (hand == HandSide::Left) ? leftHandSource_ : rightHandSource_;
    if (target == vr::k_ulInvalidInputValueHandle) {
        return;
    }

    vr::VRInput()->TriggerHapticVibrationAction(hapticAction_, 0.0f, std::clamp(durationSec, 0.005f, 1.0f),
                                                std::clamp(frequencyHz, 1.0f, 320.0f),
                                                std::clamp(amplitude, 0.0f, 1.0f), target);
}

} // namespace uvr::openvr
