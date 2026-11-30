# Building from source (Windows x64)

This builds `engine.exe` and its runtime DLLs with `modern\build-x64.ps1`. You need about 15 GB of free disk
space and, the first time, 30 to 60 minutes (vcpkg compiles FFmpeg and Boost). Later builds are incremental.

Linux and macOS: this fork is built and tested on Windows x64 only. The upstream CMake build in
[doc/installation.md](../doc/installation.md) is the starting point for other platforms, but nothing here has been
checked against it yet.

## 1. Prerequisites

Everything below is free. Run the commands in a normal (not elevated, unless the installer asks) PowerShell.

1. **Visual Studio 2022 Build Tools** with the C++ toolset and a Windows SDK:

   ```powershell
   winget install --id Microsoft.VisualStudio.2022.BuildTools --override "--passive --wait --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
   ```

   "Desktop development with C++" in the Visual Studio Installer is the same thing; it includes MSVC v143 and
   the Windows 10/11 SDK. Full Visual Studio 2022 works as well.

2. **Git, CMake and Ninja:**

   ```powershell
   winget install --id Git.Git
   winget install --id Kitware.CMake
   winget install --id Ninja-build.Ninja
   ```

   Open a new PowerShell afterwards so `git`, `cmake` and `ninja` are on `PATH`. Check with
   `git --version; cmake --version; ninja --version`.

3. **vcpkg**, in a short path without spaces:

   ```powershell
   git clone https://github.com/microsoft/vcpkg C:\vcpkg
   C:\vcpkg\bootstrap-vcpkg.bat -disableMetrics
   $env:VCPKG_ROOT = 'C:\vcpkg'
   ```

   Set `VCPKG_ROOT` permanently (System Properties, Environment Variables) if you want it in every shell.

4. **The source:**

   ```powershell
   git clone https://github.com/dr-blitz/kotor-modern kotor-engine
   cd kotor-engine
   ```

## 2. How the build script finds things

`modern\build-x64.ps1` takes everything from parameters or environment variables; nothing is hard-coded to a
machine.

| What | Parameter | Environment variable | Default |
|---|---|---|---|
| vcpkg checkout (needs `vcpkg.exe`) | `-VcpkgRoot` | `VCPKG_ROOT` | none, required |
| Folder with `ninja.exe` | `-NinjaDir` | `NINJA_DIR` | `ninja.exe` on `PATH` |
| Visual Studio 2022 install folder | `-VsPath` | | found with `vswhere` |
| Windows SDK NuGet packages (see below) | `-WindowsSdkDir` | `KOTOR_WINSDK` | none: the SDK from Visual Studio |
| NVIDIA Streamline SDK (optional DLAA) | `-StreamlineSdk` | | none: plain build |

It imports the MSVC x64 environment (`vcvarsall.bat x64`) for the duration of the script only, installs the
libraries through vcpkg (Boost, GLM, SDL3, OpenAL Soft, libmad, FFmpeg, plus GoogleTest for `-Tests`), configures
CMake with Ninja in Release, and builds. Logs go to `modern\logs\`. Your `PATH`, `INCLUDE` and `LIB` are
restored when it finishes.

`-WindowsSdkDir` is only for machines that have no installed Windows SDK: it points at the extracted
`Microsoft.Windows.SDK.CPP` and `Microsoft.Windows.SDK.CPP.x64` NuGet packages (version 10.0.26100.4948), and the
script then uses the overlay triplet `modern\triplets\x64-windows-vendored.cmake`. With a normal Visual Studio
install leave it out; vcpkg's `x64-windows-release` triplet is used.

## 3. Build and test

If PowerShell refuses to run the script, allow it for this window only:
`Set-ExecutionPolicy -Scope Process Bypass`.

```powershell
.\modern\build-x64.ps1 -Tests   # builds modern_tests into build-x64-tests\ and runs it
.\modern\build-x64.ps1          # builds the engine into build-x64\
```

Useful switches: `-Reconfigure` deletes the build folder and configures again, `-SkipVcpkg` skips the
dependency step once the libraries are installed. `-Tests` builds only the quick `modern_tests` target; the
full upstream `tests` target needs a lot of RAM at full parallelism.

Outputs:

- `build-x64\bin\engine.exe`, the runtime DLLs beside it and `shaderpack.erf` (the engine needs it in its
  working directory).
- `build-x64-tests\bin\modern_tests.exe`.

## 4. Run the engine

You need your own KOTOR or KOTOR 2 install (the folder containing `chitin.key`). Run from the `bin` folder so
the engine finds `shaderpack.erf`:

```powershell
cd build-x64\bin
.\engine.exe --game "C:\Path\To\Knights of the Old Republic"
```

Options are listed by `engine.exe --help` and in [doc/engine-options.md](../doc/engine-options.md); `F1` opens
the settings panel in game. `modern\verify.ps1 -Game <folder>` boots the engine to the main menu and checks
that the game folder was not modified.

## 5. Package a release

```powershell
.\modern\package-release.ps1 -DryRun            # lists the payload, writes nothing
.\modern\package-release.ps1 -Version 0.1.0
```

This writes `modern\dist\kotor-modern-patcher-win64.zip` and its `.sha256`: the engine, the DLLs,
`shaderpack.erf`, `Patch-KOTOR.bat`, the patcher, the licence and a short README. It then extracts the zip and
checks every hash and that the extracted patcher runs. It needs the `build-x64` output from step 3.

## Optional DLAA build

DLAA is off unless you build it in. NVIDIA's Streamline SDK is not part of this repository and its runtime DLLs
are never committed or distributed with a release.

1. Download the Streamline SDK from NVIDIA and accept its licence. Note the folder that contains `include\`.
2. Build with the SDK headers: `.\modern\build-x64.ps1 -StreamlineSdk C:\path\to\streamline` (output in
   `build-x64-dlss\`).
3. To use it you need an RTX graphics card. Copy NVIDIA's runtime DLLs (`sl.interposer.dll`, `sl.common.dll`,
   `sl.dlss.dll`, `nvngx_dlss.dll`, from the SDK's `bin\x64`) next to `build-x64-dlss\bin\engine.exe` and run that
   engine as in step 4. DLAA needs modern lighting (`--lighting 1`); enable it with `--dlaa 1` or in the panel's
   Graphics tab. The patcher deploys the plain `build-x64\bin` engine; to deploy the DLAA build copy its `bin`
   folder over `build-x64\bin` first and pass `-StreamlineDir <sdk folder>` to `install-steam-patcher.ps1`.
