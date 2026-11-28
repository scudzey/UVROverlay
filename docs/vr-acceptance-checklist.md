# Tier-3 Live SteamVR Acceptance Checklist

Headless CI validates pure domain logic, memory safety (ASan), Qt offscreen UI synchronization, D3D11 WARP ImGui rendering, and packaged binary startup. Because real headset ergonomics, Desktop Window Manager (DWM) capture latency, and SteamVR runtime behavior require live hardware, complete this checklist before publishing a Stable Release or merging hardware-layer changes (`src/capture/`, `src/vr/`, `src/vrmenu/`, `src/ui/`).

## Environment
- [ ] Windows 10 (1903+) / Windows 11 with SteamVR running and headset + controllers tracked.
- [ ] Launch the **extracted portable ZIP** (`UVROverlay-vX.Y.Z-win64-portable.zip`), not only a build directory binary.

## 1. Window Capture & GPU Efficiency
- [ ] Desktop UI opens cleanly and enumerates visible Win32/UWP windows (no hidden cloaked/zero-size clutter).
- [ ] Adding a window spawns a crisp, borderless overlay in **World** space offset away from the center control area (does not block the VR menu).
- [ ] Static window capture stays near idle GPU usage; 60 FPS video/scrolling renders smoothly with no flicker or tearing.
- [ ] Closing the captured application window automatically removes the VR overlay cleanly with no crash or leaked session.

## 2. In-VR Menu (Dashboard + Floating Quick-Toggle)
- [ ] **UVROverlay** tab appears in the SteamVR Dashboard with the 256×256 icon and responds cleanly to laser pointer clicks.
- [ ] Pressing the configured `ToggleMenu` button spawns the floating dark menu upright in front of the HMD and renders above world overlays.
- [ ] Aiming at the floating menu shows the laser cursor with smooth tracking and stable clicking (no jitter misses) and suppresses accidental background overlay grabs.
- [ ] Adding, selecting, toggling visibility, recentering, and removing overlays from the In-VR menu stays synchronized with the desktop Qt window.

## 3. Rotation, Transform & Controller Controls
- [ ] Sweeping **Yaw** across ±90° and ±180° (in both desktop UI and In-VR menu) rotates smoothly with zero gimbal flips on Pitch or Roll.
- [ ] Direct controller grab/drag moves overlays smoothly and respects **Lock Move**.
- [ ] Anchor cycling (`World -> HMD -> LeftHand -> RightHand -> World`) works without unexpected jumps.
- [ ] Width/alpha quadrant adjustments and hover haptics trigger cleanly.

## 4. Clean Shutdown
- [ ] Closing the desktop window exits cleanly within 1 second with no lingering `UVROverlay.exe` process or SteamVR orphan overlays.
