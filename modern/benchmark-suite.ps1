<#
.SYNOPSIS
  Run the visual benchmark sweep over the curated scenes and profiles, and write a report.

.DESCRIPTION
  Drives engine.exe through the scene scripts in modern\benchmarks\scenes with --commands-file and
  --frametrace, once per scene and graphics profile, with the engine's working directory inside the run
  folder. Each scene script pans its own camera and captures its viewpoints, so the captures and frame times
  of two runs are comparable.

  A run folder is created under modern\run\benchmark\<timestamp>\<profile>\<scene>\ and holds the captures
  (TGA plus PNG), the frame trace, the engine log and meta.json. The suite then computes average frame
  time/FPS, 1 % low, p95 and p99, a mean channel value per capture (non-black proof) and the pixel
  difference of every capture against the same viewpoint under the classic profile, writes summary.json,
  and builds report.html through benchmarks\build-report.ps1.

  The game folder is only read. Everything written goes below the run folder.

  -Quick is the regression gate: the first two scenes, classic against showcase, and the suite fails (exit 1) when
  a run does not exit cleanly, a capture is missing or black, or a trace has too few frames. Profiling
  numbers are machine-dependent, so the gate checks those structural facts, not a frame-time target.

  Profiles: classic (--pbr 0 --lighting 0), showcase (every modern lighting feature, tuned), and one
  showcase-no* profile per feature, generated from the showcase flags with that one feature off. A scene
  runs classic, showcase and the profiles its header lists in "# compare:". An engine that predates a flag
  is handled: an "unrecognised option" answer drops that flag and the run is retried, and summary.json
  records it.

.PARAMETER GamePath
  The KOTOR install. Default is $env:KOTOR_GAME, otherwise Steam and GOG installs are searched for.

.PARAMETER EnginePath
  The engine executable. Default is build-x64\bin\engine.exe of this repository.

.PARAMETER Profiles
  Which profiles to run. Default all; a scene still runs only classic, showcase and its own compare profiles.

.PARAMETER Scenes
  Scene names or paths. Default every file in benchmarks\scenes.

.PARAMETER Quick
  Two scenes against classic and showcase, for a fast pass/fail gate.

.PARAMETER CompareWith
  A previous run folder. The report gains a current-versus-baseline comparison.

.PARAMETER OutRoot
  Where run folders go. Default modern\run\benchmark.

.PARAMETER Width
  Render width. Default 1920.

.PARAMETER Height
  Render height. Default 1080.

.PARAMETER TimeoutSec
  Per-run timeout. Default 180.

.PARAMETER DryRun
  Print the plan for every run and write nothing.

.PARAMETER SkipReport
  Do not build report.html.

.EXAMPLE
  .\modern\benchmark-suite.ps1 -Quick

.EXAMPLE
  .\modern\benchmark-suite.ps1 -Profiles classic,showcase -CompareWith .\modern\run\benchmark\20261129-1200
#>
[CmdletBinding()]
param(
    [string]$GamePath = $env:KOTOR_GAME,
    [string]$EnginePath,
    [string[]]$Profiles,
    [string[]]$Scenes,
    [switch]$Quick,
    [string]$CompareWith,
    [string]$OutRoot,
    [int]$Width = 1920,
    [int]$Height = 1080,
    [int]$TimeoutSec = 180,
    [switch]$DryRun,
    [switch]$SkipReport
)
$ErrorActionPreference = 'Stop'

