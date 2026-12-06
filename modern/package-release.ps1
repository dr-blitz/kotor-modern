<#
.SYNOPSIS
  Build the portable Windows x64 release zip: engine, runtime DLLs, shader pack, patcher and license notices.

.DESCRIPTION
  Collects build-x64\bin\engine.exe, the runtime DLLs beside it, shaderpack.erf, Patch-KOTOR.bat,
  install-steam-patcher.ps1, the GPL-3.0 text, third-party notices and a generated README.txt into
  modern\dist\kotor-modern-patcher-win64.zip, with a SHA256SUMS.txt inside and the zip's own hash in a
  .sha256 file beside it.

  The zip is then verified: it is extracted to a scratch folder, every entry is hashed against the manifest,
  the launcher is checked, and the extracted patcher must find engine.exe next to itself and pass -Status and
  -DryRun. The scratch folders are removed afterwards unless -KeepStaging is given.

  -DryRun lists the payload and the plan and writes nothing.

.PARAMETER Version
  Version string for the README. Default is `git describe` of the tree.

.PARAMETER OutputDir
  Where the zip and its .sha256 go. Default modern\dist.

.PARAMETER GamePath
  Game folder for the verification dry run. Optional: without it the extracted patcher auto-detects.

.PARAMETER DryRun
  Print the plan and the payload without writing, packing or extracting anything.

.PARAMETER KeepStaging
  Keep modern\dist\<name>.staging and <name>.verify after the run.

.PARAMETER SkipVerify
  Do not extract and re-test the zip.

.EXAMPLE
  .\modern\package-release.ps1 -DryRun

.EXAMPLE
  .\modern\package-release.ps1 -Version 0.1.0
#>
[CmdletBinding()]
param(
    [string]$Version,
    [string]$OutputDir,
    [string]$GamePath,
    [switch]$DryRun,
    [switch]$KeepStaging,
    [switch]$SkipVerify
)
$ErrorActionPreference = 'Stop'

$repo = Split-Path -Parent $PSScriptRoot
$bin = Join-Path $repo 'build-x64\bin'
$engineSource = Join-Path $bin 'engine.exe'
$shaderSource = Join-Path $bin 'shaderpack.erf'
$materialsSource = @(
    (Join-Path $bin 'materials.json'),
    (Join-Path $bin 'modern\materials.json'),
    (Join-Path $PSScriptRoot 'materials.json')
) | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | Select-Object -First 1
if (-not $materialsSource) { $materialsSource = Join-Path $PSScriptRoot 'materials.json' }
$patcherSource = Join-Path $PSScriptRoot 'install-steam-patcher.ps1'
$steamLibrariesSource = Join-Path $PSScriptRoot 'steam-libraries.ps1'
$launcherSource = Join-Path $PSScriptRoot 'Patch-KOTOR.bat'
$licenseSource = Join-Path $repo 'COPYING'
if (-not $OutputDir) { $OutputDir = Join-Path $PSScriptRoot 'dist' }

$packageName = 'kotor-modern-patcher-win64'
$zipPath = Join-Path $OutputDir "$packageName.zip"
$sumsPath = Join-Path $OutputDir "$packageName.zip.sha256"
$stagingDir = Join-Path $OutputDir "$packageName.staging"
$verifyDir = Join-Path $OutputDir "$packageName.verify"
$script:actions = 0

function Write-Action([string]$What, [string]$Detail = '') {
    $script:actions++
    $lead = if ($DryRun) { '[dry] ' } else { '' }
    $suffix = if ($Detail) { "  ($Detail)" } else { '' }
    Write-Host ('{0}{1}{2}' -f $lead, $What, $suffix)
}

