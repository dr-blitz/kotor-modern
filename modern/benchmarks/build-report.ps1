<#
.SYNOPSIS
  Build the self-contained report.html for one benchmark run.

.DESCRIPTION
  Reads summary.json of a run folder made by modern\benchmark-suite.ps1 and writes report.html beside the
  captures: per scene a caption (what it shows, what to look at), thumbnails, a frame-time table, and a
  full-screen viewer. The PNGs are referenced by relative path, not embedded, so the report stays small;
  keep it inside the run folder (or move the folder as a whole). CSS and script are inline, no server and no
  CDN, so it opens from file://.

  Viewer: click a shot. Left/right arrows change viewpoint, up/down or the number keys change the comparison
  pair (classic against showcase, then each showcase-no* profile against showcase), Space swaps the two sides,
  the wheel zooms, dragging pans, Z toggles 1:1 pixels, 0 fits, Esc closes. Drag the handle to move the split.

.PARAMETER RunDir
  The run folder holding summary.json and the captures.

.PARAMETER CompareWith
  A baseline run folder; the frame-time table gains a delta against its same scene and profile.

.PARAMETER OutputPath
  Default <RunDir>\report.html.

.EXAMPLE
  .\modern\benchmarks\build-report.ps1 -RunDir .\modern\run\benchmark\20261129-1200
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$RunDir,
    [string]$CompareWith,
    [string]$OutputPath
)
$ErrorActionPreference = 'Stop'

$runRoot = (Resolve-Path -LiteralPath $RunDir).Path
$summaryPath = Join-Path $runRoot 'summary.json'
if (-not (Test-Path -LiteralPath $summaryPath)) { throw "No summary.json in $runRoot" }
if (-not $OutputPath) { $OutputPath = Join-Path $runRoot 'report.html' }

function Read-Summary([string]$Path) {
    if ($Path) { Get-Content -LiteralPath $Path -Raw | ConvertFrom-Json } else { $null }
}

function Get-Run($Summary, [string]$Scene, [string]$Profile) {
    if (-not $Summary) { return $null }
    @($Summary.runs | Where-Object { $_.scene -eq $Scene -and $_.profile -eq $Profile }) | Select-Object -First 1
}

$summary = Read-Summary $summaryPath
$baseline = if ($CompareWith) { Read-Summary (Join-Path (Resolve-Path -LiteralPath $CompareWith).Path 'summary.json') } else { $null }

