<#
.SYNOPSIS
  Idempotent x64 Release build of the reone engine.

.DESCRIPTION
  Imports vcvarsall x64 from the newest Visual Studio 2022 or newer (or Build Tools) install found by vswhere,
  installs dependencies through vcpkg, configures CMake (Ninja) and builds Release.
  With the Windows SDK that comes with Visual Studio it uses the vcpkg triplet x64-windows-release.
  On a machine without an installed Windows SDK, point -WindowsSdkDir at the extracted NuGet packages
  (Microsoft.Windows.SDK.CPP and .x64, 10.0.26100.4948); the overlay triplet x64-windows-vendored is used then.
  Logs go to modern\logs\. The caller's PATH/INCLUDE/LIB are restored on exit.

.PARAMETER VcpkgRoot
  A bootstrapped vcpkg checkout (contains vcpkg.exe). Default $env:VCPKG_ROOT; required.

.PARAMETER NinjaDir
  Folder with ninja.exe. Default $env:NINJA_DIR, otherwise ninja is taken from PATH.

.PARAMETER WindowsSdkDir
  Optional. Folder with the extracted Windows SDK NuGet packages, for machines with no installed Windows SDK.
  Default $env:KOTOR_WINSDK; empty uses the SDK from the Visual Studio install.

.PARAMETER VsPath
  Optional. Visual Studio 2022 or newer install folder (the one containing VC\). Default: found with vswhere.

.EXAMPLE
  .\modern\build-x64.ps1
  .\modern\build-x64.ps1 -Reconfigure
#>
[CmdletBinding()]
param(
    [string]$VcpkgRoot = $env:VCPKG_ROOT,
    [string]$NinjaDir = $env:NINJA_DIR,
    [string]$WindowsSdkDir = $env:KOTOR_WINSDK,
    [string]$VsPath,
    [switch]$Reconfigure,
    [switch]$SkipVcpkg,
    [string]$StreamlineSdk,  # NVIDIA Streamline SDK root (headers only): builds the optional DLAA bridge in build-x64[-tests]-dlss; empty keeps the plain build
    [switch]$Tests   # build and run the quick gtest target (modern_tests; the full 'tests' target needs >16 GB RAM at full parallelism) in build-x64-tests instead of the engine
)
$ErrorActionPreference = 'Continue' # native stderr must not abort; exit codes are checked explicitly

$repo      = Split-Path -Parent $PSScriptRoot
$logDir    = Join-Path $PSScriptRoot 'logs'
$buildDir  = Join-Path $repo ($(if ($Tests) { 'build-x64-tests' } else { 'build-x64' }) + $(if ($StreamlineSdk) { '-dlss' } else { '' }))
$vcpkgRoot = $VcpkgRoot
$sdkRoot   = $WindowsSdkDir
$triplet   = if ($sdkRoot) { 'x64-windows-vendored' } else { 'x64-windows-release' }
$overlay   = Join-Path $PSScriptRoot 'triplets'
New-Item -ItemType Directory -Force $logDir | Out-Null

# Only what the engine target needs (no wx, sdl2, glew); gtest only with -Tests.
$packages = @(
    'boost-algorithm', 'boost-endian', 'boost-format', 'boost-functional',
    'boost-program-options', 'boost-json', 'boost-stacktrace', 'boost-exception',
    'glm', 'sdl3', 'openal-soft', 'libmad',
    'ffmpeg[avcodec,avformat,swresample,swscale]'
)

if ($Tests) { $packages += 'gtest' }
$testsFlag = if ($Tests) { 'ON' } else { 'OFF' }

