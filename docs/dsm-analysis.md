# MIT Design Structure Matrix (DSM) Analysis

This document presents a formal **MIT Design Structure Matrix (DSM)** analysis of the current **UVROverlay** codebase, following the methodology of Steward (1981), Eppinger & Browning (*Design Structure Matrix Methods and Applications*, MIT Press, 2012), and MacCormack, Rusnak & Baldwin (*Exploring the Structure of Complex Software Designs*, MIT/HBS, *Management Science*, 2006).

---

## 1. Methodology & Matrix Convention

- **Convention:** **Inputs in Rows (IR / IC)** — the standard MIT DSM convention.
  - A mark in cell $(i, j)$ (row $i$, column $j$) means **module $i$ depends on (reads from / includes / calls) module $j$**.
  - **Lower triangle ($j < i$):** Feed-forward dependencies (healthy layered flow).
  - **Upper triangle ($j > i$):** Feedback dependencies / architectural cycles (undesirable coupling).
- **Metrics Computed:**
  - **$C_e$ (Efferent Coupling / Fan-Out):** Number of modules that module $i$ directly depends on (row sum).
  - **$C_a$ (Afferent Coupling / Fan-In):** Number of modules that directly depend on module $j$ (column sum).
  - **$I$ (Instability):** $I = \frac{C_e}{C_a + C_e} \in [0, 1]$ (0 = maximally stable foundation; 1 = maximally volatile entry point).
  - **Visibility Matrix ($V$):** Transitive closure of adjacency matrix $M$ ($V = \sum_{k=0}^{N-1} M^k$ over Boolean algebra, including self on diagonal).
  - **Visibility Fan-In ($VFI$) / Visibility Fan-Out ($VFO$):** Number of modules directly or transitively affected by changing module $j$ ($VFI$), or affecting module $i$ ($VFO$), excluding self.
  - **Propagation Cost ($PC$):** MacCormack et al.'s structural complexity metric:
    $$PC = \frac{1}{N^2} \sum_{i=1}^{N} \sum_{j=1}^{N} V_{ij}$$
    Measures the average percentage of the system potentially affected by a change to a randomly chosen component.

All matrices and metrics below were computed mechanically from `#include` graphs and symbol references across all 11 source modules (`3,606 LOC`).

---

## 2. Internal Static (Compile-Time) DSM — Partitioned

Partitioning the 11 internal modules via topological sequencing produces a **strictly lower-triangular matrix (`0` marks above the diagonal)**:

| # | Module | OVL | RND | WDS | MGR | TEX | STA | VTX | WOV | WSE | MWN | MAN | $C_e$ | $C_a$ | $I$ | $VFI$ | $VFO$ |
|---:|---|:---:|:---:|:---:|:---:|:---:|:---:|:---:|:---:|:---:|:---:|:---:|---:|---:|---:|---:|---:|
| 1 | **Overlay** (`OVL`) | `·` | | | | | | | | | | | 0 | 3 | 0.00 | 5 | 0 |
| 2 | **RenderEnvironment** (`RND`) | | `·` | | | | | | | | | | 0 | 4 | 0.00 | 5 | 0 |
| 3 | **WindowDescriptor** (`WDS`) | | | `·` | | | | | | | | | 0 | 2 | 0.00 | 3 | 0 |
| 4 | **OverlayManager** (`MGR`) | `X` | | | `·` | | | | | | | | 1 | 2 | 0.33 | 2 | 1 |
| 5 | **OverlayTexture** (`TEX`) | | `X` | | | `·` | | | | | | | 1 | 3 | 0.25 | 3 | 1 |
| 6 | **StaticOverlay** (`STA`) *(dead)* | `X` | | | | | `·` | | | | | | 1 | 1 | 0.50 | 1 | 1 |
| 7 | **VertexObject** (`VTX`) *(dead)* | | `X` | | | | | `·` | | | | | 1 | 1 | 0.50 | 1 | 1 |
| 8 | **WindowOverlay** (`WOV`) | `X` | | | | `X` | | | `·` | | | | 2 | 2 | 0.50 | 2 | 3 |
| 9 | **WindowSelect** (`WSE`) | | | `X` | | | | | | `·` | | | 1 | 1 | 0.50 | 1 | 1 |
| 10 | **MainWindow** (`MWN`) | *(t)* | `X` | *(t)* | `X` | `X` | | | `X` | `X` | `·` | | 5 | 1 | 0.83 | 1 | 7 |
| 11 | **main** (`MAN`) | *(t)* | `X` | `X` | `X` | `X` | `X` | `X` | `X` | | `X` | `·` | 8 | 0 | 1.00 | 0 | 10 |

