# SPDX-License-Identifier: MPL-2.0
# Windows x64 release build & portable ZIP packager.
# Output: dist/DawnsVoice_<version>_Windows_x64.zip
#
# Usage:
#   .\scripts\package_win.ps1
#   .\scripts\package_win.ps1 -QtDir "C:\Qt\6.8.0\mingw_64" -Version "1.0.0"

param(
    [string]$Version = "",
    [string]$QtDir = "",
    [string]$BuildDir = "",
    [switch]$SkipBuild
)

$ErrorActionPreference = "Stop"

$RepoRoot = Split-Path -Parent $PSScriptRoot
Set-Location $RepoRoot

# Auto-read VERSION from CMakeLists.txt if not explicitly specified
if ([string]::IsNullOrWhiteSpace($Version)) {
    $cmakeText = Get-Content -Path (Join-Path $RepoRoot "CMakeLists.txt") -Raw
    if ($cmakeText -match 'project\s*\(\s*dawns-voice\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)') {
        $Version = $Matches[1]
    } else {
        $Version = "1.0.0"
    }
}

# Resolve Qt6 prefix from parameter, environment variables, or PATH
if ([string]::IsNullOrWhiteSpace($QtDir)) {
    if (-not [string]::IsNullOrWhiteSpace($env:QT_ROOT_DIR)) {
        $QtDir = $env:QT_ROOT_DIR
    } elseif (-not [string]::IsNullOrWhiteSpace($env:Qt6_DIR)) {
        $QtDir = $env:Qt6_DIR
    } elseif (-not [string]::IsNullOrWhiteSpace($env:CMAKE_PREFIX_PATH)) {
        $QtDir = ($env:CMAKE_PREFIX_PATH -split ';')[0]
    } else {
        $wdq = Get-Command windeployqt.exe -ErrorAction SilentlyContinue
        if ($wdq) {
            $QtDir = Split-Path -Parent (Split-Path -Parent $wdq.Source)
        }
    }
}
if (-not [string]::IsNullOrWhiteSpace($QtDir)) {
    # Normalize if Qt6_DIR points to <prefix>\lib\cmake\Qt6
    if ((Test-Path (Join-Path $QtDir "Qt6Config.cmake")) -and (-not (Test-Path (Join-Path $QtDir "bin")))) {
        $QtDir = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $QtDir))
    }
    $qtBin = Join-Path $QtDir "bin"
    if ((Test-Path $qtBin) -and ($env:PATH -notlike "*$qtBin*")) {
        $env:PATH = "$qtBin;$env:PATH"
    }
    # Add Qt-installed Tools (MinGW & Ninja from install-qt-action) if present alongside QtDir
    $qtTools = Join-Path (Split-Path -Parent (Split-Path -Parent $QtDir)) "Tools"
    if (Test-Path $qtTools) {
        foreach ($toolDir in @(
            (Get-ChildItem -Path $qtTools -Directory -Filter "mingw*" -ErrorAction SilentlyContinue | ForEach-Object { Join-Path $_.FullName "bin" }),
            (Join-Path $qtTools "Ninja")
        )) {
            if ($toolDir -and (Test-Path $toolDir) -and ($env:PATH -notlike "*$toolDir*")) {
                $env:PATH = "$toolDir;$env:PATH"
            }
        }
    }
}

if ([string]::IsNullOrWhiteSpace($BuildDir)) {
    $BuildDir = Join-Path $RepoRoot "build"
}

# Stop running app if open so linker can overwrite DawnsVoice.exe
Stop-Process -Name "DawnsVoice" -Force -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 200

if (-not $SkipBuild) {
    Write-Host "==> Configuring & building DawnsVoice v$Version (Windows x64)..." -ForegroundColor Cyan
    $cmakeArgs = @(
        "-S", $RepoRoot,
        "-B", $BuildDir,
        "-G", "Ninja",
        "-DCMAKE_BUILD_TYPE=Release",
        "-DDAWN_APP_VERSION=$Version"
    )
    if (-not [string]::IsNullOrWhiteSpace($QtDir)) {
        $cmakeArgs += "-DCMAKE_PREFIX_PATH=$QtDir"
    }
    if ((Get-Command gcc.exe -ErrorAction SilentlyContinue) -and (Get-Command g++.exe -ErrorAction SilentlyContinue)) {
        $cmakeArgs += "-DCMAKE_C_COMPILER=gcc"
        $cmakeArgs += "-DCMAKE_CXX_COMPILER=g++"
    }

    & cmake @cmakeArgs
    if ($LASTEXITCODE -ne 0) { throw "CMake configure failed ($LASTEXITCODE)" }

    & cmake --build $BuildDir
    if ($LASTEXITCODE -ne 0) { throw "Build failed ($LASTEXITCODE)" }
}

