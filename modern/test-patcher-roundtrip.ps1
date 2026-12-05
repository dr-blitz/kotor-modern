<#
.SYNOPSIS
  Round-trip test for install-steam-patcher.ps1 against a synthetic KOTOR 1 install in a temp folder.

.DESCRIPTION
  Deploys the built engine over a fake clean install, simulates a play session, uninstalls, and checks that the
  game folder is bit-identical to what it was, that the player's data survived under a temp LOCALAPPDATA, and
  that an unrecorded re-deploy over an engine executable is refused. Needs engine.exe, shaderpack.erf and the
  runtime DLLs in -BinDir (run modern\build-x64.ps1 first). Touches nothing outside its own temp folders.

.PARAMETER BinDir
  Folder with the built engine. Default build-x64\bin in the repository.
#>
[CmdletBinding()]
param([string]$BinDir)
$ErrorActionPreference = 'Continue'
$repo = Split-Path -Parent $PSScriptRoot
if (-not $BinDir) { $BinDir = Join-Path $repo 'build-x64\bin' }
$patcher = Join-Path $PSScriptRoot 'install-steam-patcher.ps1'
$psHost = (Get-Process -Id $PID).Path
$work = Join-Path ([IO.Path]::GetTempPath()) ('kotor-patcher-test-' + [guid]::NewGuid().ToString('N'))
$appData = Join-Path $work 'localappdata'
$saved = Join-Path $appData 'kotor-modern\k1'
$failures = New-Object Collections.Generic.List[string]
$savedLocalAppData = $env:LOCALAPPDATA

function Check([bool]$Condition, [string]$Message) {
    if ($Condition) { Write-Host "  ok   $Message" } else { Write-Host "  FAIL $Message" -ForegroundColor Red; $failures.Add($Message) }
}

