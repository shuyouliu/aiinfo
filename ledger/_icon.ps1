Add-Type -AssemblyName System.Drawing

function New-Icon {
    param([string]$Path, [int]$Size)
    $dir = Split-Path -Parent $Path
    if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }

    $bmp = New-Object System.Drawing.Bitmap($Size, $Size)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.Clear([System.Drawing.Color]::Transparent)

    $pad = [int]($Size * 0.08)
    $r = [int]($Size * 0.22)
    $w = $Size - 2 * $pad
    $d = 2 * $r
    $gp = New-Object System.Drawing.Drawing2D.GraphicsPath
    $gp.AddArc($pad, $pad, $d, $d, 180, 90)
    $gp.AddArc($pad + $w - $d, $pad, $d, $d, 270, 90)
    $gp.AddArc($pad + $w - $d, $pad + $w - $d, $d, $d, 0, 90)
    $gp.AddArc($pad, $pad + $w - $d, $d, $d, 90, 90)
    $gp.CloseFigure()

    $bg = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 47, 107, 255))
    $g.FillPath($bg, $gp)

    $white = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::White)
    $unit = $Size / 100.0
    $lineH = [int](7 * $unit)
    $left = [int](30 * $unit)
    $tops = @(30, 47, 64)
    $lens = @(40, 40, 22)
    for ($i = 0; $i -lt 3; $i++) {
        $rect = New-Object System.Drawing.Rectangle($left, [int]($tops[$i] * $unit), [int]($lens[$i] * $unit), $lineH)
        $g.FillRectangle($white, $rect)
    }

    $bmp.Save($Path, [System.Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose()
    $bmp.Dispose()
    Write-Host ("wrote " + $Path + " " + (Get-Item $Path).Length + " bytes")
}

New-Icon -Path 'D:\mywork\aiinfo\ledger\AppScope\resources\base\media\app_icon.png' -Size 512
New-Icon -Path 'D:\mywork\aiinfo\ledger\entry\src\main\resources\base\media\startIcon.png' -Size 216
