# Converts the engine's uncompressed 24/32-bit TGA capture to PNG (GDI+ has no TGA codec).
param([Parameter(Mandatory)][string]$In, [Parameter(Mandatory)][string]$Out)
Add-Type -AssemblyName System.Drawing
$b = [IO.File]::ReadAllBytes($In)
$idLen = $b[0]; $type = $b[2]; $w = $b[12] + 256*$b[13]; $h = $b[14] + 256*$b[15]; $bpp = $b[16]; $desc = $b[17]
if ($type -ne 2 -or ($bpp -ne 24 -and $bpp -ne 32)) { throw "unsupported TGA type=$type bpp=$bpp" }
$bytes = $bpp / 8; $off = 18 + $idLen
$bmp = New-Object Drawing.Bitmap $w, $h, ([Drawing.Imaging.PixelFormat]::Format24bppRgb)
$data = $bmp.LockBits((New-Object Drawing.Rectangle 0,0,$w,$h), 'WriteOnly', 'Format24bppRgb')
$stride = $data.Stride; $row = New-Object byte[] $stride
$topDown = ($desc -band 0x20) -ne 0
for ($y = 0; $y -lt $h; $y++) {
  $src = $off + $y * $w * $bytes
  if ($bytes -eq 3) { [Array]::Copy($b, $src, $row, 0, $w*3) }
  else { for ($x=0;$x -lt $w;$x++){ $row[3*$x]=$b[$src+4*$x]; $row[3*$x+1]=$b[$src+4*$x+1]; $row[3*$x+2]=$b[$src+4*$x+2] } }
  $dy = if ($topDown) { $y } else { $h - 1 - $y }
  [Runtime.InteropServices.Marshal]::Copy($row, 0, [IntPtr]($data.Scan0.ToInt64() + $dy*$stride), $stride)
}
$bmp.UnlockBits($data); $bmp.Save($Out, [Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
