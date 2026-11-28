# UVROverlay Modernization & Alignment Documentation

This documentation set establishes a verified technical baseline for **UVROverlay** (last actively developed in 2016–2017) and defines the architectural blueprint for modernizing it into a maintainable, testable Windows VR overlay application.

## Document Map & Recommended Reading Order

| # | Document | Purpose | Audience |
|---|---|---|---|
| 0 | **[AGENTS.md](../AGENTS.md)** | High-signal quick reference, invariants, critical hazards, and rules of engagement. | Coding agents starting any task |
| 1 | **[Current State & Architecture](current-state-architecture.md)** | Exhaustive walkthrough of how UVROverlay currently works (lifecycle, threading, math, DirectX/GDI capture, Qt UI, dead code, bugs, and build configuration). | Agents & developers onboarding to the codebase |
| 2 | **[MIT Design Structure Matrix (DSM) Analysis](dsm-analysis.md)** | Formal static & runtime DSM, Propagation Cost, SDK blast-radius matrix, header-leakage audit, and target modular DSM. | Architects & agents planning refactors |
| 3 | **[VR SDK Modernization Analysis](vr-sdk-modernization.md)** | Audit of current OpenVR 1.0.5 API usage vs. OpenVR 2.x (`IVROverlay_028` + `IVRInput`) and OpenXR (`XR_EXTX_overlay` / `XR_APILAYER`), with concrete migration plan. | Agents implementing Phase 3 (VR SDK upgrade) |
| 4 | **[Eigen Removal & Idiomatic Project Structure](eigen-removal-and-project-structure.md)** | Step-by-step removal of vendored `third_party/Eigen-3.2.9`, math library trade-offs, Boost/D3DX elimination, and idiomatic CMake + `vcpkg` repository layout. | Agents implementing Phase 1 (Build & Repo Hygiene) |

---

## Executive Summary of Findings

1. **Compact, salvageable core (~3,606 LOC):** Excluding 324 vendored Eigen files, the entire project consists of 11 C++ modules. The core domain idea (capturing Win32 windows into GPU textures and manipulating them in 3D VR space) is concise and clear.
2. **Zero compile-time cycles, but severe external SDK entanglement:** MIT DSM analysis shows the internal `#include` graph is a clean DAG (`0` compile-time feedback marks), **but** external SDKs leak everywhere via headers: OpenVR has an **81.8% transitive blast radius** (9/11 modules), Boost **81.8%**, and Win32 **100%**. There is also a critical **runtime feedback cycle** between `OverlayManager` and `MainWindow`.
3. **Hardcoded 2016 build environment:** The Visual Studio 2015 solution references absolute paths on the original author's machine (`D:\Qt\Qt5.7.0`, `E:\googletest-release-1.8.0`, `C:\openVR`, `D:\Users\scudzey\Downloads\eigen-...`) and the deprecated June 2010 DirectX SDK (`D3DX11`, `D3dx9math`). Ironically, `third_party/Eigen-3.2.9` is committed to Git but **never referenced** by `.vcxproj`.
4. **VR SDK recommendation (2026 reality):** Native universal OpenXR overlays (`XR_EXTX_overlay`) remain experimental/unratified with no broad runtime adoption. The pragmatic, proven path is to **decouple behind an internal `IVROverlayBackend` interface** and ship **OpenVR 2.x (`IVROverlay_028` + `IVRInput`)** first (which works over both OpenVR and OpenXR games when SteamVR is the active runtime), while preserving clean extension points for an optional **OpenXR API Layer (`XR_APILAYER`)** backend in a later phase.
5. **High-leverage technical debt to clear early:** Removing Boost (replaced by C++20 STL), removing legacy D3DX (replaced by Windows SDK D3D11 + WRL), replacing GDI `BitBlt` with `Windows.Graphics.Capture`, and fixing integer-Euler pose storage (moving to quaternion-based poses) directly resolve the longstanding bugs listed in the original `README.md`.

---

## Phased Modernization Roadmap

To avoid a risky "big-bang rewrite," execute modernization in five verifiable phases:

```mermaid
flowchart LR
    P1["Phase 1: Build & Repo Hygiene\n(CMake + vcpkg, drop Eigen vendor & dead code)"] --> P2["Phase 2: Decouple Core & Tests\n(Extract uvr_core, Pose math, GTest suite)"]
    P2 --> P3["Phase 3: VR SDK Upgrade\n(IVROverlayBackend + OpenVR 2.x + IVRInput)"]
    P3 --> P4["Phase 4: Capture & Render Upgrade\n(Drop D3DX/GDI BitBlt -> DX11 + WGC)"]
    P4 --> P5["Phase 5: UI & New Features\n(Qt 6, State Persistence, Hotkeys, Optional OpenXR Layer)"]
```

| Phase | Primary Goal | Key Deliverables | Exit Criteria |
|---|---|---|---|
| **Phase 1: Build & Repo Hygiene** | Make the repo reproducible on a clean modern Windows machine | Remove `third_party/Eigen-3.2.9`; delete dead files (`StaticOverlay`, `VertexObject`, `.pro`/`.pri`, `GeneratedFiles/`); add `CMakeLists.txt`, `CMakePresets.json`, `vcpkg.json`; replace Boost & D3DX | Clean `cmake --preset default && cmake --build` succeeds with MSVC 2022/2026 and zero hardcoded paths |
| **Phase 2: Core Decoupling & Tests** | Break SDK leakage identified in DSM and fix math/concurrency bugs | Extract `uvr_core` (quaternion `Pose`, `OverlayModel`, `OverlayController`, `IInputMapper`, abstract `IVROverlayBackend` / `ICaptureBackend`); wire real GoogleTest suite | `ctest` passes unit tests for transforms, hit-testing, state transitions, and tracking-mode conversions without SteamVR running |
| **Phase 3: VR SDK Modernization** | Upgrade OpenVR 1.0.5 -> OpenVR 2.x with Action System | Implement `OpenVRBackend` (`EVRInitError`, `SetOverlayTexture`, `VROverlayFlags_NoBackside`, `VR_Shutdown`, role-based hand queries); author `actions.json` + default bindings for `IVRInput` | Overlays spawn, track HMD/hands/world, and respond to modern controller bindings (Index, Quest Touch, Vive) with haptics |
| **Phase 4: Capture & Concurrency** | Eliminate GDI limitations and per-overlay thread/deadlock hazards | Replace GDI `BitBlt` with `Windows.Graphics.Capture` (WGC) on shared D3D11 device; replace per-overlay threads with unified frame/capture scheduler; fix all mutex deadlocks and pointer leaks | Hardware-accelerated Chrome/Electron/DX windows capture cleanly at target FPS with low CPU overhead and clean shutdown |
| **Phase 5: UI & Feature Roadmap** | Modernize UI and resume feature development | Upgrade Qt 5.7 -> Qt 6 (MVVM bridge); implement original roadmap items (JSON state persistence, global hotkeys, in-VR menu, optional OpenXR `XR_APILAYER` backend) | Feature parity + saved layouts + clean CI build |