# The showcase look as flag/value pairs, in command-line order. The A/B profiles are generated from it.
$showcaseFlags = [ordered]@{
    '--pbr' = '1'; '--lighting' = '1'; '--exposure' = '0.2'; '--ssao' = '1'; '--ssr' = '0'; '--bloom' = '1'
    '--fxaa' = '1'; '--sharpen' = '1'; '--shadowres' = '2'; '--shadowsoftness' = '1.5'; '--ssgi' = '1.5'
    '--contactshadows' = '1'; '--materialdetail' = '1.3'; '--parallax' = '1'; '--subsurface' = '0.8'; '--saberlight' = '1.25'
}
# Profile name -> the flags that differ from showcase.
$featureOff = [ordered]@{
    'showcase-noshadowsoft' = @{ '--shadowsoftness' = '0' }
    'showcase-nogi'         = @{ '--ssgi' = '0' }
    'showcase-nocontact'    = @{ '--contactshadows' = '0' }
    'showcase-nosss'        = @{ '--subsurface' = '0' }
    'showcase-noparallax'   = @{ '--parallax' = '0'; '--materialdetail' = '0' }
    'showcase-nosaber'      = @{ '--saberlight' = '0' }
}
$profileFlags = [ordered]@{ 'classic' = @('--pbr', '0', '--lighting', '0') }
foreach ($name in @('showcase') + @($featureOff.Keys)) {
    $merged = [ordered]@{} + $showcaseFlags
    if ($featureOff.Contains($name)) { foreach ($flag in $featureOff[$name].Keys) { $merged[$flag] = $featureOff[$name][$flag] } }
    $profileFlags[$name] = @($merged.GetEnumerator() | ForEach-Object { $_.Key; $_.Value })
}
$knownProfiles = @($profileFlags.Keys)

# -File hands "a,b" over as one element, so every list is split and checked here.
if (-not $Profiles) { $Profiles = $knownProfiles }
$Profiles = @($Profiles | ForEach-Object { $_ -split ',' } | ForEach-Object { $_.Trim() } |
    Where-Object { $_ } | Select-Object -Unique)
foreach ($name in $Profiles) {
    if ($knownProfiles -notcontains $name) { throw "Unknown profile '$name'. Known: $($knownProfiles -join ', ')" }
}
if ($Scenes) { $Scenes = @($Scenes | ForEach-Object { $_ -split ',' } | ForEach-Object { $_.Trim() } | Where-Object { $_ }) }

$repo = Split-Path -Parent $PSScriptRoot
$sceneDir = Join-Path $PSScriptRoot 'benchmarks\scenes'
$converter = Join-Path $PSScriptRoot 'tga2png.ps1'
$reportScript = Join-Path $PSScriptRoot 'benchmarks\build-report.ps1'
if (-not $EnginePath) { $EnginePath = Join-Path $repo 'build-x64\bin\engine.exe' }
if (-not $OutRoot) { $OutRoot = Join-Path $repo 'modern\run\benchmark' }

