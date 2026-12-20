<#
.SYNOPSIS
  Live Tier A compatibility verification for KOTOR 2 patched with TSLRCM + M4-78EP
  and stacked Tier B loose HD texture packs.

.DESCRIPTION
  Builds a temporary isolated KOTOR 2 install tree from a read-only retail K2
  directory and a HoloPatcher/Workshop patch folder (such as TSLRCM + M4-78EP),
  never modifying either source directory. Exercises module warps across vanilla,
  TSLRCM, and M4-78EP zones (001ebo, 101per, 201tel, 301nar, 801dro..803dro),
  captures non-black headless screenshots, and optionally mounts loose HD texture
  packs via --modsdir / --modsfile to verify combined Tier A + Tier B resolution.

.PARAMETER Kotor2Path
  Path to retail KOTOR 2 install. Auto-discovered via steam-libraries.ps1 if omitted.

.PARAMETER PatchDir
  Path to patched overlay folder (must contain dialog.tlk, modules/, override/).
  Defaults to Steam Workshop 208580\1402798020 (TSLRCM + M4-78EP) if present.

.PARAMETER EnginePath
  Path to engine.exe. Defaults to build-x64\bin\engine.exe.

.PARAMETER WorkRoot
  Optional scratch root path. Uses %TEMP% when omitted.

.PARAMETER KeepTemp
  Preserve the temporary scratch root after completion for inspection.