*(Note: `X` = direct `#include` dependency; `*(t)*` = semantic symbol usage obtained transitively via another header — e.g., `MainWindow` directly calls `Overlay` methods and uses `WindowDescriptor` via `OverlayManager.h` and `windowselect.h`.)*

### Internal DSM Summary Metrics

| Scope | $N$ | Direct Edges | Above Diagonal (Cycles) | Propagation Cost ($PC$, MacCormack) | Off-Diagonal Visibility Density |
|---|---:|---:|---:|---:|---:|
| All 11 internal modules | 11 | 20 | **0** | **29.8%** | 22.7% |
| Active 9 internal modules *(excl. dead `STA`, `VTX`)* | 9 | 16 | **0** | **37.0%** | 29.2% |

### Key Takeaway on Internal Structure

At first glance, the internal compile-time graph looks deceptively clean: **no circular `#include` cycles** and a clear layering from foundation interfaces (`Overlay`, `RenderEnvironment`, `WindowDescriptor`) up to composition (`MainWindow`, `main`). However, two hidden structural flaws undermine this appearance:

1. **Dynamic (Runtime) Feedback Cycle:** While static includes are acyclic, runtime control flow has a **bidirectional feedback loop** (`OverlayManager` <-> `MainWindow` via shared mutable `WindowOverlay`).
2. **External SDK "Bus" Contagion:** The foundational modules (`Overlay`, `RenderEnvironment`) are not pure abstractions — they embed third-party SDK headers directly in their public contracts, infecting nearly the entire codebase.

---

## 3. Dynamic (Runtime / Control-Flow) DSM — Uncovering the Hidden Cycle

When we model **runtime information & control flow** (including Qt signals/slots and shared mutable state on `WindowOverlay`), an **upper-triangular feedback block** emerges between `OverlayManager`, `WindowOverlay`, and `MainWindow`:

| Runtime Actor | `RenderEnv` | `OverlayTex` | `WindowOverlay` | `OverlayManager` | `MainWindow` |
|---|:---:|:---:|:---:|:---:|:---:|
| **RenderEnvironment** | `·` | | | | |
| **OverlayTexture** | `L` (mutex/D3D) | `·` | | | |
| **WindowOverlay** | | `C` (BitBlt/Copy) | `·` | | |
| **OverlayManager** *(200Hz thread)* | | | `M` (mutates pose/scale/alpha) | `·` | |
| **MainWindow** *(Qt UI thread)* | `C` (creates) | `C` (creates) | `M` (mutates via slots) | `R` (reads vec) + **`F` (signal feedback)** | `·` |

