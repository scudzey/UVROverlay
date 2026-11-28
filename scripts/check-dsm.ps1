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

Write-Host "DSM boundaries OK: all target boundaries clean." -ForegroundColor Cyan

# 6. OpenVR action-manifest semantic cross-validation (OpenVRInput.cpp <-> actions.json <-> bindings_*.json).
$manifestErrors = @()
$inputCppPath = "src/vr/openvr/OpenVRInput.cpp"
$actionsJsonPath = "assets/input/actions.json"

$inputCpp = Get-Content $inputCppPath -Raw
$actionsJson = Get-Content $actionsJsonPath -Raw | ConvertFrom-Json

$codeMatches = [regex]::Matches($inputCpp, '"/actions/[^"]+"') | ForEach-Object { $_.Value.Trim('"') } | Sort-Object -Unique
$codeActionSets = @($codeMatches | Where-Object { $_ -match '^/actions/[^/]+$' })
$codeActions = @($codeMatches | Where-Object { $_ -match '^/actions/[^/]+/(in|out)/[^/]+$' })

$declaredSets = @($actionsJson.action_sets | ForEach-Object { $_.name })
$declaredActions = @($actionsJson.actions | ForEach-Object { $_.name })
$enUsLoc = $actionsJson.localization | Where-Object { $_.language_tag -eq "en_US" } | Select-Object -First 1

foreach ($set in $codeActionSets) {
    if ($declaredSets -notcontains $set) {
        $manifestErrors += "Action set '$set' used in $inputCppPath is missing from $actionsJsonPath"
    }
}

foreach ($act in $codeActions) {
    if ($declaredActions -notcontains $act) {
        $manifestErrors += "Action '$act' used in $inputCppPath is missing from $actionsJsonPath"
    }
    if (-not $enUsLoc -or -not ($enUsLoc.PSObject.Properties.Name -contains $act)) {
        $manifestErrors += "Action '$act' is missing an en_US localization entry in $actionsJsonPath"
    }
}

foreach ($decl in $declaredActions) {
    if ($codeActions -notcontains $decl) {
        $manifestErrors += "Declared action '$decl' in $actionsJsonPath is never referenced in $inputCppPath"
    }
}

foreach ($bindingEntry in $actionsJson.default_bindings) {
    $bindingPath = Join-Path "assets/input" $bindingEntry.binding_url
    if (-not (Test-Path $bindingPath)) {
        $manifestErrors += "Default binding file not found: $bindingPath"
        continue
    }
    $bindingRaw = Get-Content $bindingPath -Raw
    foreach ($decl in $declaredActions) {
        if ($bindingRaw -notmatch [regex]::Escape("`"$decl`"")) {
            $manifestErrors += "Action '$decl' is not bound in $bindingPath"
        }
    }
}

if ($manifestErrors.Count -gt 0) {
    Write-Host "OPENVR MANIFEST VALIDATION FAILED:" -ForegroundColor Red
    $manifestErrors | ForEach-Object { Write-Host "  - $_" -ForegroundColor Red }
    exit 1
}

Write-Host "OpenVR manifest OK: $($codeActions.Count) actions verified across actions.json and $($actionsJson.default_bindings.Count) controller binding profiles." -ForegroundColor Cyan
Write-Host "ALL AUDITS PASSED." -ForegroundColor Green