$scenes = New-Object Collections.Generic.List[object]
$rows = New-Object Collections.Generic.List[object]
foreach ($scene in @($summary.scenes)) {
    $info = $summary.sceneInfo.$scene
    $runs = @($summary.runs | Where-Object { $_.scene -eq $scene })
    # classic first, showcase second, then the A/B profiles in run order.
    $names = @($runs | ForEach-Object { $_.profile } | Sort-Object { if ($_ -eq 'classic') { 0 } elseif ($_ -eq 'showcase') { 1 } else { 2 } }, { $_ })
    $reference = Get-Run $summary $scene 'showcase'
    $viewpoints = New-Object Collections.Generic.List[object]
    if ($reference) {
        foreach ($shot in @($reference.shots)) {
            if ($shot.isFlicker -or -not $shot.png) { continue }
            $images = [ordered]@{}
            foreach ($name in $names) {
                $run = Get-Run $summary $scene $name
                $match = @($run.shots | Where-Object { $_.name -eq $shot.name -and -not $_.isFlicker -and $_.png }) | Select-Object -First 1
                if ($match) { $images[$name] = "$name/$scene/shots/$($match.png)" }
            }
            $viewpoints.Add([ordered]@{ name = $shot.name; images = $images; diff = $shot.diffVsClassic })
        }
    }
    $sceneGame = if ($info.game) { $info.game.ToUpperInvariant() } else { 'K1' }
    $scenes.Add([ordered]@{
        name = $scene; game = $sceneGame; title = $info.title; shows = $info.shows; look = $info.look
        profiles = $names; viewpoints = $viewpoints
    })
    foreach ($run in $runs) {
        $old = Get-Run $baseline $scene $run.profile
        $pair = if ($summary.compare -and $summary.compare.pairs) {
            @($summary.compare.pairs | Where-Object { $_.scene -eq $scene -and $_.profile -eq $run.profile }) | Select-Object -First 1
        } else { $null }
        $t = $run.timings
        $f = $run.flicker
        $fOld = if ($old) { $old.flicker } else { $null }
        $deltaFlicker = if ($pair -and $null -ne $pair.deltaFlicker) { $pair.deltaFlicker } elseif ($f -and $fOld) { [math]::Round($f.meanLumaDelta - $fOld.meanLumaDelta, 4) } else { $null }
        $rows.Add([ordered]@{
            scene = $scene; profile = $run.profile; exitCode = $run.exitCode
            fps = if ($t) { $t.fps } else { $null }; avgMs = if ($t) { $t.avgMs } else { $null }
            p95Ms = if ($t) { $t.p95Ms } else { $null }; p99Ms = if ($t) { $t.p99Ms } else { $null }
            low1Fps = if ($t) { $t.low1Fps } else { $null }
            flicker = if ($f) { $f.meanLumaDelta } else { $null }
            deltaFps = if ($t -and $old -and $old.timings) { [math]::Round($t.fps - $old.timings.fps, 1) } else { $null }
            deltaFlicker = $deltaFlicker
            maxDiffBase = if ($pair) { $pair.maxDiffVsBaseline } else { $null }
            flags = @($run.unsupportedFlags) -join ' '
        })
    }
}

$data = [ordered]@{
    # Leaf names only: the report is shared, and full paths describe the machine that ran it.
    createdAt = $summary.createdAt; engine = (Split-Path -Leaf $summary.engine); engineSha = $summary.engineSha256
    game = (Split-Path -Leaf $summary.game); gameSource = $summary.gameSource
    gameK2 = if ($summary.gameK2) { Split-Path -Leaf $summary.gameK2 } else { $null }
    resolution = "$($summary.width)x$($summary.height)"
    baseline = [bool]$baseline
    baselineLeaf = if ($baseline) { Split-Path -Leaf (Resolve-Path -LiteralPath $CompareWith).Path } else { $null }
    classicMaxDiff = if ($summary.compare) { $summary.compare.classicMaxDiff } else { $null }
    gate = $summary.gate; rows = $rows; scenes = $scenes
}
# "</" inside a script block would end it early.
$json = ($data | ConvertTo-Json -Depth 10 -Compress) -replace '</', '<\/'