$ExeSrc = Join-Path $BuildDir "DawnsVoice.exe"
if (-not (Test-Path $ExeSrc)) { throw "Missing built executable: $ExeSrc" }

$DistRoot = Join-Path $RepoRoot "dist"
$ArchiveBase = "DawnsVoice_${Version}_Windows_x64"
$StageDir = Join-Path $DistRoot $ArchiveBase
$ZipPath  = Join-Path $DistRoot "${ArchiveBase}.zip"

if (Test-Path $StageDir) { Remove-Item -Recurse -Force $StageDir }
if (Test-Path $ZipPath)  { Remove-Item -Force $ZipPath }
New-Item -ItemType Directory -Force -Path $StageDir | Out-Null

Write-Host "==> Staging portable files in $StageDir..." -ForegroundColor Cyan
Copy-Item $ExeSrc $StageDir
$ShineDll = Join-Path $BuildDir "shine.dll"
if (Test-Path $ShineDll) { Copy-Item $ShineDll $StageDir }

# Deploy Qt runtime DLLs & platform/style plugins
$Windeployqt = ""
if (-not [string]::IsNullOrWhiteSpace($QtDir)) {
    $candidate = Join-Path $QtDir "bin\windeployqt.exe"
    if (Test-Path $candidate) { $Windeployqt = $candidate }
}
if ([string]::IsNullOrWhiteSpace($Windeployqt)) {
    $Windeployqt = (Get-Command windeployqt.exe -ErrorAction Stop).Source
}
& $Windeployqt --release --no-translations --no-opengl-sw --no-system-d3d-compiler --no-network (Join-Path $StageDir "DawnsVoice.exe")
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed ($LASTEXITCODE)" }

# Prune unused plugin folders (app only uses Qt6Core/Gui/Widgets + embedded ICO PNG frames)
foreach ($unused in @("tls", "networkinformation", "generic", "imageformats", "iconengines")) {
    $p = Join-Path $StageDir $unused
    if (Test-Path $p) { Remove-Item -Recurse -Force $p }
}
foreach ($unusedDll in @("Qt6Network.dll", "Qt6Svg.dll")) {
    $p = Join-Path $StageDir $unusedDll
    if (Test-Path $p) { Remove-Item -Force $p }
}

# Ensure MinGW runtime DLLs are bundled so the ZIP runs on any clean Windows PC
$gpp = Get-Command g++.exe -ErrorAction SilentlyContinue
if ($gpp) {
    $compilerBin = Split-Path -Parent $gpp.Source
    foreach ($dll in @("libgcc_s_seh-1.dll", "libstdc++-6.dll", "libwinpthread-1.dll")) {
        $srcDll = Join-Path $compilerBin $dll
        $dstDll = Join-Path $StageDir $dll
        if ((Test-Path $srcDll) -and (-not (Test-Path $dstDll))) {
            Copy-Item $srcDll $dstDll
        }
    }
}

# Verify self-contained portability with a clean Windows-only PATH (no Qt / MinGW in PATH)
Write-Host "==> Running clean-PATH smoke test..." -ForegroundColor Cyan
$savedPath = $env:PATH
try {
    $env:PATH = "C:\Windows\System32;C:\Windows"
    & (Join-Path $StageDir "DawnsVoice.exe") --smoke-test-gui
    if ($LASTEXITCODE -ne 0) { throw "Clean-PATH smoke test failed with exit code $LASTEXITCODE" }
} finally {
    $env:PATH = $savedPath
}

Write-Host "==> Packing $ZipPath..." -ForegroundColor Cyan
Compress-Archive -Path (Join-Path $StageDir "*") -DestinationPath $ZipPath -CompressionLevel Optimal -Force

$hash = (Get-FileHash -Path $ZipPath -Algorithm SHA256).Hash.ToLowerInvariant()
$sizeMB = [Math]::Round((Get-Item $ZipPath).Length / 1MB, 2)
Write-Host "Done: $ZipPath ($sizeMB MB)" -ForegroundColor Green
Write-Host "SHA256: $hash" -ForegroundColor Green