function Get-Sha256([string]$Path) {
    (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash
}

function Assert-Sha256([string]$Path, [string]$Expected, [string]$What) {
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { throw "${What}: missing $Path" }
    if ((Get-Sha256 $Path) -ne $Expected) { throw "${What}: hash mismatch ($Path)" }
}

function Assert-File([string]$Path, [string]$What) {
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { throw "$What missing: $Path" }
}

function Get-VcpkgInstallInfo {
    $cache = Join-Path $repo 'build-x64\CMakeCache.txt'
    if (-not (Test-Path -LiteralPath $cache -PathType Leaf)) {
        throw 'Cannot find build-x64\CMakeCache.txt; build the engine before packaging.'
    }

    $installedEntry = Select-String -LiteralPath $cache -Pattern '^VCPKG_INSTALLED_DIR:PATH=(.+)$' |
        Select-Object -Last 1
    $tripletEntry = Select-String -LiteralPath $cache -Pattern '^VCPKG_TARGET_TRIPLET:STRING=(.+)$' |
        Select-Object -Last 1
    if (-not $installedEntry -or -not $tripletEntry) {
        throw "The build cache does not identify its vcpkg install directory and target triplet: $cache"
    }

    $installedDir = [IO.Path]::GetFullPath($installedEntry.Matches[0].Groups[1].Value)
    $triplet = $tripletEntry.Matches[0].Groups[1].Value
    $shareRoot = Join-Path (Join-Path $installedDir $triplet) 'share'
    if (-not (Test-Path -LiteralPath $shareRoot -PathType Container)) {
        throw "Cannot find vcpkg license files for $triplet at $shareRoot"
    }
    [pscustomobject]@{ InstalledDir = $installedDir; Triplet = $triplet; ShareRoot = $shareRoot }
}

function Get-ThirdPartyLicenseText {
    $sections = New-Object Collections.Generic.List[string]
    $vcpkg = Get-VcpkgInstallInfo
    $ports = @(Get-ChildItem -LiteralPath $vcpkg.ShareRoot -Directory | Sort-Object Name)
    foreach ($required in @('boost-headers', 'ffmpeg', 'fmt', 'glm', 'libmad', 'openal-soft', 'sdl3')) {
        $port = $ports | Where-Object Name -eq $required | Select-Object -First 1
        if (-not $port -or -not (Test-Path -LiteralPath (Join-Path $port.FullName 'copyright') -PathType Leaf)) {
            throw "Required vcpkg license is missing for '$required' in $($vcpkg.ShareRoot)"
        }
    }
    foreach ($port in $ports) {
        $path = Join-Path $port.FullName 'copyright'
        if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { continue }
        $name = "$($port.Name) (vcpkg)"
        $text = Get-Content -LiteralPath $path -Raw
        if (-not $text) { throw "The vcpkg license file is empty: $path" }
        $sections.Add("$name`r`n$('=' * $name.Length)`r`n$text")
    }

    $localLicenses = @(
        @{ Name = 'Dear ImGui (MIT)'; Path = Join-Path $repo 'extern\dearimgui\LICENSE.txt' },
        @{ Name = 'GLM'; Path = Join-Path $repo 'extern\glm\copying.txt' },
        @{ Name = 'libbacktrace (BSD 3-clause)'; Path = Join-Path $repo 'extern\libbacktrace\LICENSE' },
        @{ Name = 'CMU Pronouncing Dictionary'; Path = Join-Path $repo 'extern\cmudict\LICENSE.txt' },
        @{ Name = 'Apache License 2.0 (GLAD)'; Path = Join-Path $PSScriptRoot 'licenses\Apache-2.0.txt' },
        @{ Name = 'WTFPL 2.0 (GLAD)'; Path = Join-Path $PSScriptRoot 'licenses\WTFPL.txt' }
    )
    foreach ($license in $localLicenses) {
        Assert-File $license.Path "$($license.Name) license"
        $sections.Add("$($license.Name)`r`n$('=' * $license.Name.Length)`r`n$(Get-Content -LiteralPath $license.Path -Raw)")
    }

    $stbPath = Join-Path $repo 'extern\dearimgui\imstb_truetype.h'
    Assert-File $stbPath 'ImGui stb license source'
    $stbMatch = [regex]::Match((Get-Content -LiteralPath $stbPath -Raw),
        '(?s)/\*\r?\n-+\r?\nThis software is available under 2 licenses.*?\r?\n\*/')
    if (-not $stbMatch.Success) { throw 'Could not extract the embedded stb license notice.' }
    $sections.Add("Dear ImGui stb components (MIT or public domain)`r`n===============================================`r`n$($stbMatch.Value)")

    $khronosPath = Join-Path $repo 'extern\glad\include\KHR\khrplatform.h'
    Assert-File $khronosPath 'Khronos license source'
    $khronosMatch = [regex]::Match((Get-Content -LiteralPath $khronosPath -Raw),
        '(?s)/\*\r?\n\*\* Copyright \(c\) 2008-2018 The Khronos Group Inc\..*?\*/')
    if (-not $khronosMatch.Success) { throw 'Could not extract the Khronos license notice.' }
    $sections.Add("Khronos KHR platform header`r`n============================`r`n$($khronosMatch.Value)")
    $sections.Add("GLAD generated OpenGL loader`r`n============================`r`nSPDX-License-Identifier: (WTFPL OR CC0-1.0) AND Apache-2.0. This distribution uses the WTFPL and Apache License 2.0 texts included above.")
    [string]::Join("`r`n`r`n", $sections)
}

# A release must not carry a developer machine path in the files a user reads.
function Test-NoLocalPaths([string]$Path) {
    $hits = @(Select-String -LiteralPath $Path -Pattern '[A-Za-z]:\\(Users|dev|SteamLibrary)\\' -ErrorAction SilentlyContinue)
    foreach ($hit in $hits) { Write-Warning "$(Split-Path -Leaf $Path):$($hit.LineNumber): $($hit.Line.Trim())" }
    return ($hits.Count -eq 0)
}

function Invoke-Package {
    Assert-File $engineSource 'engine.exe'
    Assert-File $shaderSource 'shaderpack.erf'
    Assert-File $materialsSource 'materials.json'
    Assert-File $patcherSource 'install-steam-patcher.ps1'
    Assert-File $steamLibrariesSource 'steam-libraries.ps1'
    Assert-File $launcherSource 'Patch-KOTOR.bat'
    Assert-File $licenseSource 'COPYING'
    $dlls = @(Get-ChildItem -LiteralPath $bin -File -Filter '*.dll' | Sort-Object Name)
    if ($dlls.Count -eq 0) { throw "No runtime DLLs beside engine.exe in $bin; the build output looks incomplete" }
    $streamlineDlls = @($dlls | Where-Object { $_.Name -match '^(?:sl\..*|nvngx_.*)\.dll$' })
    if ($streamlineDlls.Count -gt 0) {
        throw ("Streamline runtime DLLs must not be included in a public release: {0}" -f
            (($streamlineDlls | ForEach-Object Name) -join ', '))
    }

    if (-not (Test-NoLocalPaths $patcherSource)) {
        throw 'install-steam-patcher.ps1 still carries a developer path; a release must not'
    }
    if (-not (Test-NoLocalPaths $steamLibrariesSource)) {
        throw 'steam-libraries.ps1 still carries a developer path; a release must not'
    }
    if (-not (Test-NoLocalPaths $launcherSource)) {
        throw 'Patch-KOTOR.bat still carries a developer path; a release must not'
    }
    if (-not (Test-NoLocalPaths $materialsSource)) {
        throw 'materials.json still carries a developer path; a release must not'
    }
    # Source-location strings (__FILE__) in the binary would leak the builder's user folder.
    if ([Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($engineSource)) -match '[A-Za-z]:\\Users\\') {
        throw 'engine.exe embeds a C:\Users\ build path; a release must not'
    }
    if (-not (Select-String -LiteralPath $launcherSource -Pattern 'ExecutionPolicy Bypass' -Quiet)) {
        throw 'Patch-KOTOR.bat must invoke PowerShell with -ExecutionPolicy Bypass'
    }
    if (-not (Select-String -LiteralPath $launcherSource -Pattern '%~dp0' -Quiet)) {
        throw 'Patch-KOTOR.bat must resolve the installer from its own folder'
    }
    $versionText = Get-VersionText
    $readmeText = Get-Readme $versionText
    $thirdPartyLicenseText = Get-ThirdPartyLicenseText
    if ($readmeText -match '[A-Za-z]:\\(Users|dev|SteamLibrary)\\') { throw 'The generated README carries a developer path' }
    if ($thirdPartyLicenseText -match '[A-Za-z]:\\(Users|dev|SteamLibrary)\\') { throw 'Third-party license notices carry a developer path' }

    $payload = New-Object Collections.Generic.List[object]
    $payload.Add([pscustomobject]@{ Name = 'README.txt'; Source = $null; Text = $readmeText })
    $payload.Add([pscustomobject]@{ Name = 'LICENSE'; Source = $licenseSource; Text = $null })
    $payload.Add([pscustomobject]@{ Name = 'THIRD_PARTY_LICENSES.txt'; Source = $null; Text = $thirdPartyLicenseText })
    $payload.Add([pscustomobject]@{ Name = 'Patch-KOTOR.bat'; Source = $launcherSource; Text = $null })
    $payload.Add([pscustomobject]@{ Name = 'install-steam-patcher.ps1'; Source = $patcherSource; Text = $null })
    $payload.Add([pscustomobject]@{ Name = 'steam-libraries.ps1'; Source = $steamLibrariesSource; Text = $null })
    foreach ($dll in $dlls) { $payload.Add([pscustomobject]@{ Name = $dll.Name; Source = $dll.FullName; Text = $null }) }
    $payload.Add([pscustomobject]@{ Name = 'engine.exe'; Source = $engineSource; Text = $null })
    $payload.Add([pscustomobject]@{ Name = 'shaderpack.erf'; Source = $shaderSource; Text = $null })
    $payload.Add([pscustomobject]@{ Name = 'materials.json'; Source = $materialsSource; Text = $null })

    $bytes = ($payload | Where-Object { $_.Source } | ForEach-Object { (Get-Item -LiteralPath $_.Source).Length } |
        Measure-Object -Sum).Sum
    Write-Host ("Package: {0}" -f $zipPath)
    Write-Host ("Version: {0}; {1} file(s), {2:N1} MB" -f $versionText, ($payload.Count + 1), ($bytes / 1MB))
    Write-Host ("Build:   {0}" -f $bin)

    foreach ($item in $payload) { Write-Action "add $($item.Name)" }
    Write-Action 'write SHA256SUMS.txt'
    Write-Action 'compress to kotor-modern-patcher-win64.zip'
    if (-not $SkipVerify) {
        Write-Action 'verify: extract, hash every entry, check the launcher, run -Status and -DryRun'
    }
    if ($DryRun) {
        Write-Host ''
        Write-Host ("Dry run: {0} step(s) planned, nothing written." -f $script:actions) -ForegroundColor Yellow
        return
    }

    # --- stage ---------------------------------------------------------------
    if (Test-Path -LiteralPath $stagingDir) { Remove-Item -LiteralPath $stagingDir -Recurse -Force }
    if (Test-Path -LiteralPath $verifyDir) { Remove-Item -LiteralPath $verifyDir -Recurse -Force }
    $null = New-Item -ItemType Directory -Force -Path $OutputDir
    $root = Join-Path $stagingDir $packageName
    $null = New-Item -ItemType Directory -Force -Path $root

    $sums = New-Object Collections.Generic.List[string]
    foreach ($item in $payload) {
        $target = Join-Path $root $item.Name
        if ($item.Text) {
            $encoding = if ($item.Name -eq 'THIRD_PARTY_LICENSES.txt') { 'utf8' } else { 'ascii' }
            Set-Content -LiteralPath $target -Value $item.Text -Encoding $encoding
        } else {
            $sourceHash = Get-Sha256 $item.Source
            Copy-Item -LiteralPath $item.Source -Destination $target
            Assert-Sha256 $target $sourceHash "staged $($item.Name)"
        }
        $sums.Add(('{0}  {1}' -f (Get-Sha256 $target), $item.Name))
    }
    Set-Content -LiteralPath (Join-Path $root 'SHA256SUMS.txt') -Value $sums -Encoding ascii
    Write-Host ("staged: {0} file(s) under {1}" -f $payload.Count, $root) -ForegroundColor DarkGray

    Compress-Archive -Path $root -DestinationPath $zipPath -CompressionLevel Optimal -Force
    $zipHash = Get-Sha256 $zipPath
    Set-Content -LiteralPath $sumsPath -Value ('{0}  {1}' -f $zipHash, (Split-Path -Leaf $zipPath)) -Encoding ascii
    Write-Host ("zip:    {0}  ({1:N1} MB)" -f $zipPath, ((Get-Item -LiteralPath $zipPath).Length / 1MB))
    Write-Host ("sha256: {0}" -f $zipHash)

    # --- verify the zip exactly as the user will receive it -----------------
    if (-not $SkipVerify) {
        Write-Host 'verifying: extract, hash every entry, run the extracted patcher' -ForegroundColor DarkGray
        Expand-Archive -LiteralPath $zipPath -DestinationPath $verifyDir
        $extracted = Join-Path $verifyDir $packageName
        $manifest = Get-Content -LiteralPath (Join-Path $extracted 'SHA256SUMS.txt')
        $checked = 0
        foreach ($line in $manifest) {
            $match = [regex]::Match($line, '^(?<hash>[0-9A-Fa-f]{64})  (?<name>.+)$')
            if (-not $match.Success) { throw "Unreadable manifest line: $line" }
            Assert-Sha256 (Join-Path $extracted $match.Groups['name'].Value) $match.Groups['hash'].Value "zip entry $($match.Groups['name'].Value)"
            $checked++
        }

        $launcher = Join-Path $extracted 'Patch-KOTOR.bat'
        if (-not (Test-Path -LiteralPath $launcher)) { throw 'Patch-KOTOR.bat did not survive the zip' }
        if (-not (Test-Path -LiteralPath (Join-Path $extracted 'steam-libraries.ps1'))) {
            throw 'steam-libraries.ps1 did not survive the zip'
        }
        if (-not (Test-Path -LiteralPath (Join-Path $extracted 'materials.json'))) {
            throw 'materials.json did not survive the zip'
        }
        $launcherText = Get-Content -LiteralPath $launcher -Raw
        foreach ($needle in '%~dp0', 'install-steam-patcher.ps1', 'ExecutionPolicy Bypass') {
            if ($launcherText -notmatch [regex]::Escape($needle)) { throw "The extracted launcher lost '$needle'" }
        }

        $patcher = Join-Path $extracted 'install-steam-patcher.ps1'
        $statusArgs = @('-Status')
        $dryArgs = @('-DryRun')
        $verificationGame = $GamePath
        if (-not $verificationGame) {
            $verificationGame = Join-Path $verifyDir 'game-fixture'
            $null = New-Item -ItemType Directory -Force -Path $verificationGame
            Set-Content -LiteralPath (Join-Path $verificationGame 'chitin.key') -Value '' -Encoding ascii
            $null = New-Item -ItemType Directory -Force -Path (Join-Path $verificationGame 'streamwaves')
        }
        $statusArgs += @('-GamePath', $verificationGame)
        $dryArgs += @('-GamePath', $verificationGame)
        $statusOut = @(& powershell -NoProfile -ExecutionPolicy Bypass -File $patcher @statusArgs 2>&1)
        $statusCode = $LASTEXITCODE
        $buildLine = @($statusOut | Where-Object { $_ -match '^Build:\s+' })[-1]
        if (-not $buildLine -or $buildLine.Trim() -ne "Build:   $extracted") {
            throw "The extracted patcher did not use its own folder as its build directory ($buildLine)"
        }
        if ($statusCode -notin 0, 1) { throw "The extracted patcher -Status failed with exit code $statusCode" }
        $dryOut = @(& powershell -NoProfile -ExecutionPolicy Bypass -File $patcher @dryArgs 2>&1)
        $dryCode = $LASTEXITCODE
        if ($dryCode -notin 0, 1) { throw "The extracted patcher -DryRun failed with exit code $dryCode" }
        if ($dryCode -eq 1 -and -not (@($dryOut | Select-String 'already recorded'))) {
            throw 'The extracted patcher -DryRun refused for a reason other than an existing deploy'
        }
        Write-Host ("verified: {0} entry hashes, binaries found next to the script, -Status {1}, -DryRun {2}" -f
            $checked, $statusCode, $dryCode) -ForegroundColor Green
    }

    if (-not $KeepStaging) {
        Remove-Item -LiteralPath $stagingDir -Recurse -Force -ErrorAction SilentlyContinue
        Remove-Item -LiteralPath $verifyDir -Recurse -Force -ErrorAction SilentlyContinue
    }
    Write-Host ''
    Write-Host ("Done: {0}" -f $zipPath) -ForegroundColor Green
    Write-Host ("Sums: {0}" -f $sumsPath) -ForegroundColor DarkGray
}

function Get-VersionText {
    if ($Version) { return $Version }
    $described = & git -C $repo describe --tags --always --dirty 2>$null
    if ($LASTEXITCODE -eq 0 -and $described) { return $described.Trim() }
    return (Get-Date -Format 'yyyyMMdd')
}

function Get-Readme([string]$VersionText) {
    @"
kotor-modern-patcher - Windows x64
==================================

Project: https://github.com/dr-blitz/kotor-modern. GPL-3.0.

An unofficial, GPL-3.0 modernization patcher for Star Wars: Knights of the Old Republic and
KOTOR II: The Sith Lords. It replaces the game's 32-bit executable with a 64-bit
reimplementation of the engine, a fork of reone, so the game runs with widescreen HUD anchoring, a modern
settings panel, an outfit system, mod folders, PBR rendering by default and crash dumps.

It works on a retail Steam or GOG install. No game files are redistributed here: the patcher swaps the
executable and adds only what the new engine loads.

Contents
--------
  Patch-KOTOR.bat             double-click launcher for install, status and restore
  install-steam-patcher.ps1   installer, uninstaller and status report
  steam-libraries.ps1         Steam library discovery helper
  engine.exe                  the 64-bit engine (deployed as swkotor.exe or swkotor2.exe)
  *.dll                       the runtime libraries it loads
  shaderpack.erf              its shaders
  materials.json              per-texture PBR material overrides
  LICENSE                     GPL-3.0
  THIRD_PARTY_LICENSES.txt    notices and license texts for bundled dependencies
  SHA256SUMS.txt              hashes of everything above

Requirements
------------
  Windows 10 or 11 on x64. A retail KOTOR 1 or KOTOR 2 installed through Steam or GOG. Some free space in
  the game folder for the engine and its backup.

Install
-------
1. Close the game.
2. Double-click Patch-KOTOR.bat.
3. Choose 1 (install / patch) and press Enter twice: the first Enter picks the action, the second lets the
   launcher find the game on its own. If it finds nothing, or you keep a second copy, type the game folder
   (the one that holds chitin.key) instead.
4. Start the game from Steam or GOG as usual. Press F1 in game for the settings panel.

Use 4 in the same menu for a dry-run preview that writes nothing.

The original executable goes to _vanilla_backup\ inside the game folder, with SHA-256 hashes.
On uninstall, your current reone.cfg, mods.json and outfits.json are preserved under
%LOCALAPPDATA%\kotor-modern\<gameId>; saved data from older builds in the kotor-engine folder is reused.

A store file check (Steam "Verify integrity of game files", GOG "Verify/Repair") puts the vanilla
executable back. Use 2 in the menu to see that state and what repairs or removes the deploy.

Status and uninstall
--------------------
  Menu 2 checks the patch, menu 3 restores the vanilla game. Without the launcher:

     powershell -ExecutionPolicy Bypass -File .\install-steam-patcher.ps1 -Status
     powershell -ExecutionPolicy Bypass -File .\install-steam-patcher.ps1 -Uninstall

-Uninstall restores every backed-up file after checking its hash and removes what the patcher added.

Verify the download
-------------------
     Get-FileHash .\kotor-modern-patcher-win64.zip -Algorithm SHA256

Compare it with the .sha256 file beside the zip, and the zip's entries with SHA256SUMS.txt.

Credits
-------
  dr-blitz          the modernization fork, this patcher and the settings panel
  modawan/reone     the engine this forks, https://github.com/modawan/reone
  seedhartha/reone  the engine that came before it
  Dear ImGui, SDL3, OpenAL Soft, FFmpeg, Boost, fmt, GLM, GLAD, stb, libmad and cmudict keep their own licenses.
  See THIRD_PARTY_LICENSES.txt for the notices and license texts.
  Star Wars and Knights of the Old Republic are trademarks of their owners; no game data is included.

License: GPL-3.0, see LICENSE.
Version $VersionText, packaged $(Get-Date -Format 'yyyy-MM-dd').
"@
}

try {
    Invoke-Package
    exit 0
} catch {
    Write-Host ''
    Write-Host ("FAIL: {0}" -f $_.Exception.Message) -ForegroundColor Red
    exit 1
}

