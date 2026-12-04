[CmdletBinding()]
param(
    [string]$SdkPrefix = "",
    [string]$Configuration = "Release",
    [string]$Generator = "Visual Studio 17 2022",
    [switch]$SkipTests
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
Set-Location $Root

if (-not $SdkPrefix) {
    $candidate = Get-ChildItem (Join-Path $Root "release/stage") -Directory -Filter "dm-motor-sdk-*-windows-x64-msvc" |
        Sort-Object Name -Descending | Select-Object -First 1
    if (-not $candidate) { throw "pass -SdkPrefix or build dm-motor-sdk Windows package first" }
    $SdkPrefix = $candidate.FullName
}
$SdkPrefix = (Resolve-Path $SdkPrefix).Path
if (-not (Test-Path (Join-Path $SdkPrefix "lib/dmc.lib"))) {
    throw "SdkPrefix does not look like a Windows SDK prefix: $SdkPrefix"
}

$Header = Get-Content (Join-Path $Root "include/dmc/version.h") -Raw
$major = [regex]::Match($Header, '#define\s+DMC_VERSION_MAJOR\s+(\d+)').Groups[1].Value
$minor = [regex]::Match($Header, '#define\s+DMC_VERSION_MINOR\s+(\d+)').Groups[1].Value
$patch = [regex]::Match($Header, '#define\s+DMC_VERSION_PATCH\s+(\d+)').Groups[1].Value
$Version = "$major.$minor.$patch"
$Pkg = "dm-motor-public-$Version-windows-x64-msvc"
$Build = Join-Path $Root "build-examples-windows-msvc"
$Release = Join-Path $Root "release"
$StageRoot = Join-Path $Release "stage"
$Stage = Join-Path $StageRoot $Pkg

Write-Host "== package: $Pkg =="
if (Test-Path $Stage) { Remove-Item -Recurse -Force $Stage }
New-Item -ItemType Directory -Force $Stage | Out-Null
Copy-Item (Join-Path $SdkPrefix "*") $Stage -Recurse -Force

cmake -S (Join-Path $Root "examples") -B $Build -G $Generator -A x64 `
    -DCMAKE_PREFIX_PATH="$SdkPrefix" `
    -DCMAKE_BUILD_TYPE=$Configuration
if ($LASTEXITCODE -ne 0) { throw "cmake configure failed" }

cmake --build $Build --config $Configuration --parallel
if ($LASTEXITCODE -ne 0) { throw "cmake build failed" }

cmake --install $Build --config $Configuration --prefix $Stage
if ($LASTEXITCODE -ne 0) { throw "cmake install failed" }

$bat = @"
@echo off
setlocal
set "HERE=%~dp0"
set "DMC_LIBRARY_PATH=%HERE%bin\dmc.dll"
set "PATH=%HERE%bin;%PATH%"
set "PYTHONPATH=%HERE%share\python;%PYTHONPATH%"
python "%HERE%share\examples\python\run_demo.py" %*
exit /b %ERRORLEVEL%
"@
$bat | Set-Content (Join-Path $Stage "run_python_demo.bat") -Encoding ASCII

$Zip = Join-Path $Release "$Pkg.zip"
if (Test-Path $Zip) { Remove-Item $Zip -Force }
tar -a -c -f $Zip -C $StageRoot $Pkg
if ($LASTEXITCODE -ne 0) { throw "zip creation failed" }

$srcZip = Join-Path $Release "$Pkg-src.zip"
if (Test-Path $srcZip) { Remove-Item $srcZip -Force }
tar -a -c -f $srcZip -C $Root examples
if ($LASTEXITCODE -ne 0) { throw "source zip creation failed" }

$hash = (Get-FileHash $Zip -Algorithm SHA256).Hash.ToLower()
$srcHash = (Get-FileHash $srcZip -Algorithm SHA256).Hash.ToLower()
@(
    "$hash  $Pkg.zip",
    "$srcHash  $Pkg-src.zip"
) | Set-Content (Join-Path $Release "SHA256SUMS-windows-public.txt") -Encoding ASCII

Write-Host ""
Write-Host "== release =="
Write-Host $Zip
Write-Host $srcZip
