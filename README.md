# UVROverlay

**UVROverlay** is a Windows C++20 desktop application that captures arbitrary Win32/DWM application windows via **Windows.Graphics.Capture (Direct3D 11)** and projects them as interactive 3D overlays inside VR using **OpenVR 2.x (`IVROverlay_028` + `IVRInput`)**.

## Features

- Capture multiple desktop windows (including hardware-accelerated browsers, Electron apps, and DirectX windows) directly on the GPU via `Windows.Graphics.Capture`.
- Pin overlays to **World (Spatial)**, **HMD**, **Left Controller**, or **Right Controller**.
- Real-time 3D pose, scale, opacity, curvature, move-lock, and per-overlay FPS throttling controls via a **Qt 6 Widgets** control panel.
- Hardware-agnostic VR controller controls via SteamVR **`IVRInput`** action manifests (default bindings included for Vive Wand, Valve Index, and Oculus/Meta Touch):
  - **Trigger:** Grab and move overlays smoothly with quaternion orientation (no gimbal-flip jitter) and preserved grab offset.
  - **Grip / Secondary Button:** Cycle tracking anchor (preserving exact world pose when switching to spatial tracking).
  - **Thumbstick / Trackpad Click:** Adjust overlay width (top left/right) and opacity (bottom left/right).
  - **Haptic Feedback:** Hover-enter vibration on the active hand.

## Architecture & Modernization Docs

See [AGENTS.md](AGENTS.md) and the full documentation set in [docs/README.md](docs/README.md):
- [Current State & Legacy Architecture](docs/current-state-architecture.md)
- [MIT Design Structure Matrix (DSM) Analysis](docs/dsm-analysis.md)
- [VR SDK Modernization Analysis](docs/vr-sdk-modernization.md)
- [Eigen Removal & Idiomatic Project Structure](docs/eigen-removal-and-project-structure.md)

## Building on Windows

### Prerequisites
- Visual Studio 2022 (MSVC C++20 toolset) + Windows 10/11 SDK (`10.0.19041.0` or newer)
- CMake 3.25+
- [`vcpkg`](https://github.com/microsoft/vcpkg) with `VCPKG_ROOT` environment variable set

### Fast Core + VR + Capture + Unit Tests Build (No Qt Required)

```powershell
cmake --preset core-debug
cmake --build --preset core-debug
ctest --preset core-debug --output-on-failure
```

### Full Application Build (With Qt 6 Desktop UI)

```powershell
cmake --preset full-debug
cmake --build --preset full-debug
ctest --preset full-debug --output-on-failure
```

*(Dependencies — `eigen3`, `openvr`, `gtest`, and lean `qtbase` — are resolved automatically via `vcpkg.json` manifest mode.)*

## License

GNU General Public License v3.0 — see [LICENSE](LICENSE).
