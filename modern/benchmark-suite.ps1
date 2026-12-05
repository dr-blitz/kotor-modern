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
  time/FPS, 1 % low, p95 and p99, a mean channel value per capture (non-black proof), static-camera flicker
  (frame-to-frame luminance delta across flicker-* captures) and pixel differences against both the classic
  profile and an optional -CompareWith baseline run, writes summary.json, and builds report.html through
  benchmarks\build-report.ps1.

  The game folder is only read. Everything written goes below the run folder.

  -Quick is the regression gate: the first two scenes, classic against showcase, and the suite fails (exit 1) when
  a run does not exit cleanly, a capture is missing or black, or a trace has too few frames. Profiling
  numbers are machine-dependent, so the gate checks those structural facts, not a frame-time target. With
  -CompareWith and -CheckClassicZeroDiff, the gate also fails if any classic-profile capture drifts from the
  baseline.

  Profiles: classic (--pbr 0 --lighting 0), showcase (every modern lighting feature, tuned), and one
  showcase-no* profile per feature, generated from the showcase flags with that one feature off. A scene
  runs classic, showcase and the profiles its header lists in "# compare:". An engine that predates a flag
  is handled: an "unrecognised option" answer drops that flag and the run is retried, and summary.json
  records it.

.PARAMETER GamePath
  The KOTOR 1 install. Default is $env:KOTOR_GAME, otherwise Steam and GOG installs are searched for.

.PARAMETER Kotor2Path
  Optional KOTOR 2 install for `# game: k2` scenes. Default is $env:KOTOR2_GAME, otherwise Steam and GOG installs
  are searched for.

.PARAMETER CheckClassicZeroDiff
  With -CompareWith, fail the gate if any non-flicker capture under the classic profile differs from the baseline.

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
    [string]$Kotor2Path = $env:KOTOR2_GAME,
    [string]$EnginePath,
    [string[]]$Profiles,
    [string[]]$Scenes,
    [switch]$Quick,
    [string]$CompareWith,
    [switch]$CheckClassicZeroDiff,
    [string]$OutRoot,
    [int]$Width = 1920,
    [int]$Height = 1080,
    [int]$TimeoutSec = 180,
    [switch]$DryRun,
    [switch]$SkipReport
)
$ErrorActionPreference = 'Stop'
$script:ExplicitProfiles = $PSBoundParameters.ContainsKey('Profiles')
. (Join-Path $PSScriptRoot 'steam-libraries.ps1')

