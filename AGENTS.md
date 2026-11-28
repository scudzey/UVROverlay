# UVROverlay — Agent Alignment Guide

This file aligns coding agents and contributors working on **UVROverlay**.

## Project Purpose

UVROverlay is a Windows C++20 desktop application that captures arbitrary Win32/DWM application windows via **Windows.Graphics.Capture (Direct3D 11)** and projects them as interactive 3D overlays inside VR using **OpenVR 2.x (`IVROverlay_028` + `IVRInput`)**, controlled via a **Qt 6 Widgets** desktop UI or VR motion controllers.

## Architecture & Modernization Documentation

1. **[Documentation Index & Roadmap](docs/README.md)** — Reading order and modernization phases.
2. **[Current State & Legacy Architecture](docs/current-state-architecture.md)** — Historical baseline of the 2016 codebase and bugs fixed during refactoring.
3. **[MIT Design Structure Matrix (DSM) Analysis](docs/dsm-analysis.md)** — Dependency analysis and target layered architecture now enforced via CMake targets.
4. **[VR SDK Modernization Analysis](docs/vr-sdk-modernization.md)** — OpenVR 2.x (`IVROverlay_028` + `IVRInput`) vs. OpenXR (`XR_EXTX_overlay` / `XR_APILAYER`) evaluation and backend abstraction design.
5. **[Eigen Removal & Idiomatic Project Structure](docs/eigen-removal-and-project-structure.md)** — Rationale for removing vendored Eigen and structuring the CMake + `vcpkg` manifest build.

## Modernized Codebase Layout (Enforced via CMake Targets)

- **`src/core/` (`uvr_core`, STATIC):** Pure C++20 domain library — **zero Qt, zero Win32, zero OpenVR headers**. `Eigen3::Eigen` is linked `PRIVATE` and encapsulated strictly inside `MathTypes.cpp`. Stores poses as `Vec3` (meters) + unit `Quat` (no Euler gimbal-flip jitter).
- **`src/vr/openvr/` (`uvr_vr_openvr`, STATIC):** Isolated OpenVR 2.x (`IVROverlay_028` + `IVRInput`) implementation of `IVROverlayBackend`. Uses PIMPL in `OpenVRBackend.h` so `<openvr.h>` never leaks to callers.
- **`src/capture/` (`uvr_capture_win32`, STATIC):** Direct3D 11 (`D3DDeviceContext` via WRL `ComPtr`), `Windows.Graphics.Capture` (`WgcCaptureBackend`), and Win32 DWM-aware `WindowEnumerator`.
- **`src/ui/` + `src/app/` (`UVROverlay`, Qt 6 WIN32 app):** Thread-safe `OverlayViewModel`, Qt 6 `MainWindow` / `WindowSelectDialog` (`AUTOUIC`/`AUTOMOC`), and clean RAII composition root (`src/app/main.cpp`).
- **`assets/input/`:** OpenVR `IVRInput` action manifest (`actions.json`) and default controller bindings (Vive, Valve Index, Oculus/Meta Touch), deployed post-build beside `UVROverlay.exe`.
- **`tests/` (`uvr_tests`, GoogleTest):** Headless unit tests (`MathTypesTest`, `OverlayModelTest`, `InteractionControllerTest`, `OverlayControllerTest`, `OpenVRMathTest`) running without SteamVR or a GPU.

## Build & Test Commands (Windows / Visual Studio 2022 + vcpkg)

Set `VCPKG_ROOT` (e.g. `C:\vcpkg`), then:

- **Fast core + VR + capture + unit tests (no Qt build):**
  ```powershell
  cmake --preset core-debug
  cmake --build --preset core-debug
  ctest --preset core-debug --output-on-failure
  ```
- **Full desktop app (includes lean Qt 6 `qtbase`):**
  ```powershell
  cmake --preset full-debug
  cmake --build --preset full-debug
  ctest --preset full-debug --output-on-failure
  ```

## Architectural Invariants (Do Not Violate)

1. **Preserve DSM target boundaries:** Never add `#include <openvr.h>`, `<d3d11.h>`, `<Windows.h>`, `<Eigen/...>`, or Qt headers into `src/core/*.h` (keep `Eigen` private to `MathTypes.cpp`).
2. **Never re-introduce Boost, legacy D3DX, or vendored third-party source trees:** Use C++20 STL (`std::jthread`, `std::mutex`, `std::optional`, `std::chrono`) and declare external libraries in `vcpkg.json`.
3. **Never hold `OverlayController::mutex_` while joining threads or invoking UI callbacks:** Maintain the unidirectional command -> `OverlayController` -> queued `OverlayViewModel` signal flow.
4. **Add unit tests for all new domain/interaction features:** Every new behavior in `uvr_core` should ship with headless GoogleTest coverage in `tests/`.
