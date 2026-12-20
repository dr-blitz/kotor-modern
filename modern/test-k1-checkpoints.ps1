<#
.SYNOPSIS
  Automated KOTOR 1 main-story checkpoint harness covering all 36 modules across 11 story arcs.

.DESCRIPTION
  Builds an isolated shadow KOTOR 1 install tree from a read-only retail swkotor
  directory (junctioning large asset directories and copying small root files into
  a scratch root with empty writable saves/ and override/ directories), never
  modifying the retail game folder. Runs headless engine.exe across 3 batches
  covering all 36 main-story checkpoint modules, verifies clean module loading
  with zero 'Routine not implemented:', halted script, or ERROR logs, validates 1280x720
  non-black TGA screenshots on playable modules, and exercises savegame/warp.

.PARAMETER KotorPath
  Path to retail KOTOR 1 install. Auto-discovered via steam-libraries.ps1 if omitted.

.PARAMETER EnginePath
  Path to engine.exe. Defaults to build-x64\bin\engine.exe.

.PARAMETER WorkRoot
  Optional scratch root path. Uses %TEMP% when omitted.

.PARAMETER KeepTemp
  Preserve the temporary scratch root after completion for inspection.
#>
[CmdletBinding()]
param(
    [string]$KotorPath,
    [string]$EnginePath,
    [string]$WorkRoot,
    [switch]$KeepTemp
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'steam-libraries.ps1')

$repo = Split-Path -Parent $PSScriptRoot
if (-not $EnginePath) { $EnginePath = Join-Path $repo 'build-x64\bin\engine.exe' }
$EnginePath = [IO.Path]::GetFullPath($EnginePath)
$binDir = Split-Path -Parent $EnginePath
$shaderPack = Join-Path $binDir 'shaderpack.erf'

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

