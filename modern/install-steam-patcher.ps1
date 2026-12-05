<#
.SYNOPSIS
  Deploy the x64 engine over a Steam or GOG KOTOR 1 or KOTOR 2 install, or put the vanilla install back.

.DESCRIPTION
  Steam launches KOTOR 1 (app 32370) and KOTOR 2 (app 208580) by running swkotor.exe or swkotor2.exe from the
  installation folder, with that folder as the working directory; GOG does the same. The engine takes the game
  directory from its working directory when --game is absent, so the deployer replaces that executable with our
  engine under the same name and ships everything the engine loads next to it.

  A deploy backs the original executable and every file it replaces up into _vanilla_backup\ (SHA-256 checked),
  writes the built engine as swkotor.exe (KOTOR 2: swkotor2.exe) with its runtime DLLs and shaderpack.erf,
  writes a modern reone.cfg (borderless at the desktop resolution unless told otherwise), and records all of
  it in _vanilla_backup\deploy.json. Uninstall preserves reone.cfg, mods.json and outfits.json under
  %LOCALAPPDATA%\kotor-modern\<gameId> and the next deploy restores them. It also keeps engine.log and crashes\
  there, timestamped under logs\ and crashes\, so a later uninstall never overwrites an earlier one.
  A deploy refuses to run when the game's executable is already an x64 PE or identical to our engine but no
  deploy.json records it: backing that up would replace the only vanilla copy with the engine.

  -Uninstall restores every backed-up file after checking its hash and removes the files the deployer created.
  -Status only reads: it reports whether the engine is deployed, whether every deployed file and backup still
  matches the hash recorded at deploy time, and whether a store's file check (Steam "Verify integrity of game
  files", GOG "Verify/Repair") has put the vanilla executable back while leaving our files behind. It prints
  the exact commands to repair either way.
  -DryRun prints every action and touches nothing.

  Two things are on purpose untouched: the 32-bit mod's dinput8.dll and kotor_modern.ini (a 64-bit process
  loads the system dinput8 instead), and the game's own swkotor.ini. Clear any launch options for the game
  first if some were set; the engine parses the command line strictly and has no -windowed style flags.

  A store file check puts the vanilla executable back; deploy again after it. For KOTOR 2 the launch name is
  swkotor2.exe and the written configuration is the same as for KOTOR 1.

.PARAMETER GamePath
  The KOTOR installation folder. Without it the script searches the Steam libraries and the GOG
  registrations for the game -Game names. The folder needs chitin.key and exactly one of streamwaves (KOTOR 1)
  or streamvoice (KOTOR 2), the same split the engine makes.

.PARAMETER Game
  Which game to find on its own: k1, k2, or auto, which takes KOTOR 1 when both are installed. Ignored with
  -GamePath.

.PARAMETER WindowMode
  borderless (default), fullscreen or windowed for the written configuration.

.PARAMETER Resolution
  Render resolution as WIDTHxHEIGHT for the written configuration. Default is the desktop resolution for a
  borderless window and 1280x720 for a window.

.PARAMETER StreamlineDir
  Optional, deploy only: a folder with the NVIDIA Streamline production DLLs (an SDK root works too, its
  bin\x64 is used). sl.interposer.dll, sl.common.dll, sl.dlss.dll and nvngx_dlss.dll are copied next to the
  deployed engine for DLAA (needs an engine built with REONE_STREAMLINE_SDK) and recorded as created files, so
  -Uninstall removes them. They are never part of the release zip.

.PARAMETER Uninstall
  Restore the vanilla install from _vanilla_backup\ and remove the deployed files.

.PARAMETER Status
  Report only: is the engine deployed and intact, did a store file check overwrite the executable, are the
  backups intact, and which command repairs or removes the deploy. Exit code 0 means nothing needs doing
  (not deployed, or deployed and intact); 1 means the install needs attention. -Uninstall takes precedence if
  both are given.

.PARAMETER DryRun
  Show every file action without writing, copying or deleting anything.

.PARAMETER Force
  -Uninstall only: delete a deployed file whose hash no longer matches, and drop the backup at the end.

.PARAMETER KeepBackup
  -Uninstall only: keep _vanilla_backup\ (its deploy.json included) after restoring; another -Uninstall
  without this switch drops it.

.EXAMPLE
  .\install-steam-patcher.ps1 -DryRun

.EXAMPLE
  .\install-steam-patcher.ps1 -GamePath 'D:\GOG Games\Star Wars - Knights of the Old Republic'

.EXAMPLE
  .\install-steam-patcher.ps1 -Game k2 -Status

.EXAMPLE
  .\install-steam-patcher.ps1 -Uninstall
#>
[CmdletBinding()]
param(
    [string]$GamePath,
    [ValidateSet('auto', 'k1', 'k2')][string]$Game = 'auto',
    [ValidateSet('borderless', 'fullscreen', 'windowed')][string]$WindowMode = 'borderless',
    [string]$Resolution,
    [string]$StreamlineDir,
    [switch]$Uninstall,
    [switch]$Status,
    [switch]$DryRun,
    [switch]$Force,
    [switch]$KeepBackup
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'steam-libraries.ps1')

