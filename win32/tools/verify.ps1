param(
    [string]$Exe = (Join-Path (Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Definition)) 'bin\FloatClock.exe'),
    [string]$OutDir = (Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Definition))
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

Add-Type @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class Native {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    public delegate bool EnumProc(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] public static extern int GetSystemMetrics(int i);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern int GetWindowLong(IntPtr h, int idx);

    public static IntPtr FindByPid(uint target, string cls) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((h, l) => {
            uint pid; GetWindowThreadProcessId(h, out pid);
            if (pid == target) {
                var sb = new StringBuilder(256);
                GetClassName(h, sb, 256);
                if (sb.ToString() == cls) { found = h; return false; }
            }
            return true;
        }, IntPtr.Zero);
        return found;
    }
}
"@

[Native]::SetProcessDPIAware() | Out-Null

if (-not (Test-Path $Exe)) { throw "找不到 $Exe" }

Get-Process FloatClock -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Milliseconds 500

Write-Host '启动 FloatClock ...'
$proc = Start-Process -FilePath $Exe -PassThru
Start-Sleep -Milliseconds 1500

if ($proc.HasExited) { throw "进程已退出，exit=$($proc.ExitCode)" }

$hwnd = [Native]::FindByPid([uint32]$proc.Id, 'FloatClockWnd')
if ($hwnd -eq [IntPtr]::Zero) { throw '未找到窗口' }

$rc = New-Object Native+RECT
[Native]::GetWindowRect($hwnd, [ref]$rc) | Out-Null
$visible = [Native]::IsWindowVisible($hwnd)
$exStyle = [Native]::GetWindowLong($hwnd, -20)
$ww = $rc.Right - $rc.Left
$wh = $rc.Bottom - $rc.Top

Write-Host ("窗口: ({0},{1}) {2}x{3} visible={4} exStyle=0x{5:X}" -f $rc.Left, $rc.Top, $ww, $wh, $visible, $exStyle)

$proc.Refresh()
$priv = if ($proc.PrivateMemorySize64) { [math]::Round($proc.PrivateMemorySize64 / 1MB, 1) } else { 0 }
$ws   = [math]::Round($proc.WorkingSet64 / 1MB, 1)
Write-Host ("内存: Private={0}MB  WorkingSet={1}MB  线程={2}" -f $priv, $ws, $proc.Threads.Count)

$sw = [Native]::GetSystemMetrics(0)
$sh = [Native]::GetSystemMetrics(1)
Write-Host ("屏幕物理分辨率: {0}x{1}" -f $sw, $sh)

Start-Sleep -Milliseconds 400

# 全屏
$full = New-Object System.Drawing.Bitmap($sw, $sh)
$g = [System.Drawing.Graphics]::FromImage($full)
$g.CopyFromScreen(0, 0, 0, 0, (New-Object System.Drawing.Size($sw, $sh)))
$g.Dispose()
$fullPath = Join-Path $OutDir 'verify-full.png'
$full.Save($fullPath, [System.Drawing.Imaging.ImageFormat]::Png)
$full.Dispose()

# 窗口周边 1:1
$pad = 24
$cx = [Math]::Max(0, $rc.Left - $pad)
$cy = [Math]::Max(0, $rc.Top - $pad)
$cw = [Math]::Min($sw - $cx, $ww + $pad * 2)
$ch = [Math]::Min($sh - $cy, $wh + $pad * 2)

$shot = New-Object System.Drawing.Bitmap($sw, $sh)
$g2 = [System.Drawing.Graphics]::FromImage($shot)
$g2.CopyFromScreen(0, 0, 0, 0, (New-Object System.Drawing.Size($sw, $sh)))
$g2.Dispose()

$crop = $shot.Clone((New-Object System.Drawing.Rectangle($cx, $cy, $cw, $ch)), $shot.PixelFormat)
$cropPath = Join-Path $OutDir 'verify-crop.png'
$crop.Save($cropPath, [System.Drawing.Imaging.ImageFormat]::Png)

# 2 倍放大看字体
$zw = [int]($cw * 2)
$zh = [int]($ch * 2)
$zoom = New-Object System.Drawing.Bitmap($zw, $zh)
$gz = [System.Drawing.Graphics]::FromImage($zoom)
$gz.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::NearestNeighbor
$gz.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::Half
$gz.DrawImage($crop, 0, 0, $zw, $zh)
$gz.Dispose()
$zoomPath = Join-Path $OutDir 'verify-zoom.png'
$zoom.Save($zoomPath, [System.Drawing.Imaging.ImageFormat]::Png)
$zoom.Dispose()

$crop.Dispose()
$shot.Dispose()

Write-Host ("已保存: $fullPath")
Write-Host ("已保存: $cropPath")
Write-Host ("已保存: $zoomPath")

$proc | Stop-Process -Force -ErrorAction SilentlyContinue
Write-Host '已停止进程'
