# GitHub Copilot Code Review Instructions — UVROverlay

Review every pull request against UVROverlay's architectural invariants, real-time VR constraints, and end-to-end quality standards. Prioritize real bugs, race conditions, lifetime leaks, architectural boundary violations, and missing test coverage over cosmetic nits (formatting is enforced automatically by `clang-format`).

## 1. Architectural DSM Boundaries (Hard Invariants)
- **`src/core/` (`uvr_core`)** must remain pure C++20 with **zero** `#include`s of Win32 (`<Windows.h>`), Direct3D/DXGI (`<d3d11*.h>`, `<dxgi*.h>`), OpenVR (`<openvr.h>`), Qt (`<Q*>`), or Dear ImGui (`imgui*.h`).
- **`Eigen`** is strictly `PRIVATE` to `src/core/MathTypes.cpp` — never include `<Eigen/...>` in any header.
- **`<openvr.h>`** must remain isolated inside `src/vr/openvr/` behind the `OpenVRBackend` PIMPL firewall.
- **Dear ImGui** must remain isolated inside `src/vrmenu/`.
- Concrete backend classes (`OpenVRBackend`, `WgcCaptureBackend`) should only be wired inside the composition root (`src/app/main.cpp`).

## 2. Threading, Locking & Real-Time VR Performance
- **Never hold `OverlayController::mutex_` while joining threads, invoking external callbacks, or calling blocking Win32/OpenVR APIs.** Copy snapshots under the lock, release the lock, then invoke callbacks or backend operations.
- Always acquire `D3DDeviceContext::lockContext()` via RAII `std::unique_lock` before issuing D3D11 immediate-context calls across threads.
- Keep the 60 Hz VR tick loop (`OverlayController::stepOnce`, `VrMenuHost`, `OpenVRInput::poll`) free of per-frame heap allocations, blocking I/O, or unnecessary D3D11 texture/resource reallocations.
- Avoid dual-thread races on `IVRInput::UpdateActionState()`; keep input polling coherent through `OpenVRInput`'s snapshot cache.

## 3. Coordinate Systems, Math & Pose Stability
- Store overlay poses as `Vec3` (meters) + unit `Quat` (never store Euler angles as primary state).
- Convert Euler angles using **YXZ order (`Ry * Rx * Rz`)** with pitch clamped to `[-89°, 89°]` so yaw/roll sweeps across ±90° and ±180° never gimbal-flip.
- Reject or clamp invalid overlay dimensions (width ≤ 0), opacity/curvature outside `[0, 1]`, and NaN/Inf inputs.

## 4. Windows COM / WRL / D3D11 / OpenVR Hygiene
- Manage all COM interfaces with `Microsoft::WRL::ComPtr` (no raw `AddRef`/`Release` leaks).
- Check `HRESULT` / `EVROverlayError` / `EVRInputError` return values and handle window close, zero-size windows, and lost capture sessions gracefully.
- Any action path added or renamed in `src/vr/openvr/OpenVRInput.cpp` must match `assets/input/actions.json` and all 3 default binding files (`bindings_vive_controller.json`, `bindings_knuckles.json`, `bindings_oculus_touch.json`).

## 5. Complexity & End-to-End Completeness
- Flag new functions with **cyclomatic complexity > 15** or **> 80 lines** and suggest decomposing pure logic into small, testable helpers (ideally inside `src/core/`).
- Every behavior change or bug fix in `src/core/` (or pure state logic) must ship with corresponding headless GoogleTest coverage in `tests/`.
- When a PR modifies UI, VR interaction, or capture pipelines, verify shutdown ordering, error paths, and edge cases (e.g., empty window list, closed target window, hidden menu, disconnected controller) are handled end-to-end.
