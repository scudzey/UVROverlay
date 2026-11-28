# Changelog

## [0.4.0](https://github.com/scudzey/UVROverlay/compare/UVROverlay-v0.3.0...UVROverlay-v0.4.0) (2026-11-28)


### ⚠ BREAKING CHANGES

* Replaces the Visual Studio 2015 / Qt 5 / Boost / DirectX SDK (June 2010) / OpenVR 1.0.5 build and legacy project layout with a C++20 CMake + vcpkg manifest build targeting OpenVR 2.x, Windows.Graphics.Capture, and Qt 6.

### Features

* modernize UVROverlay to C++20, CMake/vcpkg, OpenVR 2.x, WGC, and Qt 6 ([4139db2](https://github.com/scudzey/UVROverlay/commit/4139db24e26122a8f8756b65522aebebde3b4069))
* **vrmenu:** add SteamVR Dashboard and floating Dear ImGui in-VR menu ([21acd3f](https://github.com/scudzey/UVROverlay/commit/21acd3f403b7d904e9697903fdd324ca0bfed169))


### Performance Improvements

* **capture,core:** add WGC double-buffering, DWM throttling, and idle backoff ([09984fd](https://github.com/scudzey/UVROverlay/commit/09984fd725cc3e4e71f120702ad118e4bca7b858))
