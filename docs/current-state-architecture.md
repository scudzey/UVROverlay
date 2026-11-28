# Current State & Architecture Analysis

This document describes the exact current state of **UVROverlay** as checked into `master` (last code commit `31f368c`, Dec 2016; last README update `f8bce8b`, May 2017; tag `ALPHA-0.0.1`). Every claim is grounded in the source files in this repository.

---

## 1. High-Level Overview

UVROverlay is a **Windows-only C++ desktop application** that captures visible desktop application windows via Win32 GDI (`BitBlt`) into DirectX 11 textures and submits them to **SteamVR / OpenVR 1.0.5** as floating 3D VR overlays. Users manage overlays through a **Qt 5 Widgets** desktop window or manipulate them directly in VR using HTC Vive wand controllers.

### Tech Stack Snapshot (Current)

| Layer | Technology in Repo | Version / Notes |
|---|---|---|
| Language | C++ (MSVC `v140` / VS 2015) | Pre-C++17 idioms; raw `new`/`delete`, `NULL`, manual mutexes |
| VR SDK | OpenVR | `1.0.5` (commit `1f776a9`, Dec 2016) |
| Graphics / Capture | Direct3D 11 + DXGI + Win32 GDI (`BitBlt`) | Also includes deprecated June 2010 DirectX SDK (`D3DX11.h`, `D3dx9math.h`) |
| Desktop UI | Qt 5 Widgets | Qt 5.7.0 (`msvc2015_64`), Qt Designer `.ui` + manual `moc`/`uic` custom build steps |
| Concurrency / Utilities | Boost | Boost 1.61 (`asio`, `thread`, `bind`, `uuid`, `optional`, `lexical_cast`, unused `ublas`) |
| Linear Algebra | Eigen | Vendored `3.2.9` under `third_party/Eigen-3.2.9` (unused by `.vcxproj`, which hardcodes a Downloads path!) |
| Unit Tests | GoogleTest | `1.8.0` referenced at `E:\googletest-release-1.8.0\...`, test project is an empty stub |
| License | GNU GPLv3 | `LICENSE` and file headers |

---

## 2. System Architecture & Runtime Flow

### Component Overview

```mermaid
flowchart TD
    Main["src/main.cpp\n(WinMain)"] --> VRInit["OpenVR vr::VR_Init\n(VRApplication_Overlay)"]
    Main --> OM["OverlayManager\n(QObject + 200Hz Boost thread)"]
    Main --> MW["MainWindow\n(Qt5 QMainWindow)"]

    MW --> RE["RenderEnvironment\n(D3D11 Device + SwapChain)"]
    MW --> WS["WindowSelect\n(QDialog + EnumWindows)"]
    WS --> WD["WindowDescriptor\n(HWND + Title + Exe)"]
    MW -- "creates & adds" --> WO["WindowOverlay\n(implements Overlay + own Boost thread)"]
    MW -- "owns pointer" --> OM

    OM -- "manages vector of" --> OVL["Overlay (Abstract Interface)"]
    WO -- "inherits" --> OVL
    WO --> OT["OverlayTexture\n(GDI BitBlt -> ID3D11Texture2D)"]
    OT --> RE

    OM -- "Qt signal: textureUpdated(int)" --> MW
    OM -- "polls poses/buttons" --> OVR["OpenVR Runtime\n(IVRSystem, IVRCompositor, IVROverlay)"]
    WO -- "updates texture & transform" --> OVR
```

### End-to-End Execution Lifecycle

