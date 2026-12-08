$ErrorActionPreference = 'Stop'

Add-Type -AssemblyName System.Drawing

$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Definition)
$assetDir = Join-Path $root 'assets'
New-Item -ItemType Directory -Force -Path $assetDir | Out-Null

function New-ClockBitmap([int]$size) {
    $bmp = New-Object System.Drawing.Bitmap($size, $size)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.Clear([System.Drawing.Color]::Transparent)

    $s = $size / 256.0
    $pad = 16 * $s
    $radius = 58 * $s
    $w = $size - $pad * 2
    $h = $size - $pad * 2

    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $path.AddArc($pad, $pad, $radius, $radius, 180, 90)
    $path.AddArc($pad + $w - $radius, $pad, $radius, $radius, 270, 90)
    $path.AddArc($pad + $w - $radius, $pad + $h - $radius, $radius, $radius, 0, 90)
    $path.AddArc($pad, $pad + $h - $radius, $radius, $radius, 90, 90)
    $path.CloseFigure()

    $back = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(255, 16, 20, 26))
    $g.FillPath($back, $path)

    $ringPen = New-Object System.Drawing.Pen ([System.Drawing.Color]::FromArgb(255, 234, 241, 250)), (11 * $s)
    $d = 148 * $s
    $o = ($size - $d) / 2
    $g.DrawEllipse($ringPen, $o, $o, $d, $d)

    $handPen = New-Object System.Drawing.Pen ([System.Drawing.Color]::FromArgb(255, 234, 241, 250)), (13 * $s)
    $handPen.StartCap = [System.Drawing.Drawing2D.LineCap]::Round
    $handPen.EndCap = [System.Drawing.Drawing2D.LineCap]::Round
    $cx = $size / 2.0
    $cy = $size / 2.0
    $g.DrawLine($handPen, $cx, $cy, $cx, $cy - 52 * $s)
    $g.DrawLine($handPen, $cx, $cy, $cx + 38 * $s, $cy + 22 * $s)

    $secPen = New-Object System.Drawing.Pen ([System.Drawing.Color]::FromArgb(255, 88, 166, 255)), (9 * $s)
    $secPen.StartCap = [System.Drawing.Drawing2D.LineCap]::Round
    $secPen.EndCap = [System.Drawing.Drawing2D.LineCap]::Round
    $g.DrawLine($secPen, $cx, $cy, $cx - 30 * $s, $cy + 24 * $s)

    $g.Dispose()
    $back.Dispose()
    $ringPen.Dispose()
    $handPen.Dispose()
    $secPen.Dispose()
    $path.Dispose()

    return $bmp
}

Write-Host '生成 assets\tray.png ...'
$tray = New-ClockBitmap 64
$tray.Save((Join-Path $assetDir 'tray.png'), [System.Drawing.Imaging.ImageFormat]::Png)
$tray.Dispose()

Write-Host '生成 assets\icon.ico ...'
$icon = New-ClockBitmap 256
$ms = New-Object System.IO.MemoryStream
$icon.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
$png = $ms.ToArray()
$ms.Dispose()
$icon.Dispose()

$icoPath = Join-Path $assetDir 'icon.ico'
$fs = [System.IO.File]::Create($icoPath)
$bw = New-Object System.IO.BinaryWriter($fs)
$bw.Write([UInt16]0)
$bw.Write([UInt16]1)
$bw.Write([UInt16]1)
$bw.Write([Byte]0)
$bw.Write([Byte]0)
$bw.Write([Byte]0)
$bw.Write([Byte]0)
$bw.Write([UInt16]1)
$bw.Write([UInt16]32)
$bw.Write([UInt32]$png.Length)
$bw.Write([UInt32]22)
$bw.Write($png)
$bw.Flush()
$fs.Close()

Write-Host ('完成: {0}, {1}' -f (Join-Path $assetDir 'tray.png'), $icoPath)