function Get-Sha256([string]$Path) { (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash }

function Write-PlanLine([string]$Text) {
    $lead = if ($DryRun) { '[dry] ' } else { '' }
    Write-Host ($lead + $Text)
}

function Test-GameFolder([string]$Path) {
    if (-not $Path) { return $false }
    if (-not (Test-Path -LiteralPath (Join-Path $Path 'chitin.key'))) { return $false }
    $waves = Test-Path -LiteralPath (Join-Path $Path 'streamwaves')
    $voice = Test-Path -LiteralPath (Join-Path $Path 'streamvoice')
    return ($waves -xor $voice)
}

function Get-SteamRoots {
    $roots = New-Object Collections.Generic.List[string]
    foreach ($steam in @("${env:ProgramFiles(x86)}\Steam", "$env:ProgramFiles\Steam")) {
        if ($steam -and (Test-Path -LiteralPath $steam) -and -not $roots.Contains($steam)) { $roots.Add($steam) }
    }
    foreach ($root in @($roots)) {
        $vdf = Join-Path $root 'steamapps\libraryfolders.vdf'
        if (-not (Test-Path -LiteralPath $vdf)) { continue }
        foreach ($match in [regex]::Matches((Get-Content -LiteralPath $vdf -Raw), '"path"\s+"([^"]+)"')) {
            $library = $match.Groups[1].Value -replace '\\\\', '\'
            if ((Test-Path -LiteralPath $library) -and -not $roots.Contains($library)) { $roots.Add($library) }
        }
    }
    $roots
}

function Get-GogPaths {
    $paths = New-Object Collections.Generic.List[string]
    foreach ($key in @('HKLM:\SOFTWARE\WOW6432Node\GOG.com\Games', 'HKLM:\SOFTWARE\GOG.com\Games',
            'HKCU:\SOFTWARE\GOG.com\Games')) {
        if (-not (Test-Path -LiteralPath $key)) { continue }
        foreach ($entry in @(Get-ChildItem -LiteralPath $key -ErrorAction SilentlyContinue)) {
            $value = Get-ItemProperty -LiteralPath $entry.PSPath -Name 'path' -ErrorAction SilentlyContinue
            if ($value -and $value.path -and -not $paths.Contains($value.path)) { $paths.Add($value.path) }
        }
    }
    foreach ($drive in @(Get-PSDrive -PSProvider FileSystem -ErrorAction SilentlyContinue)) {
        $root = Join-Path $drive.Root 'GOG Games'
        if (-not (Test-Path -LiteralPath $root)) { continue }
        foreach ($child in @(Get-ChildItem -LiteralPath $root -Directory -ErrorAction SilentlyContinue)) {
            if (-not $paths.Contains($child.FullName)) { $paths.Add($child.FullName) }
        }
    }
    $paths
}

function Find-Game {
    if ($GamePath) {
        $path = [IO.Path]::GetFullPath($GamePath)
        if (-not (Test-GameFolder $path)) {
            throw "Not a KOTOR install (needs chitin.key and one stream folder): $path"
        }
        return [pscustomobject]@{ Path = $path.TrimEnd('\'); Source = 'GamePath' }
    }
    $found = New-Object Collections.Generic.List[object]
    foreach ($root in @(Get-SteamRoots)) {
        foreach ($leaf in @('swkotor', 'swkotor2')) {
            $candidate = Join-Path $root "steamapps\common\$leaf"
            if (Test-GameFolder $candidate) { $found.Add([pscustomobject]@{ Path = $candidate; Source = 'steam' }) }
        }
    }
    foreach ($candidate in @(Get-GogPaths)) {
        if (Test-GameFolder $candidate) { $found.Add([pscustomobject]@{ Path = $candidate; Source = 'gog' }) }
    }
    if ($found.Count -eq 0) {
        throw 'No KOTOR install found. Pass -GamePath or set KOTOR_GAME.'
    }
    foreach ($candidate in $found) {
        if (Test-Path -LiteralPath (Join-Path $candidate.Path 'streamwaves')) { return $candidate }
    }
    return $found[0]
}

function Resolve-Scenes {
    $available = @(Get-ChildItem -LiteralPath $sceneDir -Filter '*.cmds' | Sort-Object Name)
    if ($available.Count -eq 0) { throw "No scene scripts in $sceneDir" }
    if ($Quick) {
        return @($available | Select-Object -First 2)
    }
    if (-not $Scenes -or $Scenes.Count -eq 0) { return $available }
    $picked = New-Object Collections.Generic.List[object]
    foreach ($name in $Scenes) {
        $leaf = Split-Path -Leaf $name
        $match = $available | Where-Object { $_.Name -eq $leaf -or $_.BaseName -eq ($leaf -replace '\.cmds$', '') } |
            Select-Object -First 1
        if (-not $match) { throw "Unknown scene '$name'. Known: $(($available | ForEach-Object { $_.BaseName }) -join ', ')" }
        if (-not $picked.Contains($match)) { $picked.Add($match) }
    }
    $picked
}

# A scene script opens with "# key: value" lines: title, shows, look, compare (the A/B profiles it runs).
function Get-SceneInfo([string]$Path) {
    $lines = @(Get-Content -LiteralPath $Path)
    $info = [ordered]@{ title = ''; shows = ''; look = ''; compare = @(); captures = 0 }
    foreach ($line in $lines) {
        if ($line -match '^#\s*(title|shows|look|compare)\s*:\s*(.*)$') {
            if ($Matches[1] -eq 'compare') { $info.compare = @($Matches[2] -split '[,\s]+' | Where-Object { $_ }) }
            else { $info[$Matches[1]] = $Matches[2].Trim() }
        }
        if ($line -match '^\s*capture\s') { $info.captures++ }
    }
    foreach ($name in $info.compare) {
        if ($knownProfiles -notcontains $name) { throw "$Path compares unknown profile '$name'" }
    }
    $info
}

function Get-TgaInfo([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path)) { return $null }
    $bytes = [IO.File]::ReadAllBytes($Path)
    if ($bytes.Length -le 18) { return $null }
    $sum = 0L
    $count = 0
    for ($i = 18; $i -lt $bytes.Length; $i += 97) { $sum += $bytes[$i]; $count++ }
    [pscustomobject]@{
        Bytes  = $bytes.Length
        Width  = $bytes[12] + 256 * $bytes[13]
        Height = $bytes[14] + 256 * $bytes[15]
        Mean   = if ($count -gt 0) { [math]::Round($sum / [double]$count, 2) } else { 0 }
    }
}

function Get-TgaMeanDiff([string]$A, [string]$B) {
    if (-not (Test-Path -LiteralPath $A) -or -not (Test-Path -LiteralPath $B)) { return $null }
    $x = [IO.File]::ReadAllBytes($A)
    $y = [IO.File]::ReadAllBytes($B)
    if ($x.Length -ne $y.Length -or $x.Length -le 18) { return $null }
    $sum = 0L
    for ($i = 18; $i -lt $x.Length; $i += 13) { $sum += [math]::Abs($x[$i] - $y[$i]) }
    [math]::Round($sum / [double](($x.Length - 18) / 13), 2)
}

function Get-FrameStats([string]$TracePath) {
    if (-not (Test-Path -LiteralPath $TracePath)) { return $null }
    $text = Get-Content -LiteralPath $TracePath -Raw
    $durations = @([regex]::Matches($text, '"dur":(\d+)') | ForEach-Object { [int]$_.Groups[1].Value })
    if ($durations.Count -lt 10) { return $null }
    $ms = @($durations | ForEach-Object { $_ / 1000.0 } | Sort-Object)
    $average = ($ms | Measure-Object -Average).Average
    $lowCount = [math]::Max(1, [int][math]::Ceiling($ms.Count * 0.01))
    $low = ($ms | Select-Object -Last $lowCount | Measure-Object -Average).Average
    [pscustomobject]@{
        Frames  = $ms.Count
        AvgMs   = [math]::Round($average, 3)
        Fps     = [math]::Round(1000 / $average, 1)
        P95Ms   = [math]::Round($ms[[math]::Min($ms.Count - 1, [int][math]::Floor($ms.Count * 0.95))], 3)
        P99Ms   = [math]::Round($ms[[math]::Min($ms.Count - 1, [int][math]::Ceiling($ms.Count * 0.99))], 3)
        Low1Ms  = [math]::Round($low, 3)
        Low1Fps = [math]::Round(1000 / $low, 1)
    }
}

function Save-Summary([string]$Path, $Summary) {
    $Summary | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $Path -Encoding utf8
}

function Invoke-EngineRun([string]$Engine, [string]$Game, [string]$WorkDir, [string]$SceneFile, [string]$Profile, [string]$TracePath) {
    $flags = @($profileFlags[$Profile])
    $unsupported = New-Object Collections.Generic.List[string]
    $base = @('--game', $Game, '--width', "$Width", '--height', "$Height", '--fullscreen', '0', '--vsync', '0',
        '--maxfps', '0', '--headless', '1', '--commands-file', $SceneFile, '--frametrace', $TracePath)
    $out = Join-Path $WorkDir 'stdout.txt'
    $err = Join-Path $WorkDir 'stderr.txt'
    for ($attempt = 0; $attempt -le 8; $attempt++) {
        $arguments = @($base) + @($flags)
        $line = ($arguments | ForEach-Object { if ($_ -match '\s') { '"' + $_ + '"' } else { $_ } }) -join ' '
        $process = Start-Process -FilePath $Engine -ArgumentList $line -WorkingDirectory $WorkDir -PassThru `
            -RedirectStandardOutput $out -RedirectStandardError $err
        $null = $process.Handle
        if (-not $process.WaitForExit($TimeoutSec * 1000)) {
            $process.Kill()
            return [pscustomobject]@{ ExitCode = -1; TimedOut = $true; Args = $line; Unsupported = $unsupported }
        }
        # An engine older than a flag answers "unrecognised option '--x'": drop that pair and try again.
        $errorText = [string](Get-Content -LiteralPath $err -Raw -ErrorAction SilentlyContinue)
        $unknown = [regex]::Match($errorText, "unrecognised option '(?<flag>--[^']+)'")
        if ($unknown.Success -and ($flags -contains $unknown.Groups['flag'].Value)) {
            $index = [array]::IndexOf($flags, $unknown.Groups['flag'].Value)
            $unsupported.Add($unknown.Groups['flag'].Value)
            $head = if ($index -gt 0) { @($flags[0..($index - 1)]) } else { @() }
            $rest = if ($index + 1 -lt $flags.Count) { @($flags[($index + 1)..($flags.Count - 1)]) } else { @() }
            $flags = @($head) + @($rest)
            continue
        }
        return [pscustomobject]@{ ExitCode = $process.ExitCode; TimedOut = $false; Args = $line; Unsupported = $unsupported }
    }
    $line = ($base + $flags | ForEach-Object { if ($_ -match '\s') { '"' + $_ + '"' } else { $_ } }) -join ' '
    return [pscustomobject]@{ ExitCode = -2; TimedOut = $false; Args = $line; Unsupported = $unsupported }
}

function Invoke-SceneRun([string]$Engine, [string]$Game, [string]$Profile, [string]$SceneName, [string]$SceneFile, [string]$WorkDir) {
    $shotsDir = Join-Path $WorkDir 'shots'
    $null = New-Item -ItemType Directory -Force -Path $shotsDir
    Copy-Item -LiteralPath (Join-Path (Split-Path -Parent $Engine) 'shaderpack.erf') -Destination $WorkDir -Force
    $trace = Join-Path $WorkDir 'trace.json'
    $result = Invoke-EngineRun $Engine $Game $WorkDir $SceneFile $Profile $trace

    $shots = New-Object Collections.Generic.List[object]
    foreach ($file in @(Get-ChildItem -LiteralPath $shotsDir -Filter '*.tga' -ErrorAction SilentlyContinue | Sort-Object Name)) {
        $info = Get-TgaInfo $file.FullName
        $png = [IO.Path]::ChangeExtension($file.FullName, '.png')
        $converted = $null
        try { & $converter -In $file.FullName -Out $png; $converted = $png } catch { $converted = $null }
        $shots.Add([pscustomobject]@{
            Name = $file.BaseName
            Tga  = $file.Name
            Png  = if ($converted) { Split-Path -Leaf $png } else { $null }
            Bytes = if ($info) { $info.Bytes } else { 0 }
            Width = if ($info) { $info.Width } else { 0 }
            Height = if ($info) { $info.Height } else { 0 }
            Mean = if ($info) { $info.Mean } else { 0 }
            DiffVsClassic = $null
        })
    }

    [pscustomobject]@{
        Scene = $SceneName
        Profile = $Profile
        ExitCode = $result.ExitCode
        TimedOut = $result.TimedOut
        Args = $result.Args
        UnsupportedFlags = @($result.Unsupported)
        Trace = 'trace.json'
        Timings = Get-FrameStats $trace
        Shots = $shots
        Ok = ($result.ExitCode -eq 0 -and -not $result.TimedOut -and $shots.Count -ge 1)
    }
}

function Invoke-Suite {
    if (-not (Test-Path -LiteralPath $EnginePath -PathType Leaf)) { throw "Engine not found: $EnginePath (build it first)" }
    $engine = (Resolve-Path -LiteralPath $EnginePath).Path
    if (-not (Test-Path -LiteralPath (Join-Path (Split-Path -Parent $engine) 'shaderpack.erf'))) {
        throw "shaderpack.erf is missing beside $engine"
    }
    $game = Find-Game
    $sceneFiles = @(Resolve-Scenes)
    if ($sceneFiles.Count -eq 0) { throw 'No scenes selected' }
    if ($Profiles.Count -eq 0) { throw 'No profiles selected' }
    $previous = $null
    if ($CompareWith) {
        $previousSummary = Join-Path $CompareWith 'summary.json'
        if (-not (Test-Path -LiteralPath $previousSummary)) { throw "No summary.json in $CompareWith" }
        $previous = Get-Content -LiteralPath $previousSummary -Raw | ConvertFrom-Json
    }
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    $runRoot = Join-Path $OutRoot $stamp
    $engineHash = Get-Sha256 $engine

    Write-Host ("Engine: {0}" -f $engine)
    Write-Host ("Game:   {0} ({1})" -f $game.Path, $game.Source)
    Write-Host ("Run:    {0}" -f $runRoot)
    Write-Host ("Matrix: {0} scene(s) x {1} profile(s) at {2}x{3}" -f $sceneFiles.Count, $Profiles.Count, $Width, $Height)
    $sceneInfo = @{}
    foreach ($scene in $sceneFiles) { $sceneInfo[$scene.BaseName] = Get-SceneInfo $scene.FullName }
    # A scene runs classic, showcase and the A/B profiles it names; -Profiles narrows that further.
    function Test-RunWanted($Profile, $Scene) {
        ($Profile -eq 'classic' -or $Profile -eq 'showcase' -or $sceneInfo[$Scene.BaseName].compare -contains $Profile)
    }
    foreach ($profile in $Profiles) {
        foreach ($scene in $sceneFiles) {
            if (-not (Test-RunWanted $profile $scene)) { continue }
            Write-PlanLine ("run {0} / {1}  [{2}]" -f $scene.BaseName, $profile, ($profileFlags[$profile] -join ' '))
        }
    }
    if ($DryRun) {
        Write-Host ''
        Write-Host 'Dry run: nothing written.'
        return 0
    }

    $null = New-Item -ItemType Directory -Force -Path $runRoot
    $runs = New-Object Collections.Generic.List[object]
    foreach ($profile in $Profiles) {
        foreach ($scene in $sceneFiles) {
            if (-not (Test-RunWanted $profile $scene)) { continue }
            $work = Join-Path $runRoot "$profile\$($scene.BaseName)"
            $null = New-Item -ItemType Directory -Force -Path $work
            Write-Host ("run {0} / {1} ..." -f $scene.BaseName, $profile) -NoNewline
            $result = Invoke-SceneRun $engine $game.Path $profile $scene.BaseName $scene.FullName $work
            $note = if ($result.UnsupportedFlags.Count -gt 0) { ' (dropped ' + ($result.UnsupportedFlags -join ', ') + ')' } else { '' }
            Write-Host (" exit {0}{1}" -f $result.ExitCode, $note)
            $result | Select-Object Scene, Profile, ExitCode, TimedOut, Args, UnsupportedFlags, Timings, Ok |
                ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $work 'meta.json') -Encoding utf8
            $runs.Add($result)
        }
    }

    # Pixel difference against the classic profile's same viewpoint, once every run is in.
    $classicByScene = @{}
    foreach ($run in $runs) { if ($run.Profile -eq 'classic') { $classicByScene[$run.Scene] = $run } }
    foreach ($run in $runs) {
        if ($run.Profile -eq 'classic' -or -not $classicByScene.ContainsKey($run.Scene)) { continue }
        $reference = $classicByScene[$run.Scene]
        foreach ($shot in $run.Shots) {
            $other = $reference.Shots | Where-Object { $_.Name -eq $shot.Name } | Select-Object -First 1
            if (-not $other) { continue }
            $shot.DiffVsClassic = Get-TgaMeanDiff `
                (Join-Path $runRoot "$($run.Profile)\$($run.Scene)\shots\$($shot.Tga)") `
                (Join-Path $runRoot "classic\$($run.Scene)\shots\$($other.Tga)")
        }
    }

    $failures = New-Object Collections.Generic.List[string]
    foreach ($run in $runs) {
        $where = "$($run.Scene)/$($run.Profile)"
        if ($run.TimedOut) { $failures.Add("${where}: timed out") }
        elseif ($run.ExitCode -ne 0) { $failures.Add("${where}: exit code $($run.ExitCode)") }
        $expected = $sceneInfo[$run.Scene].captures
        if ($run.Shots.Count -lt $expected) { $failures.Add("${where}: $($run.Shots.Count) capture(s), expected $expected") }
        foreach ($shot in $run.Shots) {
            if ($shot.Bytes -le 0) { $failures.Add("${where}/$($shot.Name): empty capture"); continue }
            if ($shot.Width -ne $Width -or $shot.Height -ne $Height) {
                $failures.Add("${where}/$($shot.Name): $($shot.Width)x$($shot.Height), expected ${Width}x${Height}")
            }
            if ($shot.Mean -lt 4) { $failures.Add("${where}/$($shot.Name): black frame (mean $($shot.Mean))") }
        }
        if (-not $run.Timings) { $failures.Add("${where}: no frame trace") }
        elseif ($run.Timings.Frames -lt 60) { $failures.Add("${where}: only $($run.Timings.Frames) traced frames") }
    }

    $compare = $null
    if ($previous) {
        $pairs = New-Object Collections.Generic.List[object]
        foreach ($run in $runs) {
            $old = @($previous.runs | Where-Object { $_.scene -eq $run.Scene -and $_.profile -eq $run.Profile }) | Select-Object -First 1
            if (-not $old -or -not $run.Timings -or -not $old.timings) { continue }
            $pairs.Add([ordered]@{
                scene = $run.Scene; profile = $run.Profile
                fpsNow = $run.Timings.Fps; fpsBefore = $old.timings.fps
                avgMsNow = $run.Timings.AvgMs; avgMsBefore = $old.timings.avgMs
                low1MsNow = $run.Timings.Low1Ms; low1MsBefore = $old.timings.low1Ms
            })
        }
        $compare = [ordered]@{ runDir = (Resolve-Path -LiteralPath $CompareWith).Path; pairs = $pairs }
    }

    $summary = [ordered]@{
        schemaVersion = 1
        createdAt     = (Get-Date).ToUniversalTime().ToString('o')
        engine        = $engine
        engineSha256  = $engineHash
        game          = $game.Path
        gameSource    = $game.Source
        width         = $Width
        height        = $Height
        quick         = [bool]$Quick
        profiles      = @($Profiles)
        scenes        = @($sceneFiles | ForEach-Object { $_.BaseName })
        sceneInfo     = $sceneInfo
        runs          = $runs
        compare       = $compare
        gate          = [ordered]@{ passed = ($failures.Count -eq 0); failures = $failures }
    }
    $summaryPath = Join-Path $runRoot 'summary.json'
    Save-Summary $summaryPath $summary

    if (-not $SkipReport) {
        # A hashtable: an array splat would pass '-RunDir' to the script as a positional value.
        $reportArgs = @{ RunDir = $runRoot }
        if ($compare) { $reportArgs.CompareWith = $compare.runDir }
        & $reportScript @reportArgs
    }

    Write-Host ''
    Write-Host ("Summary: {0}" -f $summaryPath)
    if ($failures.Count -gt 0) {
        Write-Host ("FAIL: {0} check(s)" -f $failures.Count) -ForegroundColor Red
        foreach ($failure in $failures) { Write-Host ("  {0}" -f $failure) -ForegroundColor Red }
        return 1
    }
    Write-Host ("PASS: {0} run(s), captures and frame traces sound" -f $runs.Count) -ForegroundColor Green
    return 0
}

try {
    exit (Invoke-Suite)
} catch {
    Write-Host ''
    Write-Host ("FAIL: {0}" -f $_.Exception.Message) -ForegroundColor Red
    exit 1
}
