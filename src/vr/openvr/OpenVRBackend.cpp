#include "OpenVRBackend.h"

#include "OpenVRInput.h"
#include "OpenVRMath.h"

#include <openvr.h>

#include <array>
#include <mutex>

namespace uvr::openvr {

struct OpenVRBackend::Impl {
    explicit Impl(std::filesystem::path manifestPath) : actionManifestPath(std::move(manifestPath)) {}

    vr::ETrackingUniverseOrigin trackingOrigin() const {
        if (vr::VRCompositor()) {
            return vr::VRCompositor()->GetTrackingSpace();
        }
        return vr::TrackingUniverseStanding;
    }

    vr::TrackedDeviceIndex_t resolveAnchorDevice(TrackingAnchor anchor) const {
        if (!vrSystem) {
            return vr::k_unTrackedDeviceIndexInvalid;
        }
        switch (anchor) {
        case TrackingAnchor::Hmd:
            return vr::k_unTrackedDeviceIndex_Hmd;
        case TrackingAnchor::LeftHand:
            return vrSystem->GetTrackedDeviceIndexForControllerRole(vr::TrackedControllerRole_LeftHand);
        case TrackingAnchor::RightHand:
            return vrSystem->GetTrackedDeviceIndexForControllerRole(vr::TrackedControllerRole_RightHand);
        case TrackingAnchor::World:
        default:
            return vr::k_unTrackedDeviceIndexInvalid;
        }
    }

