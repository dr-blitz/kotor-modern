<#
.SYNOPSIS
  Headless live mod smoke test against a read-only retail KOTOR 1 install.

.DESCRIPTION
  Creates temporary loose mods and a mods.json outside the game directory, runs
  engine.exe in headless mode with --modsdir / --modsfile / --commands-file,
  and verifies load order, cross-subfolder collisions, deterministic intra-mod
  tie-breaking, resource provenance (whichres / explain / mods explain), and
  materials.json overlay counts without modifying the game folder.

.PARAMETER GamePath
  Path to a KOTOR 1 install. Auto-discovered via steam-libraries.ps1 if omitted.

.PARAMETER EnginePath
  Path to engine.exe. Defaults to build-x64\bin\engine.exe.

.PARAMETER KeepTemp
  Preserve the temporary scratch directory after the run for inspection.
#>
[CmdletBinding()]
param(
    [string]$GamePath,
    [string]$EnginePath,
    [switch]$KeepTemp
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'steam-libraries.ps1')

$repo = Split-Path -Parent $PSScriptRoot
if (-not $EnginePath) { $EnginePath = Join-Path $repo 'build-x64\bin\engine.exe' }
$EnginePath = [IO.Path]::GetFullPath($EnginePath)
$binDir = Split-Path -Parent $EnginePath
$shaderPack = Join-Path $binDir 'shaderpack.erf'
$baseMaterialsPath = Join-Path $repo 'modern\materials.json'

if (-not (Test-Path -LiteralPath $EnginePath -PathType Leaf)) {
    throw "engine.exe not found: $EnginePath"
}
if (-not (Test-Path -LiteralPath $shaderPack -PathType Leaf)) {
    throw "shaderpack.erf not found beside engine.exe: $shaderPack"
}

function Test-K1Folder([string]$Path) {
    if (-not $Path) { return $false }
    return (Test-Path -LiteralPath (Join-Path $Path 'chitin.key') -PathType Leaf) -and
           (Test-Path -LiteralPath (Join-Path $Path 'streamwaves') -PathType Container) -and
           -not (Test-Path -LiteralPath (Join-Path $Path 'streamvoice') -PathType Container)
}

