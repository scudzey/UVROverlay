# UVROverlay

[![CI](https://github.com/scudzey/UVROverlay/actions/workflows/ci.yml/badge.svg)](https://github.com/scudzey/UVROverlay/actions/workflows/ci.yml)

**UVROverlay** is a Windows C++20 desktop application that captures arbitrary Win32/DWM application windows via **Windows.Graphics.Capture (Direct3D 11)** and projects them as interactive 3D overlays inside VR using **OpenVR 2.x (`IVROverlay_028` + `IVRInput`)**.

## Downloads

- **Stable Releases:** [Latest Release](https://github.com/scudzey/UVROverlay/releases/latest) (versioned via `release-please` with `SHA256SUMS.txt` and GitHub build provenance attestation)
- **Rolling Canary Pre-Release:** [Canary Build](https://github.com/scudzey/UVROverlay/releases/tag/canary) (automatically rebuilt on every push to `master`)

## Features

- Capture multiple desktop windows (including hardware-accelerated browsers, Electron apps, and DirectX windows) directly on the GPU via `Windows.Graphics.Capture` with DWM-level `MinUpdateInterval` throttling and double-buffered textures (`0.00%` idle GPU).
- **In-VR Menu System:** Dedicated VR-first Dear ImGui menu hosted both as a **SteamVR Dashboard Tab** and as an **in-game floating quick-toggle overlay** (`ToggleMenu` action) with laser-pointer raycasting, adaptive smoothing, and click-stability deadzone.
- Pin overlays to **World (Spatial)**, **HMD**, **Left Controller**, or **Right Controller**.
- Real-time 3D pose (YXZ Euler + quaternion storage with zero gimbal-flip jitter), scale, opacity, curvature, move-lock, recenter, and per-overlay FPS controls synchronized live between the **Qt 6 Widgets** desktop window and the **In-VR Menu**.
- Hardware-agnostic VR controller controls via SteamVR **`IVRInput`** action manifests (default bindings included for Vive Wand, Valve Index, and Oculus/Meta Touch).

## Architecture & Modernization Docs

See [AGENTS.md](AGENTS.md) and the full documentation set in [docs/README.md](docs/README.md):
- [Current State & Legacy Architecture](docs/current-state-architecture.md)
- [MIT Design Structure Matrix (DSM) Analysis](docs/dsm-analysis.md)
- [VR SDK Modernization Analysis](docs/vr-sdk-modernization.md)
- [Eigen Removal & Idiomatic Project Structure](docs/eigen-removal-and-project-structure.md)

## Building & Packaging on Windows

### Prerequisites
- Visual Studio 2022 (MSVC C++20 toolset) + Windows 10/11 SDK (`10.0.19041.0` or newer)
- CMake 3.25+
- [`vcpkg`](https://github.com/microsoft/vcpkg) with `VCPKG_ROOT` environment variable set

### Fast Core + VR + Capture + VRMenu + Unit Tests Build (No Qt Required)

```powershell
cmake --preset core-debug
cmake --build --preset core-debug
ctest --preset core-debug --output-on-failure
```

### Full Release Build & Self-Contained Portable ZIP

```powershell
cmake --preset full-release
cmake --build --preset full-release
ctest --preset full-release --output-on-failure
cpack --preset full-release
```

*(Dependencies — `eigen3`, `openvr`, `imgui`, `gtest`, and lean `qtbase` — are resolved automatically via `vcpkg.json` manifest mode.)*

## License

GNU General Public License v3.0 — see [LICENSE](LICENSE).
