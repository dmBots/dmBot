[CmdletBinding()]
param(
    [string]$Configuration = "Release",
    [string]$Generator = "Visual Studio 17 2022",
    [string]$Python = "python",
    [switch]$SkipTests
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
Set-Location $Root

$Header = Get-Content (Join-Path $Root "include/dmc/version.h") -Raw
$major = [regex]::Match($Header, '#define\s+DMC_VERSION_MAJOR\s+(\d+)').Groups[1].Value
$minor = [regex]::Match($Header, '#define\s+DMC_VERSION_MINOR\s+(\d+)').Groups[1].Value
$patch = [regex]::Match($Header, '#define\s+DMC_VERSION_PATCH\s+(\d+)').Groups[1].Value
if (-not $major -or -not $minor -or -not $patch) {
    throw "cannot parse version from include/dmc/version.h"
}
$Version = "$major.$minor.$patch"
$Pkg = "dm-motor-sdk-$Version-windows-x64-msvc"
$Build = Join-Path $Root "build-windows-msvc"
$Release = Join-Path $Root "release"
$StageRoot = Join-Path $Release "stage"
$Stage = Join-Path $StageRoot $Pkg

Write-Host "== package: $Pkg =="
New-Item -ItemType Directory -Force $Release, $StageRoot | Out-Null
if (Test-Path $Stage) { Remove-Item -Recurse -Force $Stage }
New-Item -ItemType Directory -Force $Stage | Out-Null

cmake -S $Root -B $Build -G $Generator -A x64 `
    -DCMAKE_BUILD_TYPE=$Configuration `
    -DDMC_WITH_SOCKETCAN=OFF `
    -DDMC_WITH_DMCAN=ON `
    -DDMC_BUILD_TESTS=ON
if ($LASTEXITCODE -ne 0) { throw "cmake configure failed" }

cmake --build $Build --config $Configuration --parallel
if ($LASTEXITCODE -ne 0) { throw "cmake build failed" }

if (-not $SkipTests) {
    Push-Location $Build
    try {
        ctest -C $Configuration --output-on-failure
        if ($LASTEXITCODE -ne 0) { throw "ctest failed" }
    } finally {
        Pop-Location
    }
}

cmake --install $Build --config $Configuration --prefix $Stage
if ($LASTEXITCODE -ne 0) { throw "cmake install failed" }

# Windows 专用 Python wheel：把 C ABI DLL 及其依赖放进 dmc/lib/。
$PythonDir = Join-Path $Root "python"
$WheelStage = Join-Path $Stage "share/python"
$LibDir = Join-Path $PythonDir "dmc/lib"
New-Item -ItemType Directory -Force $WheelStage, $LibDir | Out-Null
foreach ($name in @("dmc.dll", "dmcan.dll", "libusb-1.0.dll")) {
    $source = Join-Path $Stage "bin/$name"
    if (-not (Test-Path $source)) { throw "missing $source" }
    Copy-Item $source (Join-Path $LibDir $name) -Force
}

Push-Location $PythonDir
try {
    & $Python setup.py bdist_wheel --plat-name win_amd64
    if ($LASTEXITCODE -ne 0) { throw "wheel build failed" }
    $wheel = Get-ChildItem (Join-Path $PythonDir "dist") -Filter "dmc_sdk-$Version-*-win_amd64.whl" |
        Select-Object -First 1
    if (-not $wheel) { throw "cannot find dmc_sdk-$Version-*-win_amd64.whl" }
    Copy-Item $wheel.FullName $WheelStage -Force
} finally {
    Pop-Location
    Remove-Item -Recurse -Force $LibDir -ErrorAction SilentlyContinue
    Remove-Item -Recurse -Force (Join-Path $PythonDir "build") -ErrorAction SilentlyContinue
    Remove-Item -Recurse -Force (Join-Path $PythonDir "dist") -ErrorAction SilentlyContinue
    Remove-Item -Recurse -Force (Join-Path $PythonDir "dmc_sdk.egg-info") -ErrorAction SilentlyContinue
}

$wheelName = (Get-ChildItem $WheelStage -Filter "*.whl" | Select-Object -First 1).Name
$readme = @"
dm-motor-sdk $Version (Windows x64, MSVC)
=========================================

Runtime:
  bin\dmc.dll
  bin\dmcan.dll
  bin\libusb-1.0.dll

Quick check (no hardware access):
  bin\dev_info.exe --backend dmcan
  bin\velocity_tracking.exe --check

C++:
  include\dmc\ + lib\dmc_*.lib + lib\dmc.lib
  find_package(dmc 0.1 REQUIRED)
  target_link_libraries(my_app PRIVATE dmc::app)

Python:
  py -3 -m pip install share\python\$wheelName
  set DMC_LIBRARY_PATH=%CD%\bin\dmc.dll
  set PATH=%CD%\bin;%PATH%

First motion:
  bin\velocity_tracking.exe --backend dmcan --sn <SN> --channel 0 ^
    --motor DM4310:0x01:0x11 --mode vel --target 0 --duration 2

Notes:
  - Windows build is MSVC x64 only; SocketCAN is not available.
  - Target machine needs MSVC 2015-2022 redistributable.
  - The dmcan backend needs a libusb-compatible WinUSB driver.
  - dmc.dll, dmcan.dll and libusb-1.0.dll must stay in the same directory.
"@
$readme | Set-Content (Join-Path $Stage "README.txt") -Encoding UTF8

$Zip = Join-Path $Release "$Pkg.zip"
if (Test-Path $Zip) { Remove-Item $Zip -Force }
tar -a -c -f $Zip -C $StageRoot $Pkg
if ($LASTEXITCODE -ne 0) { throw "zip creation failed" }

$hash = (Get-FileHash $Zip -Algorithm SHA256).Hash.ToLower()
$wheelHash = (Get-FileHash (Join-Path $WheelStage $wheelName) -Algorithm SHA256).Hash.ToLower()
@(
    "$hash  $Pkg.zip",
    "$wheelHash  $wheelName"
) | Set-Content (Join-Path $Release "SHA256SUMS-windows.txt") -Encoding ASCII

Write-Host ""
Write-Host "== release =="
Write-Host $Zip
Write-Host (Join-Path $WheelStage $wheelName)