function Find-K1Install([string]$ExplicitPath) {
    if ($ExplicitPath) {
        $resolved = [IO.Path]::GetFullPath($ExplicitPath).TrimEnd('\')
        if (-not (Test-K1Folder $resolved)) {
            throw "Not a valid KOTOR 1 install (needs chitin.key and streamwaves, not streamvoice): $resolved"
        }
        return $resolved
    }
    foreach ($root in @(Get-SteamRoots)) {
        $candidate = Join-Path $root 'steamapps\common\swkotor'
        if (Test-K1Folder $candidate) { return $candidate }
    }
    throw 'Could not auto-discover a KOTOR 1 Steam install; pass -KotorPath.'
}

function Write-Utf8File([string]$Path, [string]$Text) {
    $parent = Split-Path -Parent $Path
    if ($parent) { $null = New-Item -ItemType Directory -Force -Path $parent }
    [IO.File]::WriteAllText($Path, $Text, (New-Object Text.UTF8Encoding $false))
}

function Format-QuotedArgs([string[]]$Arguments) {
    return @($Arguments | ForEach-Object {
        if ($_ -match '[\s"]') {
            '"' + (($_ -replace '(\\*)"', '$1$1\"') -replace '(\\+)$', '$1$1') + '"'
        } else {
            $_
        }
    })
}

function Get-TgaMeanChannel([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { return $null }
    $bytes = [IO.File]::ReadAllBytes($Path)
    if ($bytes.Length -lt 18) { return $null }
    $bpp = [int]$bytes[16]
    if ($bytes[2] -ne 2 -or ($bpp -ne 24 -and $bpp -ne 32)) { return $null }
    $channels = [int]($bpp / 8)
    $w = [BitConverter]::ToUInt16($bytes, 12)
    $h = [BitConverter]::ToUInt16($bytes, 14)
    $offset = 18 + $bytes[0]
    $expected = $offset + $w * $h * $channels
    if ($bytes.Length -lt $expected -or $w -le 0 -or $h -le 0) { return $null }
    [double]$sum = 0
    $pixels = $w * $h
    $step = [Math]::Max(1, [int][Math]::Floor($pixels / 16384))
    [int]$sampled = 0
    for ($p = 0; $p -lt $pixels; $p += $step) {
        $idx = $offset + $p * $channels
        $sum += ($bytes[$idx] + $bytes[$idx + 1] + $bytes[$idx + 2]) / 3.0
        $sampled++
    }
    return [pscustomobject]@{
        ImageType = [int]$bytes[2]
        Width     = $w
        Height    = $h
        Mean      = [Math]::Round($sum / [Math]::Max(1, $sampled), 2)
    }
}

$k1Dir = Find-K1Install $KotorPath

$work = if ($WorkRoot) {
    Join-Path ([IO.Path]::GetFullPath($WorkRoot)) ('k1-checkpoints-' + [guid]::NewGuid().ToString('N'))
} else {
    Join-Path ([IO.Path]::GetTempPath()) ('kotor-k1-checkpoints-' + [guid]::NewGuid().ToString('N'))
}

$shadowK1 = Join-Path $work 'shadow_k1'
$failures = New-Object Collections.Generic.List[string]
$results = New-Object Collections.Generic.List[object]

function Assert-Check([bool]$Condition, [string]$Message) {
    if ($Condition) {
        Write-Host "  ok   $Message"
    } else {
        Write-Host "  FAIL $Message" -ForegroundColor Red
        $failures.Add($Message)
    }
}

function Invoke-CheckpointBatch {
    param(
        [Parameter(Mandatory)][string]$Label,
        [Parameter(Mandatory)][string]$RunDir,
        [string[]]$CaptureAreas = @(),
        [string[]]$LoadOnlyAreas = @(),
        [int]$CaptureSettleFrames = 600,
        [int]$LoadSettleFrames = 120,
        [string[]]$PostCommands = @(),
        [Parameter(Mandatory)][string]$ShadowGame,
        [Parameter(Mandatory)][string]$EnginePath,
        [Parameter(Mandatory)][string]$ShaderPack
    )

    $shotsDir = Join-Path $RunDir 'shots'
    $cmdsPath = Join-Path $RunDir 'commands.cmds'
    $null = New-Item -ItemType Directory -Force -Path $shotsDir
    Copy-Item -LiteralPath $ShaderPack -Destination (Join-Path $RunDir 'shaderpack.erf') -Force

    $cmdLines = New-Object Collections.Generic.List[string]
    $cmdLines.Add('pause 30')
    $cmdLines.Add('skipmovie')
    $cmdLines.Add('autoskipenable 1')
    $cmdLines.Add('autoskipentries 1 1 1 1 1 1 1 1 1 1 1 1')
    $cmdLines.Add('autoskipreplies 1 1 1 1 1 1 1 1 1 1 1 1')

    $captureEntries = New-Object Collections.Generic.List[object]
    $idx = 1
    foreach ($area in $CaptureAreas) {
        $tag = '{0:D2}-{1}' -f $idx, $area
        $cmdLines.Add("warp $area")
        $cmdLines.Add("pause $CaptureSettleFrames")
        $cmdLines.Add('skipmovie')
        $cmdLines.Add('pause 40')
        $cmdLines.Add("capture shots/$tag.tga 1")
        $captureEntries.Add([pscustomobject]@{ Area = $area; Tag = $tag })
        $idx++
    }
    foreach ($cmd in $PostCommands) {
        $cmdLines.Add($cmd)
    }
    foreach ($area in $LoadOnlyAreas) {
        $cmdLines.Add("warp $area")
        $cmdLines.Add("pause $LoadSettleFrames")
        $cmdLines.Add('skipmovie')
    }
    $cmdLines.Add('quit')
    Write-Utf8File $cmdsPath (($cmdLines -join "`n") + "`n")

    $engineArgs = @(
        '--game', $ShadowGame,
        '--width', '1280',
        '--height', '720',
        '--fullscreen', '0',
        '--vsync', '0',
        '--maxfps', '0',
        '--headless', '1',
        '--pbr', '1',
        '--lighting', '1',
        '--exposure', '0.2',
        '--auto-exposure', '1',
        '--taa', '1',
        '--fxaa', '0',
        '--logsev', 'info',
        '--commands-file', $cmdsPath
    )

    $quoted = Format-QuotedArgs $engineArgs
    Write-Host "Running $Label..."
    $proc = Start-Process -FilePath $EnginePath -ArgumentList $quoted -WorkingDirectory $RunDir -PassThru `
        -RedirectStandardOutput (Join-Path $RunDir 'stdout.txt') -RedirectStandardError (Join-Path $RunDir 'stderr.txt')
    $null = $proc.Handle
    if (-not $proc.WaitForExit(240000)) {
        try { $proc.Kill(); $proc.WaitForExit() } catch {}
        throw "$Label timed out after 240s"
    }

    $logPath = Join-Path $RunDir 'engine.log'
    $logExists = Test-Path -LiteralPath $logPath -PathType Leaf
    Assert-Check ($proc.ExitCode -eq 0) "$Label exited 0 (actual: $($proc.ExitCode))"
    Assert-Check $logExists "$Label engine.log exists"
    $log = if ($logExists) { [IO.File]::ReadAllText($logPath) } else { '' }
    Assert-Check ($log -notmatch 'Routine not implemented:') "$Label zero 'Routine not implemented:' logs"
    Assert-Check ($log -notmatch 'Script\s+''[^'']+''\s+halted at') "$Label zero halted script errors"
    Assert-Check ($log -notmatch '(?m)\bERROR\b') "$Label zero ERROR logs"

    foreach ($entry in $captureEntries) {
        $area = $entry.Area
        $loaded = $log -match ("(?m)Module '" + [regex]::Escape($area) + "' loaded (successfully|in \d+ ms)")
        Assert-Check $loaded "$Label module '$area' loaded successfully"
        $tga = Join-Path $shotsDir "$($entry.Tag).tga"
        $info = Get-TgaMeanChannel $tga
        $tgaOk = ($null -ne $info -and $info.ImageType -eq 2 -and $info.Width -eq 1280 -and $info.Height -eq 720 -and $info.Mean -gt 5.0)
        Assert-Check $tgaOk ("$Label capture $($entry.Tag) 1280x720 non-black (type=$($info.ImageType) size=$($info.Width)x$($info.Height) mean=$($info.Mean))")
        $results.Add([pscustomobject]@{
            Batch   = $Label
            Module  = $area
            Mode    = 'Capture'
            Loaded  = $loaded
            Width   = if ($info) { $info.Width } else { 0 }
            Height  = if ($info) { $info.Height } else { 0 }
            Mean    = if ($info) { $info.Mean } else { $null }
            Pass    = ($loaded -and $tgaOk)
        })
    }

    foreach ($area in $LoadOnlyAreas) {
        $loaded = $log -match ("(?m)Module '" + [regex]::Escape($area) + "' loaded (successfully|in \d+ ms)")
        Assert-Check $loaded "$Label module '$area' loaded successfully (LoadOnly)"
        $results.Add([pscustomobject]@{
            Batch   = $Label
            Module  = $area
            Mode    = 'LoadOnly'
            Loaded  = $loaded
            Width   = $null
            Height  = $null
            Mean    = $null
            Pass    = $loaded
        })
    }

    return $log
}

try {
    Write-Host "Retail K1:  $k1Dir (read-only)"
    Write-Host "Shadow K1:  $shadowK1"
    Write-Host "Engine:     $EnginePath"

    $null = New-Item -ItemType Directory -Force -Path $shadowK1

    # Copy small read-only root files so nothing writes back to retail.
    foreach ($reqFile in @('chitin.key', 'dialog.tlk')) {
        $src = Join-Path $k1Dir $reqFile
        if (-not (Test-Path -LiteralPath $src -PathType Leaf)) {
            throw "Required KOTOR 1 root file missing: $src"
        }
        Copy-Item -LiteralPath $src -Destination (Join-Path $shadowK1 $reqFile) -Force
    }
    $patchErf = Join-Path $k1Dir 'patch.erf'
    if (Test-Path -LiteralPath $patchErf -PathType Leaf) {
        Copy-Item -LiteralPath $patchErf -Destination (Join-Path $shadowK1 'patch.erf') -Force
    }

    # Junction read-only asset subdirectories; never write into them.
    foreach ($dirName in @('data', 'lips', 'modules', 'movies', 'rims', 'streammusic', 'streamsounds', 'streamwaves', 'TexturePacks')) {
        $src = Join-Path $k1Dir $dirName
        if (Test-Path -LiteralPath $src -PathType Container) {
            $dst = Join-Path $shadowK1 $dirName
            $null = cmd /c "mklink /J `"$dst`" `"$src`""
            if ($LASTEXITCODE -ne 0) { throw "Failed to create junction for $dirName" }
        }
    }

    # Empty writable saves/ and override/ directories isolated from retail.
    $shadowSaves = Join-Path $shadowK1 'saves'
    $shadowOverride = Join-Path $shadowK1 'override'
    $null = New-Item -ItemType Directory -Force -Path $shadowSaves, $shadowOverride

    # Batch 1: Taris, Dantooine, Tatooine playable hubs & Star Maps (10 modules)
    $batch1Capture = @(
        'tar_m03aa', 'tar_m04aa', 'tar_m05aa', 'tar_m03ad',
        'danm13', 'danm14aa', 'danm15',
        'tat_m17aa', 'tat_m18aa', 'tat_m20aa'
    )
    $null = Invoke-CheckpointBatch `
        -Label 'Batch 1 (Taris, Dantooine, Tatooine)' `
        -RunDir (Join-Path $work 'run_batch1') `
        -CaptureAreas $batch1Capture `
        -ShadowGame $shadowK1 `
        -EnginePath $EnginePath `
        -ShaderPack $shaderPack

    # Batch 2: Kashyyyk, Manaan, Korriban, Leviathan, Lehon, Star Forge (21 modules)
    # ebo_m40ad (Ebon Hawk escape turret) locks GlobalFade when warped directly
    # without a PC, so run it LoadOnly after all Batch 2 captures and savegame.
    $batch2Capture = @(
        'kas_m22aa', 'kas_m23aa', 'kas_m25aa',
        'manm26ad', 'manm26ae', 'manm28aa', 'manm28ad',
        'korr_m33aa', 'korr_m36aa', 'korr_m39aa',
        'lev_m40aa', 'lev_m40ab', 'lev_m40ac',
        'unk_m41aa', 'unk_m43aa', 'unk_m44aa',
        'sta_m45aa', 'sta_m45ab', 'sta_m45ac', 'sta_m45ad'
    )
    $batch2LoadOnly = @('ebo_m40ad')
    $log2 = Invoke-CheckpointBatch `
        -Label 'Batch 2 (Kashyyyk..Star Forge)' `
        -RunDir (Join-Path $work 'run_batch2') `
        -CaptureAreas $batch2Capture `
        -LoadOnlyAreas $batch2LoadOnly `
        -PostCommands @('savegame 2 k1_checkpoint', 'pause 15', 'warp tar_m03aa', 'pause 60') `
        -ShadowGame $shadowK1 `
        -EnginePath $EnginePath `
        -ShaderPack $shaderPack

    $saveEntries = @(Get-ChildItem -LiteralPath $shadowSaves -Directory -ErrorAction SilentlyContinue)
    $slot2Dir = $saveEntries | Where-Object { $_.Name -like '000002*' } | Select-Object -First 1
    $slot2FilesOk = ($null -ne $slot2Dir) -and
                    (Test-Path -LiteralPath (Join-Path $slot2Dir.FullName 'SAVEGAME.sav') -PathType Leaf) -and
                    (Test-Path -LiteralPath (Join-Path $slot2Dir.FullName 'savenfo.res') -PathType Leaf)
    $manualSaveOk = $slot2FilesOk -and
                    ($log2 -match 'Save request #\d+ terminal: status=DurableSuccess slot=2 name="k1_checkpoint"')
    Assert-Check $manualSaveOk "savegame 2 k1_checkpoint created durable slot with SAVEGAME.sav & savenfo.res in shadow saves/ ($($saveEntries.Name -join ', '))"

    # Batch 3: Endar Spire prologue + Swoop minigames (5 modules)
    $batch3Capture = @('end_m01ab')
    $batch3LoadOnly = @('end_m01aa', 'tar_m03mg', 'tat_m17mg', 'manm26mg')
    $null = Invoke-CheckpointBatch `
        -Label 'Batch 3 (Endar Spire & Swoop minigames)' `
        -RunDir (Join-Path $work 'run_batch3') `
        -CaptureAreas $batch3Capture `
        -LoadOnlyAreas $batch3LoadOnly `
        -LoadSettleFrames 120 `
        -ShadowGame $shadowK1 `
        -EnginePath $EnginePath `
        -ShaderPack $shaderPack

    $uniqueModules = @($results | Select-Object -ExpandProperty Module -Unique)
    Assert-Check ($uniqueModules.Count -eq 36) "All 36 unique checkpoint modules exercised (actual: $($uniqueModules.Count))"

    Write-Host ''
    Write-Host 'Checkpoint summary:'
    foreach ($r in $results) {
        $detail = if ($r.Mode -eq 'Capture') { "Capture $($r.Width)x$($r.Height) mean=$($r.Mean)" } else { 'LoadOnly' }
        $status = if ($r.Pass) { 'PASS' } else { 'FAIL' }
        Write-Host ("  [{0}] {1,-12} {2}" -f $status, $r.Module, $detail)
    }

    if ($failures.Count -gt 0) {
        throw "$($failures.Count) K1 checkpoint check(s) failed"
    }
    Write-Host 'PASS: K1 36-module checkpoint verification succeeded' -ForegroundColor Green
}
finally {
    if ($KeepTemp) {
        Write-Host "Scratch directory preserved at: $work"
    } elseif (Test-Path -LiteralPath $work) {
        # Remove junctions first cleanly via cmd rmdir so Remove-Item never follows them.
        $safeToRemove = $true
        if (Test-Path -LiteralPath $shadowK1) {
            Get-ChildItem -LiteralPath $shadowK1 -Force -ErrorAction SilentlyContinue | Where-Object {
                ($_.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0
            } | ForEach-Object {
                $null = cmd /c "rmdir `"$($_.FullName)`""
                if ($LASTEXITCODE -ne 0) {
                    Write-Warning "Failed to remove junction '$($_.FullName)' (exit=$LASTEXITCODE)"
                    $safeToRemove = $false
                }
            }
            $remaining = @(Get-ChildItem -LiteralPath $shadowK1 -Force -ErrorAction SilentlyContinue | Where-Object {
                ($_.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0
            })
            if ($remaining.Count -gt 0) {
                Write-Warning "Skipping Remove-Item on '$work': reparse point(s) remain in '$shadowK1': $($remaining.FullName -join ', ')"
                $safeToRemove = $false
            }
        }
        if ($safeToRemove) {
            try {
                Remove-Item -LiteralPath $work -Recurse -Force
            } catch {
                Write-Warning "Failed to remove scratch directory '$work': $_"
            }
        }
    }
}