$savedPath = $env:Path; $savedInclude = $env:INCLUDE; $savedLib = $env:LIB
$savedRoot = $env:VCPKG_ROOT; $savedSdk = $env:KOTOR_WINSDK
try {
    # vcvarsall wipes/rebuilds PATH; keep system dirs + cmake + git reachable.
    if (-not $vcpkgRoot -or -not (Test-Path (Join-Path $vcpkgRoot 'vcpkg.exe'))) { throw 'vcpkg.exe not found: pass -VcpkgRoot or set VCPKG_ROOT to a bootstrapped vcpkg checkout' }
    if (-not $VsPath) {
        $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
        if (Test-Path $vswhere) {
            $VsPath = (& $vswhere -latest -products * -version '[17.0,)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1)
        }
    }
    if (-not $VsPath) { throw 'Visual Studio 2022 or newer with the C++ x64 tools not found: install the Build Tools or pass -VsPath' }
    $ninjaExe = if ($NinjaDir) { Join-Path $NinjaDir 'ninja.exe' } else { (Get-Command ninja.exe -ErrorAction SilentlyContinue).Source }
    if (-not $ninjaExe -or -not (Test-Path $ninjaExe)) { throw 'ninja.exe not found: put it on PATH or pass -NinjaDir' }
    $ninjaDir = Split-Path $ninjaExe
    $cmakeCmd = Get-Command cmake -ErrorAction SilentlyContinue
    if (-not $cmakeCmd) { throw 'cmake is not on PATH' }
    $cmakeDir = Split-Path $cmakeCmd.Source
    $env:Path = "C:\Windows\System32;C:\Windows;C:\Windows\System32\Wbem;C:\Windows\System32\WindowsPowerShell\v1.0;C:\Program Files\Git\cmd;$cmakeDir;$env:Path"
    $cmdExe = 'C:\Windows\System32\cmd.exe'
    $vcvars = Join-Path $VsPath 'VC\Auxiliary\Build\vcvarsall.bat'

    Write-Host '==> importing MSVC x64 environment'
    foreach ($line in (& $cmdExe /c "`"$vcvars`" x64 >nul 2>&1 && set")) {
        if ($line -match '^([^=]+)=(.*)$') { Set-Item -Path ("env:" + $matches[1]) -Value $matches[2] }
    }
    if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) { throw 'cl.exe missing after vcvarsall' }
    # CMake takes the first cl.exe on PATH. An inherited x86 prompt (kotor-modern)
    # leaves Hostx86\x86 ahead of Hostx64, and the compiler check is then
    # /machine:X86 and fails to link against the x64 CRT.
    $cl = (Get-Command cl.exe).Source
    if ($cl -notmatch '(?i)\\Hostx64\\x64\\cl\.exe$') {
        $found = Get-ChildItem (Join-Path $VsPath 'VC\Tools\MSVC\*\bin\Hostx64\x64\cl.exe') -ErrorAction SilentlyContinue |
            Sort-Object FullName -Descending | Select-Object -First 1
        if (-not $found) { throw "vcvarsall x64 left cl.exe at '$cl'" }
        $cl = $found.FullName
        $env:Path = "$(Split-Path $cl);$env:Path"
    }
    # An inherited x86 prompt also leaves the x86 CRT first on INCLUDE/LIB, so
    # pin the x64 toolset's own include and lib directories ahead of it.
    $msvcRoot = Split-Path (Split-Path (Split-Path (Split-Path $cl)))
    $env:INCLUDE = "$(Join-Path $msvcRoot 'include');$env:INCLUDE"
    $env:LIB = "$(Join-Path $msvcRoot 'lib\x64');$env:LIB"

    if ($sdkRoot) {
        $v = '10.0.26100.0'; $p = '10.0.26100.4948'
        $inc  = Join-Path $sdkRoot "microsoft.windows.sdk.cpp.$p\c\Include\$v"
        $libX = Join-Path $sdkRoot "microsoft.windows.sdk.cpp.x64.$p\c"
        $bin  = Join-Path $sdkRoot "microsoft.windows.sdk.cpp.$p\c\bin\$v\x64"
        foreach ($x in @($inc, $libX, $bin)) { if (-not (Test-Path $x)) { throw "Windows SDK package path missing: $x" } }
        $env:INCLUDE = "$inc\um;$inc\shared;$inc\ucrt;$inc\winrt;$inc\cppwinrt;$env:INCLUDE"
        $env:LIB     = "$libX\um\x64;$libX\ucrt\x64;$env:LIB"
        $env:Path    = "$bin;$env:Path"
    }
    $env:KOTOR_WINSDK = $sdkRoot   # read by the vendored triplet
    $env:Path = "$ninjaDir;$env:Path"
    $env:VCPKG_ROOT = $vcpkgRoot
    $env:CMAKE_POLICY_VERSION_MINIMUM = '3.5'

    if (-not $SkipVcpkg) {
        Write-Host "==> vcpkg install ($triplet)"
        & "$vcpkgRoot\vcpkg.exe" install --triplet $triplet --host-triplet $triplet --overlay-triplets=$overlay --clean-after-build @packages 2>&1 |
            Tee-Object -FilePath (Join-Path $logDir 'vcpkg.log') -Append
        if ($LASTEXITCODE -ne 0) { throw "vcpkg install failed ($LASTEXITCODE)" }
    }

    if ($Reconfigure -and (Test-Path $buildDir)) { Remove-Item -LiteralPath $buildDir -Recurse -Force }
    if (-not (Test-Path (Join-Path $buildDir 'build.ninja'))) {
        Write-Host '==> cmake configure'
        & cmake -S $repo -B $buildDir -G Ninja -DCMAKE_BUILD_TYPE=Release `
            "-DCMAKE_MAKE_PROGRAM=$ninjaExe" `
            "-DCMAKE_C_COMPILER=$cl" "-DCMAKE_CXX_COMPILER=$cl" `
            "-DCMAKE_TOOLCHAIN_FILE=$vcpkgRoot\scripts\buildsystems\vcpkg.cmake" `
            "-DVCPKG_TARGET_TRIPLET=$triplet" "-DVCPKG_OVERLAY_TRIPLETS=$overlay" `
            "-DREONE_STREAMLINE_SDK=$StreamlineSdk" "-DBUILD_TESTS=$testsFlag" "-DREONE_MODERN_TESTS=$testsFlag" -DBUILD_LAUNCHER=OFF -DBUILD_TOOLKIT=OFF `
            -DBUILD_DATAMINER=OFF -DBUILD_GFF2JSON=OFF -DBUILD_UNERF=OFF -DBUILD_NCSRUN=OFF `
            "-DCMAKE_POLICY_VERSION_MINIMUM=3.5" 2>&1 | Tee-Object -FilePath (Join-Path $logDir 'configure.log')
        if ($LASTEXITCODE -ne 0) { throw "cmake configure failed ($LASTEXITCODE)" }
    }

    Write-Host '==> build'
    $target = if ($Tests) { @('--target', 'modern_tests') } else { @() }
    & cmake --build $buildDir @target 2>&1 | Tee-Object -FilePath (Join-Path $logDir $(if ($Tests) { 'build-tests.log' } else { 'build.log' }))
    if ($LASTEXITCODE -ne 0) { throw "build failed ($LASTEXITCODE)" }

    if ($Tests) {
        $testExe = Join-Path $buildDir 'bin\modern_tests.exe'
        Write-Host "==> $testExe"
        & $testExe 2>&1 | Tee-Object -FilePath (Join-Path $logDir 'tests.log')
        if ($LASTEXITCODE -ne 0) { throw "tests failed ($LASTEXITCODE)" }
        return
    }

    $exe = Join-Path $buildDir 'bin\engine.exe'
    if (-not (Test-Path $exe)) { throw "engine.exe missing at $exe" }
    Write-Host "==> OK: $exe"
}
finally {
    $env:Path = $savedPath; $env:INCLUDE = $savedInclude; $env:LIB = $savedLib; $env:VCPKG_ROOT = $savedRoot; $env:KOTOR_WINSDK = $savedSdk
}