function Find-KotorInstall([string]$ExplicitPath) {
    if ($ExplicitPath) {
        $resolved = [IO.Path]::GetFullPath($ExplicitPath).TrimEnd('\')
        if (-not (Test-K1Folder $resolved)) {
            throw "Not a valid KOTOR 1 install (needs chitin.key and streamwaves): $resolved"
        }
        return $resolved
    }
    foreach ($root in @(Get-SteamRoots)) {
        $candidate = Join-Path $root 'steamapps\common\swkotor'
        if (Test-K1Folder $candidate) {
            return $candidate
        }
    }
    throw 'Could not auto-discover a KOTOR 1 Steam install; pass -GamePath.'
}

function Write-Utf8File([string]$Path, [string]$Text) {
    $parent = Split-Path -Parent $Path
    if ($parent) { $null = New-Item -ItemType Directory -Force -Path $parent }
    [IO.File]::WriteAllText($Path, $Text, (New-Object Text.UTF8Encoding $false))
}

$gameDir = Find-KotorInstall $GamePath
$baseMaterialCount = 41
if (Test-Path -LiteralPath $baseMaterialsPath -PathType Leaf) {
    $baseJson = Get-Content -LiteralPath $baseMaterialsPath -Raw | ConvertFrom-Json
    if ($baseJson.materials) {
        $baseMaterialCount = @($baseJson.materials.PSObject.Properties).Count
    }
}

$work = Join-Path ([IO.Path]::GetTempPath()) ('kotor mods smoke-' + [guid]::NewGuid().ToString('N'))
$runDir = Join-Path $work 'run'
$modsDir = Join-Path $work 'mods'
$modsFile = Join-Path $work 'mods.json'
$cmdsFile = Join-Path $work 'commands.cmds'
$failures = New-Object Collections.Generic.List[string]

function Assert-Condition([bool]$Condition, [string]$Message) {
    if ($Condition) {
        Write-Host "  ok   $Message"
    } else {
        Write-Host "  FAIL $Message" -ForegroundColor Red
        $failures.Add($Message)
    }
}

try {
    $null = New-Item -ItemType Directory -Force -Path $runDir, $modsDir
    Copy-Item -LiteralPath $shaderPack -Destination (Join-Path $runDir 'shaderpack.erf') -Force

    # 1. mod_high (highest priority): appearance.2da in sub_a/, intra-mod duplicate in a/ vs z/, and materials.json.
    $highDir = Join-Path $modsDir 'mod_high'
    Write-Utf8File (Join-Path $highDir 'sub_a\appearance.2da') "2DA V2.b`n"
    Write-Utf8File (Join-Path $highDir 'a\dup_test.2da') "2DA V2.b`n"
    Write-Utf8File (Join-Path $highDir 'z\dup_test.2da') "2DA V2.b`n"
    Write-Utf8File (Join-Path $highDir 'materials.json') '{"materials":{"smoke_test_mat":{"roughness":0.42,"metallic":0.75}}}'

    # 2. mod_low (lowest priority): appearance.2da in alt_folder/ (cross-subfolder collision) + fallback_only.2da.
    $lowDir = Join-Path $modsDir 'mod_low'
    Write-Utf8File (Join-Path $lowDir 'alt_folder\appearance.2da') "2DA V2.b`n"
    Write-Utf8File (Join-Path $lowDir 'fallback_only.2da') "2DA V2.b`n"

    # 3. mod_broken (middle priority in mods.json, folder intentionally omitted on disk).
    $modsConfig = [ordered]@{
        mods = @(
            [ordered]@{ name = 'mod_high'; enabled = $true; priority = 2 },
            [ordered]@{ name = 'mod_broken'; enabled = $true; priority = 1 },
            [ordered]@{ name = 'mod_low'; enabled = $true; priority = 0 }
        )
    }
    Write-Utf8File $modsFile ($modsConfig | ConvertTo-Json -Depth 4)

    $commands = @(
        'mods list'
        'whichres appearance.2da'
        'mods explain dup_test.2da'
        'explain fallback_only.2da'
        'quit'
    ) -join "`n"
    Write-Utf8File $cmdsFile ($commands + "`n")

    $engArgs = @(
        '--game', $gameDir,
        '--headless', '1',
        '--logsev', 'info',
        '--modsdir', $modsDir,
        '--modsfile', $modsFile,
        '--commands-file', $cmdsFile
    )
    $quotedArgs = @($engArgs | ForEach-Object {
        if ($_ -match '[\s"]') {
            '"' + (($_ -replace '(\\*)"', '$1$1\"') -replace '(\\+)$', '$1$1') + '"'
        } else {
            $_
        }
    })
    Write-Host "Running: $EnginePath $($quotedArgs -join ' ')"
    $stdoutPath = Join-Path $runDir 'stdout.txt'
    $stderrPath = Join-Path $runDir 'stderr.txt'
    $proc = Start-Process -FilePath $EnginePath -ArgumentList $quotedArgs -WorkingDirectory $runDir -PassThru `
        -RedirectStandardOutput $stdoutPath -RedirectStandardError $stderrPath
    $null = $proc.Handle
    if (-not $proc.WaitForExit(60000)) {
        try { $proc.Kill(); $proc.WaitForExit() } catch {}
        throw 'engine.exe timed out after 60 seconds'
    }

    $exitCode = $proc.ExitCode
    $logPath = Join-Path $runDir 'engine.log'
    $log = if (Test-Path -LiteralPath $logPath -PathType Leaf) { [IO.File]::ReadAllText($logPath) } else { '' }

    Assert-Condition ($exitCode -eq 0) "engine.exe exited 0 (actual: $exitCode)"
    Assert-Condition ($log -match '(?m)Mounted 2 of 2 enabled mod\(s\)') 'both valid mods mounted despite stale missing mod_broken entry'
    Assert-Condition ($log -match '(?m)\bmod_high enabled \(4 files\)') 'mods list includes mod_high (4 files)'
    Assert-Condition ($log -match '(?m)\bmod_low enabled \(2 files\)') 'mods list includes mod_low (2 files)'
    Assert-Condition ($log -match '(?m)collision appearance\.2da: mod_high > mod_low \(first wins\)') 'mods list reports cross-subfolder collision appearance.2da: mod_high > mod_low'
    Assert-Condition ($log -match '(?m)1\. \[WINNER\] folder .*mod_high \(loose directory, mod\) -> sub_a/appearance\.2da') 'whichres appearance.2da shows mod_high winner -> sub_a/appearance.2da'
    Assert-Condition ($log -match '(?m)2\. folder .*mod_low \(loose directory, mod\) -> alt_folder/appearance\.2da') 'whichres appearance.2da shows mod_low shadowed -> alt_folder/appearance.2da'
    Assert-Condition ($log -match '(?m)1\. \[WINNER\] folder .*mod_high \(loose directory, mod\) -> a/dup_test\.2da') 'mods explain dup_test.2da shows deterministic intra-mod winner -> a/dup_test.2da'
    Assert-Condition ($log -match "(?m)duplicate resource dup_test\.2da at 'z/dup_test\.2da' shadowed by 'a/dup_test\.2da'") 'intra-mod shadow warning logged for z/dup_test.2da'
    Assert-Condition ($log -match '(?m)1\. \[WINNER\] folder .*mod_low \(loose directory, mod\) -> fallback_only\.2da') 'explain fallback_only.2da shows mod_low winner -> fallback_only.2da'

    $matMatch = [regex]::Match($log, 'Loaded (\d+) material override\(s\)')
    $matCount = if ($matMatch.Success) { [int]$matMatch.Groups[1].Value } else { 0 }
    Assert-Condition ($matMatch.Success -and $matCount -gt $baseMaterialCount) "material overrides loaded ($matCount > base $baseMaterialCount)"

    if ($failures.Count -gt 0) {
        Write-Host "--- engine.log ---" -ForegroundColor Yellow
        Write-Host $log
        throw "$($failures.Count) mod smoke check(s) failed"
    }

    Write-Host 'PASS: live mod smoke checks succeeded' -ForegroundColor Green
}
finally {
    if ($KeepTemp) {
        Write-Host "Temp directory preserved at: $work"
    } elseif (Test-Path -LiteralPath $work) {
        Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
    }
}