1. **Process Startup ([src/main.cpp](file:///c:/Users/scudz/workspaces/vrOverlay/src/main.cpp#L91-L173)):**
   - Calls `vr::VR_Init(&m_eLastHmdError, vr::VRApplication_Overlay)`. If SteamVR is not running or fails to initialize, exits immediately with return code `1` (no error dialog).
   - Allocates `mgr = new OverlayManager()` on the heap (which immediately starts a background `boost::thread` running `boost::asio::io_service` on a timer).
   - Creates `QApplication` and `MainWindow w(0, mgr, pVRSystem)` and calls `w.show()`.
   - Prepares a `RAWINPUTDEVICE` array for joystick/mouse, but `RegisterRawInputDevices(...)` is commented out (lines 162–168).
   - Enters the Qt event loop (`return a.exec()`). Note: `vr::VR_Shutdown()` is **never called**, and `mgr` is **never deleted**.

2. **Direct3D Initialization ([UniversalVROverlay/mainwindow.cpp](file:///c:/Users/scudz/workspaces/vrOverlay/UniversalVROverlay/mainwindow.cpp#L39-L46), [src/RenderEnvironment.cpp](file:///c:/Users/scudz/workspaces/vrOverlay/src/RenderEnvironment.cpp#L20-L149)):**
   - `MainWindow::show()` queries `m_vrSystem->GetDXGIOutputInfo(&adapterIndex)` and instantiates `m_env = new RenderEnvironment(adapterIndex, hWnd)`.
   - `RenderEnvironment` creates an `IDXGIFactory1`, hardware `ID3D11Device` + `ID3D11DeviceContext`, and a `1920x1080` BGRA GDI-compatible `IDXGISwapChain` bound to the Qt `MainWindow` HWND — even though `RenderEnvironment::RenderFrame()` is **never called** anywhere in the app.
   - **Bug:** `adapterIndex` is completely ignored (`m_factory->EnumAdapters1(0, &adapter)` is hardcoded, and `D3D11CreateDeviceAndSwapChain` passes `NULL` for the adapter anyway).

3. **Adding a Window Overlay ([UniversalVROverlay/mainwindow.cpp](file:///c:/Users/scudz/workspaces/vrOverlay/UniversalVROverlay/mainwindow.cpp#L64-L70), [L367-L387](file:///c:/Users/scudz/workspaces/vrOverlay/UniversalVROverlay/mainwindow.cpp#L367-L387)):**
   - Clicking `+` opens modal `WindowSelect` ([UniversalVROverlay/windowselect.cpp](file:///c:/Users/scudz/workspaces/vrOverlay/UniversalVROverlay/windowselect.cpp#L21-L81)), which calls Win32 `EnumWindows(WindowSelectEnum, ...)` to collect visible top-level windows with non-empty titles and readable process executable names (`OpenProcess` + `GetModuleFileNameEx`).
   - Selecting a window emits `WindowSelected(WindowDescriptor&)` -> `MainWindow::on_AddOverlay()`.
   - `on_AddOverlay()` creates `new WindowOverlay(new OverlayTexture(m_env), m_vrSystem)`, registers it with `m_mgr->addOverlay(overlay)`, sets its HWND/title/exe/zero-matrix, and calls `overlay->ShowOverlay()`.

4. **Overlay Creation & Per-Overlay Texture Refresh Loop ([src/WindowOverlay.cpp](file:///c:/Users/scudz/workspaces/vrOverlay/src/WindowOverlay.cpp#L87-L142), [L362-L425](file:///c:/Users/scudz/workspaces/vrOverlay/src/WindowOverlay.cpp#L362-L425)):**
   - `WindowOverlay::ShowOverlay()` queries `GetClientRect(m_targetHwnd)`, creates a `DXGI_FORMAT_B8G8R8A8_UNORM` texture with `D3D11_RESOURCE_MISC_GDI_COMPATIBLE`, captures the window once via `OverlayTexture::setTextureFromWindow()`, creates an OpenVR overlay keyed by a random Boost UUID (`vr::VROverlay()->CreateOverlay(...)`), submits the initial texture via `SetOverlayTexture()`, sets alpha, calls `ShowOverlay()`, and spawns a **dedicated `boost::thread`** running `m_io->run()`.
   - On each timer tick (`m_rate` ms: 1, 5, 10, 24, 30, 50, or 60 FPS), `WindowOverlay::asyncUpdate()` calls `updateTexture()`:
     1. Calls `GetWindowRect(m_targetHwnd)` (note mismatch with `GetClientRect` in `ShowOverlay()`, causing an immediate texture reallocation on the first tick!).
     2. Calls `OverlayTexture::setTextureFromWindow()`: locks `RenderEnvironment::m_mtx`, recreates `ID3D11Texture2D` if size changed, acquires `IDXGISurface1::GetDC(TRUE, &textureDC)`, runs GDI `BitBlt(..., SRCCOPY)` from the target window's `GetDC(targetHWND)`, releases DCs, calls `PSSetShaderResources(0, 1, &m_resource)`, and unlocks.
     3. If the texture pointer changed, clears and re-submits via `SetOverlayTexture()`.
     4. Calls `vr::VROverlay()->GetOverlayTexture(...)` to fetch OpenVR's internal `ID3D11ShaderResourceView*`, copies `m_texVal` into it via `ID3D11DeviceContext::CopyResource()`, and releases it with `ReleaseNativeOverlayHandle(...)`.
     5. Re-applies tracking via `setOverlayTracking()`.

5. **VR Controller Interaction Loop ([src/OverlayManager.cpp](file:///c:/Users/scudz/workspaces/vrOverlay/src/OverlayManager.cpp#L93-L334)):**
   - `OverlayManager` runs its own background `boost::thread` firing `asyncUpdate()` every **5 ms (~200 Hz)** (initial delay 20 ms, rescheduled every 5 ms).
   - Every tick, it scans all `k_unMaxTrackedDeviceCount` devices to locate `controller1` and `controller2`, fetches their poses and button states via `GetControllerStateWithPose()`, and iterates all visible overlays:
     - Fetches overlay world transform at center UV `(0.5, 0.5)` via `GetTransformForOverlayCoordinates()`.
     - Converts controller pose into overlay-local space using `Eigen`: $T_{\text{local}} = T_{\text{overlay}}^{-1} \cdot T_{\text{controller}}$.
     - Performs a box proximity hit test around the overlay center: $|x|, |y| < 0.5 \cdot (\text{scale}/100)$ and $|z| < 0.1\text{ m}$.
     - If a controller is inside the overlay hit-box:
       - Attempts a haptic buzz (`TriggerHapticPulse(controller1, 2, 2000)` — commented as broken because Vive wand haptic axis is `0`, not `2`).
       - **Trigger (`rAxis[1].x > 0.75f`):** Grabs and repositions the overlay via `TrackingUpdate()`, computing new relative matrix $T_{\text{new}} = T_{\text{anchor}}^{-1} \cdot T_{\text{controller}}$ for HMD/controller-tracked overlays (or direct controller pose for spatial overlays).
       - **Touchpad click (debounced):** 4 quadrants adjust opacity $\pm 5\%$ (bottom left/right) or scale $\pm 5\%$ (top left/right).
       - **Grip button click (debounced):** Cycles tracking attachment mode (`SPACIAL -> HMD -> CONTROLLER1 -> CONTROLLER2`).
       - Emits Qt signal `textureUpdated(count)` so `MainWindow` refreshes the displayed sliders/textboxes if that overlay is currently selected.

### Runtime Sequence Diagram

```mermaid
sequenceDiagram
    participant UI as MainWindow (Qt UI Thread)
    participant OM as OverlayManager (200Hz Boost Thread)
    participant WO as WindowOverlay (N Per-Overlay Threads)
    participant OT as OverlayTexture + RenderEnvironment
    participant OVR as OpenVR / SteamVR

    UI->>WO: on_AddOverlay() -> ShowOverlay()
    WO->>OT: GenerateTexture() & setTextureFromWindow()
    WO->>OVR: CreateOverlay() + SetOverlayTexture() + ShowOverlay()

    loop Every 1000/FPS ms (per overlay)
        WO->>OT: lockD3D() -> GDI BitBlt -> unlockD3d()
        WO->>OVR: GetOverlayTexture() -> CopyResource() -> ReleaseNativeOverlayHandle()
        WO->>OVR: SetOverlayTransform*()
    end

    loop Every 5 ms (200 Hz)
        OM->>OVR: GetControllerStateWithPose() + GetTransformForOverlayCoordinates()
        OM->>WO: setOverlayMatrix() / setScale() / setTransparancy() / setTracking()
        WO->>OVR: SetOverlayTransform*() / SetOverlayAlpha()
        OM-->>UI: emit textureUpdated(index) [Qt QueuedConnection]
        UI->>WO: read getters & refresh widgets (with blockSignals)
    end
```

---

## 3. Complete Component Inventory

Total project source: **3,606 LOC** across 11 modules (excluding generated Qt files and 324 vendored Eigen files).

| Module | Files | LOC | Status | Responsibility |
|---|---|---|---|---|
| `main` | [src/main.cpp](file:///c:/Users/scudz/workspaces/vrOverlay/src/main.cpp) | 206 | Active (has dead code) | `WinMain`, `VR_Init`, creates `OverlayManager` & `MainWindow`. Contains unused `EnumProc`, unused global `wndVec`, commented raw-input code. |
| `MainWindow` | [UniversalVROverlay/mainwindow.h](file:///c:/Users/scudz/workspaces/vrOverlay/UniversalVROverlay/mainwindow.h), [.cpp](file:///c:/Users/scudz/workspaces/vrOverlay/UniversalVROverlay/mainwindow.cpp), [.ui](file:///c:/Users/scudz/workspaces/vrOverlay/UniversalVROverlay/mainwindow.ui) | 801 (+741 UI XML) | Active (God UI class) | Desktop control panel: overlay list, translation buttons/textboxes, rotation sliders, scale, opacity, FPS selector, tracking mode dropdown. Contains disabled `WM_INPUT` HID code (`&& false`). |
| `WindowSelect` | [UniversalVROverlay/windowselect.h](file:///c:/Users/scudz/workspaces/vrOverlay/UniversalVROverlay/windowselect.h), [.cpp](file:///c:/Users/scudz/workspaces/vrOverlay/UniversalVROverlay/windowselect.cpp), [.ui](file:///c:/Users/scudz/workspaces/vrOverlay/UniversalVROverlay/windowselect.ui) | 132 (+68 UI XML) | Active (incomplete) | Modal dialog enumerating Win32 windows. Note: `windowRefreshButton` exists in `.ui` but has **no connected slot**. |
| `WindowDescriptor` | [UniversalVROverlay/WindowDescriptor.h](file:///c:/Users/scudz/workspaces/vrOverlay/UniversalVROverlay/WindowDescriptor.h), [.cpp](file:///c:/Users/scudz/workspaces/vrOverlay/UniversalVROverlay/WindowDescriptor.cpp) | 102 | Active (cleanest leaf) | Value object holding `HWND`, window title (`std::wstring`), and exe name. Default args `=NULL` on `const std::wstring&` are invalid/UB if omitted. |
| `Overlay` | [inc/Overlay.h](file:///c:/Users/scudz/workspaces/vrOverlay/inc/Overlay.h) | 79 | Active (fat interface) | Pure virtual interface with 22 virtual methods. Pulls `<boost/asio.hpp>`, `<boost/uuid/...>`, `<windows.h>`, `<openvr.h>` into all consumers. |
| `OverlayManager` | [inc/OverlayManager.h](file:///c:/Users/scudz/workspaces/vrOverlay/inc/OverlayManager.h), [src/OverlayManager.cpp](file:///c:/Users/scudz/workspaces/vrOverlay/src/OverlayManager.cpp) | 571 | Active (hot path) | Owns `vector<shared_ptr<Overlay>>`, runs 200Hz controller polling & hit-test thread, emits Qt `textureUpdated(int)`. Contains unused Boost uBLAS `InvertMatrix`. |
| `WindowOverlay` | [inc/WindowOverlay.h](file:///c:/Users/scudz/workspaces/vrOverlay/inc/WindowOverlay.h), [src/WindowOverlay.cpp](file:///c:/Users/scudz/workspaces/vrOverlay/src/WindowOverlay.cpp) | 806 | Active (God domain class) | Implements `Overlay`, manages per-overlay thread/timer, OpenVR handle lifecycle, Eigen TRS math, and texture upload loop. |
| `OverlayTexture` | [inc/OverlayTexture.h](file:///c:/Users/scudz/workspaces/vrOverlay/inc/OverlayTexture.h), [src/OverlayTexture.cpp](file:///c:/Users/scudz/workspaces/vrOverlay/src/OverlayTexture.cpp) | 241 | Active | Wraps D3D11 `ID3D11Texture2D` + `IDXGISurface1`, captures Win32 window via GDI `BitBlt`, copies to OpenVR SRV. |
| `RenderEnvironment` | [inc/RenderEnvironment.h](file:///c:/Users/scudz/workspaces/vrOverlay/inc/RenderEnvironment.h), [src/RenderEnvironment.cpp](file:///c:/Users/scudz/workspaces/vrOverlay/src/RenderEnvironment.cpp) | 271 | Active (bloated) | Initializes D3D11 device/context/mutex. Also creates an unused swapchain, blend/rasterizer/depth states, and `VertexType` (`D3DXVECTOR3`). |
| `StaticOverlay` | [inc/StaticOverlay.h](file:///c:/Users/scudz/workspaces/vrOverlay/inc/StaticOverlay.h), [src/StaticOverlay.cpp](file:///c:/Users/scudz/workspaces/vrOverlay/src/StaticOverlay.cpp) | 162 | **Dead / Uninstantiable** | Leftover image-file overlay class. Only implements 7 of 22 pure virtual methods on `Overlay`. Never instantiated. |
| `VertexObject` | [inc/VertexObject.h](file:///c:/Users/scudz/workspaces/vrOverlay/inc/VertexObject.h), [src/VertexObject.cpp](file:///c:/Users/scudz/workspaces/vrOverlay/src/VertexObject.cpp) | 215 | **Dead Code** | Unused D3D11 quad vertex/index buffer helper (`draw()` is commented out; leaks `vertices`/`indices` in `Init()`). |
| `UniversalVROverlayTest` | [UniversalVROverlayTest/UniversalVROverlayTest.cpp](file:///c:/Users/scudz/workspaces/vrOverlay/UniversalVROverlayTest/UniversalVROverlayTest.cpp) | 11 | **Empty Stub** | `int main() { return 0; }`. No actual test cases exist. |

---

## 4. Concurrency Model & Critical Bugs Inventory

### Threading Topology

When $N$ window overlays are active, UVROverlay runs **$N + 2$ threads**:
- **Thread 1 (Main / Qt GUI Thread):** Runs `QApplication::exec()`, handles widget slots, calls `Overlay` setters directly without locking `WindowOverlay::mtx_`, and reads `OverlayManager::getOverlays()` without locking `OverlayManager::mtx_`.
- **Thread 2 (`OverlayManager::m_updateThread`):** 200 Hz `boost::asio` timer loop locking `OverlayManager::mtx_`, querying OpenVR poses, calling `Overlay` setters, and emitting Qt signals cross-thread.
- **Threads $3 \dots N+2$ (1 `WindowOverlay::m_updateThread` per overlay):** Each runs its own `boost::asio::io_service` + `deadline_timer`, locking `WindowOverlay::mtx_` and `RenderEnvironment::m_mtx` to `BitBlt` and `CopyResource`.

### Verified Critical Bugs & Root Causes

| Severity | Location | Issue & Impact |
|---|---|---|
| **Critical (Deadlock)** | [src/WindowOverlay.cpp:52-66](file:///c:/Users/scudz/workspaces/vrOverlay/src/WindowOverlay.cpp#L52-L66) | `~WindowOverlay()` acquires `boost::lock_guard<boost::mutex> guard(mtx_)`, then calls `HideOverlay()` -> `m_updateThread->join()`. If `updateTexture()` on `m_updateThread` is blocked waiting on `mtx_`, deleting an overlay **deadlocks permanently**. |
| **Critical (Deadlock)** | [src/OverlayTexture.cpp:126-149](file:///c:/Users/scudz/workspaces/vrOverlay/src/OverlayTexture.cpp#L126-L149) | `setTextureFromWindow()` calls `m_d3dEnv->lockD3D()` on line 126, then returns `false` early on lines 145 and 148 if `QueryInterface` or `GetDC` fails **without calling `unlockD3d()`**, permanently deadlocking all overlays. |
| **Critical (UB / Crash)** | [src/OverlayTexture.cpp:23-29](file:///c:/Users/scudz/workspaces/vrOverlay/src/OverlayTexture.cpp#L23-L29) | `OverlayTexture` constructor leaves 7 raw COM pointers (`m_texVal`, `m_presentTex`, `m_resource`, `m_presentResource`, `m_surface`, `m_view`, `m_buffer`) **uninitialized**. `~OverlayTexture()` calls `->Release()` on garbage pointers. |
| **Critical (Data Race)** | [UniversalVROverlay/mainwindow.cpp](file:///c:/Users/scudz/workspaces/vrOverlay/UniversalVROverlay/mainwindow.cpp#L81) | `MainWindow` reads `m_mgr->getOverlays()` (returning const-ref to `m_overlayVec`) and mutates `WindowOverlay` fields from the Qt UI thread with **no synchronization** against `OverlayManager::mtx_` or `WindowOverlay::mtx_`. |
| **High (Unsigned Bug)** | [src/OverlayManager.cpp:97-142](file:///c:/Users/scudz/workspaces/vrOverlay/src/OverlayManager.cpp#L97-L142), [src/WindowOverlay.cpp:309-354](file:///c:/Users/scudz/workspaces/vrOverlay/src/WindowOverlay.cpp#L309-L354) | `controller1`/`controller2` are unsigned (`vr::TrackedDeviceIndex_t` / `uint32_t`) initialized to `-1` (`0xFFFFFFFF`). Subsequent checks `controller1 >= 0` and `controller2 >= 0` are **always true**, breaking single-controller or zero-controller discovery. |
| **High (Math / README Bug)** | [src/WindowOverlay.cpp:467-492](file:///c:/Users/scudz/workspaces/vrOverlay/src/WindowOverlay.cpp#L467-L492), [L582-605](file:///c:/Users/scudz/workspaces/vrOverlay/src/WindowOverlay.cpp#L582-L605) | `setOverlayMatrix()` truncates translations to `int` (`* 25.0f`) and decomposes rotation via `Eigen::Matrix3f::eulerAngles(0, 1, 2)` into `int` degrees, then calls `updateTransform()` which recomposes `T * Rx * Ry * Rz * S`. `eulerAngles()` returns non-continuous branch flips near $\pm 90^\circ$/$\pm 180^\circ$ — **directly causing the README's "shaky angular movements" and "spatial tracking does not replicate positioning" bugs**. |
| **High (Logic Bug)** | [src/WindowOverlay.cpp:427-443](file:///c:/Users/scudz/workspaces/vrOverlay/src/WindowOverlay.cpp#L427-L443) | `setScale()` uses two separate `if` statements (`if (scale < 0) m_scale = 0; if (scale > 100) m_scale = 100; else m_scale = scale;`). Any negative `scale` hits the `else` branch and overwrites `m_scale` with the negative value! |
| **Medium (Resource Leaks)** | [src/OverlayManager.cpp:49-51](file:///c:/Users/scudz/workspaces/vrOverlay/src/OverlayManager.cpp#L49-L51), [src/RenderEnvironment.cpp:105-154](file:///c:/Users/scudz/workspaces/vrOverlay/src/RenderEnvironment.cpp#L105-L154), [UniversalVROverlay/mainwindow.cpp:34-37](file:///c:/Users/scudz/workspaces/vrOverlay/UniversalVROverlay/mainwindow.cpp#L34-L37) | `~OverlayManager()` leaks and abandons its running thread; `~RenderEnvironment()` releases zero COM objects and leaks the first `m_swapRenderView` created on line 105 before overwriting it on line 140; `~MainWindow()` leaks `m_env`; `on_addOverlayButton_clicked()` leaks `new WindowSelect()`. |
| **Medium (API Misuse)** | [src/WindowOverlay.cpp:102](file:///c:/Users/scudz/workspaces/vrOverlay/src/WindowOverlay.cpp#L102) vs [L382](file:///c:/Users/scudz/workspaces/vrOverlay/src/WindowOverlay.cpp#L382) | `ShowOverlay()` sizes the texture with `GetClientRect()`, while `updateTexture()` uses `GetWindowRect()`, forcing an unnecessary GPU texture destroy/recreate on the very first frame. |
| **Medium (Haptics Bug)** | [src/OverlayManager.cpp:202](file:///c:/Users/scudz/workspaces/vrOverlay/src/OverlayManager.cpp#L202) | Calls `TriggerHapticPulse(controller1, 2, 2000)` unconditionally on `controller1` even when `controller2` triggered hover, and passes axis `2` instead of `0` (hence the comment `-- Not working fix`). |
| **Low (Missing UI Wiring)** | [src/WindowOverlay.cpp:494-497](file:///c:/Users/scudz/workspaces/vrOverlay/src/WindowOverlay.cpp#L494-L497), [src/OverlayManager.cpp:312](file:///c:/Users/scudz/workspaces/vrOverlay/src/OverlayManager.cpp#L312) | `WindowOverlay::getOverlayUuid()` returns a default nil UUID instead of `m_overlayUID`; Controller 2 grip toggle omits `emit textureUpdated(count)`; `m_moveLockFlag` has no UI control exposed in `mainwindow.ui`. |

---

## 5. Build System & External Dependency Rot

Auditing [UniversalVROverlay.sln](file:///c:/Users/scudz/workspaces/vrOverlay/UniversalVROverlay.sln), [UniversalVROverlay.vcxproj](file:///c:/Users/scudz/workspaces/vrOverlay/UniversalVROverlay/UniversalVROverlay.vcxproj), [UniversalVROverlay.pro](file:///c:/Users/scudz/workspaces/vrOverlay/UniversalVROverlay/UniversalVROverlay.pro), and [UniversalVROverlayTest.vcxproj](file:///c:/Users/scudz/workspaces/vrOverlay/UniversalVROverlayTest/UniversalVROverlayTest.vcxproj) reveals why the project cannot build without modernization:

1. **Obsolete Toolset & SDKs:** Platform toolset `v140` (VS 2015), Windows SDK `8.1`, and the discontinued **Microsoft DirectX SDK (June 2010)** (`D3DX11.h`, `D3dx9math.h`).
2. **Hardcoded Machine-Specific Paths:**
   - Qt 5.7: `D:\Qt\Qt5.7.0\5.7\msvc2015_64\include\...`
   - Eigen: `D:\Users\scudzey\Downloads\eigen-eigen-dc6cfdf9bcec\eigen-eigen-dc6cfdf9bcec` (only in `Debug|x64`; absent from `Release|x64` and `Test|x64`!)
   - OpenVR: Mixed `$(OpenVR_Path)` and hardcoded `C:\openVR\lib\win64`
   - GoogleTest: `E:\googletest-release-1.8.0\googletest\msvc\...`
   - Boost: `$(Boost_Path)\include\boost-1_61`
3. **Broken Secondary Build Files:** `UniversalVROverlay.pro` / `.pri` reference deleted files (`main2.cpp`, `OverlayManagerFormView.h/.cpp`, `resources.h`, `stdafx.h`) and `/Boost/`.
4. **Configuration Quirks:**
   - `Release|x64` links Release Qt libs (`Qt5Core.lib`) at `WarningLevel=Level1` and contains a malformed define `-D-D_SCL_SECURE_NO_WARNINGS`.
   - `Debug|x64` links **Release** Qt libs (`Qt5Core.lib`) against `MultiThreadedDebugDLL` (`MDd`) — an ABI/heap mismatch!
   - `Test|x64` contains a leftover DRM-like define `TEST_VER;HDD_SERIAL=2224541564`.
   - `.vcxproj` declares `.NET` `<Reference>` entries (`System`, `System.Windows.Forms`, etc.) even though this is a native C++ Qt project.
   - `GeneratedFiles/ui_mainwindow.h` and `GeneratedFiles/ui_windowselect.h` are checked into Git, while `moc_*.cpp` files are referenced by `.vcxproj` and generated via hardcoded `$(QTDIR)\bin\moc.exe` custom build rules.