And crucially, **above the diagonal**:
- `OverlayManager` -> `MainWindow` via Qt `emit textureUpdated(count)` (runtime notification upward from backend to UI).
- `MainWindow` -> `WindowOverlay` -> `OverlayManager::asyncUpdate()` (UI changes mutate `WindowOverlay` state read 5 ms later by `OverlayManager`).
- Because `MainWindow::on_textureUpdate()` calls `on_overlayList_itemSelectionChanged()` which writes back into Qt sliders/textboxes, `MainWindow` has to wrap **15 separate `blockSignals(true)` / `blockSignals(false)` calls** ([mainwindow.cpp:84-157](file:///c:/Users/scudz/workspaces/vrOverlay/UniversalVROverlay/mainwindow.cpp#L84-L157)) to manually break an infinite UI <-> Model oscillation loop!

**DSM Diagnosis:** This is a classic **coupled state-synchronization cycle** caused by sharing raw mutable domain objects across threads without a unidirectional command/event bus or thread-safe ViewModel boundary.

---

## 4. Extended External-Dependency DSM (The Real Pathology)

Extending the DSM to include the **7 external/third-party subsystems** reveals the single biggest obstacle to modernizing UVROverlay's VR SDK and removing vendored dependencies.

Legend: **`D`** = Direct dependency in module's `.h`/`.cpp`; **`T`** = Transitive dependency leaked via `#include` of another internal header; **`-`** = Insulated.

| # | Module | OpenVR | DX11/DXGI | Legacy D3DX | Win32/GDI | Qt 5 | Boost | Eigen | Total Direct Ext | Total Effective Ext |
|---:|---|:---:|:---:|:---:|:---:|:---:|:---:|:---:|---:|---:|
| 1 | **Overlay** | **D** | - | - | **D** | - | **D** | - | 3 | 3 |
| 2 | **RenderEnvironment** | **D** *(unused!)* | **D** | **D** | **D** | - | **D** | - | 5 | 5 |
| 3 | **WindowDescriptor** | - | - | - | **D** | - | - | - | 1 | 1 |
| 4 | **OverlayManager** | **D** | - | - | T | **D** | **D** | **D** *(hdr leak)* | 4 | 5 |
| 5 | **OverlayTexture** | T | **D** | **D** *(unused!)* | **D** | - | **D** | - | 4 | 5 |
| 6 | **StaticOverlay** *(dead)* | **D** | - | - | T | - | **D** | - | 2 | 3 |
| 7 | **VertexObject** *(dead)* | T | **D** | **D** | T | - | T | - | 2 | 5 |
| 8 | **WindowOverlay** | **D** | **D** | **D** *(unused!)* | **D** | - | **D** | **D** *(hdr leak)* | 6 | 6 |
| 9 | **WindowSelect** | - | - | - | **D** | **D** | - | - | 2 | 2 |
| 10 | **MainWindow** | **D** | T | T | **D** | **D** | **D** | T | 4 | **7 (ALL!)** |
| 11 | **main** | **D** | T | T | **D** | **D** | **D** | T | 4 | **7 (ALL!)** |

### External SDK Blast Radius (Visibility Fan-In across 11 Internal Modules)

| External Subsystem | Direct Modules | Direct + Transitive Blast Radius | DSM Classification | Architectural Verdict |
|---|---:|---:|---|---|
| **Win32 / GDI / HID** | 8 / 11 (72.7%) | **11 / 11 (100.0%)** | Global Bus | Expected for Windows app, but should be confined to platform/capture adapters so core logic is testable. |
| **OpenVR 1.0.5** | 7 / 11 (63.6%) | **9 / 11 (81.8%)** | **Pathological Bus** | **Severe blocker for VR SDK modernization.** Changing VR SDKs requires touching almost every file. |
| **Boost 1.61** | 8 / 11 (72.7%) | **9 / 11 (81.8%)** | **Pathological Bus** | Completely obsolete in C++20; injected everywhere by `Overlay.h` (`<boost/asio.hpp>`, `<boost/uuid/...>`). |
| **DirectX 11 / DXGI** | 4 / 11 (36.4%) | **6 / 11 (54.5%)** | Leaking Subsystem | Leaks into `MainWindow` and `main` via `WindowOverlay.h` -> `OverlayTexture.h` -> `RenderEnvironment.h`. |
| **Legacy D3DX (2010)** | 4 / 11 (36.4%) | **6 / 11 (54.5%)** | Dead Legacy Bus | Only actually used by dead `VertexObject` (`D3DXVECTOR3`/`2` in `RenderEnvironment.h`); zero live usages! |
| **Qt 5** | 4 / 11 (36.4%) | **4 / 11 (36.4%)** | Leaking into Core | `OverlayManager` inherits `QObject` solely for 1 signal, pulling Qt MOC into the core VR loop. |
| **Eigen 3.2.9** | 2 / 11 (18.2%) | **4 / 11 (36.4%)** | Unnecessary Header Leak | **Zero** `Eigen::` types appear in `OverlayManager.h` or `WindowOverlay.h`, yet both headers include `<Eigen/Dense>` & `<Eigen/Geometry>`! |

---

## 5. Five Structural Anti-Patterns Identified by DSM

1. **Phantom / Cargo-Cult `#include`s Inflating Blast Radius:**
   - [inc/RenderEnvironment.h:30](file:///c:/Users/scudz/workspaces/vrOverlay/inc/RenderEnvironment.h#L30) includes `<openvr.h>` without using any OpenVR type — causing `OverlayTexture` and `VertexObject` to transitively depend on OpenVR.
   - [inc/OverlayTexture.h:22](file:///c:/Users/scudz/workspaces/vrOverlay/inc/OverlayTexture.h#L22) and [inc/WindowOverlay.h:30](file:///c:/Users/scudz/workspaces/vrOverlay/inc/WindowOverlay.h#L30) include `<D3DX11.h>` without using any `D3DX11` API.
   - [inc/OverlayManager.h:28-30](file:///c:/Users/scudz/workspaces/vrOverlay/inc/OverlayManager.h#L28-L30) and [inc/WindowOverlay.h:26-27](file:///c:/Users/scudz/workspaces/vrOverlay/inc/WindowOverlay.h#L26-L27) include `<Eigen/...>` in public headers even though Eigen is only used in `.cpp` implementation files.
   - [inc/OverlayManager.h:24-26](file:///c:/Users/scudz/workspaces/vrOverlay/inc/OverlayManager.h#L24-L26) includes Boost uBLAS headers for an unused `InvertMatrix` template.
   - [src/main.cpp:26,31](file:///c:/Users/scudz/workspaces/vrOverlay/src/main.cpp#L26-L31) includes `StaticOverlay.h` and `VertexObject.h` despite never instantiating either.

2. **Leaky "Abstract" Interface (`Overlay.h`):**
   - `Overlay` is intended to decouple `OverlayManager` and `MainWindow` from concrete overlay implementations, yet its method signatures directly expose `vr::VREvent_t`, `vr::HmdMatrix34_t`, `vr::VROverlayHandle_t`, and `boost::uuids::uuid`, and it includes `<boost/asio.hpp>` and `<windows.h>`. As a result, `Overlay` acts as a **dependency amplifier** rather than a firewall.

3. **Concentrated God-Modules (60.4% of Code in 3 Files):**
   - `WindowOverlay` (806 LOC), `MainWindow` (801 LOC), and `OverlayManager` (571 LOC) hold 60.4% of the project and mix unrelated concerns:
     - `WindowOverlay` mixes: domain model (transform/scale/opacity/FPS), OpenVR API calls, Eigen math, thread/timer scheduling, and GDI capture orchestration.
     - `OverlayManager` mixes: Qt `QObject` signaling, OpenVR device enumeration, 3D proximity hit-testing, controller gesture state machine (touchpad quadrants/debouncing), and overlay collection ownership.
     - `MainWindow` mixes: Qt presentation, Direct3D lifecycle ownership (`new RenderEnvironment`), OpenVR factory wiring (`new WindowOverlay(..., m_vrSystem)`), and disabled Win32 HID raw-input parsing.

4. **UI-as-Composition-Root Violation:**
   - `MainWindow` directly instantiates `RenderEnvironment`, `OverlayTexture`, and `WindowOverlay`, giving `MainWindow` an efferent coupling of $C_e = 5$ internal modules and an effective external dependency count of **7 / 7 external libraries (100%)**.

5. **Zero-Testability Boundary:**
   - Because even pure transform math (`updateTransform()`, `TrackingUpdate()`, hit-testing) is embedded inside methods that directly call `vr::VROverlay()` and `vr::VRCompositor()` singletons, **not a single behavior can be unit-tested without an active SteamVR runtime**.

---

## 6. Target Modularized DSM (Recommended Architecture)

To enable **swappable VR SDK backends** (OpenVR 2.x now, optional OpenXR API Layer later), **headless GoogleTest coverage**, and **clean feature velocity**, we decompose the system into 4 explicit architectural layers separated by pure C++ interfaces (Dependency Inversion Principle):

```mermaid
flowchart TB
    subgraph Core["uvr_core (Pure C++20 — Zero Qt, Zero Win32, Zero VR SDK)"]
        MT["MathTypes\n(Vec3, Quat, Pose, Mat4)"]
        OMod["OverlayModel\n(State, Rate, Bounds, TrackingMode)"]
        IVR["IVROverlayBackend\n(Pure Abstract VR Interface)"]
        ICap["ICaptureBackend\n(Pure Abstract Capture Interface)"]
        IInp["InteractionController\n(Hit-test & Gesture Logic)"]
        Ctrl["OverlayController\n(Orchestration & Scheduling)"]
    end

    subgraph Adapters["Platform & SDK Adapters (Isolated Leaves)"]
        OVR["OpenVRBackend\n(OpenVR 2.x + IVRInput)"]
        OXR["OpenXRLayerBackend\n(Future Optional Phase 5)"]
        WGC["WgcCaptureBackend\n(D3D11 + Windows.Graphics.Capture)"]
        WEnum["WindowEnumerator\n(Win32 EnumWindows)"]
    end

    subgraph UI["Presentation (Qt 6)"]
        VM["QtViewModel\n(Thread-safe Signal/Slot Bridge)"]
        MW["QtMainWindow + WindowSelect"]
    end

    App["AppMain (Composition Root)"]

    OMod --> MT
    IVR --> MT
    IInp --> MT
    IInp --> OMod
    Ctrl --> OMod
    Ctrl --> IVR
    Ctrl --> ICap
    Ctrl --> IInp

    OVR -. "implements" .-> IVR
    OXR -. "implements" .-> IVR
    WGC -. "implements" .-> ICap

    VM --> Ctrl
    VM --> OMod
    VM --> WEnum
    MW --> VM

    App --> Ctrl
    App --> OVR
    App --> WGC
    App --> WEnum
    App --> VM
    App --> MW
```

### Target Partitioned DSM (Inputs in Rows)

| # | Target Module | External Dep | MT | MOD | IVR | ICP | INP | CTL | OVR | WGC | WEN | QVM | QMW | APP | $C_e$ | $C_a$ |
|---:|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | `MathTypes` | *(MathLib in `.cpp`)* | `·` | | | | | | | | | | | | 0 | 5 |
| 2 | `OverlayModel` | None | `X` | `·` | | | | | | | | | | | 1 | 3 |
| 3 | `IVROverlayBackend` | None | `X` | | `·` | | | | | | | | | | 1 | 2 |
| 4 | `ICaptureBackend` | None | | | | `·` | | | | | | | | | 0 | 2 |
| 5 | `InteractionController` | None | `X` | `X` | | | `·` | | | | | | | | 2 | 1 |
| 6 | `OverlayController` | None | | `X` | `X` | `X` | `X` | `·` | | | | | | | 4 | 2 |
| 7 | `OpenVRBackend` | **OpenVR 2.x** | `X` | | `X` | | | | `·` | | | | | | 2 | 1 |
| 8 | `WgcCaptureBackend` | **Win32/D3D11/WGC** | | | | `X` | | | | `·` | | | | | 1 | 1 |
| 9 | `WindowEnumerator` | **Win32** | | | | | | | | | `·` | | | | 0 | 2 |
| 10 | `QtViewModel` | **Qt 6** | | `X` | | | | `X` | | | `X` | `·` | | | 3 | 2 |
| 11 | `QtMainWindow` | **Qt 6** | | | | | | | | | | `X` | `·` | | 1 | 1 |
| 12 | `AppMain` | **Qt 6** | | | | | | `X` | `X` | `X` | `X` | `X` | `X` | `·` | 6 | 0 |

### Before vs. After Quantitative Comparison

| Architectural Metric | Current (2016) | Target Modular Architecture | Improvement |
|---|---:|---:|---|
| Direct External Dependency Edges | **37** | **7** | **-81% external coupling** |
| Total Full-System Dependency Edges | **57** | **28** | **-51% total edges** |
| **OpenVR Blast Radius (Transitive VFI)** | **9 / 11 (81.8%)** | **1–2 / 12 (8.3–16.7%)** *(only `OpenVRBackend` + `AppMain`)* | **~5x–10x reduction** |
| **Boost Blast Radius** | **9 / 11 (81.8%)** | **0 / 12 (0%)** | **Eliminated** |
| **Legacy D3DX Blast Radius** | **6 / 11 (54.5%)** | **0 / 12 (0%)** | **Eliminated** |
| **Win32/D3D11 Blast Radius** | **11 / 11 (100%)** | **2–3 / 12 (17–25%)** | **Core & UI insulated** |
| **Qt Blast Radius** | **4 / 11 (36.4%, incl. core)** | **3 / 12 (UI/App only, 0% in core)** | **Core fully Qt-free** |
| Unit-Testable Modules (Headless, No VR) | **1 / 11** (`WindowDescriptor` only) | **6 / 12** (Entire `uvr_core`) | **Full domain & math testability** |
| Runtime Feedback Loops | Unsynchronized bidirectional UI <-> Thread loop | Unidirectional Command -> `OverlayController` -> Event -> `QtViewModel` | Eliminates `blockSignals` hacks & races |

---

## 7. Actionable Refactoring Sequence Derived from DSM

1. **Immediate Zero-Risk Cuts (Before Any Rewrite):**
   - Delete `StaticOverlay.*` and `VertexObject.*` (dead modules).
   - Remove phantom includes (`<openvr.h>` in `RenderEnvironment.h`, `<D3DX11.h>` in `OverlayTexture.h`/`WindowOverlay.h`, `<Eigen/...>` moved from headers to `.cpp`, unused Boost uBLAS `InvertMatrix` in `OverlayManager.h`).
2. **Invert the `Overlay` Boundary:**
   - Replace `vr::HmdMatrix34_t` and `vr::VROverlayHandle_t` in `Overlay.h` with internal `uvr::Pose` and `uvr::OverlayId` (plain `uint64_t` or UUID value type).
   - Remove `QObject` inheritance from `OverlayManager`; use a plain `std::function` callback or thread-safe observer queue bridged by `QtViewModel`.
3. **Move Composition Out of `MainWindow`:**
   - Move `RenderEnvironment` and `WindowOverlay` construction out of `MainWindow::show()` and `MainWindow::on_AddOverlay()` into `AppMain` / `OverlayController`.
4. **Isolate OpenVR Inside `OpenVRBackend`:**
   - Once all `vr::` symbols live exclusively in `src/vr/openvr/`, upgrading OpenVR 1.0.5 -> 2.x (and later adding an OpenXR API Layer backend) becomes a contained adapter change with zero ripple into UI or domain logic.