$repo = Split-Path -Parent $PSScriptRoot
# A release zip unpacks this script next to engine.exe; the dev tree keeps the binaries under build-x64\bin.
$bin = $null
foreach ($candidate in @($PSScriptRoot, (Join-Path $repo 'build-x64\bin'))) {
    if ((Test-Path -LiteralPath (Join-Path $candidate 'engine.exe')) -and
        (Test-Path -LiteralPath (Join-Path $candidate 'shaderpack.erf'))) { $bin = $candidate; break }
}
if (-not $bin) { $bin = Join-Path $repo 'build-x64\bin' }
$engineSource = Join-Path $bin 'engine.exe'
$shaderSource = Join-Path $bin 'shaderpack.erf'
$materialsSource = @(
    (Join-Path $bin 'materials.json'),
    (Join-Path $bin 'modern\materials.json'),
    (Join-Path $PSScriptRoot 'materials.json')
) | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | Select-Object -First 1
if (-not $materialsSource) { $materialsSource = Join-Path $PSScriptRoot 'materials.json' }
$backupDirName = '_vanilla_backup'
$manifestName = 'deploy.json'
# Files the engine writes at run time; the uninstaller removes them again.
# reone.cfg is here because the settings panel rewrites it; a backed-up original is still restored instead.
$runtimeOutputs = @('engine.log', 'imgui.ini', 'mods.json', 'outfits.json', 'crashes', 'reone.cfg')
$preservedRuntimeData = @('reone.cfg', 'mods.json', 'outfits.json')
$script:actions = 0
$script:statusCode = 0

function Write-Step([string]$Verb, [string]$Target, [string]$Note = '') {
    $script:actions++
    $lead = if ($DryRun) { '[dry] ' } else { '' }
    $suffix = if ($Note) { "  ($Note)" } else { '' }
    Write-Host ('{0}{1,-8} {2}{3}' -f $lead, $Verb, $Target, $suffix)
}

function Ensure-Dir([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path)) {
        if (-not $DryRun) { $null = New-Item -ItemType Directory -Force -Path $Path }
    }
}