#>
[CmdletBinding()]
param(
    [string]$Kotor2Path,
    [string]$PatchDir,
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
$converter = Join-Path $PSScriptRoot 'tga2png.ps1'

if (-not (Test-Path -LiteralPath $EnginePath -PathType Leaf)) {
    throw "engine.exe not found: $EnginePath"
}
if (-not (Test-Path -LiteralPath $shaderPack -PathType Leaf)) {
    throw "shaderpack.erf not found beside engine.exe: $shaderPack"
}

function Test-K2Folder([string]$Path) {
    if (-not $Path) { return $false }
    return (Test-Path -LiteralPath (Join-Path $Path 'chitin.key') -PathType Leaf) -and
           (Test-Path -LiteralPath (Join-Path $Path 'streamvoice') -PathType Container) -and
           -not (Test-Path -LiteralPath (Join-Path $Path 'streamwaves') -PathType Container)
}

function Find-K2Install([string]$ExplicitPath) {
    if ($ExplicitPath) {
        $resolved = [IO.Path]::GetFullPath($ExplicitPath).TrimEnd('\')
        if (-not (Test-K2Folder $resolved)) {
            throw "Not a valid KOTOR 2 install (needs chitin.key and streamvoice): $resolved"
        }
        return $resolved
    }
    foreach ($root in @(Get-SteamRoots)) {
        $candidate = Join-Path $root 'steamapps\common\Knights of the Old Republic II'
        if (Test-K2Folder $candidate) { return $candidate }
    }
    throw 'Could not auto-discover a KOTOR 2 Steam install; pass -Kotor2Path.'
}

function Find-DefaultPatchDir([string]$ExplicitPath) {
    if ($ExplicitPath) {
        return [IO.Path]::GetFullPath($ExplicitPath).TrimEnd('\')
    }
    foreach ($root in @(Get-SteamRoots)) {
        $candidate = Join-Path $root 'steamapps\workshop\content\208580\1402798020'
        if (Test-Path -LiteralPath (Join-Path $candidate 'dialog.tlk') -PathType Leaf) {
            return $candidate
        }
    }
    return $null
}

function Find-WorkshopMod([string]$Id) {
    foreach ($root in @(Get-SteamRoots)) {
        $candidate = Join-Path $root "steamapps\workshop\content\208580\$Id"
        if (Test-Path -LiteralPath $candidate -PathType Container) { return $candidate }
    }
    return $null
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
        Width  = $w
        Height = $h
        Mean   = [Math]::Round($sum / [Math]::Max(1, $sampled), 2)
    }
}

$k2Dir = Find-K2Install $Kotor2Path
$patchRoot = Find-DefaultPatchDir $PatchDir
if (-not $patchRoot) {
    throw 'Could not locate TSLRCM/M4-78EP patch folder; pass -PatchDir.'
}

$work = if ($WorkRoot) {
    Join-Path ([IO.Path]::GetFullPath($WorkRoot)) ('tier-a-' + [guid]::NewGuid().ToString('N'))
} else {
    Join-Path ([IO.Path]::GetTempPath()) ('kotor tier a-' + [guid]::NewGuid().ToString('N'))
}

$patchedGame = Join-Path $work 'patched_k2'
$failures = New-Object Collections.Generic.List[string]

function Assert-Check([bool]$Condition, [string]$Message) {
    if ($Condition) {
        Write-Host "  ok   $Message"
    } else {
        Write-Host "  FAIL $Message" -ForegroundColor Red
        $failures.Add($Message)
    }
}

function Invoke-TierAScenario {
    param(
        [Parameter(Mandatory)][string]$Label,
        [Parameter(Mandatory)][string]$RunDir,
        [string[]]$PreambleCommands = @(),
        [string[]]$CaptureAreas = @(),
        [string[]]$LoadOnlyAreas = @(),
        [string[]]$ExtraArgs = @(),
        [string]$CapturePrefix = '',
        [switch]$NumberedCaptures,
        [Parameter(Mandatory)][string]$PatchedGame,
        [Parameter(Mandatory)][string]$EnginePath,
        [Parameter(Mandatory)][string]$ShaderPack,
        [string]$ConverterPath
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
    foreach ($cmd in $PreambleCommands) {
        $cmdLines.Add($cmd)
    }

    $captureEntries = New-Object Collections.Generic.List[object]
    $idx = 1
    foreach ($area in $CaptureAreas) {
        $tag = if ($NumberedCaptures) { '{0:D2}-{1}' -f $idx, $area } else { "$CapturePrefix$area" }
        $cmdLines.Add("warp $area")
        $cmdLines.Add('pause 600')
        $cmdLines.Add('skipmovie')
        $cmdLines.Add('pause 40')
        $cmdLines.Add("capture shots/$tag.tga 1")
        $captureEntries.Add([pscustomobject]@{ Area = $area; Tag = $tag })
        $idx++
    }
    foreach ($area in $LoadOnlyAreas) {
        $cmdLines.Add("warp $area")
        $cmdLines.Add('pause 40')
    }
    $cmdLines.Add('quit')
    Write-Utf8File $cmdsPath (($cmdLines -join "`n") + "`n")

    $engineArgs = @(
        '--game', $PatchedGame,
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
        '--logsev', 'info'
    ) + @($ExtraArgs) + @('--commands-file', $cmdsPath)

    $quoted = Format-QuotedArgs $engineArgs
    Write-Host "Running $Label..."
    $proc = Start-Process -FilePath $EnginePath -ArgumentList $quoted -WorkingDirectory $RunDir -PassThru `
        -RedirectStandardOutput (Join-Path $RunDir 'stdout.txt') -RedirectStandardError (Join-Path $RunDir 'stderr.txt')
    $null = $proc.Handle
    if (-not $proc.WaitForExit(180000)) {
        try { $proc.Kill(); $proc.WaitForExit() } catch {}
        throw "$Label timed out after 180s"
    }

    $logPath = Join-Path $RunDir 'engine.log'
    $logExists = Test-Path -LiteralPath $logPath -PathType Leaf
    Assert-Check ($proc.ExitCode -eq 0) "$Label exited 0 (actual: $($proc.ExitCode))"
    Assert-Check $logExists "$Label engine.log exists"
    $log = if ($logExists) { [IO.File]::ReadAllText($logPath) } else { '' }
    Assert-Check ($log -notmatch 'RoutineNotImplementedException') "$Label zero RoutineNotImplementedException throws"
    Assert-Check ($log -notmatch '(?m)^.*\bFATAL\b') "$Label zero FATAL errors"
    foreach ($area in (@($CaptureAreas) + @($LoadOnlyAreas))) {
        Assert-Check ($log -match ("(?m)Module '" + [regex]::Escape($area) + "' loaded (successfully|in \d+ ms)")) "$Label module '$area' loaded cleanly"
    }

    foreach ($entry in $captureEntries) {
        $tag = $entry.Tag
        $tga = Join-Path $shotsDir "$tag.tga"
        $png = Join-Path $shotsDir "$tag.png"
        $info = Get-TgaMeanChannel $tga
        if ($info -and $ConverterPath -and (Test-Path -LiteralPath $ConverterPath -PathType Leaf)) {
            try { $null = & $ConverterPath -In $tga -Out $png } catch {}
        }
        Assert-Check ($null -ne $info -and $info.Width -eq 1280 -and $info.Height -eq 720 -and $info.Mean -gt 1.0) `
            ("$Label capture $tag 1280x720 non-black (size=$($info.Width)x$($info.Height) mean=$($info.Mean))")
    }

    return $log
}

try {
    Write-Host "Vanilla K2:  $k2Dir (read-only)"
    Write-Host "Patch Root:  $patchRoot (read-only)"
    Write-Host "Overlay Dir: $patchedGame"

    $null = New-Item -ItemType Directory -Force -Path $patchedGame

    # Junction large read-only game asset folders; never touch the Steam install.
    foreach ($dirName in @('data', 'TexturePacks', 'Movies', 'StreamMusic', 'StreamSounds', 'StreamVoice', 'miles')) {
        $src = Join-Path $k2Dir $dirName
        if (Test-Path -LiteralPath $src -PathType Container) {
            $dst = Join-Path $patchedGame $dirName
            $null = cmd /c mklink /J "`"$dst`"" "`"$src`""
            if ($LASTEXITCODE -ne 0) { throw "Failed to create junction for $dirName" }
        }
    }
    foreach ($fileName in @('chitin.key', 'swkotor2.exe')) {
        $src = Join-Path $k2Dir $fileName
        if (Test-Path -LiteralPath $src -PathType Leaf) {
            Copy-Item -LiteralPath $src -Destination (Join-Path $patchedGame $fileName) -Force
        }
    }

    # Merge lips, modules, override, and dialog.tlk into the isolated overlay.
    foreach ($sub in @('lips', 'modules', 'override')) {
        $dstSub = Join-Path $patchedGame $sub
        $null = New-Item -ItemType Directory -Force -Path $dstSub
        $vanillaSub = Join-Path $k2Dir $sub
        if (Test-Path -LiteralPath $vanillaSub -PathType Container) {
            Copy-Item -Path (Join-Path $vanillaSub '*') -Destination $dstSub -Recurse -Force
        }
        $patchSub = Join-Path $patchRoot $sub
        if (Test-Path -LiteralPath $patchSub -PathType Container) {
            Copy-Item -Path (Join-Path $patchSub '*') -Destination $dstSub -Recurse -Force
        }
    }
    $patchTlk = Join-Path $patchRoot 'dialog.tlk'
    if (-not (Test-Path -LiteralPath $patchTlk -PathType Leaf)) {
        throw "Missing patched dialog.tlk: $patchTlk"
    }
    Copy-Item -LiteralPath $patchTlk -Destination (Join-Path $patchedGame 'dialog.tlk') -Force

    # Scenario 1: Patched TSLRCM + M4-78EP module warps & screenshots
    # 001ebo and 101per are K2 intro cutscene modules whose OnEnter scripts call
    # SetFadeUntilScript() / HoldWorldFadeInForDialog() when warped without a PC;
    # run them last so GlobalFade::_locked cannot darken subsequent captures.
    $captureAreas1 = @('201tel', '301nar', '003ebo', '801dro', '802dro', '803dro')
    $loadOnlyAreas1 = @('101per', '001ebo')
    $log1 = Invoke-TierAScenario `
        -Label 'Scenario 1 (TSLRCM + M4-78EP)' `
        -RunDir (Join-Path $work 'run_patched') `
        -PreambleCommands @('whichres appearance.2da') `
        -CaptureAreas $captureAreas1 `
        -LoadOnlyAreas $loadOnlyAreas1 `
        -NumberedCaptures `
        -PatchedGame $patchedGame `
        -EnginePath $EnginePath `
        -ShaderPack $shaderPack `
        -ConverterPath $converter
    Assert-Check ($log1 -match '(?m)1\. \[WINNER\] folder .*override .* -> appearance\.2da') 'whichres appearance.2da resolved to patched override'

    # Scenario 2: Stacked Tier B loose HD texture packs on top of TSLRCM + M4-78EP
    $hdSpecs = @(
        @{ Name = 'nar_shaddaa_hd'; Id = '575834077'; Probe = 'nar_bar3.tga'; Area = '301nar' },
        @{ Name = 'ebon_hawk_hd';   Id = '583882397'; Probe = 'ebo_met1.tga'; Area = '003ebo' },
        @{ Name = 'saber_hd';       Id = '511658857'; Probe = 'w_lsabreblue01.tga'; Area = $null }
    )
    $mountedSpecs = New-Object Collections.Generic.List[object]
    $prio = $hdSpecs.Count - 1
    foreach ($spec in $hdSpecs) {
        $srcMod = Find-WorkshopMod $spec.Id
        if ($srcMod) {
            $mountedSpecs.Add([pscustomobject]@{
                Name     = $spec.Name
                Id       = $spec.Id
                Probe    = $spec.Probe
                Area     = $spec.Area
                SrcDir   = $srcMod
                Priority = $prio
            })
        }
        $prio--
    }

    if ($mountedSpecs.Count -gt 0) {
        $modsDir2 = Join-Path $work 'hd_mods'
        $modsFile2 = Join-Path $work 'hd_mods.json'
        $run2 = Join-Path $work 'run_hd'
        $null = New-Item -ItemType Directory -Force -Path $modsDir2

        $modList = New-Object Collections.Generic.List[object]
        foreach ($spec in $mountedSpecs) {
            $dstMod = Join-Path $modsDir2 $spec.Name
            $null = New-Item -ItemType Directory -Force -Path $dstMod
            Copy-Item -Path (Join-Path $spec.SrcDir '*') -Destination $dstMod -Recurse -Force
            $modList.Add([ordered]@{ name = $spec.Name; enabled = $true; priority = $spec.Priority })
        }
        Write-Utf8File $modsFile2 (([ordered]@{ mods = @($modList.ToArray()) }) | ConvertTo-Json -Depth 4)

        $hdCaptureAreas = @($mountedSpecs | Where-Object { $_.Area } | ForEach-Object { $_.Area } | Select-Object -Unique)
        if ($hdCaptureAreas.Count -eq 0) {
            $hdCaptureAreas = @('301nar')
        }
        $hdLoadOnlyAreas = @('001ebo')

        $preamble2 = New-Object Collections.Generic.List[string]
        $preamble2.Add('mods list')
        foreach ($spec in $mountedSpecs) {
            $preamble2.Add("whichres $($spec.Probe)")
        }

        $log2 = Invoke-TierAScenario `
            -Label "Scenario 2 (TSLRCM + M4-78EP + $($mountedSpecs.Count) HD Texture Packs)" `
            -RunDir $run2 `
            -PreambleCommands $preamble2.ToArray() `
            -CaptureAreas $hdCaptureAreas `
            -LoadOnlyAreas $hdLoadOnlyAreas `
            -ExtraArgs @('--modsdir', $modsDir2, '--modsfile', $modsFile2) `
            -CapturePrefix 'hd-' `
            -PatchedGame $patchedGame `
            -EnginePath $EnginePath `
            -ShaderPack $shaderPack `
            -ConverterPath $converter

        Assert-Check ($log2 -match ("(?m)Mounted $($mountedSpecs.Count) of $($mountedSpecs.Count) enabled mod\(s\)")) "Scenario 2 mounted all $($mountedSpecs.Count) HD mods"
        if ($mountedSpecs | Where-Object { $_.Name -in @('nar_shaddaa_hd', 'ebon_hawk_hd') }) {
            Assert-Check ($log2 -match 'TXI: missing value for') 'Scenario 2 handled valueless HD .txi keys with warning (no crash)'
        }
        foreach ($spec in $mountedSpecs) {
            $escMod = [regex]::Escape($spec.Name)
            $escProbe = [regex]::Escape($spec.Probe)
            Assert-Check ($log2 -match "(?m)1\. \[WINNER\] folder .*$escMod .* -> .*$escProbe") "whichres $($spec.Probe) served by $escMod"
        }
    } else {
        Write-Host 'No HD workshop packs found locally; skipping Scenario 2.'
    }

    if ($failures.Count -gt 0) {
        throw "$($failures.Count) Tier A check(s) failed"
    }
    Write-Host 'PASS: Tier A live verification succeeded' -ForegroundColor Green
}
finally {
    if ($KeepTemp) {
        Write-Host "Scratch directory preserved at: $work"
    } elseif (Test-Path -LiteralPath $work) {
        # Remove junctions first cleanly via cmd rmdir so Remove-Item never follows them
        $safeToRemove = $true
        if (Test-Path -LiteralPath $patchedGame) {
            Get-ChildItem -LiteralPath $patchedGame -Force -ErrorAction SilentlyContinue | Where-Object {
                ($_.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0
            } | ForEach-Object {
                $null = cmd /c rmdir "`"$($_.FullName)`""
                if ($LASTEXITCODE -ne 0) {
                    Write-Warning "Failed to remove junction '$($_.FullName)' (exit=$LASTEXITCODE)"
                    $safeToRemove = $false
                }
            }
            $remaining = @(Get-ChildItem -LiteralPath $patchedGame -Force -ErrorAction SilentlyContinue | Where-Object {
                ($_.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0
            })
            if ($remaining.Count -gt 0) {
                Write-Warning "Skipping Remove-Item on '$work': reparse point(s) remain in '$patchedGame': $($remaining.FullName -join ', ')"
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