# The showcase look as flag/value pairs, in command-line order. The A/B profiles are generated from it.
$showcaseFlags = [ordered]@{
    '--pbr' = '1'; '--lighting' = '1'; '--exposure' = '0.2'; '--auto-exposure' = '0'; '--ssao' = '1'; '--ssr' = '0'; '--bloom' = '1'
    '--fxaa' = '1'; '--taa' = '0'; '--sharpen' = '1'; '--shadowres' = '2'; '--shadowsoftness' = '1.5'; '--ssgi' = '1.5'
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
    'showcase-taa'          = [ordered]@{ '--fxaa' = '0'; '--taa' = '1'; '--auto-exposure' = '1' }
    'showcase-high'         = [ordered]@{ '--fxaa' = '0'; '--taa' = '1'; '--auto-exposure' = '1'; '--render-scale' = '1.5' }
    'showcase-rt'           = [ordered]@{ '--fxaa' = '0'; '--taa' = '1'; '--auto-exposure' = '1'; '--rt-shadows' = '1' }
    'showcase-ssr'          = [ordered]@{ '--fxaa' = '0'; '--taa' = '1'; '--auto-exposure' = '1'; '--ssr' = '1' }
    'showcase-rt-reflect'   = [ordered]@{ '--fxaa' = '0'; '--taa' = '1'; '--auto-exposure' = '1'; '--rt-reflections' = '1' }
    'showcase-rt-both'      = [ordered]@{ '--fxaa' = '0'; '--taa' = '1'; '--auto-exposure' = '1'; '--rt-shadows' = '1'; '--rt-reflections' = '1' }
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

function Test-K1Folder([string]$Path) {
    (Test-GameFolder $Path) -and (Test-Path -LiteralPath (Join-Path $Path 'streamwaves'))
}

function Test-K2Folder([string]$Path) {
    (Test-GameFolder $Path) -and (Test-Path -LiteralPath (Join-Path $Path 'streamvoice'))
}

function Find-Games {
    $k1 = $null
    $k2 = $null

    if ($GamePath) {
        $path = [IO.Path]::GetFullPath($GamePath).TrimEnd('\')
        if (-not (Test-GameFolder $path)) {
            throw "Not a KOTOR install (needs chitin.key and one stream folder): $path"
        }
        if (Test-K1Folder $path) {
            $k1 = [pscustomobject]@{ Path = $path; Source = 'GamePath' }
        } elseif (-not $Kotor2Path) {
            $k2 = [pscustomobject]@{ Path = $path; Source = 'GamePath' }
        }
    }
    if ($Kotor2Path) {
        $path2 = [IO.Path]::GetFullPath($Kotor2Path).TrimEnd('\')
        if (-not (Test-K2Folder $path2)) {
            throw "Not a KOTOR 2 install (needs chitin.key and streamvoice): $path2"
        }
        $k2 = [pscustomobject]@{ Path = $path2; Source = 'Kotor2Path' }
    }

    $candidates = New-Object Collections.Generic.List[object]
    foreach ($root in @(Get-SteamRoots)) {
        foreach ($leaf in @('swkotor', 'Knights of the Old Republic II', 'swkotor2')) {
            $candidate = Join-Path $root "steamapps\common\$leaf"
            if (Test-GameFolder $candidate) { $candidates.Add([pscustomobject]@{ Path = $candidate; Source = 'steam' }) }
        }
    }
    foreach ($candidate in @(Get-GogPaths)) {
        if (Test-GameFolder $candidate) { $candidates.Add([pscustomobject]@{ Path = $candidate; Source = 'gog' }) }
    }
    foreach ($candidate in $candidates) {
        if (-not $k1 -and (Test-K1Folder $candidate.Path)) { $k1 = $candidate }
        if (-not $k2 -and (Test-K2Folder $candidate.Path)) { $k2 = $candidate }
    }
    [pscustomobject]@{ K1 = $k1; K2 = $k2 }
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

# A scene script opens with "# key: value" lines: title, shows, look, game (k1|k2), compare (the A/B profiles it runs).
function Get-SceneInfo([string]$Path) {
    $lines = @(Get-Content -LiteralPath $Path)
    $info = [ordered]@{ title = ''; shows = ''; look = ''; game = 'k1'; compare = @(); captures = 0 }
    foreach ($line in $lines) {
        if ($line -match '^#\s*(title|shows|look|game|compare)\s*:\s*(.*)$') {
            if ($Matches[1] -eq 'compare') {
                $info.compare = @($Matches[2] -split '[,\s]+' | Where-Object { $_ })
            } elseif ($Matches[1] -eq 'game') {
                $g = $Matches[2].Trim().ToLowerInvariant()
                if ($g -ne 'k1' -and $g -ne 'k2') { throw "$Path declares unknown game '$g' (expected k1 or k2)" }
                $info.game = $g
            } else {
                $info[$Matches[1]] = $Matches[2].Trim()
            }
        }
        if ($line -match '^\s*capture\s') { $info.captures++ }
    }
    foreach ($name in $info.compare) {
        if ($knownProfiles -notcontains $name) { throw "$Path compares unknown profile '$name'" }
    }
    $info
}

Add-Type -TypeDefinition @'
using System;
using System.IO;

public sealed class KotorTgaInfo {
    public long Bytes;
    public int Width;
    public int Height;
    public double Mean;
}

public sealed class KotorTgaDiff {
    public double MeanDiff;
    public int MaxDiff;
    public double ChangedPct;
}

public sealed class KotorFlickerStats {
    public int Frames;
    public int Pairs;
    public double MeanLumaDelta;
    public double MaxPairDelta;
}

public static class KotorTgaMetrics {
    private static bool TryReadImage(string path, out byte[] data, out int offset, out int width, out int height, out int step) {
        data = null; offset = 0; width = 0; height = 0; step = 0;
        if (string.IsNullOrEmpty(path) || !File.Exists(path)) return false;
        data = File.ReadAllBytes(path);
        if (data.Length <= 18) return false;
        int idLen = data[0];
        int imageType = data[2];
        if (imageType != 2 && imageType != 3) return false;
        width = data[12] + 256 * data[13];
        height = data[14] + 256 * data[15];
        int bpp = data[16];
        if (width <= 0 || height <= 0 || (bpp != 24 && bpp != 32)) return false;
        step = bpp / 8;
        offset = 18 + idLen;
        long need = (long)offset + (long)width * height * step;
        return data.Length >= need;
    }

    public static KotorTgaInfo GetInfo(string path) {
        byte[] data; int off; int w; int h; int step;
        if (!TryReadImage(path, out data, out off, out w, out h, out step)) {
            if (!File.Exists(path)) return null;
            byte[] raw = File.ReadAllBytes(path);
            if (raw.Length <= 18) return null;
            KotorTgaInfo fallback = new KotorTgaInfo();
            fallback.Bytes = raw.Length;
            fallback.Width = raw[12] + 256 * raw[13];
            fallback.Height = raw[14] + 256 * raw[15];
            long sum = 0; int cnt = 0;
            for (int i = 18; i < raw.Length; i += 97) { sum += raw[i]; cnt++; }
            fallback.Mean = cnt > 0 ? Math.Round(sum / (double)cnt, 2) : 0.0;
            return fallback;
        }
        long pixels = (long)w * h;
        long total = 0;
        int pos = off;
        for (long i = 0; i < pixels; i++) {
            total += data[pos] + data[pos + 1] + data[pos + 2];
            pos += step;
        }
        KotorTgaInfo info = new KotorTgaInfo();
        info.Bytes = data.Length;
        info.Width = w;
        info.Height = h;
        info.Mean = Math.Round(total / (3.0 * pixels), 2);
        return info;
    }

    public static KotorTgaDiff GetDiff(string pathA, string pathB) {
        byte[] a, b; int offA, offB, wA, wB, hA, hB, stepA, stepB;
        if (!TryReadImage(pathA, out a, out offA, out wA, out hA, out stepA)) return null;
        if (!TryReadImage(pathB, out b, out offB, out wB, out hB, out stepB)) return null;
        if (wA != wB || hA != hB) return null;
        long pixels = (long)wA * hA;
        long sum = 0;
        int maxDiff = 0;
        long changed = 0;
        int pA = offA, pB = offB;
        for (long i = 0; i < pixels; i++) {
            int db = Math.Abs(a[pA] - b[pB]);
            int dg = Math.Abs(a[pA + 1] - b[pB + 1]);
            int dr = Math.Abs(a[pA + 2] - b[pB + 2]);
            sum += db + dg + dr;
            int mx = db > dg ? (db > dr ? db : dr) : (dg > dr ? dg : dr);
            if (mx > maxDiff) maxDiff = mx;
            if (mx > 1) changed++;
            pA += stepA;
            pB += stepB;
        }
        KotorTgaDiff res = new KotorTgaDiff();
        res.MeanDiff = Math.Round(sum / (3.0 * pixels), 3);
        res.MaxDiff = maxDiff;
        res.ChangedPct = Math.Round((100.0 * changed) / pixels, 2);
        return res;
    }

    public static KotorFlickerStats GetFlicker(string[] paths) {
        if (paths == null || paths.Length < 2) return null;
        double sumPair = 0.0;
        double maxPair = 0.0;
        int pairCount = 0;
        byte[] prevData = null; int prevOff = 0, prevW = 0, prevH = 0, prevStep = 0;
        for (int idx = 0; idx < paths.Length; idx++) {
            byte[] curData; int curOff, curW, curH, curStep;
            if (!TryReadImage(paths[idx], out curData, out curOff, out curW, out curH, out curStep)) return null;
            if (prevData != null) {
                if (curW != prevW || curH != prevH) return null;
                long pixels = (long)curW * curH;
                double deltaSum = 0.0;
                int pA = prevOff, pB = curOff;
                for (long i = 0; i < pixels; i++) {
                    double lA = 0.0722 * prevData[pA] + 0.7152 * prevData[pA + 1] + 0.2126 * prevData[pA + 2];
                    double lB = 0.0722 * curData[pB] + 0.7152 * curData[pB + 1] + 0.2126 * curData[pB + 2];
                    deltaSum += Math.Abs(lB - lA);
                    pA += prevStep;
                    pB += curStep;
                }
                double pairMean = deltaSum / pixels;
                sumPair += pairMean;
                if (pairMean > maxPair) maxPair = pairMean;
                pairCount++;
            }
            prevData = curData; prevOff = curOff; prevW = curW; prevH = curH; prevStep = curStep;
        }
        if (pairCount == 0) return null;
        KotorFlickerStats stats = new KotorFlickerStats();
        stats.Frames = paths.Length;
        stats.Pairs = pairCount;
        stats.MeanLumaDelta = Math.Round(sumPair / pairCount, 4);
        stats.MaxPairDelta = Math.Round(maxPair, 4);
        return stats;
    }
}
'@

function Get-TgaInfo([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path)) { return $null }
    [KotorTgaMetrics]::GetInfo($Path)
}

function Get-TgaDiff([string]$A, [string]$B) {
    if (-not (Test-Path -LiteralPath $A) -or -not (Test-Path -LiteralPath $B)) { return $null }
    [KotorTgaMetrics]::GetDiff($A, $B)
}

function Get-FlickerStats([string[]]$Paths) {
    if (-not $Paths -or $Paths.Count -lt 2) { return $null }
    [KotorTgaMetrics]::GetFlicker($Paths)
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

function Invoke-SceneRun([string]$Engine, [string]$Game, [string]$GameKey, [string]$Profile, [string]$SceneName, [string]$SceneFile, [string]$WorkDir) {
    $shotsDir = Join-Path $WorkDir 'shots'
    $null = New-Item -ItemType Directory -Force -Path $shotsDir
    Copy-Item -LiteralPath (Join-Path (Split-Path -Parent $Engine) 'shaderpack.erf') -Destination $WorkDir -Force
    $trace = Join-Path $WorkDir 'trace.json'
    $result = Invoke-EngineRun $Engine $Game $WorkDir $SceneFile $Profile $trace

    $shots = New-Object Collections.Generic.List[object]
    $flickerPaths = New-Object Collections.Generic.List[string]
    foreach ($file in @(Get-ChildItem -LiteralPath $shotsDir -Filter '*.tga' -ErrorAction SilentlyContinue | Sort-Object Name)) {
        $info = Get-TgaInfo $file.FullName
        $isFlicker = ($file.BaseName -match '^flicker-\d+$')
        if ($isFlicker) { $flickerPaths.Add($file.FullName) }
        $png = [IO.Path]::ChangeExtension($file.FullName, '.png')
        $converted = $null
        if (-not $isFlicker) {
            try { & $converter -In $file.FullName -Out $png; $converted = $png } catch { $converted = $null }
        }
        $shots.Add([pscustomobject]@{
            Name           = $file.BaseName
            Tga            = $file.Name
            Png            = if ($converted) { Split-Path -Leaf $png } else { $null }
            IsFlicker      = [bool]$isFlicker
            Bytes          = if ($info) { $info.Bytes } else { 0 }
            Width          = if ($info) { $info.Width } else { 0 }
            Height         = if ($info) { $info.Height } else { 0 }
            Mean           = if ($info) { $info.Mean } else { 0 }
            DiffVsClassic  = $null
            DiffVsBaseline = $null
        })
    }

    $flicker = if ($flickerPaths.Count -ge 2) { Get-FlickerStats @($flickerPaths.ToArray()) } else { $null }

    [pscustomobject]@{
        Scene            = $SceneName
        Game             = $GameKey
        Profile          = $Profile
        ExitCode         = $result.ExitCode
        TimedOut         = $result.TimedOut
        Args             = $result.Args
        UnsupportedFlags = @($result.Unsupported)
        Trace            = 'trace.json'
        Timings          = Get-FrameStats $trace
        Flicker          = $flicker
        Shots            = $shots
        Ok               = ($result.ExitCode -eq 0 -and -not $result.TimedOut -and $shots.Count -ge 1)
    }
}

function Invoke-Suite {
    if (-not (Test-Path -LiteralPath $EnginePath -PathType Leaf)) { throw "Engine not found: $EnginePath (build it first)" }
    $engine = (Resolve-Path -LiteralPath $EnginePath).Path
    if (-not (Test-Path -LiteralPath (Join-Path (Split-Path -Parent $engine) 'shaderpack.erf'))) {
        throw "shaderpack.erf is missing beside $engine"
    }
    $games = Find-Games
    if (-not $games.K1 -and -not $games.K2) {
        throw 'No KOTOR install found. Pass -GamePath or set KOTOR_GAME.'
    }
    $requestedScenes = @(Resolve-Scenes)
    if ($requestedScenes.Count -eq 0) { throw 'No scenes selected' }
    if ($Profiles.Count -eq 0) { throw 'No profiles selected' }

    $sceneInfo = @{}
    $activeScenes = New-Object Collections.Generic.List[object]
    $explicitScenes = [bool]($Scenes -and $Scenes.Count -gt 0)
    foreach ($scene in $requestedScenes) {
        $info = Get-SceneInfo $scene.FullName
        if ($info.game -eq 'k1' -and -not $games.K1) {
            throw "Scene '$($scene.BaseName)' requires KOTOR 1, which was not found. Pass -GamePath or set KOTOR_GAME."
        }
        if ($info.game -eq 'k2' -and -not $games.K2) {
            if ($explicitScenes) {
                throw "Scene '$($scene.BaseName)' requires KOTOR 2, which was not found. Pass -Kotor2Path or set KOTOR2_GAME."
            }
            Write-Warning ("Skipping K2 scene '{0}': no KOTOR 2 install found (pass -Kotor2Path or set KOTOR2_GAME)." -f $scene.BaseName)
            continue
        }
        $sceneInfo[$scene.BaseName] = $info
        $activeScenes.Add($scene)
    }
    $sceneFiles = @($activeScenes.ToArray())
    if ($sceneFiles.Count -eq 0) { throw 'No runnable scenes selected' }

    $previous = $null
    $baselineRoot = $null
    if ($CompareWith) {
        $baselineRoot = (Resolve-Path -LiteralPath $CompareWith).Path
        $previousSummary = Join-Path $baselineRoot 'summary.json'
        if (-not (Test-Path -LiteralPath $previousSummary)) { throw "No summary.json in $CompareWith" }
        $previous = Get-Content -LiteralPath $previousSummary -Raw | ConvertFrom-Json
    }
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    $runRoot = Join-Path $OutRoot $stamp
    $engineHash = Get-Sha256 $engine

    Write-Host ("Engine: {0}" -f $engine)
    if ($games.K1) { Write-Host ("Game K1: {0} ({1})" -f $games.K1.Path, $games.K1.Source) }
    if ($games.K2) { Write-Host ("Game K2: {0} ({1})" -f $games.K2.Path, $games.K2.Source) }
    Write-Host ("Run:    {0}" -f $runRoot)
    Write-Host ("Matrix: {0} scene(s) x {1} profile(s) at {2}x{3}" -f $sceneFiles.Count, $Profiles.Count, $Width, $Height)

    # A scene runs classic, showcase and the A/B profiles it names; explicit -Profiles runs across all selected scenes.
    function Test-RunWanted($Profile, $Scene) {
        ($script:ExplicitProfiles -or $Profile -eq 'classic' -or $Profile -eq 'showcase' -or $sceneInfo[$Scene.BaseName].compare -contains $Profile)
    }
    foreach ($profile in $Profiles) {
        foreach ($scene in $sceneFiles) {
            if (-not (Test-RunWanted $profile $scene)) { continue }
            $gk = $sceneInfo[$scene.BaseName].game
            Write-PlanLine ("run {0} [{1}] / {2}  [{3}]" -f $scene.BaseName, $gk, $profile, ($profileFlags[$profile] -join ' '))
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
            $gk = $sceneInfo[$scene.BaseName].game
            $targetGame = if ($gk -eq 'k2') { $games.K2 } else { $games.K1 }
            $work = Join-Path $runRoot "$profile\$($scene.BaseName)"
            $null = New-Item -ItemType Directory -Force -Path $work
            Write-Host ("run {0} [{1}] / {2} ..." -f $scene.BaseName, $gk, $profile) -NoNewline
            $result = Invoke-SceneRun $engine $targetGame.Path $gk $profile $scene.BaseName $scene.FullName $work
            $note = if ($result.UnsupportedFlags.Count -gt 0) { ' (dropped ' + ($result.UnsupportedFlags -join ', ') + ')' } else { '' }
            $flickerNote = if ($result.Flicker) { (" flicker={0:N3}" -f $result.Flicker.MeanLumaDelta) } else { '' }
            Write-Host (" exit {0}{1}{2}" -f $result.ExitCode, $flickerNote, $note)
            $result | Select-Object Scene, Game, Profile, ExitCode, TimedOut, Args, UnsupportedFlags, Timings, Flicker, Ok |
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
            if ($shot.IsFlicker) { continue }
            $other = $reference.Shots | Where-Object { $_.Name -eq $shot.Name -and -not $_.IsFlicker } | Select-Object -First 1
            if (-not $other) { continue }
            $d = Get-TgaDiff `
                (Join-Path $runRoot "$($run.Profile)\$($run.Scene)\shots\$($shot.Tga)") `
                (Join-Path $runRoot "classic\$($run.Scene)\shots\$($other.Tga)")
            if ($d) { $shot.DiffVsClassic = $d.MeanDiff }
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
        $classicMaxDiff = $null
        foreach ($run in $runs) {
            $old = @($previous.runs | Where-Object { $_.scene -eq $run.Scene -and $_.profile -eq $run.Profile }) | Select-Object -First 1
            if (-not $old) { continue }

            $shotDiffs = New-Object Collections.Generic.List[double]
            $pairMaxDiff = $null
            foreach ($shot in $run.Shots) {
                if ($shot.IsFlicker) { continue }
                $curTga = Join-Path $runRoot "$($run.Profile)\$($run.Scene)\shots\$($shot.Tga)"
                $baseTga = Join-Path $baselineRoot "$($run.Profile)\$($run.Scene)\shots\$($shot.Tga)"
                $d = Get-TgaDiff $curTga $baseTga
                if (-not $d) { continue }
                $shot.DiffVsBaseline = [ordered]@{
                    meanDiff   = $d.MeanDiff
                    maxDiff    = $d.MaxDiff
                    changedPct = $d.ChangedPct
                }
                $shotDiffs.Add($d.MeanDiff)
                if ($null -eq $pairMaxDiff -or $d.MeanDiff -gt $pairMaxDiff) { $pairMaxDiff = $d.MeanDiff }
                if ($run.Profile -eq 'classic') {
                    if ($null -eq $classicMaxDiff -or $d.MeanDiff -gt $classicMaxDiff) { $classicMaxDiff = $d.MeanDiff }
                    if ($CheckClassicZeroDiff -and $d.MeanDiff -gt 0) {
                        $failures.Add("$($run.Scene)/classic/$($shot.Name): drifted from baseline (meanDiff=$($d.MeanDiff), maxDiff=$($d.MaxDiff))")
                    }
                }
            }

            $pairMeanDiff = if ($shotDiffs.Count -gt 0) {
                [math]::Round((($shotDiffs | Measure-Object -Average).Average), 3)
            } else { $null }
            $fNow = if ($run.Flicker) { $run.Flicker.MeanLumaDelta } else { $null }
            $fOld = if ($old.flicker) { $old.flicker.meanLumaDelta } else { $null }
            $fDelta = if ($null -ne $fNow -and $null -ne $fOld) { [math]::Round($fNow - $fOld, 4) } else { $null }

            $pairs.Add([ordered]@{
                scene              = $run.Scene
                profile            = $run.Profile
                fpsNow             = if ($run.Timings) { $run.Timings.Fps } else { $null }
                fpsBefore          = if ($old.timings) { $old.timings.fps } else { $null }
                avgMsNow           = if ($run.Timings) { $run.Timings.AvgMs } else { $null }
                avgMsBefore        = if ($old.timings) { $old.timings.avgMs } else { $null }
                low1MsNow          = if ($run.Timings) { $run.Timings.Low1Ms } else { $null }
                low1MsBefore       = if ($old.timings) { $old.timings.low1Ms } else { $null }
                flickerNow         = $fNow
                flickerBefore      = $fOld
                deltaFlicker       = $fDelta
                meanDiffVsBaseline = $pairMeanDiff
                maxDiffVsBaseline  = $pairMaxDiff
            })
        }
        $compare = [ordered]@{
            runDir         = $baselineRoot
            classicMaxDiff = $classicMaxDiff
            pairs          = $pairs
        }
    }

    $primaryGame = if ($games.K1) { $games.K1 } else { $games.K2 }
    $summary = [ordered]@{
        schemaVersion = 2
        createdAt     = (Get-Date).ToUniversalTime().ToString('o')
        engine        = $engine
        engineSha256  = $engineHash
        game          = $primaryGame.Path
        gameSource    = $primaryGame.Source
        gameK2        = if ($games.K2) { $games.K2.Path } else { $null }
        gameK2Source  = if ($games.K2) { $games.K2.Source } else { $null }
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
