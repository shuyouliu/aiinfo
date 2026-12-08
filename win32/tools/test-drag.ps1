$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

Add-Type @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class M {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    public delegate bool EnumProc(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] public static extern int GetSystemMetrics(int i);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern void mouse_event(uint f, uint dx, uint dy, uint d, IntPtr e);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string c, string t);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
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

[M]::SetProcessDPIAware() | Out-Null
$exe = 'D:\mywork\aiinfo\win32\bin\FloatClock.exe'
$ini = 'D:\mywork\aiinfo\win32\bin\floatclock.ini'
$out = 'D:\mywork\aiinfo\win32'

Get-Process FloatClock -ErrorAction SilentlyContinue | Stop-Process -Force
Remove-Item $ini -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 400

$p = Start-Process -FilePath $exe -PassThru
Start-Sleep -Milliseconds 1500
$hwnd = [M]::FindByPid([uint32]$p.Id, 'FloatClockWnd')
if ($hwnd -eq [IntPtr]::Zero) { throw '窗口未找到' }

$rc = New-Object M+RECT
[M]::GetWindowRect($hwnd, [ref]$rc) | Out-Null
$w = $rc.Right - $rc.Left; $h = $rc.Bottom - $rc.Top
Write-Host ("起始位置: ({0},{1}) {2}x{3}" -f $rc.Left, $rc.Top, $w, $h)

# --- 拖动测试 ---
$cx = $rc.Left + [int]($w / 2)
$cy = $rc.Top + [int]($h / 2)
[M]::SetCursorPos($cx, $cy) | Out-Null
Start-Sleep -Milliseconds 250
[M]::mouse_event(0x0002, 0, 0, 0, [IntPtr]::Zero)   # LEFTDOWN
Start-Sleep -Milliseconds 150
for ($i = 1; $i -le 6; $i++) {
    [M]::SetCursorPos($cx - $i * 60, $cy + $i * 40) | Out-Null
    Start-Sleep -Milliseconds 60
}
[M]::mouse_event(0x0004, 0, 0, 0, [IntPtr]::Zero)   # LEFTUP
Start-Sleep -Milliseconds 400

$rc2 = New-Object M+RECT
[M]::GetWindowRect($hwnd, [ref]$rc2) | Out-Null
$moved = ($rc2.Left -ne $rc.Left) -or ($rc2.Top -ne $rc.Top)
Write-Host ("拖动后: ({0},{1})  移动={2}  delta=({3},{4})" -f $rc2.Left, $rc2.Top, $moved, ($rc2.Left - $rc.Left), ($rc2.Top - $rc.Top))

# --- 位置是否已写入 ini ---
Start-Sleep -Milliseconds 300
if (Test-Path $ini) {
    $txt = Get-Content $ini -Encoding Default
    $xLine = $txt | Where-Object { $_ -match '^X=' }
    $yLine = $txt | Where-Object { $_ -match '^Y=' }
    Write-Host ("ini 记录: {0} {1}" -f $xLine, $yLine)
}

# --- 托盘图标：展开溢出窗口 ---
$overflow = [M]::FindWindow('NotifyIconOverflowWindow', $null)
if ($overflow -ne [IntPtr]::Zero) {
    [M]::ShowWindow($overflow, 5) | Out-Null   # SW_SHOW
    Start-Sleep -Milliseconds 700
    $sw = [M]::GetSystemMetrics(0); $sh = [M]::GetSystemMetrics(1)
    $scr = New-Object System.Drawing.Bitmap($sw, $sh)
    $g = [System.Drawing.Graphics]::FromImage($scr)
    $g.CopyFromScreen(0, 0, 0, 0, (New-Object System.Drawing.Size($sw, $sh)))
    $g.Dispose()
    $box = New-Object M+RECT
    [M]::GetWindowRect($overflow, [ref]$box) | Out-Null
    $crop = $scr.Clone((New-Object System.Drawing.Rectangle($box.Left, $box.Top, ($box.Right-$box.Left), ($box.Bottom-$box.Top))), $scr.PixelFormat)
    $ovPath = Join-Path $out 'verify-overflow.png'
    $crop.Save($ovPath, [System.Drawing.Imaging.ImageFormat]::Png)
    $crop.Dispose(); $scr.Dispose()
    Write-Host "溢出区截图: $ovPath"
    [M]::ShowWindow($overflow, 0) | Out-Null   # SW_HIDE
} else {
    Write-Host '溢出窗口未找到（可能未启用折叠）'
}

# --- 当前窗口截图 ---
Start-Sleep -Milliseconds 300
$sw = [M]::GetSystemMetrics(0); $sh = [M]::GetSystemMetrics(1)
$scr2 = New-Object System.Drawing.Bitmap($sw, $sh)
$g2 = [System.Drawing.Graphics]::FromImage($scr2)
$g2.CopyFromScreen(0, 0, 0, 0, (New-Object System.Drawing.Size($sw, $sh)))
$g2.Dispose()
$pad = 24
$cxx = [Math]::Max(0, $rc2.Left - $pad)
$cyy = [Math]::Max(0, $rc2.Top - $pad)
$cww = [Math]::Min($sw - $cxx, ($rc2.Right-$rc2.Left) + $pad*2)
$chh = [Math]::Min($sh - $cyy, ($rc2.Bottom-$rc2.Top) + $pad*2)
$c2 = $scr2.Clone((New-Object System.Drawing.Rectangle($cxx, $cyy, $cww, $chh)), $scr2.PixelFormat)
$dragPath = Join-Path $out 'verify-drag.png'
$c2.Save($dragPath, [System.Drawing.Imaging.ImageFormat]::Png)
$c2.Dispose(); $scr2.Dispose()
Write-Host "拖动后截图: $dragPath"

$p | Stop-Process -Force -ErrorAction SilentlyContinue
Write-Host '完成'
