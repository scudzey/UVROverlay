## Summary
<!-- Describe what this PR changes and why. -->

## End-to-End Feature Completeness
- [ ] User-facing workflow is complete end-to-end (startup, happy path, error/empty states, and clean shutdown).
- [ ] No new DSM boundary violations (`src/core` stays pure C++20; `Eigen`, `openvr.h`, and `imgui` stay isolated).
- [ ] Complexity checked (no unjustified functions > 80 lines or CCN > 15; hotspots reduced where touched).

## Automated Verification
- [ ] Unit / journey tests added or updated in `tests/` for all new or changed behavior.
- [ ] `scripts/check-dsm.ps1` passes locally.
- [ ] `ctest` passes cleanly in Release / Debug.

## Hardware-in-the-Loop VR Acceptance (Tier 3)
<!-- Required when modifying src/capture/, src/vr/, src/vrmenu/, or src/ui/. See docs/vr-acceptance-checklist.md. -->
- [ ] Completed [VR Acceptance Checklist](docs/vr-acceptance-checklist.md) in live SteamVR session (or N/A — explain why):
  - Tested on: <!-- e.g., Windows 11, RTX 5090, SteamVR + Valve Index / Quest -->