function Get-Sha256([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { return $null }
    (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash
}

function Assert-Sha256([string]$Path, [string]$Expected, [string]$What) {
    $actual = Get-Sha256 $Path
    if (-not $actual) { throw "${What}: missing $Path" }
    if ($actual -ne $Expected) { throw "${What}: hash $actual does not match the recorded $Expected ($Path)" }
}

# Copies and hashes both ends: a truncated or blocked copy must not pass as a backup or a deploy.
function Copy-Verified([string]$From, [string]$To) {
    $hash = Get-Sha256 $From
    if (-not $hash) { throw "Source missing: $From" }
    Ensure-Dir (Split-Path -Parent $To)
    Copy-Item -LiteralPath $From -Destination $To -Force
    Assert-Sha256 $To $hash "copy of $From"
    $hash
}

function Save-Manifest([string]$Path, $Manifest) {
    if (-not $DryRun) {
        $Manifest | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $Path -Encoding utf8
    }
}

function Test-GameFolder([string]$Path, [string]$Which) {
    if (-not $Path) { return $false }
    if (-not (Test-Path -LiteralPath (Join-Path $Path 'chitin.key'))) { return $false }
    # The same split the engine's GameProbe makes: streamwaves is KOTOR, streamvoice is TSL.
    $waves = Test-Path -LiteralPath (Join-Path $Path 'streamwaves')
    $voice = Test-Path -LiteralPath (Join-Path $Path 'streamvoice')
    if ($Which -eq 'k1') { return ($waves -and -not $voice) }
    return ($voice -and -not $waves)
}

function Get-GogFolders {
    # GOG registers a game folder under a per-game key, and the folder name is localised, so the folder is
    # tested rather than matched by name. The usual GOG Games folders are scanned as well.
    $folders = New-Object Collections.Generic.List[string]
    foreach ($key in @('HKLM:\SOFTWARE\WOW6432Node\GOG.com\Games', 'HKLM:\SOFTWARE\GOG.com\Games',
            'HKCU:\SOFTWARE\GOG.com\Games')) {
        if (-not (Test-Path -LiteralPath $key)) { continue }
        foreach ($entry in @(Get-ChildItem -LiteralPath $key -ErrorAction SilentlyContinue)) {
            $value = Get-ItemProperty -LiteralPath $entry.PSPath -Name 'path' -ErrorAction SilentlyContinue
            if ($value -and $value.path -and (Test-Path -LiteralPath $value.path)) {
                $path = $value.path.TrimEnd('\')
                if (-not $folders.Contains($path)) { $folders.Add($path) }
            }
        }
    }
    foreach ($drive in @(Get-PSDrive -PSProvider FileSystem -ErrorAction SilentlyContinue)) {
        $root = Join-Path $drive.Root 'GOG Games'
        if (-not (Test-Path -LiteralPath $root)) { continue }
        foreach ($child in @(Get-ChildItem -LiteralPath $root -Directory -ErrorAction SilentlyContinue)) {
            if (-not $folders.Contains($child.FullName)) { $folders.Add($child.FullName) }
        }
    }
    $folders
}

function Get-GameCandidates([string[]]$Ids) {
    # Every install the script can find on its own: Steam libraries first, then GOG registrations.
    $found = New-Object Collections.Generic.List[object]
    $add = {
        param($path, $id, $store)
        if (-not (Test-GameFolder $path $id)) { return }
        $path = $path.TrimEnd('\')
        if ($found | Where-Object { $_.Path -eq $path }) { return }
        $found.Add([pscustomobject]@{ Path = $path; Id = $id; Store = $store })
    }
    foreach ($root in @(Get-SteamRoots)) {
        foreach ($id in $Ids) {
            $leaf = if ($id -eq 'k1') { 'swkotor' } else { 'swkotor2' }
            & $add (Join-Path $root "steamapps\common\$leaf") $id 'steam'
        }
    }
    foreach ($folder in @(Get-GogFolders)) {
        foreach ($id in $Ids) { & $add $folder $id 'gog' }
    }
    $found
}

function Get-DesktopResolution {
    $video = Get-CimInstance Win32_VideoController -ErrorAction SilentlyContinue |
        Where-Object { $_.CurrentHorizontalResolution -and $_.CurrentVerticalResolution } |
        Select-Object -First 1
    if ($video) { return "$($video.CurrentHorizontalResolution)x$($video.CurrentVerticalResolution)" }

    try {
        if (-not ('KotorModernDpi' -as [type])) {
            Add-Type -TypeDefinition @'
using System.Runtime.InteropServices;
public static class KotorModernDpi {
    [DllImport("user32.dll")]
    public static extern bool SetProcessDPIAware();
}
'@
        }
        [void][KotorModernDpi]::SetProcessDPIAware()
        Add-Type -AssemblyName System.Windows.Forms -ErrorAction Stop
        $bounds = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
        if ($bounds.Width -gt 0 -and $bounds.Height -gt 0) { return "$($bounds.Width)x$($bounds.Height)" }
    } catch {
        Write-Warning ("Could not query desktop resolution: {0}" -f $_.Exception.Message)
    }
    Write-Warning 'Falling back to 1920x1080 for the borderless resolution.'
    return '1920x1080'
}

function Get-DeployResolution {
    if ($Resolution) {
        $match = [regex]::Match($Resolution, '^(?<width>\d{3,5})x(?<height>\d{3,5})$')
        if (-not $match.Success) { throw "-Resolution must be WIDTHxHEIGHT, e.g. 2560x1440, not $Resolution" }
        return @([int]$match.Groups['width'].Value, [int]$match.Groups['height'].Value)
    }
    # A borderless window is the desktop, so its render size is the desktop's. A window on a desktop-sized
    # surface would hang off the screen edges, so windowed falls back to 720p instead.
    if ($WindowMode -eq 'windowed') { return @(1280, 720) }
    $desktop = (Get-DesktopResolution).Split('x')
    return @([int]$desktop[0], [int]$desktop[1])
}

# A 32-bit engine would start under Steam or GOG and then fail to load its 64-bit dependencies.
function Assert-X64([string]$Path) {
    $bytes = [IO.File]::ReadAllBytes($Path)
    if ($bytes.Length -lt 0x40) { throw "Not a PE file: $Path" }
    $peOffset = [BitConverter]::ToInt32($bytes, 0x3C)
    if (($peOffset + 6) -ge $bytes.Length) { throw "Not a PE file: $Path" }
    if ([BitConverter]::ToUInt32($bytes, $peOffset) -ne 0x00004550) { throw "Not a PE file: $Path" }
    $machine = [BitConverter]::ToUInt16($bytes, $peOffset + 4)
    if ($machine -ne 0x8664) { throw ('Not an x64 executable (PE machine 0x{0:X4}): {1}' -f $machine, $Path) }
}

# True for an executable that is already x64 or byte-identical to our engine.
function Test-LooksDeployed([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { return $false }
    if ((Get-Sha256 $Path) -eq (Get-Sha256 $engineSource)) { return $true }
    try { Assert-X64 $Path; return $true } catch { return $false }
}

function Assert-NotRunning([string]$Folder) {
    $prefix = [IO.Path]::GetFullPath($Folder).TrimEnd('\') + '\'
    $busy = Get-Process -ErrorAction SilentlyContinue | Where-Object {
        try {
            $_.Path -and [IO.Path]::GetFullPath($_.Path).StartsWith($prefix, [StringComparison]::OrdinalIgnoreCase)
        } catch { $false }
    }
    if ($busy) { throw ('Close the game first: ' + (($busy | ForEach-Object { $_.ProcessName }) -join ', ')) }
}

function Resolve-GameFolder {
    if ($GamePath) {
        $path = [IO.Path]::GetFullPath($GamePath)
        if (-not (Test-Path -LiteralPath $path -PathType Container)) { throw "Game folder not found: $path" }
        $id = if (Test-GameFolder $path 'k1') { 'k1' } elseif (Test-GameFolder $path 'k2') { 'k2' } else { $null }
        if (-not $id) {
            throw "$path is not a KOTOR install: it needs chitin.key and exactly one of streamwaves (KOTOR 1) or streamvoice (KOTOR 2)"
        }
        return [pscustomobject]@{ Path = $path.TrimEnd('\'); Id = $id; Store = 'GamePath' }
    }
    $wanted = switch ($Game) { 'k1' { @('k1') } 'k2' { @('k2') } default { @('k1', 'k2') } }
    $found = @(Get-GameCandidates $wanted)
    if ($found.Count -eq 0) {
        $what = if ($Game -eq 'auto') { 'KOTOR 1 or KOTOR 2' } else { $Game.ToUpperInvariant() }
        throw "No Steam or GOG $what install found. Pass -GamePath '<folder holding chitin.key>'."
    }
    $pick = $found[0]
    foreach ($other in $found) { if ($other.Id -eq 'k1') { $pick = $other; break } }
    if ($found.Count -gt 1) {
        Write-Host ("Note: {0} installs found; using {1}. Pass -GamePath to pick another." -f
            $found.Count, $pick.Path) -ForegroundColor DarkGray
    }
    return $pick
}

function Invoke-Deploy {
    $game = Resolve-GameFolder
    $root = $game.Path
    $exeName = if ($game.Id -eq 'k1') { 'swkotor.exe' } else { 'swkotor2.exe' }
    $backupDir = Join-Path $root $backupDirName
    $backupFiles = Join-Path $backupDir 'files'
    $manifestPath = Join-Path $backupDir $manifestName

    Write-Host ("Game:    {0} ({1})" -f $game.Id.ToUpperInvariant(), $root)
    Write-Host ("Source:  {0}" -f $game.Store)
    Write-Host ("Build:   {0}" -f $bin)
    Write-Host ("Backup:  {0}" -f $backupDir)

    if (Test-Path -LiteralPath $manifestPath) {
        throw "A deploy is already recorded in $manifestPath. Run with -Uninstall first (it restores the vanilla executable), then deploy again; -Status says what is out of place."
    }
    Assert-NotRunning $root
    if (-not (Test-Path -LiteralPath $engineSource)) { throw "engine.exe is not built: $engineSource (run modern\build-x64.ps1)" }
    if (-not (Test-Path -LiteralPath $shaderSource)) { throw "shaderpack.erf is not built: $shaderSource (run modern\build-x64.ps1)" }
    if (-not (Test-Path -LiteralPath $materialsSource)) { throw "materials.json is not found: $materialsSource" }
    Assert-X64 $engineSource
    # No deploy.json yet the executable is already ours: a backup would overwrite the only vanilla copy.
    if (Test-LooksDeployed (Join-Path $root $exeName)) {
        throw "$exeName in $root is already an x64 engine, but no deploy is recorded ($manifestPath). Backing it up would lose the vanilla executable. Restore the vanilla file first (Steam: Verify integrity of game files; GOG: Verify/Repair), then deploy again."
    }
    $dlls = @(Get-ChildItem -LiteralPath $bin -File -Filter '*.dll' | Sort-Object Name)
    if ($dlls.Count -eq 0) { throw "No runtime DLLs beside engine.exe in $bin; the build output looks incomplete" }

    $resolution = Get-DeployResolution
    $configName = 'reone.cfg'
    $configTarget = Join-Path $root $configName
    $configText = Get-ModernConfig $resolution[0] $resolution[1]
    $configExisted = Test-Path -LiteralPath $configTarget

    # The engine, renamed so the store entry starts it, then every DLL it loads, then the shader pack.
    $ship = @([pscustomobject]@{ Name = $exeName; Source = $engineSource; Note = 'engine, renamed for the store launch' })
    foreach ($dll in $dlls) { $ship += [pscustomobject]@{ Name = $dll.Name; Source = $dll.FullName; Note = '' } }
    $ship += [pscustomobject]@{ Name = 'shaderpack.erf'; Source = $shaderSource; Note = '' }
    $ship += [pscustomobject]@{ Name = 'materials.json'; Source = $materialsSource; Note = '' }
    if ($StreamlineDir) {
        $slDir = if (Test-Path -LiteralPath (Join-Path $StreamlineDir 'bin\x64\sl.interposer.dll')) { Join-Path $StreamlineDir 'bin\x64' } else { $StreamlineDir }
        foreach ($name in @('sl.interposer.dll', 'sl.common.dll', 'sl.dlss.dll', 'nvngx_dlss.dll')) {
            $source = Join-Path $slDir $name
            if (-not (Test-Path -LiteralPath $source)) { throw "Streamline DLL missing: $source" }
            $ship += [pscustomobject]@{ Name = $name; Source = $source; Note = 'NVIDIA Streamline runtime for DLAA' }
        }
    }

    $replaced = New-Object Collections.Generic.List[object]
    $created = New-Object Collections.Generic.List[object]

    # --- backup phase: everything that already exists, before anything is overwritten
    Ensure-Dir $backupFiles
    foreach ($item in $ship) {
        $target = Join-Path $root $item.Name
        if (-not (Test-Path -LiteralPath $target)) {
            $created.Add([pscustomobject]@{ Path = $item.Name; DeployedSha256 = $null })
            continue
        }
        Write-Step 'Backup' $item.Name "to $backupDirName\files\$($item.Name)"
        $originalHash = if ($DryRun) { $null } else { Copy-Verified $target (Join-Path $backupFiles $item.Name) }
        $replaced.Add([pscustomobject]@{ Path = $item.Name; Backup = "files/$($item.Name)"; OriginalSha256 = $originalHash; DeployedSha256 = $null })
    }
    if ($configExisted) {
        Write-Step 'Backup' $configName "to $backupDirName\files\$configName"
        $originalHash = if ($DryRun) { $null } else { Copy-Verified $configTarget (Join-Path $backupFiles $configName) }
        $replaced.Add([pscustomobject]@{ Path = $configName; Backup = "files/$configName"; OriginalSha256 = $originalHash; DeployedSha256 = $null })
    } else {
        $created.Add([pscustomobject]@{ Path = $configName; DeployedSha256 = $null })
    }

    # The manifest goes down before the first overwrite, so a half-finished deploy can still be undone.
    $manifest = [ordered]@{
        game         = $root
        gameId       = $game.Id
        store        = $game.Store
        deployedAt   = (Get-Date).ToUniversalTime().ToString('o')
        backupDir    = $backupDirName
        note         = 'Written by modern/install-steam-patcher.ps1; -Uninstall restores files\ and deletes the created ones'
        files        = $replaced
        created      = $created
        runtimeOutputs = @($runtimeOutputs)
    }
    Write-Step 'Write' "$backupDirName\$manifestName"
    Save-Manifest $manifestPath $manifest

    # --- deploy phase: copy, hash both ends, and record the written hash
    foreach ($item in $ship) {
        Write-Step 'Deploy' $item.Name $item.Note
        if ($DryRun) { continue }
        $hash = Copy-Verified $item.Source (Join-Path $root $item.Name)
        $entry = @($replaced | Where-Object { $_.Path -eq $item.Name }) + @($created | Where-Object { $_.Path -eq $item.Name })
        foreach ($found in $entry) { $found.DeployedSha256 = $hash }
        Save-Manifest $manifestPath $manifest
    }
    foreach ($name in @('mods.json', 'outfits.json')) {
        $savedData = Get-SavedDataSource $game.Id $name
        if (-not (Test-Path -LiteralPath $savedData -PathType Leaf)) { continue }
        Write-Step 'Write' $name "your saved data from $savedData"
        if (-not $DryRun) { $null = Copy-Verified $savedData (Join-Path $root $name) }
    }
    # Settings saved in game survive a redeploy, unless the window was asked for on this command line.
    $savedConfig = Get-SavedDataSource $game.Id 'reone.cfg'
    $useSaved = (Test-Path -LiteralPath $savedConfig) -and -not ($PSBoundParameters.ContainsKey('WindowMode') -or $PSBoundParameters.ContainsKey('Resolution'))
    if ($useSaved) {
        Write-Step 'Write' $configName "your saved settings from $savedConfig"
    } else {
        Write-Step 'Write' $configName "window mode $WindowMode, $($resolution[0])x$($resolution[1])"
    }
    if (-not $DryRun) {
        if ($useSaved) {
            $null = Copy-Verified $savedConfig $configTarget
        } else {
            Set-Content -LiteralPath $configTarget -Value $configText -Encoding ascii
        }
        $hash = Get-Sha256 $configTarget
        if (-not $hash) { throw "The configuration was not written: $configTarget" }
        foreach ($found in @($replaced | Where-Object { $_.Path -eq $configName }) + @($created | Where-Object { $_.Path -eq $configName })) {
            $found.DeployedSha256 = $hash
        }
        Save-Manifest $manifestPath $manifest
    }

    Write-Host ''
    Write-Host ("Launch $($game.Id.ToUpperInvariant()) from your store as usual; $exeName is now the engine.") -ForegroundColor Cyan
    Write-Host 'A store file check puts the vanilla executable back; deploy again after it.' -ForegroundColor DarkGray
}

function Invoke-Status {
    $game = Resolve-GameFolder
    $root = $game.Path
    $backupDir = Join-Path $root $backupDirName
    $manifestPath = Join-Path $backupDir $manifestName
    $self = $PSCommandPath

    Write-Host ("Game:    {0} ({1})" -f $game.Id.ToUpperInvariant(), $root)
    Write-Host ("Source:  {0}" -f $game.Store)
    Write-Host ("Build:   {0}" -f $bin)

    if (-not (Test-Path -LiteralPath $manifestPath)) {
        $stray = @(Get-ChildItem -LiteralPath $root -File -ErrorAction SilentlyContinue |
            Where-Object { ($runtimeOutputs -contains $_.Name) -or $_.Name -eq 'shaderpack.erf' -or $_.Name -eq 'materials.json' })
        Write-Host ''
        Write-Host 'Verdict: NOT DEPLOYED - no deploy.json in _vanilla_backup\; this script has nothing out.' -ForegroundColor Green
        if ($stray.Count -gt 0) {
            Write-Host ("Note:    {0} engine file(s) sit in the folder anyway ({1}); a manual copy or an older run left them." -f
                $stray.Count, (($stray | ForEach-Object { $_.Name }) -join ', '))
            Write-Host 'Deploy:'
            Write-Host ("  & '{0}' -GamePath '{1}'" -f $self, $root)
        }
        return 0
    }

    $manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
    $exeName = if ($manifest.gameId -eq 'k2') { 'swkotor2.exe' } else { 'swkotor.exe' }
    Write-Host ("Deploy:  {0} ({1})" -f $manifest.deployedAt, $manifest.gameId.ToUpperInvariant())

    $replaced = @($manifest.files)
    $created = @($manifest.created)
    $missing = New-Object Collections.Generic.List[string]
    $altered = New-Object Collections.Generic.List[string]
    $problems = New-Object Collections.Generic.List[string]
    $backupsDamaged = $false

    foreach ($entry in $replaced) {
        $backup = Join-Path $backupDir ($entry.Backup -replace '/', '\')
        if (-not (Test-Path -LiteralPath $backup)) {
            $problems.Add("backup missing: $($entry.Backup)")
            $backupsDamaged = $true
            continue
        }
        if ((Get-Sha256 $backup) -ne $entry.OriginalSha256) {
            $problems.Add("backup altered: $($entry.Backup)")
            $backupsDamaged = $true
        }
    }
    foreach ($entry in $created) {
        # The engine rewrites its own outputs (reone.cfg holds the player's saved settings): not damage.
        if ($runtimeOutputs -contains $entry.Path) { continue }
        $target = Join-Path $root $entry.Path
        if (-not (Test-Path -LiteralPath $target)) { $missing.Add($entry.Path); continue }
        if ((Get-Sha256 $target) -ne $entry.DeployedSha256) { $altered.Add($entry.Path) }
    }

    $exeEntry = $replaced | Where-Object { $_.Path -eq $exeName } | Select-Object -First 1
    $exeHash = Get-Sha256 (Join-Path $root $exeName)
    $exeDeployed = [bool]($exeHash -and $exeEntry -and $exeEntry.DeployedSha256 -and $exeHash -eq $exeEntry.DeployedSha256)
    $exeVanilla = [bool]($exeHash -and $exeEntry -and $exeEntry.OriginalSha256 -and $exeHash -eq $exeEntry.OriginalSha256)
    $leftovers = @($created | Where-Object { Test-Path -LiteralPath (Join-Path $root $_.Path) })

    $deployCommand = "& '{0}' -GamePath '{1}'" -f $self, $root
    $uninstallCommand = "& '{0}' -GamePath '{1}' -Uninstall" -f $self, $root
    $redeployCommand = "& '{0}' -GamePath '{1}' -Uninstall; & '{0}' -GamePath '{1}'" -f $self, $root
    $status = 0

    Write-Host ''
    if ($exeVanilla) {
        $status = 1
        Write-Host 'Verdict: STEAM/GOG VERIFY OVERWROTE THE EXECUTABLE - the vanilla exe is back, so the engine is off,' -ForegroundColor Yellow
        Write-Host ("         while {0} file(s) the deploy created are still here." -f $leftovers.Count)
        Write-Host 'Put the engine back (the uninstall restores the vanilla files, the deploy re-applies it):'
        Write-Host ("  {0}" -f $redeployCommand)
        Write-Host 'or take the whole deploy out:'
        Write-Host ("  {0}" -f $uninstallCommand)
    } elseif ($exeDeployed -and $missing.Count -eq 0 -and $altered.Count -eq 0 -and $problems.Count -eq 0) {
        Write-Host ("Verdict: DEPLOYED - {0} replaced and {1} created file(s) match their recorded SHA-256; backups intact." -f
            $replaced.Count, $created.Count) -ForegroundColor Green
        Write-Host ("         {0} is the 64-bit engine; nothing needs doing." -f $exeName)
        Write-Host 'Remove the deploy:'
        Write-Host ("  {0}" -f $uninstallCommand)
    } else {
        $status = 1
        if (-not $exeHash) {
            Write-Host "Verdict: PARTLY DEPLOYED - $exeName is missing." -ForegroundColor Yellow
        } elseif (-not $exeDeployed -and -not $exeVanilla) {
            Write-Host "Verdict: PARTLY DEPLOYED - $exeName is neither the deployed engine nor the backed-up vanilla file." -ForegroundColor Yellow
        } else {
            Write-Host 'Verdict: PARTLY DEPLOYED - files no longer match what was written.' -ForegroundColor Yellow
        }
        foreach ($name in $missing) { Write-Host ("         missing: {0}" -f $name) }
        foreach ($name in $altered) { Write-Host ("         altered: {0}" -f $name) }
        foreach ($problem in $problems) { Write-Host ("         {0}" -f $problem) }
        Write-Host 'Repair:'
        Write-Host ("  {0}" -f $redeployCommand)
        Write-Host 'or clean up:'
        Write-Host ("  {0}" -f $uninstallCommand)
        if ($backupsDamaged) { Write-Host '         A damaged backup cannot be restored from here; a store file check plus the deploy above is the safe route.' }
    }

    $outputs = @($runtimeOutputs | Where-Object { Test-Path -LiteralPath (Join-Path $root $_) })
    if ($outputs.Count -gt 0) { Write-Host ("Info:    engine output present: {0}" -f ($outputs -join ', ')) }

    return $status
}

function Find-Deployment {
    $candidates = New-Object Collections.Generic.List[string]
    if ($GamePath) {
        $candidates.Add([IO.Path]::GetFullPath($GamePath))
    } else {
        foreach ($candidate in @(Get-GameCandidates @('k1', 'k2'))) { $candidates.Add($candidate.Path) }
    }
    foreach ($path in $candidates) {
        $manifest = Join-Path $path "$backupDirName\$manifestName"
        if (Test-Path -LiteralPath $manifest) { return [pscustomobject]@{ Game = $path; Manifest = $manifest } }
    }
    return $null
}

function Get-SavedDataPath([string]$Id, [string]$Name) {
    Join-Path $env:LOCALAPPDATA "kotor-modern\$Id\$Name"
}

function Get-SavedDataSource([string]$Id, [string]$Name) {
    $saved = Get-SavedDataPath $Id $Name
    if (Test-Path -LiteralPath $saved -PathType Leaf) { return $saved }
    # Preserve user data saved by older builds before the folder was renamed.
    $legacy = Join-Path $env:LOCALAPPDATA "kotor-engine\$Id\$Name"
    if (Test-Path -LiteralPath $legacy -PathType Leaf) { return $legacy }
    return $saved
}

# shortcut: the stamp has millisecond resolution, two uninstalls in the same millisecond would merge.
function Save-EngineOutput([string]$Id, [string]$Name, [string]$Source) {
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmssfff'
    $base = Join-Path $env:LOCALAPPDATA "kotor-modern\$Id"
    $files = if (Test-Path -LiteralPath $Source -PathType Container) { @(Get-ChildItem -LiteralPath $Source -File -Recurse) } else { @(Get-Item -LiteralPath $Source) }
    foreach ($file in $files) {
        $dest = if ($Name -eq 'crashes') {
            Join-Path $base ("crashes\$stamp\" + $file.FullName.Substring($Source.Length).TrimStart('\'))
        } else { Join-Path $base "logs\engine-$stamp.log" }
        Write-Step 'Keep' $Name "to $dest"
        if (-not $DryRun) { $null = Copy-Verified $file.FullName $dest }
    }
}

function Invoke-Uninstall {
    $deployment = Find-Deployment
    if (-not $deployment) {
        throw "No deploy is recorded (no $backupDirName\$manifestName found). Pass -GamePath '<folder>'."
    }
    $root = $deployment.Game.TrimEnd('\')
    $backupDir = Join-Path $root $backupDirName
    $manifestPath = $deployment.Manifest
    $manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json

    Write-Host ("Game:    {0}" -f $root)
    if ($manifest.store) { Write-Host ("Source:  {0}" -f $manifest.store) }
    Write-Host ("Deploy:  {0}" -f $manifest.deployedAt)
    Assert-NotRunning $root

    $restored = @($manifest.files | ForEach-Object { $_.Path })
    $kept = 0

    foreach ($name in $preservedRuntimeData) {
        $target = Join-Path $root $name
        if (Test-Path -LiteralPath $target -PathType Container) {
            throw "Cannot preserve runtime data because $target is a directory."
        }
        if (-not (Test-Path -LiteralPath $target -PathType Leaf)) { continue }
        $entry = @($manifest.files) + @($manifest.created) |
            Where-Object { $_.Path -eq $name } | Select-Object -First 1
        $currentHash = Get-Sha256 $target
        if ($name -eq 'reone.cfg' -and $entry -and $entry.DeployedSha256 -and
            $currentHash -eq $entry.DeployedSha256) { continue }
        $savedPath = Get-SavedDataPath $manifest.gameId $name
        Write-Step 'Keep' $name "current data to $savedPath"
        if (-not $DryRun) { $null = Copy-Verified $target $savedPath }
    }

    # --- restore every replaced file from its verified backup
    foreach ($entry in @($manifest.files)) {
        $target = Join-Path $root $entry.Path
        $relative = $entry.Backup -replace '/', '\'
        $backup = Join-Path $backupDir $relative
        if (-not $DryRun) { Assert-Sha256 $backup $entry.OriginalSha256 "backup of $($entry.Path)" }
        $current = Get-Sha256 $target
        if ($current -and $entry.DeployedSha256 -and $current -ne $entry.DeployedSha256) {
            $note = if ($preservedRuntimeData -contains $entry.Path) {
                'current settings were saved under LOCALAPPDATA; the original is restored here'
            } else {
                'the original backup is restored here'
            }
            Write-Warning "$($entry.Path) changed since the deploy; $note"
        }
        Write-Step 'Restore' $entry.Path "from $backupDirName\$relative"
        if (-not $DryRun) { $null = Copy-Verified $backup $target }
    }

    # --- delete what the deployer created, unless the file has changed under it
    foreach ($entry in @($manifest.created)) {
        if ($runtimeOutputs -contains $entry.Path) { continue }
        $target = Join-Path $root $entry.Path
        if (-not (Test-Path -LiteralPath $target)) { Write-Step 'Gone' $entry.Path 'already absent'; continue }
        $current = Get-Sha256 $target
        if ($current -and $entry.DeployedSha256 -and $current -ne $entry.DeployedSha256 -and -not $Force) {
            Write-Warning "$($entry.Path) changed since the deploy; kept (use -Force to delete)"
            $kept++
            continue
        }
        Write-Step 'Delete' $entry.Path
        if (-not $DryRun) { Remove-Item -LiteralPath $target -Force }
    }

    # --- engine output: logs, panel layout, crash dumps (a file the user brought along stays)
    foreach ($name in @($manifest.runtimeOutputs)) {
        if ($restored -contains $name) { continue }
        $target = Join-Path $root $name
        if (-not (Test-Path -LiteralPath $target)) { continue }
        if ($name -eq 'engine.log' -or $name -eq 'crashes') { Save-EngineOutput $manifest.gameId $name $target }
        Write-Step 'Delete' $name 'engine output'
        if (-not $DryRun) { Remove-Item -LiteralPath $target -Force -Recurse }
    }

    if ($KeepBackup) {
        # The manifest stays too, so a further -Uninstall without -KeepBackup can still drop the backup.
        Write-Host ("Kept {0} with its {1}; another -Uninstall without -KeepBackup drops it." -f $backupDir, $manifestName) -ForegroundColor DarkGray
    } else {
        Write-Step 'Delete' "$backupDirName\$manifestName"
        if (-not $DryRun) { Remove-Item -LiteralPath $manifestPath -Force }
        Write-Step 'Delete' "$backupDirName\" 'the backup itself'
        if (-not $DryRun) { Remove-Item -LiteralPath $backupDir -Force -Recurse }
    }

    if ($kept -gt 0) {
        Write-Host ''
        Write-Host ("{0} deployed file(s) differ from what was written and were kept; a store file check also restores them." -f $kept) -ForegroundColor Yellow
    }
    Write-Host ''
    Write-Host 'The install is vanilla again; launch it from your store as usual.' -ForegroundColor Cyan
}

function Get-ModernConfig([int]$Width, [int]$Height) {
    # The showcase look (the benchmark suite's showcase profile) and the other modern defaults the engine would not
    # take anyway are named here; everything else stays at its default until the settings panel (F1) writes it. The file is ASCII so the parser never meets a BOM.
    $mode = @{ windowed = 0; borderless = 1; fullscreen = 2 }[$WindowMode]
    @(
        '# kotor-modern configuration, written by modern/install-steam-patcher.ps1'
        '# The engine reads reone.cfg from its working directory, which the store sets to this folder.'
        "width=$Width"
        "height=$Height"
        "windowmode=$mode"
        'vsync=1'
        'maxfps=0'
        'pbr=1'
        'lighting=1'
        'ssao=1'
        'fxaa=1'
        'sharpen=1'
        'bloom=1'
        'exposure=0.2'
        'shadowres=2'
        'shadowsoftness=1.5'
        'ssgi=1.5'
        'contactshadows=1'
        'materialdetail=1.3'
        'parallax=1'
        'subsurface=0.8'
        'saberlight=1.25'
        'watermark=0'
        'guiscale=1'
        'guiaspect=fit'
        'guianchor=center'
        'hudsafe=0'
        'modernui=1'
    ) -join "`r`n"
}

try {
    if ($Uninstall -and $Status) { Write-Warning '-Uninstall takes precedence over -Status' }
    if ($Uninstall) {
        Invoke-Uninstall
    } elseif ($Status) {
        $script:statusCode = Invoke-Status
    } else {
        Invoke-Deploy
    }
    Write-Host ''
    if ($Status -and -not $Uninstall) {
        Write-Host ('Status is read-only; nothing was written. Exit code {0}.' -f $script:statusCode) -ForegroundColor DarkGray
        exit $script:statusCode
    }
    if ($DryRun) {
        Write-Host ("Dry run: {0} action(s) planned, nothing written." -f $script:actions) -ForegroundColor Yellow
    } else {
        Write-Host ("Done: {0} file action(s)." -f $script:actions) -ForegroundColor Green
    }
    exit 0
} catch {
    Write-Host ''
    Write-Host ("FAIL: {0}" -f $_.Exception.Message) -ForegroundColor Red
    exit 1
}

