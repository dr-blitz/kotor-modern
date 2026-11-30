# Launch the x64 engine against the Steam KOTOR install, reach the main menu, grab a screenshot,
# collect ~15 s of frame timing, close it, and prove the Steam folder was not touched.
# Usage: powershell -File modern\verify.ps1 [-Classic] [-Width 1920] [-Height 1080]
# PBR is the engine default. -Classic passes --pbr 0.
param(
  [switch]$Classic,
  [int]$Width = 1920,
  [int]$Height = 1080,
  [string]$Game = $env:KOTOR_GAME,
  [int]$SparseSamples = 100,   # one capture every 31 frames; capture cost is amortised away
  [int]$DenseFrames = 2000     # one capture per frame; includes readback cost, gives a distribution
)
$ErrorActionPreference = 'Stop'
if (-not $Game) { throw 'Pass -Game or set KOTOR_GAME to the game install.' }
$root = Split-Path -Parent $PSScriptRoot
$bin = Join-Path $root 'build-x64\bin'
$tag = if ($Classic) { 'retro' } else { 'pbr' }
$run = Join-Path $root "modern\run\$tag"          # engine cwd: reone.cfg, engine.log, imgui.ini, saves of its own
$rep = Join-Path $root 'modern\run\reports'
$sfx = if ($Classic) { '' } else { '-pbr' }
$null = New-Item -ItemType Directory -Force $run, $rep

function Get-SteamSnapshot {
  # path|size|mtime for every file in the game folder
  $lines = Get-ChildItem $Game -Recurse -File -Force |
    Sort-Object FullName | ForEach-Object { "$($_.FullName)|$($_.Length)|$($_.LastWriteTimeUtc.Ticks)" }
  $h = [Security.Cryptography.SHA256]::Create().ComputeHash([Text.Encoding]::UTF8.GetBytes(($lines -join "`n")))
  [pscustomobject]@{ Count = $lines.Count; Hash = ([BitConverter]::ToString($h) -replace '-', ''); Lines = $lines }
}

$before = Get-SteamSnapshot
Write-Host "Steam snapshot before: $($before.Count) files, $($before.Hash.Substring(0,16))"

# fresh writable state each run; shaderpack.erf is looked up in the cwd
Get-ChildItem $run -Force | Remove-Item -Recurse -Force
Copy-Item (Join-Path $bin 'shaderpack.erf') $run

# commands file: menu screenshot, sparse samples (pause 30 => 31 frames apart), dense per-frame captures to NUL, quit
$menuTga = Join-Path $run 'menu.tga'
$cmd = New-Object Collections.Generic.List[string]
$cmd.Add('pause 60'); $cmd.Add("capture $($menuTga -replace '\\','/') 1")
for ($i = 0; $i -lt $SparseSamples; $i++) { $cmd.Add('pause 30'); $cmd.Add('capture NUL') }
for ($i = 0; $i -lt $DenseFrames; $i++) { $cmd.Add('capture NUL') }
$cmd.Add('quit')
$cmdFile = Join-Path $run 'verify.cmds'
Set-Content $cmdFile $cmd -Encoding ascii

$engArgs = @('--game', $Game, '--width', $Width, '--height', $Height, '--fullscreen', 0,
  '--pbr', $(if ($Classic) { 0 } else { 1 }), '--commands-file', 'verify.cmds')
