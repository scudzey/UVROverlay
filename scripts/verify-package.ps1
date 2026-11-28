# Verifies that a packaged Release portable ZIP is self-contained and free of debug/test DLLs.
param(
    [Parameter(Mandatory = $true)]
    [string]$ZipPath
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

if (-not (Test-Path $ZipPath)) {
    Write-Error "ZIP archive not found: $ZipPath"
    exit 1
}

$extractRoot = Join-Path ([System.IO.Path]::GetTempPath()) ("uvr-pkg-verify-" + [System.Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $extractRoot | Out-Null

try {
    Expand-Archive -Path $ZipPath -DestinationPath $extractRoot -Force

    # Locate top-level folder inside ZIP (CPack creates a single top-level directory).
    $exe = Get-ChildItem -Path $extractRoot -Recurse -Filter "UVROverlay.exe" | Select-Object -First 1
    if (-not $exe) {
        Write-Error "UVROverlay.exe not found inside $ZipPath"
        exit 1
    }
    $pkgDir = $exe.Directory.FullName

    $requiredFiles = @(
        "UVROverlay.exe",
        "openvr_api.dll",
        "Qt6Core.dll",
        "Qt6Gui.dll",
        "Qt6Widgets.dll",
        "platforms/qwindows.dll",
        "styles/qmodernwindowsstyle.dll",
        "vcruntime140.dll",
        "msvcp140.dll",
        "assets/input/actions.json",
        "assets/input/bindings_vive_controller.json",
        "assets/input/bindings_knuckles.json",
        "assets/input/bindings_oculus_touch.json",
        "LICENSE",
        "README.md"
    )

    $missing = @()
    foreach ($rel in $requiredFiles) {
        $full = Join-Path $pkgDir $rel
        if (-not (Test-Path $full)) {
            $missing += $rel
        }
    }

    if ($missing.Count -gt 0) {
        Write-Host "PACKAGE VERIFICATION FAILED — missing required files:" -ForegroundColor Red
        $missing | ForEach-Object { Write-Host "  - $_" -ForegroundColor Red }
        exit 1
    }

    # Ensure no test or Debug Qt DLLs leaked into the Release bundle.
    $forbidden = Get-ChildItem -Path $pkgDir -Recurse -File | Where-Object {
        $_.Name -match '^(gtest|gmock).*\.dll$' -or
        $_.Name -match '^Qt6.*d\.dll$' -or
        $_.Name -match '^qwindowsd\.dll$'
    }
    if ($forbidden) {
        Write-Host "PACKAGE VERIFICATION FAILED — forbidden debug/test DLLs found:" -ForegroundColor Red
        $forbidden | ForEach-Object { Write-Host "  - $($_.FullName)" -ForegroundColor Red }
        exit 1
    }

    # Execute the extracted portable binary in headless --smoke-test mode to verify real DLL loading,
    # Qt platform plugin initialization, action manifest lookup, and D3D11 WARP initialization.
    $smokeProc = Start-Process -FilePath $exe.FullName -ArgumentList "--smoke-test" -WorkingDirectory $pkgDir -Wait -PassThru -NoNewWindow
    if ($smokeProc.ExitCode -ne 0) {
        Write-Host "PACKAGE VERIFICATION FAILED — UVROverlay.exe --smoke-test exited with code $($smokeProc.ExitCode)" -ForegroundColor Red
        exit 1
    }

    $allFiles = Get-ChildItem -Path $pkgDir -Recurse -File
    $zipSizeMb = [math]::Round((Get-Item $ZipPath).Length / 1MB, 2)
    Write-Host "PACKAGE VERIFIED OK: $ZipPath ($zipSizeMb MB, $($allFiles.Count) files, --smoke-test PASS)" -ForegroundColor Green

    if ($env:GITHUB_STEP_SUMMARY) {
        $zipName = Split-Path -Leaf $ZipPath
        @(
            '## Portable Package Verification'
            ''
            '| Artifact | Size | Files | `--smoke-test` |'
            '|---|---:|---:|---|'
            "| ``$zipName`` | $zipSizeMb MB | $($allFiles.Count) | PASS (exit 0) |"
            ''
        ) | Add-Content -Path $env:GITHUB_STEP_SUMMARY -Encoding utf8
    }
} finally {
    if (Test-Path $extractRoot) {
        Remove-Item -Recurse -Force $extractRoot
    }
}