$part1 = @'
<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>kotor-modern benchmark report</title>
<style>
:root { color-scheme: dark }
* { box-sizing: border-box }
body { margin: 0; font: 14px/1.45 "Segoe UI", system-ui, sans-serif; background: #0b0d12; color: #d8dee9 }
header { padding: 20px 24px; border-bottom: 1px solid #1d2330; background: #10141c }
h1 { margin: 0 0 8px; font-size: 18px; letter-spacing: .02em }
.meta { color: #7c8798; font-size: 12px; display: grid; gap: 2px }
.gate { margin: 18px 24px; padding: 12px 14px; border-radius: 8px; font-size: 13px }
.gate.pass { background: #0f2a1b; border: 1px solid #1d5c37; color: #8fe3b0 }
.gate.fail { background: #2a1414; border: 1px solid #5c1d1d; color: #f0a0a0 }
.gate ul { margin: 6px 0 0 18px; padding: 0 }
section { padding: 8px 24px 18px }
h2 { font-size: 16px; margin: 0 0 4px; color: #c3cedd }
p.cap { margin: 2px 0; color: #9aa7b8; max-width: 110ch }
p.cap b { color: #e8c07d; font-weight: 600 }
.scene { margin: 0 0 30px; padding-top: 14px; border-top: 1px solid #1a202b }
.thumbs { display: grid; gap: 12px; grid-template-columns: repeat(auto-fit, minmax(340px, 1fr)); margin: 10px 0 }
.thumb { margin: 0; background: #10141c; border: 1px solid #1d2330; border-radius: 8px; overflow: hidden; cursor: zoom-in }
.thumb:hover { border-color: #e8c07d }
.thumb img { display: block; width: 100%; aspect-ratio: 16 / 9; object-fit: cover; background: #000 }
.thumb figcaption { padding: 6px 10px; font-size: 12px; color: #7c8798 }
table { border-collapse: collapse; width: 100%; font-variant-numeric: tabular-nums }
th, td { text-align: left; padding: 4px 10px; border-bottom: 1px solid #1a202b; font-size: 12.5px }
th { color: #7c8798; font-weight: 600 }
td.num, th.num { text-align: right }
.bad { color: #f0a0a0 } .good { color: #8fe3b0 }
.note { color: #7c8798; font-size: 12px; margin: 8px 0 0; max-width: 110ch }
footer { padding: 18px 24px 30px; color: #5f6a7a; font-size: 12px }
#viewer { position: fixed; inset: 0; background: #000; display: none; z-index: 10; user-select: none; overflow: hidden; touch-action: none }
#viewer.open { display: block }
#stage { position: absolute; left: 0; top: 0; transform-origin: 0 0; will-change: transform }
#stage img { position: absolute; left: 0; top: 0; width: 100%; height: 100%; max-width: none; -webkit-user-drag: none }
#viewer.pixel #stage img { image-rendering: pixelated }
#divider { position: absolute; top: 0; bottom: 0; width: 3px; margin-left: -1px; background: #e8c07d; box-shadow: 0 0 8px #000a; cursor: ew-resize; touch-action: none }
#divider::after { content: "\2194"; position: absolute; top: 50%; left: 50%; transform: translate(-50%, -50%); width: 34px; height: 34px; line-height: 32px; text-align: center; border-radius: 50%; background: #e8c07d; color: #111; font-size: 18px }
#bar { position: absolute; left: 0; right: 0; top: 0; display: flex; flex-wrap: wrap; gap: 6px; align-items: center; padding: 8px 12px; background: linear-gradient(#000d, #0000); pointer-events: none }
#bar > * { pointer-events: auto }
#bar button { font: inherit; font-size: 12.5px; padding: 3px 10px; border-radius: 5px; border: 1px solid #39435a; background: #161c28; color: #d8dee9; cursor: pointer }
#bar button.on { background: #e8c07d; color: #111; border-color: #e8c07d }
#bar .label { color: #d8dee9; font-size: 12.5px; padding: 0 6px; text-shadow: 0 1px 3px #000 }
#bar .spacer { flex: 1 }
.side { position: absolute; bottom: 14px; padding: 3px 10px; border-radius: 5px; background: #000b; color: #fff; font-size: 13px; pointer-events: none }
#sideL { left: 14px } #sideR { right: 14px }
#help { position: absolute; bottom: 14px; left: 50%; transform: translateX(-50%); color: #9aa7b8; font-size: 11.5px; background: #000a; padding: 3px 10px; border-radius: 5px; pointer-events: none; white-space: nowrap }
@media (max-width: 1100px) { #help { display: none } }
</style>
</head>
<body>
<header>
  <h1>kotor-modern benchmark report</h1>
  <div class="meta" id="meta"></div>
</header>
<div id="gate"></div>
<section id="scenes"></section>
<section>
  <h2>Frame times and flicker</h2>
  <table>
    <thead><tr><th>Scene</th><th>Profile</th><th class="num">FPS</th><th class="num">Avg ms</th><th class="num">p95 ms</th><th class="num">p99 ms</th><th class="num">1% low FPS</th><th class="num">Flicker</th><th class="num" id="deltaHead">Delta FPS</th><th class="num" id="deltaFlickerHead">Delta Flicker</th><th class="num" id="diffBaseHead">Max Diff vs Base</th><th>Dropped flags</th></tr></thead>
    <tbody id="rows"></tbody>
  </table>
  <p class="note">1% low is the mean of the slowest 1% of frames and includes capture and scene-load stalls (the engine writes a TGA and settles between viewpoints), so it reads far below the average; p95 and p99 are the steadier tail figures. Flicker is the mean frame-to-frame luminance delta (0-255) across static-camera burst captures (lower is steadier). Compare profiles of one scene, not scenes with each other.</p>
</section>
<footer>Click a shot for the full-screen viewer. Images are loaded from this folder, so keep report.html beside the profile folders.</footer>
<div id="viewer">
  <div id="stage"><img id="imgR" alt=""><img id="imgL" alt=""></div>
  <div id="divider"></div>
  <div id="bar"></div>
  <div class="side" id="sideL"></div><div class="side" id="sideR"></div>
  <div id="help">&larr;/&rarr; viewpoint &middot; &uarr;/&darr; or 1-9 comparison &middot; Space swap sides &middot; wheel zoom &middot; drag pan &middot; Z 1:1 &middot; 0 fit &middot; Esc close</div>
</div>
<script id="report-data" type="application/json">
'@

$part2 = @'
</script>
<script>
(function () {
  var data = JSON.parse(document.getElementById('report-data').textContent);
  function el(tag, cls, text) {
    var n = document.createElement(tag);
    if (cls) { n.className = cls; }
    if (text !== undefined) { n.textContent = text; }
    return n;
  }
  function cell(v, cls) { return el('td', cls === undefined ? 'num' : cls, v === null || v === undefined ? '-' : String(v)); }
  document.title = 'benchmark report ' + data.createdAt;
  var meta = document.getElementById('meta');
  meta.appendChild(el('div', null, 'engine ' + data.engine + '  sha256 ' + data.engineSha));
  meta.appendChild(el('div', null, 'game ' + data.game + (data.gameK2 ? ' + ' + data.gameK2 : '') + ' (' + data.gameSource + ')  at ' + data.resolution));
  meta.appendChild(el('div', null, 'run ' + data.createdAt + (data.baseline ? '  baseline ' + data.baselineLeaf + (data.classicMaxDiff !== null && data.classicMaxDiff !== undefined ? '  classicMaxDiff ' + data.classicMaxDiff : '') : '')));
  var gate = document.getElementById('gate');
  gate.className = 'gate ' + (data.gate && data.gate.passed ? 'pass' : 'fail');
  if (data.gate && data.gate.passed) {
    gate.textContent = 'Gate passed: every run exited cleanly with its captures at the expected size, none black, and a frame trace.';
  } else {
    gate.textContent = 'Gate failed:';
    var ul = el('ul');
    ((data.gate && data.gate.failures) || ['unknown']).forEach(function (f) { ul.appendChild(el('li', null, f)); });
    gate.appendChild(ul);
  }
  if (!data.baseline) {
    document.getElementById('deltaHead').textContent = '';
    document.getElementById('deltaFlickerHead').textContent = '';
    document.getElementById('diffBaseHead').textContent = '';
  }
  var rows = document.getElementById('rows');
  data.rows.forEach(function (r) {
    var tr = el('tr');
    tr.appendChild(cell(r.scene, ''));
    tr.appendChild(cell(r.profile, ''));
    [r.fps, r.avgMs, r.p95Ms, r.p99Ms, r.low1Fps, r.flicker].forEach(function (v) { tr.appendChild(cell(v)); });
    var d = data.baseline ? cell(r.deltaFps) : el('td');
    if (r.deltaFps < 0) { d.classList.add('bad'); } else if (r.deltaFps > 0) { d.classList.add('good'); }
    tr.appendChild(d);
    var df = data.baseline ? cell(r.deltaFlicker) : el('td');
    if (r.deltaFlicker > 0) { df.classList.add('bad'); } else if (r.deltaFlicker < 0) { df.classList.add('good'); }
    tr.appendChild(df);
    var md = data.baseline ? cell(r.maxDiffBase) : el('td');
    if (r.profile === 'classic' && r.maxDiffBase > 0) { md.classList.add('bad'); }
    tr.appendChild(md);
    tr.appendChild(cell(r.flags || '-', ''));
    if (r.exitCode) { tr.classList.add('bad'); }
    rows.appendChild(tr);
  });

  // ---- full-screen viewer ----
  var viewer = document.getElementById('viewer'), stage = document.getElementById('stage');
  var imgL = document.getElementById('imgL'), imgR = document.getElementById('imgR');
  var divider = document.getElementById('divider'), bar = document.getElementById('bar');
  var sideL = document.getElementById('sideL'), sideR = document.getElementById('sideR');
  var sc = null, vp = 0, pair = 0, swapped = false;
  var W = 1920, H = 1080, scale = 1, tx = 0, ty = 0, split = 0.5, fitScale = 1;
  // Pair k compares profile k of the scene (classic first) against showcase.
  function pairs() { return sc.profiles.filter(function (p) { return p !== 'showcase'; }); }
  function fit() {
    var w = viewer.clientWidth, h = viewer.clientHeight;
    fitScale = Math.min(w / W, h / H);
    scale = fitScale; tx = (w - W * scale) / 2; ty = (h - H * scale) / 2;
  }
  function apply() {
    stage.style.width = W + 'px'; stage.style.height = H + 'px';
    stage.style.transform = 'translate(' + tx + 'px,' + ty + 'px) scale(' + scale + ')';
    divider.style.left = (tx + split * W * scale) + 'px';   // split lives in image space: it follows zoom and pan
    imgL.style.clipPath = 'inset(0 ' + (100 - split * 100) + '% 0 0)';
    viewer.classList.toggle('pixel', scale >= 2);
  }
  function show() {
    var v = sc.viewpoints[vp], others = pairs(), other = others[pair];
    var left = swapped ? 'showcase' : other, right = swapped ? other : 'showcase';
    imgL.src = v.images[left] || ''; imgR.src = v.images[right] || '';
    sideL.textContent = left; sideR.textContent = right;
    bar.textContent = '';
    bar.appendChild(el('span', 'label', sc.name + '  ' + v.name + '  (' + (vp + 1) + '/' + sc.viewpoints.length + ')'));
    others.forEach(function (p, i) {
      var b = el('button', i === pair ? 'on' : '', (i + 1) + ' ' + p + ' | showcase');
      b.onclick = function () { pair = i; show(); };
      bar.appendChild(b);
    });
    var sw = el('button', '', 'swap (Space)'); sw.onclick = function () { swapped = !swapped; show(); };
    bar.appendChild(sw);
    bar.appendChild(el('span', 'spacer'));
    var z = el('button', '', '1:1 (Z)'); z.onclick = toggleOneToOne; bar.appendChild(z);
    var x = el('button', '', 'close (Esc)'); x.onclick = close; bar.appendChild(x);
    apply();
  }
  function open(s, i) { sc = s; vp = i; pair = 0; swapped = false; split = 0.5; viewer.classList.add('open'); fit(); show(); }
  function close() { viewer.classList.remove('open'); imgL.removeAttribute('src'); imgR.removeAttribute('src'); }
  function toggleOneToOne() {
    if (Math.abs(scale - 1) < 0.001) { fit(); }
    else { scale = 1; tx = (viewer.clientWidth - W) / 2; ty = (viewer.clientHeight - H) / 2; }
    apply();
  }
  viewer.addEventListener('wheel', function (e) {
    e.preventDefault();
    var next = Math.max(fitScale * 0.5, Math.min(16, scale * (e.deltaY < 0 ? 1.15 : 1 / 1.15)));
    tx = e.clientX - (e.clientX - tx) * next / scale; ty = e.clientY - (e.clientY - ty) * next / scale; scale = next; apply();
  }, { passive: false });
  var drag = null;
  divider.addEventListener('pointerdown', function (e) { drag = { div: true }; viewer.setPointerCapture(e.pointerId); e.stopPropagation(); });
  viewer.addEventListener('pointerdown', function (e) {
    if (e.target.closest('#bar') || drag) { return; }
    drag = { x: e.clientX, y: e.clientY, tx: tx, ty: ty }; viewer.setPointerCapture(e.pointerId);
  });
  viewer.addEventListener('pointermove', function (e) {
    if (!drag) { return; }
    if (drag.div) { split = Math.max(0, Math.min(1, (e.clientX - tx) / (W * scale))); }
    else { tx = drag.tx + e.clientX - drag.x; ty = drag.ty + e.clientY - drag.y; }
    apply();
  });
  function clearDrag() { drag = null; }
  viewer.addEventListener('pointerup', clearDrag);
  viewer.addEventListener('pointercancel', clearDrag);
  window.addEventListener('resize', function () { if (viewer.classList.contains('open')) { fit(); apply(); } });
  imgR.addEventListener('load', function () {
    if (imgR.naturalWidth && (imgR.naturalWidth !== W || imgR.naturalHeight !== H)) { W = imgR.naturalWidth; H = imgR.naturalHeight; fit(); apply(); }
  });
  window.addEventListener('keydown', function (e) {
    if (!viewer.classList.contains('open')) { return; }
    var k = e.key, n = sc.viewpoints.length, m = pairs().length;
    if (k === 'Escape') { close(); }
    else if (k === 'ArrowRight') { vp = (vp + 1) % n; show(); }
    else if (k === 'ArrowLeft') { vp = (vp + n - 1) % n; show(); }
    else if (k === 'ArrowDown') { pair = (pair + 1) % m; show(); }
    else if (k === 'ArrowUp') { pair = (pair + m - 1) % m; show(); }
    else if (k === ' ') { swapped = !swapped; show(); }
    else if (k === 'z' || k === 'Z') { toggleOneToOne(); }
    else if (k === '0') { fit(); apply(); }
    else if (/^[1-9]$/.test(k) && +k <= m) { pair = +k - 1; show(); }
    else { return; }
    e.preventDefault();
  });

  var host = document.getElementById('scenes');
  data.scenes.forEach(function (s) {
    var box = el('div', 'scene');
    box.appendChild(el('h2', null, (s.title || s.name) + (s.game ? ' [' + s.game + ']' : '')));
    [['Shows ', s.shows], ['Look at ', s.look], ['Profiles ', s.profiles.join(', ')]].forEach(function (pair) {
      var p = el('p', 'cap'); p.appendChild(el('b', null, pair[0])); p.appendChild(document.createTextNode(pair[1])); box.appendChild(p);
    });
    var grid = el('div', 'thumbs');
    s.viewpoints.forEach(function (v, i) {
      var f = el('figure', 'thumb'), img = el('img');
      img.src = v.images.showcase || ''; img.loading = 'lazy'; img.alt = s.name + ' ' + v.name;
      f.appendChild(img);
      f.appendChild(el('figcaption', null, v.name + (v.diff !== null && v.diff !== undefined ? '   pixel difference to classic: ' + v.diff : '')));
      f.onclick = function () { open(s, i); };
      grid.appendChild(f);
    });
    box.appendChild(grid);
    host.appendChild(box);
  });
})();
</script>
</body>
</html>
'@

$html = ($part1 + $json + $part2)
Set-Content -LiteralPath $OutputPath -Value $html -Encoding utf8
Write-Host ("Report: {0}  ({1:N1} MB)" -f $OutputPath, ((Get-Item -LiteralPath $OutputPath).Length / 1MB))
Write-Host ("Scenes: {0}, viewpoints: {1}" -f $scenes.Count, (($scenes | ForEach-Object { $_.viewpoints.Count } | Measure-Object -Sum).Sum))
