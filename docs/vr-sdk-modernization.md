# VR SDK Modernization Analysis: OpenVR 1.0.5 vs. Modern VR SDKs (2026)

Modernizing the VR SDK is the first major feature/platform milestone for **UVROverlay**. This document audits every OpenVR 1.0.5 API call in the current codebase, evaluates the 2026 PC VR overlay ecosystem (**OpenVR 2.x** vs. **OpenXR**), and defines a concrete migration plan.

---

## 1. Exact Audit of Current OpenVR 1.0.5 Usage

UVROverlay currently targets **OpenVR 1.0.5** (released late 2016). Below is the complete inventory of every OpenVR interface, type, and function referenced across the repository:

### Lifecycle & System (`vr::IVRSystem`, global functions)

| Current API Call / Type | Location(s) | Status in Modern OpenVR 2.x |
|---|---|---|
| `vr::HmdError` | [src/main.cpp:109](file:///c:/Users/scudz/workspaces/vrOverlay/src/main.cpp#L109) | **Deprecated / renamed** -> use `vr::EVRInitError` and `vr::VRInitError_None`. |
| `vr::VR_Init(&err, vr::VRApplication_Overlay)` | [src/main.cpp:110](file:///c:/Users/scudz/workspaces/vrOverlay/src/main.cpp#L110) | **Still valid** — standard initialization mode for overlay utilities. |
| *(Missing)* `vr::VR_Shutdown()` | Nowhere! | **Missing** — must be called on clean shutdown to avoid dangling SteamVR sessions. |
| `IVRSystem::GetDXGIOutputInfo(&adapterIndex)` | [UniversalVROverlay/mainwindow.cpp:43](file:///c:/Users/scudz/workspaces/vrOverlay/UniversalVROverlay/mainwindow.cpp#L43) | **Still valid**, though currently its output `adapterIndex` is ignored by `RenderEnvironment`! |
| `IVRSystem::GetTrackedDeviceClass(i)` | [src/OverlayManager.cpp:126,359](file:///c:/Users/scudz/workspaces/vrOverlay/src/OverlayManager.cpp#L126), [src/WindowOverlay.cpp:326](file:///c:/Users/scudz/workspaces/vrOverlay/src/WindowOverlay.cpp#L326) | **Still exists**, but scanning `0..k_unMaxTrackedDeviceCount` to guess `controller1`/`controller2` is fragile (and currently has an unsigned `-1` underflow bug). Use `IVRInput` hand paths (`/user/hand/left`, `/user/hand/right`) or `GetTrackedDeviceIndexForControllerRole()`. |
| `IVRSystem::GetControllerStateWithPose(...)` | [src/OverlayManager.cpp:155-157,377-379](file:///c:/Users/scudz/workspaces/vrOverlay/src/OverlayManager.cpp#L155-L157) | **Legacy / Deprecated for input.** Hardcodes Vive wand assumptions (`rAxis[0]` touchpad, `rAxis[1]` trigger, `k_EButton_SteamVR_Touchpad`, `k_EButton_Grip`). Broken or awkward on Quest Touch, Valve Index Knuckles, Pico, etc. **Must migrate to `IVRInput`.** |
| `IVRSystem::TriggerHapticPulse(idx, axis, us)` | [src/OverlayManager.cpp:202](file:///c:/Users/scudz/workspaces/vrOverlay/src/OverlayManager.cpp#L202) | **Legacy / Deprecated** (and currently broken due to passing axis `2`). **Must migrate to `IVRInput::TriggerHapticVibrationAction()`.** |

### Compositor (`vr::IVRCompositor`)

| Current API Call / Type | Location(s) | Status in Modern OpenVR 2.x |
|---|---|---|
| `IVRCompositor::GetTrackingSpace()` | [src/OverlayManager.cpp:155-165,377-379](file:///c:/Users/scudz/workspaces/vrOverlay/src/OverlayManager.cpp#L155-L165), [src/WindowOverlay.cpp:181,316](file:///c:/Users/scudz/workspaces/vrOverlay/src/WindowOverlay.cpp#L181) | **Still valid**, returns `TrackingUniverseSeated` or `TrackingUniverseStanding`. |
| `vr::VRCompositor()` *(bare call)* | [src/WindowOverlay.cpp:149,379](file:///c:/Users/scudz/workspaces/vrOverlay/src/WindowOverlay.cpp#L149), [src/StaticOverlay.cpp:80](file:///c:/Users/scudz/workspaces/vrOverlay/src/StaticOverlay.cpp#L80) | Legacy quirk from 2016 OpenVR where overlays required initializing compositor pointer first; still harmless to check non-null, but `IVROverlay` check suffices once initialized. |

### Overlay (`vr::IVROverlay`)

| Current API Call / Type | Location(s) | Status in Modern OpenVR 2.x (`IVROverlay_028`) |
|---|---|---|
| `CreateOverlay` / `DestroyOverlay` / `ShowOverlay` / `HideOverlay` | [src/WindowOverlay.cpp:116,133,160](file:///c:/Users/scudz/workspaces/vrOverlay/src/WindowOverlay.cpp#L116) | **Still valid.** Note: OpenVR 2.0.10+ renders a translucent grey backside by default; set `VROverlayFlags_NoBackside` if single-sided rendering is desired. |
| `SetOverlayTexture` / `ClearOverlayTexture` | [src/WindowOverlay.cpp:128-129,159,404-406](file:///c:/Users/scudz/workspaces/vrOverlay/src/WindowOverlay.cpp#L128-L129) | **Still valid and the recommended primary submission path** (`vr::Texture_t{ texPtr, vr::TextureType_DirectX, vr::ColorSpace_Auto }`). |
| `GetOverlayTexture` + `CopyResource` + `ReleaseNativeOverlayHandle` | [src/WindowOverlay.cpp:413-419](file:///c:/Users/scudz/workspaces/vrOverlay/src/WindowOverlay.cpp#L413-L419) | **Still exists in `IVROverlay`, but is an anti-pattern for normal overlays.** Calling `GetOverlayTexture` every frame to copy into SteamVR's internal texture breaks standard frame pacing, risks VRAM leaks if error paths skip `ReleaseNativeOverlayHandle`, and is unnecessary — standard modern DX11 overlays simply render/capture to their own `ID3D11Texture2D` (or double-buffered textures) and call `SetOverlayTexture()` when dirty. |
| `SetOverlayAlpha` | [src/WindowOverlay.cpp:130,300](file:///c:/Users/scudz/workspaces/vrOverlay/src/WindowOverlay.cpp#L130) | **Still valid.** |
| `SetOverlayTransformAbsolute` / `SetOverlayTransformTrackedDeviceRelative` | [src/WindowOverlay.cpp:316,347,352,357](file:///c:/Users/scudz/workspaces/vrOverlay/src/WindowOverlay.cpp#L316) | **Still valid.** Consider also using `SetOverlayWidthInMeters()` (currently scale is baked into the 3x4 transform matrix via `Eigen::Scaling`, which works but interacts awkwardly with `GetTransformForOverlayCoordinates` and OpenVR's own cursor/laser hit-testing!). |
| `GetTransformForOverlayCoordinates` | [src/OverlayManager.cpp:165](file:///c:/Users/scudz/workspaces/vrOverlay/src/OverlayManager.cpp#L165), [src/WindowOverlay.cpp:181](file:///c:/Users/scudz/workspaces/vrOverlay/src/WindowOverlay.cpp#L181) | **Still valid.** |
| `SetOverlayFromFile` | [src/StaticOverlay.cpp:65,92](file:///c:/Users/scudz/workspaces/vrOverlay/src/StaticOverlay.cpp#L65) | Still valid, though `StaticOverlay` is dead code. |

---

## 2. The 2026 PC VR Overlay Ecosystem: OpenVR vs. OpenXR

A decade after UVROverlay was written, **OpenXR** has become the industry standard for VR *games and engines* (SteamVR, Meta Link, Virtual Desktop / VDXR, Pimax, Varjo, Monado). However, **multi-application VR overlays are a major exception** where the ecosystem reality diverges sharply from standard VR game development.

### Option A: Modern OpenVR SDK (`v2.12+`, `IVROverlay_028` + `IVRInput`)

- **How it works:** Runs as a standalone `VRApplication_Overlay` process talking directly to the SteamVR compositor via `IVROverlay` and `IVRInput`.
- **Crucial Compatibility Fact:** Whenever **SteamVR** is the user's active OpenXR runtime, OpenVR `IVROverlay` apps render cleanly on top of **both legacy OpenVR games and modern OpenXR games**. Almost every major commercial PC VR overlay tool (*OVR Toolkit*, *XSOverlay*, *Desktop+*, *fpsVR*) still uses OpenVR `IVROverlay` as its primary backend.
- **What's New Since 1.0.5:**
  - **`IVRInput` Action System:** Hardware-agnostic controller input via JSON action manifests (`actions.json`) + user-rebindable SteamVR bindings. Works seamlessly across Valve Index, Meta Quest (via Steam Link / Link / Virtual Desktop -> SteamVR), Vive, Pico, and Bigscreen Beyond controllers.
  - **Rich Overlay Features:** `SetOverlayCurvature()` (curved cinema screens), `SetOverlaySortOrder()`, `VROverlayFlags_NoBackside`, `VROverlayFlags_EnableControlBar`, `CreateDashboardOverlay()` (integrates into the SteamVR dashboard!), `ComputeOverlayIntersection()` (built-in laser-pointer raycasting instead of requiring the user to stick their controller physically inside the panel!).
- **Limitation:** Requires SteamVR to be running. Does **not** appear when a user runs an OpenXR game directly on Meta Link's native OpenXR runtime or Virtual Desktop's VDXR runtime without SteamVR.

### Option B: OpenXR (`XR_EXTX_overlay` vs. OpenXR API Layer `XR_APILAYER`)

There are two very different OpenXR overlay mechanisms — understanding their real 2026 status is essential:

1. **`XR_EXTX_overlay` (Experimental Extension — NOT RECOMMENDED):**
   - Originally prototyped by LunarG and Pluto VR to allow standalone overlay OpenXR apps to composite onto unaware host apps.
   - **2026 Reality:** Never ratified as an official `XR_KHR` or `XR_EXT` extension. Major PC VR runtimes (SteamVR OpenXR, Meta PC Link, Virtual Desktop VDXR) do **not** implement universal `XR_EXTX_overlay` multi-client compositing. Building on `XR_EXTX_overlay` is a dead end on Windows PC VR.

2. **OpenXR Implicit API Layer (`XR_APILAYER` — Viable, High Complexity):**
   - **How it works (pioneered by tools like *OpenKneeboard*):** You ship a lightweight **DLL** registered in the Windows Registry (`HKLM\SOFTWARE\Khronos\OpenXR\1\ApiLayers\Implicit`). Every OpenXR game loads your DLL into its own process. Your layer intercepts `xrEndFrame()`, reads shared GPU textures (via DXGI NT shared handles / IPC) from the UVROverlay desktop daemon, and appends `XrCompositionLayerQuad` (or `XrCompositionLayerCylinderKHR`) entries directly into the game's frame submission!
   - **Pros:** Truly runtime-agnostic — works across Meta PC Link, Virtual Desktop (VDXR), PimaxXR, Varjo, and SteamVR OpenXR with zero SteamVR overhead.
   - **Cons:**
     - High engineering & maintenance complexity: must handle D3D11, D3D12, OpenGL, and Vulkan host games (or D3D11-on-12 interop), cross-process texture synchronization, and strict crash safety (a bug in your DLL crashes the user's VR game!).
     - Anti-cheat friction in some multiplayer titles.
     - Input/pose interception must hook host `xrSyncActions` / `xrLocateSpace` without disturbing the game's own action sets.

### Comparison Matrix

| Criterion | OpenVR 2.x (`IVROverlay` + `IVRInput`) | OpenXR `XR_EXTX_overlay` | OpenXR API Layer (`XR_APILAYER`) |
|---|---|---|---|
| **Maturity & Stability (2026)** | High (industry standard for PC VR overlays) | Abandoned / Experimental | Medium-High (requires careful multi-API interop) |
| **Runtime Coverage** | SteamVR (covers OpenVR + SteamVR OpenXR games) | Almost none on Windows | All OpenXR runtimes (VDXR, Meta Link, SteamVR, Pimax) |
| **Migration Effort from Current Repo** | **Low–Medium** (same conceptual model) | N/A (unviable) | **High** (in-process DLL + IPC + multi-graphics API) |
| **Crash Isolation** | Separate process (cannot crash host game) | Separate process | **In-process DLL** (bug crashes host game) |
| **Controller Input Support** | Native SteamVR `IVRInput` + user rebinding | Fragmented | Complex (no universal overlay action focus) |
| **Curved / Dashboard / Laser Pointer** | Built-in (`IVROverlay_028`) | N/A | Manual (`XrCompositionLayerCylinderKHR` + custom raycast) |

---

## 3. Recommended Strategy: Two-Phase Backend Abstraction

Do **not** hardcode OpenVR 2.x directly into core or UI code (repeating the 2016 DSM mistake where OpenVR had an 81.8% blast radius), and do **not** attempt an OpenXR API Layer as Phase 1.

Instead, adopt a **clean `IVROverlayBackend` abstraction**:

```cpp
// src/core/IVROverlayBackend.h  (ZERO OpenVR / OpenXR / Win32 headers!)
namespace uvr {

using OverlayHandle = uint64_t;
constexpr OverlayHandle kInvalidOverlay = 0;

enum class TrackingAnchor { World, Hmd, LeftHand, RightHand };

struct Pose {
    Vec3 position{0.f, 0.f, -1.f};   // meters
    Quat orientation{1.f, 0.f, 0.f, 0.f}; // unit quaternion
};

struct OverlayRenderParams {
    Pose pose;
    TrackingAnchor anchor = TrackingAnchor::Hmd;
    float widthMeters = 1.0f;
    float alpha = 1.0f;
    float curvature = 0.0f; // 0.0 = flat, 0.0..1.0 = curved
    bool visible = true;
};

struct ControllerActionState {
    bool poseValid = false;
    Pose worldPose;
    bool grabHeld = false;
    bool cycleAnchorPressed = false;
    Vec2 adjustAxis{0.f, 0.f}; // thumbstick / touchpad for scale & opacity
    bool adjustPressed = false;
};

class IVROverlayBackend {
public:
    virtual ~IVROverlayBackend() = default;
    virtual bool initialize() = 0;
    virtual void shutdown() = 0;

    virtual OverlayHandle createOverlay(std::string_view key, std::string_view name) = 0;
    virtual void destroyOverlay(OverlayHandle handle) = 0;
    virtual void setOverlayParams(OverlayHandle handle, const OverlayRenderParams& params) = 0;
    virtual void submitSharedTexture(OverlayHandle handle, void* sharedHandleOrTexture, uint32_t w, uint32_t h) = 0;

    virtual std::optional<Pose> getOverlayWorldPose(OverlayHandle handle) = 0;
    virtual std::optional<Pose> getAnchorWorldPose(TrackingAnchor anchor) = 0;
    virtual void pollInput(ControllerActionState& leftHand, ControllerActionState& rightHand) = 0;
    virtual void triggerHaptic(TrackingAnchor hand, float durationSec, float freqHz, float amplitude) = 0;
};

} // namespace uvr
```

- **Phase 3 (Immediate Target):** Implement `OpenVRBackend` on **OpenVR 2.x** (`vcpkg` port `openvr`). Gets UVROverlay working reliably on modern headsets with modern controllers in minimal time.
- **Phase 5+ (Optional Expansion):** If VDXR / Meta Link native OpenXR support (without SteamVR) becomes a priority, implement `OpenXRLayerBackend` (IPC shared-texture daemon + `XR_APILAYER` DLL) behind the exact same `IVROverlayBackend` interface — with **zero** changes to `OverlayController`, `OverlayModel`, or the Qt UI!

---

## 4. Detailed Migration Checklist: OpenVR 1.0.5 -> OpenVR 2.x

### 4.1 Lifecycle & Initialization
- Replace `vr::HmdError` with `vr::EVRInitError` and check `err != vr::VRInitError_None`.
- Report human-readable errors using `vr::VR_GetVRInitErrorAsEnglishDescription(err)`.
- Add RAII shutdown calling `vr::VR_Shutdown()` in `OpenVRBackend::shutdown()` / destructor.
- Actually pass the `adapterIndex` returned by `IVRSystem::GetDXGIOutputInfo(&adapterIndex)` into D3D11 device creation (`IDXGIFactory1::EnumAdapters1(adapterIndex, &adapter)`) so multi-GPU / laptop systems create textures on the GPU driving the HMD!

### 4.2 Migrating Legacy Controller Polling to `IVRInput`
Replace the entire hardcoded `GetControllerStateWithPose` / `k_EButton_SteamVR_Touchpad` / `rAxis[0]`/`rAxis[1]` / `TriggerHapticPulse` logic in `OverlayManager.cpp`:

1. **Create `assets/input/actions.json`** defining logical actions:
   - `/actions/overlay/in/HandPose` (`pose`)
   - `/actions/overlay/in/GrabOverlay` (`boolean` — e.g., trigger pull or grip)
   - `/actions/overlay/in/CycleTracking` (`boolean` — e.g., grip click or secondary button)
   - `/actions/overlay/in/AdjustOverlay` (`vector2` — thumbstick or trackpad)
   - `/actions/overlay/in/AdjustCommit` (`boolean` — stick/pad click, optional)
   - `/actions/overlay/out/Haptic` (`vibration`)
   - Action set `/actions/overlay` with `"usage": "leftright"`.
2. **Ship default controller bindings** (`bindings_vive_controller.json`, `bindings_knuckles.json`, `bindings_oculus_touch.json`, `bindings_holographic_controller.json`) so Vive, Index, Quest Touch, and WMR controllers work out of the box and can be rebound in SteamVR Settings.
3. **At startup:** Call `vr::VRInput()->SetActionManifestPath(absPath)` and cache handles via `GetActionSetHandle()`, `GetActionHandle()`, and `GetInputSourceHandle("/user/hand/left")` / `"/user/hand/right"`.
4. **Per-frame update (driven at display/poll cadence, e.g. 90 Hz or `WaitGetPoses`/timer):**
   - Call `vr::VRInput()->UpdateActionState(&activeSet, sizeof(activeSet), 1)`.
   - Query `GetPoseActionDataForNextFrame(...)` (or `GetPoseActionDataRelativeToNow`) for left/right hand world poses.
   - Query `GetDigitalActionData(...)` and `GetAnalogActionData(...)` for grab, cycle, and adjust controls.
   - Replace `TriggerHapticPulse()` with `vr::VRInput()->TriggerHapticVibrationAction(hHaptic, 0.f, 0.05f, 160.f, 0.5f, handSource)`.
5. **Fix the Controller Tracking Attachment Mapping:**
   - Replace fragile `controller1` / `controller2` device-index scanning with `vr::VRSystem()->GetTrackedDeviceIndexForControllerRole(vr::TrackedControllerRole_LeftHand)` and `TrackedControllerRole_RightHand`, checking against `vr::k_unTrackedDeviceIndexInvalid` (never `-1` with `>= 0`!).

### 4.3 Modernizing Texture Submission & Overlay Configuration
- **Replace `GetOverlayTexture()` + `CopyResource()` + `ReleaseNativeOverlayHandle()`** with standard `vr::VROverlay()->SetOverlayTexture(handle, &vrTex)` where `vrTex = { d3dTexture, vr::TextureType_DirectX, vr::ColorSpace_Auto }`.
- **Use `SetOverlayWidthInMeters(handle, widthMeters)`** instead of baking scale into the 3x4 `HmdMatrix34_t`! Keeping the transform matrix purely rigid-body (rotation + translation only, orthonormal rotation submatrix) fixes scaling artifacts, simplifies pose inversion ($R^T$ instead of general $4\times 4$ LU inverse), and makes OpenVR's `ComputeOverlayIntersection()` work accurately.
- **Explicitly set backside flag:** Call `vr::VROverlay()->SetOverlayFlag(handle, vr::VROverlayFlags_NoBackside, true)` if you want the classic single-sided look instead of OpenVR 2.0.10+'s default grey backside.
- **Add Laser-Pointer / Raycast Interaction (Optional Upgrade):** Use `vr::VROverlay()->ComputeOverlayIntersection()` alongside or instead of physical hand-inside-panel collision so users can grab/resize distant spatial overlays comfortably.

### 4.4 Adjacent Windows Capture Modernization (High Synergy with VR SDK Upgrade)
While updating `OverlayTexture` for `SetOverlayTexture`, plan Phase 4 to replace **GDI `BitBlt` + `D3D11_RESOURCE_MISC_GDI_COMPATIBLE`** with **Windows.Graphics.Capture (WGC)** (`Windows::Graphics::Capture::GraphicsCaptureItem` + `Direct3D11CaptureFramePool`):
- Captures directly to a GPU `ID3D11Texture2D` (zero CPU readback / GDI surface lock stalls).
- Works on hardware-accelerated Chrome, Edge, Discord, Electron, DirectX, and UWP windows — directly solving the #1 Known Issue in `README.md`.
- Event-driven (`FrameArrived`) so static windows consume ~0% GPU/CPU when nothing changes on screen.
- Eliminates `D3DX11.h` and `D3dx9math.h` completely (using standard Windows 10/11 SDK headers + `Microsoft::WRL::ComPtr`).