# Every file and directory under a folder with its SHA-256 (directories carry none), keyed by relative path.
function Get-Snapshot([string]$Root) {
    $map = @{}
    foreach ($item in Get-ChildItem -LiteralPath $Root -Recurse -Force) {
        $key = $item.FullName.Substring($Root.Length).TrimStart('\')
        $map[$key] = if ($item.PSIsContainer) { 'dir' } else { (Get-FileHash -LiteralPath $item.FullName -Algorithm SHA256).Hash }
    }
    $map
}

# A clean KOTOR 1 folder: chitin.key, streamwaves\, a 32-bit PE swkotor.exe and a few sentinel files.
function New-Fixture([string]$Path) {
    New-Item -ItemType Directory -Force -Path (Join-Path $Path 'streamwaves'), (Join-Path $Path 'override') | Out-Null
    Set-Content -LiteralPath (Join-Path $Path 'chitin.key') -Value 'KEY V1  fixture' -Encoding ascii
    Set-Content -LiteralPath (Join-Path $Path 'streamwaves\sentinel.wav') -Value 'RIFF fixture' -Encoding ascii
    Set-Content -LiteralPath (Join-Path $Path 'override\sentinel.txt') -Value 'keep me' -Encoding ascii
    Set-Content -LiteralPath (Join-Path $Path 'swkotor.ini') -Value '[Game Options]' -Encoding ascii
    # Minimal PE: DOS header with e_lfanew = 0x40, "PE\0\0", machine 0x014C (x86).
    $pe = New-Object byte[] 0x100
    $pe[0] = 0x4D; $pe[1] = 0x5A; $pe[0x3C] = 0x40
    $pe[0x40] = 0x50; $pe[0x41] = 0x45; $pe[0x44] = 0x4C; $pe[0x45] = 0x01
    [IO.File]::WriteAllBytes((Join-Path $Path 'swkotor.exe'), $pe)
}

function Invoke-Patcher([string[]]$Arguments) {
    $out = & $psHost -NoProfile -ExecutionPolicy Bypass -File $patcher @Arguments 2>&1 | Out-String
    [pscustomobject]@{ Code = $LASTEXITCODE; Output = $out }
}

try {
    foreach ($name in @('engine.exe', 'shaderpack.erf')) {
        if (-not (Test-Path -LiteralPath (Join-Path $BinDir $name))) { throw "$name missing in $BinDir; build the engine first" }
    }
    $game = Join-Path $work 'game'
    New-Item -ItemType Directory -Force -Path $appData | Out-Null
    New-Fixture $game
    $env:LOCALAPPDATA = $appData   # the child process inherits it; the real profile stays untouched
    $before = Get-Snapshot $game
    $common = @('-GamePath', $game, '-WindowMode', 'windowed', '-Resolution', '1280x720')

    Write-Host 'deploy'
    $deploy = Invoke-Patcher $common
    Check ($deploy.Code -eq 0) 'deploy exits 0'
    if ($deploy.Code -ne 0) { Write-Host $deploy.Output }
    Check (Test-Path -LiteralPath (Join-Path $game '_vanilla_backup\deploy.json')) 'deploy.json recorded'
    $status = Invoke-Patcher @('-GamePath', $game, '-Status')
    Check ($status.Code -eq 0) '-Status exits 0 on a fresh deploy'
    if ($status.Code -ne 0) { Write-Host $status.Output }
    Check (Test-Path -LiteralPath (Join-Path $game 'materials.json') -PathType Leaf) 'materials.json deployed next to game executable'
    $manifest = Get-Content -LiteralPath (Join-Path $game '_vanilla_backup\deploy.json') -Raw | ConvertFrom-Json
    Check ([bool](@($manifest.created) + @($manifest.files) | Where-Object { $_.Path -eq 'materials.json' })) 'deploy.json records materials.json'

    Write-Host 'simulated session'
    Add-Content -LiteralPath (Join-Path $game 'reone.cfg') -Value 'width=999' -Encoding ascii
    Set-Content -LiteralPath (Join-Path $game 'mods.json') -Value '{"mods":["a"]}' -Encoding ascii
    Set-Content -LiteralPath (Join-Path $game 'outfits.json') -Value '{"outfits":["b"]}' -Encoding ascii
    Set-Content -LiteralPath (Join-Path $game 'engine.log') -Value 'log line' -Encoding ascii
    Set-Content -LiteralPath (Join-Path $game 'imgui.ini') -Value '[Window]' -Encoding ascii
    New-Item -ItemType Directory -Force -Path (Join-Path $game 'crashes') | Out-Null
    Set-Content -LiteralPath (Join-Path $game 'crashes\crash-test.dmp') -Value 'dump bytes' -Encoding ascii

    Write-Host 'uninstall'
    $uninstall = Invoke-Patcher @('-GamePath', $game, '-Uninstall')
    Check ($uninstall.Code -eq 0) 'uninstall exits 0'
    if ($uninstall.Code -ne 0) { Write-Host $uninstall.Output }
    $after = Get-Snapshot $game
    $diff = @($before.Keys + $after.Keys | Sort-Object -Unique | Where-Object { $before[$_] -ne $after[$_] })
    Check ($diff.Count -eq 0) ('game folder is bit-identical to the snapshot' + $(if ($diff) { ' (differs: ' + ($diff -join ', ') + ')' }))
    Check ((Get-Content -LiteralPath (Join-Path $saved 'reone.cfg') -Raw -ErrorAction SilentlyContinue) -match 'width=999') 'reone.cfg preserved with the edit'
    Check ((Get-Content -LiteralPath (Join-Path $saved 'mods.json') -Raw -ErrorAction SilentlyContinue) -match '"a"') 'mods.json preserved'
    Check ((Get-Content -LiteralPath (Join-Path $saved 'outfits.json') -Raw -ErrorAction SilentlyContinue) -match '"b"') 'outfits.json preserved'
    $log = @(Get-ChildItem -LiteralPath (Join-Path $saved 'logs') -Filter 'engine-*.log' -ErrorAction SilentlyContinue)
    Check (($log.Count -eq 1) -and ((Get-Content -LiteralPath $log[0].FullName -Raw) -match 'log line')) 'engine.log preserved under logs\'
    $dump = @(Get-ChildItem -LiteralPath (Join-Path $saved 'crashes') -Recurse -Filter 'crash-test.dmp' -ErrorAction SilentlyContinue)
    Check ($dump.Count -eq 1) 'crashes\crash-test.dmp preserved under crashes\'

    Write-Host 'refused re-deploy over an engine executable'
    $odd = Join-Path $work 'game-already-engine'
    New-Fixture $odd
    Copy-Item -LiteralPath (Join-Path $BinDir 'engine.exe') -Destination (Join-Path $odd 'swkotor.exe') -Force
    $oddBefore = Get-Snapshot $odd
    $refused = Invoke-Patcher (@('-GamePath', $odd) + $common[2..($common.Count - 1)])
    Check ($refused.Code -ne 0) 'deploy over an unrecorded engine exits non-zero'
    Check (-not (Test-Path -LiteralPath (Join-Path $odd '_vanilla_backup'))) 'refusal creates no _vanilla_backup\'
    $oddAfter = Get-Snapshot $odd
    Check (@($oddBefore.Keys + $oddAfter.Keys | Sort-Object -Unique | Where-Object { $oddBefore[$_] -ne $oddAfter[$_] }).Count -eq 0) 'refusal leaves the folder untouched'
}
catch {
    Write-Host "ERROR: $($_.Exception.Message)" -ForegroundColor Red
    $failures.Add($_.Exception.Message)
}
finally {
    $env:LOCALAPPDATA = $savedLocalAppData
    if (Test-Path -LiteralPath $work) { Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue }
}

if ($failures.Count -gt 0) {
    Write-Host ("{0} check(s) failed" -f $failures.Count) -ForegroundColor Red
    exit 1
}
Write-Host 'patcher round trip passed' -ForegroundColor Green
exit 0
