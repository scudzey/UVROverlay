# Removing Vendored Eigen & Idiomatic C++ Project Structure

This document answers two closely related questions for modernizing **UVROverlay**:
1. What is required to remove the vendored **Eigen 3.2.9** library (`third_party/Eigen-3.2.9/`) from the Git repository?
2. How should the project, its dependencies, and its build system be structured idiomatically for modern C++ on Windows?

---

## 1. Audit of Eigen in the Current Repository

### Physical Footprint in Git & Working Tree
- **Location:** `third_party/Eigen-3.2.9/` (added in commit `070069d`, Aug 9, 2016)
- **File Count:** **324 files** (compared to only ~25 actual project source/UI/build files!)
- **Working Tree Size:** **3.06 MB** (`3,058,790` bytes)
- **Git Pack Size Impact:** Almost the entire `.git` pack (`867.89 KiB`) is `third_party/Eigen-3.2.9/`.

### Surprising Build Discovery
Auditing [UniversalVROverlay.vcxproj](file:///c:/Users/scudz/workspaces/vrOverlay/UniversalVROverlay/UniversalVROverlay.vcxproj) shows that **`third_party/Eigen-3.2.9/` is never referenced anywhere in the build files!**
- In `Debug|x64` ([lines 167, 496, 534, 712](file:///c:/Users/scudz/workspaces/vrOverlay/UniversalVROverlay/UniversalVROverlay.vcxproj#L712)), the project hardcodes:
  `D:\Users\scudzey\Downloads\eigen-eigen-dc6cfdf9bcec\eigen-eigen-dc6cfdf9bcec`
- In `Release|x64`, `Test|x64`, and all `Win32` configs, **no Eigen include path is configured at all**.

### Actual Code Surface Area Using Eigen
Eigen is used in **only two `.cpp` files** (and included unnecessarily in two `.h` files):

| File | Current Eigen Usage | Notes |
|---|---|---|
| [inc/OverlayManager.h:28-30](file:///c:/Users/scudz/workspaces/vrOverlay/inc/OverlayManager.h#L28-L30) | `#include <Eigen/Dense>`, `<Eigen/Geometry>`, `<Eigen/LU>` | **Zero `Eigen::` symbols in header!** Move includes to `.cpp` or remove entirely. |
| [src/OverlayManager.cpp:171-186,391-440](file:///c:/Users/scudz/workspaces/vrOverlay/src/OverlayManager.cpp#L171-L186) | `Eigen::Transform<float, 3, Eigen::Affine>`, `Eigen::Matrix<float, 4, 4>` `.inverse()` and matrix multiply | Computes $T_{\text{overlay}}^{-1} \cdot T_{\text{controller}}$ for hit-testing and $T_{\text{anchor}}^{-1} \cdot T_{\text{controller}}$ during grab. |
| [inc/WindowOverlay.h:26-27](file:///c:/Users/scudz/workspaces/vrOverlay/inc/WindowOverlay.h#L26-L27) | `#include <Eigen/Dense>`, `<Eigen/Geometry>` | **Zero `Eigen::` symbols in header!** |
| [src/WindowOverlay.cpp:476-484,585-603](file:///c:/Users/scudz/workspaces/vrOverlay/src/WindowOverlay.cpp#L476-L484) | `Eigen::Matrix3f::eulerAngles(0, 1, 2)`, `Eigen::Translation3f`, `Eigen::AngleAxisf`, `Eigen::Scaling`, `Eigen::Transform<float, 3, Eigen::Affine>` | Composes `T * Rx * Ry * Rz * S` and decomposes rotation to Euler angles (note: using `eulerAngles` here is actually the root cause of the controller grab jitter bug!). |

---

## 2. Strategic Decision: Externalize Eigen vs. Replace Eigen

Because Eigen is used for **fewer than 40 lines of standard 3D rigid-body math** (3D vectors, quaternions, 4x4 affine transforms, and rigid-body inverse), you have three clean options once `third_party/Eigen-3.2.9/` is removed:

| Option | Pros | Cons | Best Fit If... |
|---|---|---|---|
| **Option 1: Keep Eigen (Externalized via `vcpkg` `eigen3`, latest 3.4 / 5.0.x)** | Minimal code changes to existing math calls; battle-tested `Eigen::Quaternionf` / `Eigen::Isometry3f` (note: use `Isometry3f` instead of `Affine` for rigid poses); familiar to you. | Heavy template headers increase compile times if leaked into headers (mitigated by keeping Eigen in `MathTypes.cpp`). | You plan to add advanced math later (Kalman smoothing filters, spline curves, least-squares calibration) or prefer Eigen's API. |
| **Option 2: Replace with `glm` (via `vcpkg` `glm`)** | Purpose-built for 3D graphics/VR (`glm::vec3`, `glm::quat`, `glm::mat4`); lightweight; fast compile times; matches OpenVR/OpenXR/DX tutorials closely. | Adds one small header-only package dependency. | You want idiomatic 3D graphics/VR math with clean quaternion/matrix ergonomics. |
| **Option 3: Replace with `DirectXMath` (Built into Windows SDK)** | **Zero external dependencies**; SIMD-accelerated; ships with MSVC/Windows SDK; aligns naturally with D3D11. | Slightly verbose API (`XMVECTOR`/`XMFLOAT3` alignment rules); Windows-only (though UVROverlay is already Windows-only). | You want the absolute smallest dependency footprint on Windows. |

**Recommendation:**
- Either **Option 1 (Externalized `eigen3` via `vcpkg`)** — encapsulated inside `src/core/MathTypes.cpp` and switched from `eulerAngles()` to `Eigen::Quaternionf` + `Eigen::Isometry3f` — OR **Option 2 (`glm` via `vcpkg`)**.
- Whichever library is chosen, **do not expose third-party math types in public headers** (or restrict them to `uvr_core`'s `MathTypes` leaf) so swapping later is trivial.

---

## 3. Step-by-Step: Removing Eigen from Git

### Step A: Remove from Working Tree & Future Commits (Standard, Safe — Recommended)

If you want to preserve historical commits and the `ALPHA-0.0.1` tag without rewriting Git history or force-pushing:

```powershell
# 1. Remove the vendored Eigen directory from Git tracking
git rm -r third_party/Eigen-3.2.9

# 2. If third_party/ is now empty, Git automatically drops the directory.
# 3. Verify status and commit alongside the new CMakeLists.txt + vcpkg.json
git status
git commit -m "Remove vendored Eigen 3.2.9 in favor of vcpkg dependency management"
```

### Step B (Optional): Purge Eigen from Entire Git History

Because `third_party/Eigen-3.2.9` is ~800 KB compressed in `.git`, removing it from history is **optional** (the pack is already < 1 MB). Only do this if you specifically want a spotless history and are comfortable rewriting every commit hash since `070069d` (Aug 2016) and re-tagging `ALPHA-0.0.1`:

```powershell
# Requires git-filter-repo (pip install git-filter-repo) on a fresh mirror clone:
git filter-repo --invert-paths --path third_party/Eigen-3.2.9

# Inspect resulting size:
git count-objects -vH

# WARNING: Rewrites history! Requires force push and re-cloning by any collaborators:
# git push origin --force --all
# git push origin --force --tags
```

### Step C: Remove Legacy Build References
- Delete the hardcoded `D:\Users\scudzey\Downloads\eigen-eigen-dc6cfdf9bcec\...` path in `UniversalVROverlay.vcxproj` (or retire `.vcxproj` / `.sln` / `.pro` / `.pri` entirely as part of migrating to CMake).
- Remove `#include <Eigen/...>` from `inc/OverlayManager.h` and `inc/WindowOverlay.h`.

---

## 4. Eliminating Other Obsolete Dependencies

While moving off vendored Eigen, audit the rest of the 2016 dependencies — **two of the heaviest ones can be eliminated completely**:

| Legacy Dependency | Current Usage in UVROverlay | Modern C++20 / Windows SDK Replacement |
|---|---|---|
| **Boost 1.61** *(huge build dep!)* | `boost::thread`, `boost::mutex`, `boost::lock_guard`, `boost::optional`, `boost::bind`, `boost::lexical_cast`, `boost::asio::io_service` + `deadline_timer`, `boost::uuids::random_generator`, unused `boost::numeric::ublas` | **Delete Boost entirely!**<br>• `boost::thread` / `mutex` / `lock_guard` -> `std::jthread`, `std::mutex`, `std::scoped_lock`<br>• `boost::optional` -> `std::optional`<br>• `boost::bind` -> C++ lambdas<br>• `boost::lexical_cast` -> `std::to_wstring` / `std::format`<br>• `boost::asio` timer -> `QTimer` (UI) or `std::condition_variable` + `std::chrono::steady_clock` loop<br>• `boost::uuids` -> Win32 `CoCreateGuid` + `StringFromGUID2` (10 lines) or simple monotonic `uint64_t` overlay key<br>• `boost::numeric::ublas` -> delete (dead code) |
| **June 2010 DirectX SDK (`D3DX11`, `D3dx9math`)** | `D3DXVECTOR3`/`2` in `RenderEnvironment.h` (only used by dead `VertexObject`), unused `#include <D3DX11.h>` | **Delete completely!** Use standard Windows 10/11 SDK (`<d3d11_1.h>`, `<dxgi1_2.h>`, `<wrl/client.h>` `ComPtr`). |
| **Checked-in Qt `GeneratedFiles/` & manual `moc`/`uic`** | `GeneratedFiles/ui_*.h`, manual custom build commands in `.vcxproj` | **Delete `GeneratedFiles/` from Git!** Enable `CMAKE_AUTOMOC`, `CMAKE_AUTOUIC`, `CMAKE_AUTORCC` in CMake. |
| **Hardcoded `E:\googletest-release-1.8.0`** | Empty test stub in `.sln` | Replace with `gtest` in `vcpkg.json` + CMake `find_package(GTest)` + `gtest_discover_tests()`. |

---

## 5. Dependency Management Comparison (Modern C++ on Windows)

| Tool | Verdict | Why |
|---|---|---|
| **CMake + `vcpkg` Manifest Mode (`vcpkg.json`)** | **Recommended** | First-class integration with Visual Studio 2022/2026, VS Code, and GitHub Actions on Windows; single declarative `vcpkg.json` pins exact versions (via `builtin-baseline`) for `openvr`, `eigen3` (or `glm`), `qtbase` (Qt 6), and `gtest`; binary caching avoids rebuilds; zero vendored code in Git. |
| **CMake `FetchContent`** | Good for tiny header-only libs | Great for `glm` or `gtest`, awkward for heavy binary SDKs like Qt 6 and OpenVR. |
| **Conan 2** | Viable alternative | Strong C++ package manager, though `vcpkg` has smoother zero-config Visual Studio / MSVC integration on Windows. |
| **Git Submodules** | Not recommended | Still pulls full source trees, requires manual build wiring per dependency, and suffers from detached-HEAD friction. |

---

## 6. Proposed Idiomatic Project Layout

Replace the fragmented `inc/` + `src/` + `UniversalVROverlay/` + `UniversalVROverlayTest/` + `third_party/` layout with a standard CMake multi-target repository layout:

```text
UVROverlay/
├── AGENTS.md                       # Agent alignment brief
├── README.md                       # User-facing overview & build instructions
├── LICENSE                         # GPLv3
├── .gitignore                      # Clean CMake/VS/vcpkg/build ignore rules
├── CMakeLists.txt                  # Top-level CMake (C++20, targets, CTest)
├── CMakePresets.json               # Standard configure/build/test presets (x64-windows)
├── vcpkg.json                      # Declarative dependency manifest (openvr, eigen3/glm, qtbase, gtest)
├── vcpkg-configuration.json        # Registry / baseline pinning
├── assets/
│   └── input/
│       ├── actions.json            # OpenVR IVRInput action manifest
│       ├── bindings_vive.json
│       ├── bindings_knuckles.json
│       └── bindings_oculus_touch.json
├── docs/                           # Architecture, DSM, VR SDK, and structure docs
│   ├── README.md
│   ├── current-state-architecture.md
│   ├── dsm-analysis.md
│   ├── vr-sdk-modernization.md
│   └── eigen-removal-and-project-structure.md
├── src/
│   ├── core/                       # Target: uvr_core (STATIC lib — ZERO Qt, Win32, or VR SDK!)
│   │   ├── MathTypes.h / .cpp      # Vec3, Quat, Pose, rigid-body transforms
│   │   ├── OverlayModel.h / .cpp   # State, bounds, rate, tracking anchor
│   │   ├── IVROverlayBackend.h     # Abstract VR backend contract
│   │   ├── ICaptureBackend.h       # Abstract capture contract
│   │   ├── InteractionController.h / .cpp # Hit-test & grab/adjust gesture logic
│   │   └── OverlayController.h / .cpp     # Overlay collection & lifecycle orchestration
│   ├── vr/                         # Target: uvr_vr_openvr (STATIC lib — isolates OpenVR 2.x)
│   │   └── openvr/
│   │       ├── OpenVRBackend.h / .cpp
│   │       └── OpenVRInput.h / .cpp
│   ├── capture/                    # Target: uvr_capture_win32 (STATIC lib — D3D11 + WGC + EnumWindows)
│   │   ├── D3DDeviceContext.h / .cpp
│   │   ├── WgcCaptureBackend.h / .cpp
│   │   └── WindowEnumerator.h / .cpp
│   ├── ui/                         # Target: uvr_ui (Qt 6 Widgets + ViewModel)
│   │   ├── OverlayViewModel.h / .cpp
│   │   ├── MainWindow.h / .cpp / .ui
│   │   └── WindowSelectDialog.h / .cpp / .ui
│   └── app/                        # Target: UVROverlay (WIN32 executable — composition root)
│       ├── main.cpp
│       └── UVROverlay.rc
└── tests/                          # Target: uvr_tests (GoogleTest — links uvr_core only!)
    ├── MathTypesTest.cpp           # Pose composition, inverse, quaternion stability
    ├── InteractionControllerTest.cpp # Hit-box, grab delta, debounce, lock flag
    ├── OverlayControllerTest.cpp   # Lifecycle & tracking mode transitions with mock IVROverlayBackend
    └── mocks/
        ├── MockVRBackend.h
        └── MockCaptureBackend.h
```

### Reference `vcpkg.json` (Manifest Mode)

```json
{
  "$schema": "https://raw.githubusercontent.com/microsoft/vcpkg-tool/main/docs/vcpkg.schema.json",
  "name": "uvr-overlay",
  "version-semver": "0.1.0",
  "dependencies": [
    "openvr",
    "eigen3",
    "qtbase",
    "gtest"
  ]
}
```

*(Note: If you choose `glm` instead of Eigen, replace `"eigen3"` with `"glm"`. If you choose `DirectXMath`, omit the math dependency entirely. Using `qtbase` instead of the full `qt6` metapackage installs only `Core`/`Gui`/`Widgets` and cuts first-build time dramatically!)*

### Reference Target Graph in `CMakeLists.txt`

```cmake
cmake_minimum_required(VERSION 3.25)
project(UVROverlay VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Eigen3 CONFIG REQUIRED)
find_package(openvr CONFIG REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

# 1. Pure domain library — zero Qt, Win32, or OpenVR headers!
add_library(uvr_core STATIC
    src/core/MathTypes.cpp
    src/core/OverlayModel.cpp
    src/core/InteractionController.cpp
    src/core/OverlayController.cpp
)
target_include_directories(uvr_core PUBLIC src/core)
target_link_libraries(uvr_core PRIVATE Eigen3::Eigen)

# 2. Isolated OpenVR 2.x adapter
add_library(uvr_vr_openvr STATIC
    src/vr/openvr/OpenVRBackend.cpp
    src/vr/openvr/OpenVRInput.cpp
)
target_link_libraries(uvr_vr_openvr PUBLIC uvr_core PRIVATE openvr::openvr)

# 3. Isolated Win32 / D3D11 / WGC capture adapter
add_library(uvr_capture_win32 STATIC
    src/capture/D3DDeviceContext.cpp
    src/capture/WgcCaptureBackend.cpp
    src/capture/WindowEnumerator.cpp
)
target_link_libraries(uvr_capture_win32 PUBLIC uvr_core PRIVATE d3d11 dxgi windowsapp)

# 4. Qt 6 desktop UI & composition root
qt_standard_project_setup()
qt_add_executable(UVROverlay WIN32
    src/app/main.cpp
    src/ui/OverlayViewModel.cpp
    src/ui/MainWindow.cpp
    src/ui/MainWindow.ui
    src/ui/WindowSelectDialog.cpp
    src/ui/WindowSelectDialog.ui
)
target_link_libraries(UVROverlay PRIVATE
    uvr_core
    uvr_vr_openvr
    uvr_capture_win32
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
)

# 5. Headless unit tests (runs in CI without SteamVR or a GPU!)
include(CTest)
if(BUILD_TESTING)
    find_package(GTest CONFIG REQUIRED)
    add_executable(uvr_tests
        tests/MathTypesTest.cpp
        tests/InteractionControllerTest.cpp
        tests/OverlayControllerTest.cpp
    )
    target_link_libraries(uvr_tests PRIVATE uvr_core GTest::gtest_main)
    include(GoogleTest)
    gtest_discover_tests(uvr_tests)
endif()
```

### Why This Structure Enforces the Target DSM Automatically
Because **CMake target boundaries enforce `#include` and link boundaries at build time**, the architecture cannot regress:
- `uvr_core` literally **cannot compile** if someone accidentally writes `#include <openvr.h>`, `#include <QObject>`, or `#include <d3d11.h>` — enforcing the clean DSM boundary mechanically.
- `uvr_tests` links only `uvr_core`, guaranteeing fast, headless CI testing without SteamVR or a VR headset connected.
- `Eigen3::Eigen` is linked `PRIVATE` to `uvr_core` (never `PUBLIC`), guaranteeing zero transitive header leakage into UI or VR adapters.
