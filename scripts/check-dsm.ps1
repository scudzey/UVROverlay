# Enforces UVROverlay MIT DSM architectural boundaries and validates JSON manifests.
$ErrorActionPreference = "Stop"

$jsonFiles = @(
    "vcpkg.json",
    "CMakePresets.json",
    "release-please-config.json",
    ".release-please-manifest.json",
    "assets/input/actions.json",
    "assets/input/bindings_vive_controller.json",
    "assets/input/bindings_knuckles.json",
    "assets/input/bindings_oculus_touch.json"
)

foreach ($file in $jsonFiles) {
    if (-not (Test-Path $file)) {
        Write-Error "Missing required manifest: $file"
        exit 1
    }
    $null = Get-Content $file -Raw | ConvertFrom-Json
    Write-Host "JSON OK: $file"
}

$violations = @()

# 1. src/core must have zero OpenVR, D3D11/DXGI, Win32, Boost, Qt, or ImGui includes.
$badCore = Select-String -CaseSensitive -Path "src/core/*" -Pattern '^\s*#\s*include\s*[<"].*(openvr|OpenVR|d3d11|dxgi|windows\.h|Windows\.h|boost/|Q[A-Z][A-Za-z]+|imgui)' -ErrorAction SilentlyContinue
if ($badCore) { $violations += $badCore }

# 2. Eigen must remain PRIVATE to src/core/*.cpp (never in headers).
$badEigenHdr = Select-String -Path "src/core/*.h" -Pattern '^\s*#\s*include\s*[<"].*Eigen' -ErrorAction SilentlyContinue
if ($badEigenHdr) { $violations += $badEigenHdr }

# 3. Dear ImGui must remain isolated inside src/vrmenu/.
$badImGui = Select-String -Path "src/ui/*", "src/vr/openvr/*", "src/app/*", "src/capture/*" -Pattern '^\s*#\s*include\s*[<"].*imgui' -ErrorAction SilentlyContinue
if ($badImGui) { $violations += $badImGui }

# 4. OpenVR SDK headers must remain isolated inside src/vr/openvr/ (PIMPL firewall).
$badOpenVR = Select-String -Path "src/ui/*", "src/vrmenu/*", "src/app/*", "src/capture/*" -Pattern '^\s*#\s*include\s*[<"](openvr/|openvr(_capi)?\.h)' -ErrorAction SilentlyContinue
if ($badOpenVR) { $violations += $badOpenVR }

# 5. Concrete OpenVRBackend must only be wired by the composition root (src/app/).
$badOpenVRBackend = Select-String -Path "src/ui/*", "src/vrmenu/*", "src/capture/*" -Pattern '^\s*#\s*include\s*[<"].*OpenVRBackend\.h' -ErrorAction SilentlyContinue
if ($badOpenVRBackend) { $violations += $badOpenVRBackend }

if ($violations.Count -gt 0) {
    Write-Host "DSM BOUNDARY VIOLATIONS DETECTED:" -ForegroundColor Red
    $violations | ForEach-Object { Write-Host "  $($_.Filename):$($_.LineNumber): $($_.Line)" -ForegroundColor Red }
    exit 1
}

Write-Host "DSM BOUNDARY AUDIT PASSED: all target boundaries clean." -ForegroundColor Green