Write-Host "Launching: engine.exe $($engArgs -join ' ')  (cwd $run)"
$sw = [Diagnostics.Stopwatch]::StartNew()
$p = Start-Process (Join-Path $bin 'engine.exe') -ArgumentList $engArgs -WorkingDirectory $run -PassThru `
  -RedirectStandardOutput (Join-Path $run 'stdout.txt') -RedirectStandardError (Join-Path $run 'stderr.txt')
$null = $p.Handle   # keep the handle so ExitCode is readable after exit

$logPath = Join-Path $run 'engine.log'
function Read-Log { if (Test-Path $logPath) { try { [IO.File]::ReadAllText($logPath) } catch { '' } } else { '' } }

# wait for the main menu: the menu GUI load emits a warning (flushed at once); the menu screenshot line is the proof
$menuSeen = $false
while ($sw.Elapsed.TotalSeconds -lt 90 -and -not $p.HasExited) {
  # the log is buffered until exit, so the screenshot file itself is the live signal
  if ((Test-Path $menuTga) -and (Get-Item $menuTga).Length -gt ($Width * $Height * 3)) { Start-Sleep -Milliseconds 300; $menuSeen = $true; break }
  Start-Sleep -Milliseconds 100
}
$menuWall = $sw.Elapsed.TotalSeconds

# let the scripted run finish on its own (quit command); total budget 90 s of timing after the menu
if (-not $p.WaitForExit(90000)) {
  Write-Warning 'engine still running after timing budget; closing gracefully'
  $null = $p.CloseMainWindow()
  if (-not $p.WaitForExit(10000)) { Write-Warning 'force-killing'; $p.Kill(); $p.WaitForExit() }
}
$exit = $p.ExitCode
$total = $sw.Elapsed.TotalSeconds
$log = Read-Log

# ---- results ----
$after = Get-SteamSnapshot
$steamOk = ($after.Hash -eq $before.Hash)
$gpu = (nvidia-smi --query-gpu=name,driver_version --format=csv,noheader 2>$null) -join ''
if (-not $gpu) { $gpu = (Get-CimInstance Win32_VideoController | ForEach-Object { "$($_.Name), $($_.DriverVersion)" }) -join '; ' }

$caps = [regex]::Matches($log, '(?m)^\s*(\d+)\.(\d{3}) +\w+ \[main\]\[global\] Wrote screenshot: (.+?)\s*$') |
  ForEach-Object { [pscustomobject]@{ T = [int]$_.Groups[1].Value * 1000 + [int]$_.Groups[2].Value; Path = $_.Groups[3].Value } }
$menuCap = $caps | Where-Object { $_.Path -match 'menu\.tga' } | Select-Object -First 1
$nul = @($caps | Where-Object { $_.Path -eq 'NUL' })
$menuTex = [regex]::Match($log, '(?m)^\s*(\d+)\.(\d{3}) .*(mainmenu\w*)')
$tMenuGui = if ($menuTex.Success) { [int]$menuTex.Groups[1].Value * 1000 + [int]$menuTex.Groups[2].Value } else { $null }

function Get-Stats([double[]]$ms, [int]$framesPer) {
  # ms = elapsed between successive captures; framesPer = frames each interval spans
  $ft = $ms | ForEach-Object { $_ / $framesPer }
  $sorted = $ft | Sort-Object -Descending
  $n = [math]::Max(1, [int][math]::Ceiling($sorted.Count * 0.01))
  $low = ($sorted | Select-Object -First $n | Measure-Object -Average).Average
  $avg = ($ft | Measure-Object -Average).Average
  [pscustomobject]@{ Intervals = $ft.Count; AvgMs = [math]::Round($avg, 3); AvgFps = [math]::Round(1000 / $avg, 1)
    P99Ms = [math]::Round($sorted[[int]([math]::Floor($sorted.Count * 0.01))], 3); WorstMs = [math]::Round($sorted[0], 3)
    Low1Ms = [math]::Round($low, 3); Low1Fps = [math]::Round(1000 / $low, 1) }
}
$sparseCaps = @($nul | Select-Object -First $SparseSamples)
$denseCaps = @($nul | Select-Object -Skip $SparseSamples)
$sparse = $null; $dense = $null
if ($sparseCaps.Count -gt 2) { $sparse = Get-Stats @(1..($sparseCaps.Count - 1) | ForEach-Object { $sparseCaps[$_].T - $sparseCaps[$_ - 1].T }) 31 }
if ($denseCaps.Count -gt 2) { $dense = Get-Stats @(1..($denseCaps.Count - 1) | ForEach-Object { $denseCaps[$_].T - $denseCaps[$_ - 1].T }) 1 }

# Chrome trace (ph:X, ts/dur in microseconds): tid 1 = per-frame (capture-inclusive), tid 2 = 31-frame windows
$ev = New-Object Collections.Generic.List[object]
$ev.Add(@{ ph = 'M'; name = 'thread_name'; pid = 1; tid = 1; args = @{ name = 'dense: 1 frame per event (includes per-frame glReadPixels capture)' } })
$ev.Add(@{ ph = 'M'; name = 'thread_name'; pid = 1; tid = 2; args = @{ name = 'sparse: 31 frames per event (capture amortised)' } })
for ($i = 1; $i -lt $denseCaps.Count; $i++) { $ev.Add(@{ ph = 'X'; name = 'frame'; cat = 'frame'; pid = 1; tid = 1; ts = $denseCaps[$i - 1].T * 1000; dur = ($denseCaps[$i].T - $denseCaps[$i - 1].T) * 1000 }) }
for ($i = 1; $i -lt $sparseCaps.Count; $i++) { $ev.Add(@{ ph = 'X'; name = 'frames31'; cat = 'frame'; pid = 1; tid = 2; ts = $sparseCaps[$i - 1].T * 1000; dur = ($sparseCaps[$i].T - $sparseCaps[$i - 1].T) * 1000 }) }
$tracePath = Join-Path $rep "baseline-frames$sfx.json"
@{ traceEvents = $ev; displayTimeUnit = 'ms'; metadata = @{ source = 'engine.log timestamps of scripted capture commands, 1 ms resolution'; tag = $tag } } |
  ConvertTo-Json -Depth 6 -Compress | Set-Content $tracePath -Encoding utf8

# screenshot
$png = Join-Path $rep "menu$sfx.png"
if (Test-Path $menuTga) { & (Join-Path $PSScriptRoot 'tga2png.ps1') -In $menuTga -Out $png }

$summary = [ordered]@{
  tag = $tag; args = ($engArgs -join ' '); cwd = $run; exitCode = $exit; menuScreenshotLogged = [bool]$menuCap
  menuGuiLoadedLogMs = $tMenuGui; menuScreenshotLogMs = $menuCap.T; menuWallSec = [math]::Round($menuWall, 2); totalWallSec = [math]::Round($total, 2)
  gpu = $gpu; sparse31 = $sparse; dense = $dense; trace = $tracePath; png = $png
  steamFiles = $before.Count; steamUnchanged = $steamOk
}
$summary | ConvertTo-Json -Depth 5 | Set-Content (Join-Path $rep "verify-summary$sfx.json") -Encoding utf8
$summary | ConvertTo-Json -Depth 5 | Write-Host

if (-not $steamOk) {
  $b = $before.Lines; $a = $after.Lines
  Compare-Object $b $a | Select-Object -First 20 | Out-String | Write-Host -ForegroundColor Red
  Write-Host 'FAIL: Steam folder changed' -ForegroundColor Red; exit 2
}
if (-not $menuCap -or $exit -ne 0) { Write-Host "FAIL: menu not reached or bad exit ($exit). See $logPath" -ForegroundColor Red; exit 1 }
Write-Host 'PASS: menu reached, Steam folder unchanged' -ForegroundColor Green