    std::filesystem::path actionManifestPath;
    mutable std::mutex mutex;
    vr::IVRSystem* vrSystem = nullptr;
    int32_t adapterIndex = -1;
    OpenVRInput input;
};

OpenVRBackend::OpenVRBackend(std::filesystem::path actionManifestPath)
    : impl_(std::make_unique<Impl>(std::move(actionManifestPath))) {}

OpenVRBackend::~OpenVRBackend() {
    shutdown();
}

bool OpenVRBackend::initialize(std::string& outError) {
    std::scoped_lock lock(impl_->mutex);
    if (impl_->vrSystem) {
        return true;
    }

    vr::EVRInitError initErr = vr::VRInitError_None;
    impl_->vrSystem = vr::VR_Init(&initErr, vr::VRApplication_Overlay);
    if (initErr != vr::VRInitError_None || !impl_->vrSystem) {
        const char* desc = vr::VR_GetVRInitErrorAsEnglishDescription(initErr);
        outError = desc ? desc : "Failed to initialize OpenVR overlay runtime.";
        impl_->vrSystem = nullptr;
        return false;
    }

    if (!vr::VROverlay()) {
        outError = "OpenVR IVROverlay interface is unavailable.";
        vr::VR_Shutdown();
        impl_->vrSystem = nullptr;
        return false;
    }

    int32_t adapter = -1;
    impl_->vrSystem->GetDXGIOutputInfo(&adapter);
    impl_->adapterIndex = adapter;

    std::string inputErr;
    (void)impl_->input.initialize(impl_->actionManifestPath, inputErr);
    return true;
}

void OpenVRBackend::shutdown() {
    std::scoped_lock lock(impl_->mutex);
    if (impl_->vrSystem) {
        vr::VR_Shutdown();
        impl_->vrSystem = nullptr;
        impl_->adapterIndex = -1;
    }
}

bool OpenVRBackend::isInitialized() const {
    std::scoped_lock lock(impl_->mutex);
    return impl_->vrSystem != nullptr && vr::VROverlay() != nullptr;
}

int32_t OpenVRBackend::getRecommendedAdapterIndex() const {
    std::scoped_lock lock(impl_->mutex);
    return impl_->adapterIndex;
}

VROverlayHandle OpenVRBackend::createOverlay(std::string_view key, std::string_view name) {
    std::scoped_lock lock(impl_->mutex);
    if (!impl_->vrSystem || !vr::VROverlay()) {
        return kInvalidVROverlayHandle;
    }

    vr::VROverlayHandle_t handle = vr::k_ulOverlayHandleInvalid;
    const std::string keyStr(key);
    const std::string nameStr(name);
    const vr::EVROverlayError err = vr::VROverlay()->CreateOverlay(keyStr.c_str(), nameStr.c_str(), &handle);
    if (err != vr::VROverlayError_None || handle == vr::k_ulOverlayHandleInvalid) {
        return kInvalidVROverlayHandle;
    }

    // OpenVR 2.0.10+ renders a translucent grey backside by default unless NoBackside is set.
    vr::VROverlay()->SetOverlayFlag(handle, vr::VROverlayFlags_NoBackside, true);
    return static_cast<VROverlayHandle>(handle);
}

DashboardOverlayHandles OpenVRBackend::createDashboardOverlay(std::string_view key, std::string_view friendlyName,
                                                              uint32_t widthPx, uint32_t heightPx) {
    std::scoped_lock lock(impl_->mutex);
    DashboardOverlayHandles result{};
    if (!impl_->vrSystem || !vr::VROverlay()) {
        return result;
    }

    vr::VROverlayHandle_t mainHandle = vr::k_ulOverlayHandleInvalid;
    vr::VROverlayHandle_t thumbHandle = vr::k_ulOverlayHandleInvalid;
    const std::string keyStr(key);
    const std::string nameStr(friendlyName);

    const vr::EVROverlayError err =
        vr::VROverlay()->CreateDashboardOverlay(keyStr.c_str(), nameStr.c_str(), &mainHandle, &thumbHandle);
    if (err != vr::VROverlayError_None || mainHandle == vr::k_ulOverlayHandleInvalid) {
        return result;
    }

    vr::IVROverlay* overlay = vr::VROverlay();
    overlay->SetOverlayWidthInMeters(mainHandle, 2.2f);
    overlay->SetOverlayInputMethod(mainHandle, vr::VROverlayInputMethod_Mouse);
    overlay->SetOverlayFlag(mainHandle, vr::VROverlayFlags_SendVRSmoothScrollEvents, true);
    overlay->SetOverlayFlag(mainHandle, vr::VROverlayFlags_NoBackside, true);

    vr::HmdVector2_t mouseScale{};
    mouseScale.v[0] = static_cast<float>(widthPx > 0 ? widthPx : 1280u);
    mouseScale.v[1] = static_cast<float>(heightPx > 0 ? heightPx : 800u);
    overlay->SetOverlayMouseScale(mainHandle, &mouseScale);

    result.main = static_cast<VROverlayHandle>(mainHandle);
    result.thumbnail = (thumbHandle != vr::k_ulOverlayHandleInvalid) ? static_cast<VROverlayHandle>(thumbHandle)
                                                                     : kInvalidVROverlayHandle;
    return result;
}

bool OpenVRBackend::isDashboardVisible() const {
    std::scoped_lock lock(impl_->mutex);
    if (!impl_->vrSystem || !vr::VROverlay()) {
        return false;
    }
    return vr::VROverlay()->IsDashboardVisible();
}

std::vector<OverlayPointerEvent> OpenVRBackend::pollOverlayEvents(VROverlayHandle handle, uint32_t surfaceHeightPx) {
    std::scoped_lock lock(impl_->mutex);
    std::vector<OverlayPointerEvent> events;
    if (!impl_->vrSystem || !vr::VROverlay() || handle == kInvalidVROverlayHandle) {
        return events;
    }

    const auto ovrHandle = static_cast<vr::VROverlayHandle_t>(handle);
    const float h = static_cast<float>(surfaceHeightPx > 0 ? surfaceHeightPx : 800u);
    vr::VREvent_t vrEvent{};
    while (vr::VROverlay()->PollNextOverlayEvent(ovrHandle, &vrEvent, sizeof(vrEvent))) {
        OverlayPointerEvent ev{};
        switch (vrEvent.eventType) {
        case vr::VREvent_MouseMove:
            ev.type = OverlayPointerEventType::Move;
            ev.posPx = Vec2{vrEvent.data.mouse.x, h - vrEvent.data.mouse.y};
            events.push_back(ev);
            break;
        case vr::VREvent_MouseButtonDown:
            ev.type = OverlayPointerEventType::ButtonDown;
            ev.posPx = Vec2{vrEvent.data.mouse.x, h - vrEvent.data.mouse.y};
            ev.button = (vrEvent.data.mouse.button == vr::VRMouseButton_Right) ? 1 : 0;
            events.push_back(ev);
            break;
        case vr::VREvent_MouseButtonUp:
            ev.type = OverlayPointerEventType::ButtonUp;
            ev.posPx = Vec2{vrEvent.data.mouse.x, h - vrEvent.data.mouse.y};
            ev.button = (vrEvent.data.mouse.button == vr::VRMouseButton_Right) ? 1 : 0;
            events.push_back(ev);
            break;
        case vr::VREvent_ScrollDiscrete:
        case vr::VREvent_ScrollSmooth:
            ev.type = OverlayPointerEventType::Scroll;
            ev.scrollDelta = Vec2{vrEvent.data.scroll.xdelta, vrEvent.data.scroll.ydelta};
            events.push_back(ev);
            break;
        case vr::VREvent_OverlayShown:
            ev.type = OverlayPointerEventType::Shown;
            events.push_back(ev);
            break;
        case vr::VREvent_OverlayHidden:
            ev.type = OverlayPointerEventType::Hidden;
            events.push_back(ev);
            break;
        default:
            break;
        }
    }
    return events;
}

std::optional<RaycastHit> OpenVRBackend::raycastOverlay(VROverlayHandle handle, const Pose& rayOriginPose) {
    std::scoped_lock lock(impl_->mutex);
    if (!impl_->vrSystem || !vr::VROverlay() || handle == kInvalidVROverlayHandle) {
        return std::nullopt;
    }

    const Vec3 tip = transformPoint(rayOriginPose, Vec3{0.0f, 0.0f, -1.0f});
    vr::VROverlayIntersectionParams_t params{};
    params.eOrigin = impl_->trackingOrigin();
    params.vSource.v[0] = rayOriginPose.position.x;
    params.vSource.v[1] = rayOriginPose.position.y;
    params.vSource.v[2] = rayOriginPose.position.z;
    params.vDirection.v[0] = tip.x - rayOriginPose.position.x;
    params.vDirection.v[1] = tip.y - rayOriginPose.position.y;
    params.vDirection.v[2] = tip.z - rayOriginPose.position.z;

    vr::VROverlayIntersectionResults_t results{};
    const auto ovrHandle = static_cast<vr::VROverlayHandle_t>(handle);
    if (!vr::VROverlay()->ComputeOverlayIntersection(ovrHandle, &params, &results)) {
        return std::nullopt;
    }

    return RaycastHit{Vec2{results.vUVs.v[0], results.vUVs.v[1]}, results.fDistance};
}

void OpenVRBackend::destroyOverlay(VROverlayHandle handle) {
    std::scoped_lock lock(impl_->mutex);
    if (!impl_->vrSystem || !vr::VROverlay() || handle == kInvalidVROverlayHandle) {
        return;
    }
    const auto ovrHandle = static_cast<vr::VROverlayHandle_t>(handle);
    vr::VROverlay()->HideOverlay(ovrHandle);
    vr::VROverlay()->ClearOverlayTexture(ovrHandle);
    vr::VROverlay()->DestroyOverlay(ovrHandle);
}

void OpenVRBackend::setOverlayParams(VROverlayHandle handle, const OverlayRenderParams& params) {
    std::scoped_lock lock(impl_->mutex);
    if (!impl_->vrSystem || !vr::VROverlay() || handle == kInvalidVROverlayHandle) {
        return;
    }

    const auto ovrHandle = static_cast<vr::VROverlayHandle_t>(handle);
    vr::IVROverlay* overlay = vr::VROverlay();

    overlay->SetOverlayWidthInMeters(ovrHandle, params.widthMeters);
    overlay->SetOverlayAlpha(ovrHandle, params.alpha);
    overlay->SetOverlayCurvature(ovrHandle, params.curvature);
    overlay->SetOverlaySortOrder(ovrHandle, params.sortOrder);

    const vr::HmdMatrix34_t mat = toOpenVRMatrix(params.pose);
    if (params.anchor == TrackingAnchor::World) {
        overlay->SetOverlayTransformAbsolute(ovrHandle, impl_->trackingOrigin(), &mat);
    } else {
        const vr::TrackedDeviceIndex_t deviceIdx = impl_->resolveAnchorDevice(params.anchor);
        if (deviceIdx != vr::k_unTrackedDeviceIndexInvalid) {
            overlay->SetOverlayTransformTrackedDeviceRelative(ovrHandle, deviceIdx, &mat);
        } else {
            overlay->SetOverlayTransformTrackedDeviceRelative(ovrHandle, vr::k_unTrackedDeviceIndex_Hmd, &mat);
        }
    }

    if (params.visible) {
        overlay->ShowOverlay(ovrHandle);
    } else {
        overlay->HideOverlay(ovrHandle);
    }
}

void OpenVRBackend::submitTexture(VROverlayHandle handle, const TextureSubmission& texture) {
    std::scoped_lock lock(impl_->mutex);
    if (!impl_->vrSystem || !vr::VROverlay() || handle == kInvalidVROverlayHandle || !texture.nativeTexture) {
        return;
    }

    const auto ovrHandle = static_cast<vr::VROverlayHandle_t>(handle);
    vr::Texture_t vrTex{};
    vrTex.handle = texture.nativeTexture;
    vrTex.eType = vr::TextureType_DirectX;
    vrTex.eColorSpace = vr::ColorSpace_Auto;
    vr::VROverlay()->SetOverlayTexture(ovrHandle, &vrTex);
}

std::optional<Pose> OpenVRBackend::getOverlayWorldPose(VROverlayHandle handle) {
    std::scoped_lock lock(impl_->mutex);
    if (!impl_->vrSystem || !vr::VROverlay() || handle == kInvalidVROverlayHandle) {
        return std::nullopt;
    }

    const auto ovrHandle = static_cast<vr::VROverlayHandle_t>(handle);
    vr::HmdVector2_t center{};
    center.v[0] = 0.5f;
    center.v[1] = 0.5f;
    vr::HmdMatrix34_t mat{};
    if (vr::VROverlay()->GetTransformForOverlayCoordinates(ovrHandle, impl_->trackingOrigin(), center, &mat) !=
        vr::VROverlayError_None) {
        return std::nullopt;
    }
    return fromOpenVRMatrix(mat);
}

std::optional<Pose> OpenVRBackend::getAnchorWorldPose(TrackingAnchor anchor) {
    std::scoped_lock lock(impl_->mutex);
    if (!impl_->vrSystem) {
        return std::nullopt;
    }
    if (anchor == TrackingAnchor::World) {
        return Pose{};
    }

    const vr::TrackedDeviceIndex_t idx = impl_->resolveAnchorDevice(anchor);
    if (idx == vr::k_unTrackedDeviceIndexInvalid || idx >= vr::k_unMaxTrackedDeviceCount) {
        return std::nullopt;
    }

    std::array<vr::TrackedDevicePose_t, vr::k_unMaxTrackedDeviceCount> poses{};
    impl_->vrSystem->GetDeviceToAbsoluteTrackingPose(impl_->trackingOrigin(), 0.0f, poses.data(),
                                                     static_cast<uint32_t>(poses.size()));
    if (!poses[idx].bPoseIsValid) {
        return std::nullopt;
    }
    return fromOpenVRMatrix(poses[idx].mDeviceToAbsoluteTracking);
}

void OpenVRBackend::pollInput(ControllerActionState& outLeft, ControllerActionState& outRight) {
    std::scoped_lock lock(impl_->mutex);
    if (!impl_->vrSystem) {
        outLeft = ControllerActionState{};
        outRight = ControllerActionState{};
        return;
    }
    impl_->input.poll(impl_->trackingOrigin(), outLeft, outRight);
}

void OpenVRBackend::triggerHaptic(HandSide hand, float durationSec, float frequencyHz, float amplitude) {
    std::scoped_lock lock(impl_->mutex);
    if (!impl_->vrSystem) {
        return;
    }
    impl_->input.triggerHaptic(hand, durationSec, frequencyHz, amplitude);
}

} // namespace uvr::openvr
