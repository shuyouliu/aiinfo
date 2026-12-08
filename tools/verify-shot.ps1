$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Definition)
$electron = Join-Path $root 'node_modules\electron\dist\electron.exe'
$logPath = Join-Path $root 'run.log'
$errPath = Join-Path $root 'run.err'
$shotPath = Join-Path $root 'verify-window.png'

Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type -TypeDefinition 'using System.Runtime.InteropServices; public class DpiProbe { [DllImport("user32.dll")] public static extern bool SetProcessDPIAware(); }'
[void][DpiProbe]::SetProcessDPIAware()

Get-Process electron -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 500
Remove-Item $logPath, $errPath -ErrorAction SilentlyContinue

$proc = Start-Process $electron -ArgumentList '.' -PassThru -WorkingDirectory $root `
    -RedirectStandardOutput $logPath -RedirectStandardError $errPath
Start-Sleep -Seconds 8

Write-Host ("alive=" + (-not $proc.HasExited))
if (Test-Path $logPath) {
    Get-Content $logPath
}

$bounds = New-Object System.Drawing.Rectangle 0, 0, 2880, 1800
$screen = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
$full = New-Object System.Drawing.Bitmap $screen.Width, $screen.Height
$g = [System.Drawing.Graphics]::FromImage($full)
$g.CopyFromScreen(0, 0, 0, 0, (New-Object System.Drawing.Size $screen.Width, $screen.Height))

$scale = 1440.0 / $screen.Width
$small = New-Object System.Drawing.Bitmap ([int]($screen.Width * $scale)), ([int]($screen.Height * $scale))
$g2 = [System.Drawing.Graphics]::FromImage($small)
$g2.InterpolationMode = 'HighQualityBicubic'
$g2.DrawImage($full, 0, 0, $small.Width, $small.Height)
$small.Save($shotPath, [System.Drawing.Imaging.ImageFormat]::Png)
$g.Dispose(); $g2.Dispose(); $full.Dispose(); $small.Dispose()

Write-Host ("screen=" + $screen.Width + 'x' + $screen.Height)
Write-Host ("shot=" + $shotPath)

$proc | Stop-Process -Force -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 500
Get-Process electron -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
Write-Host 'stopped'
