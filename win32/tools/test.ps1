$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

Add-Type @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class T {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    public delegate bool EnumProc(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] public static extern int GetSystemMetrics(int i);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern IntPtr FindWindowEx(IntPtr p, IntPtr c, string cls, string title);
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

[T]::SetProcessDPIAware() | Out-Null

$exe = 'D:\mywork\aiinfo\win32\bin\FloatClock.exe'
$ini = 'D:\mywork\aiinfo\win32\bin\floatclock.ini'
$out = 'D:\mywork\aiinfo\win32'

Get-Process FloatClock -ErrorAction SilentlyContinue | Stop-Process -Force
Remove-Item $ini -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 400

Write-Host '== 首次启动，测试配置写入 =='
$p = Start-Process -FilePath $exe -PassThru
Start-Sleep -Milliseconds 1500
$hwnd = [T]::FindByPid([uint32]$p.Id, 'FloatClockWnd')
if ($hwnd -eq [IntPtr]::Zero) { throw '窗口未找到' }

$rc = New-Object T+RECT
[T]::GetWindowRect($hwnd, [ref]$rc) | Out-Null
Write-Host ("窗口: ({0},{1}) {2}x{3}" -f $rc.Left, $rc.Top, ($rc.Right-$rc.Left), ($rc.Bottom-$rc.Top))

# 拖动测试：发送 WM_LBUTTONDOWN/MOUSEMOVE/UP 不易模拟真实拖动（用 GetCursorPos），跳过

# 右键菜单：PostMessage WM_RBUTTONUP，lParam=客户区坐标
$lp = [IntPtr](100 -bor (100 -shl 16))
[T]::PostMessage($hwnd, 0x0205, [IntPtr]::Zero, $lp) | Out-Null
Start-Sleep -Milliseconds 900

$sw = [T]::GetSystemMetrics(0)
$sh = [T]::GetSystemMetrics(1)
$shot = New-Object System.Drawing.Bitmap($sw, $sh)
$g = [System.Drawing.Graphics]::FromImage($shot)
$g.CopyFromScreen(0, 0, 0, 0, (New-Object System.Drawing.Size($sw, $sh)))
$g.Dispose()
$menuPath = Join-Path $out 'verify-menu.png'
$shot.Save($menuPath, [System.Drawing.Imaging.ImageFormat]::Png)
$shot.Dispose()
Write-Host "菜单截图: $menuPath"

# 关闭菜单
Add-Type -AssemblyName System.Windows.Forms
[T]::PostMessage($hwnd, 0x0100, [IntPtr]0x1B, [IntPtr]::Zero) | Out-Null   # WM_KEYDOWN VK_ESCAPE
Start-Sleep -Milliseconds 300
[System.Windows.Forms.SendKeys]::SendWait('{ESC}')
Start-Sleep -Milliseconds 400

# 退出：WM_COMMAND IDM_EXIT = 1090
[T]::PostMessage($hwnd, 0x0111, [IntPtr]1090, [IntPtr]::Zero) | Out-Null
Start-Sleep -Milliseconds 700
if ($p.HasExited) { Write-Host ('正常退出 code=' + $p.ExitCode) } else { Write-Host '未退出，强杀'; $p | Stop-Process -Force }

Write-Host '== 配置文件 =='
if (Test-Path $ini) {
    Get-Content $ini -Encoding Unicode | ForEach-Object { Write-Host ("  " + $_) }
} else {
    Write-Host '  !! ini 未生成'
}

Write-Host '== 修改配置后重启（浅色主题 + 100% 不透明 + 小字号）=='
$content = @"
[settings]
TopMost=1
ShowSeconds=1
ShowDate=1
ClickThrough=0
Opacity=100
Scale=74
Theme=1
X=200
Y=200

"@
# 用 Unicode 写入，避免 BOM 导致解析问题
[IO.File]::WriteAllText($ini, $content, (New-Object System.Text.UnicodeEncoding $false, $false))

$p2 = Start-Process -FilePath $exe -PassThru
Start-Sleep -Milliseconds 1500
$hwnd2 = [T]::FindByPid([uint32]$p2.Id, 'FloatClockWnd')
if ($hwnd2 -eq [IntPtr]::Zero) { throw '第二次启动窗口未找到' }
$rc2 = New-Object T+RECT
[T]::GetWindowRect($hwnd2, [ref]$rc2) | Out-Null
Write-Host ("窗口: ({0},{1}) {2}x{3}  (期望 200,200 且更小)" -f $rc2.Left, $rc2.Top, ($rc2.Right-$rc2.Left), ($rc2.Bottom-$rc2.Top))

Start-Sleep -Milliseconds 300
$shot2 = New-Object System.Drawing.Bitmap($sw, $sh)
$g2 = [System.Drawing.Graphics]::FromImage($shot2)
$g2.CopyFromScreen(0, 0, 0, 0, (New-Object System.Drawing.Size($sw, $sh)))
$g2.Dispose()

$pad = 24
$cx = [Math]::Max(0, $rc2.Left - $pad)
$cy = [Math]::Max(0, $rc2.Top - $pad)
$cw = [Math]::Min($sw - $cx, ($rc2.Right-$rc2.Left) + $pad*2)
$ch = [Math]::Min($sh - $cy, ($rc2.Bottom-$rc2.Top) + $pad*2)
$crop = $shot2.Clone((New-Object System.Drawing.Rectangle($cx, $cy, $cw, $ch)), $shot2.PixelFormat)
$lightPath = Join-Path $out 'verify-light.png'
$crop.Save($lightPath, [System.Drawing.Imaging.ImageFormat]::Png)
$crop.Dispose()
$shot2.Dispose()
Write-Host "浅色截图: $lightPath"

# 托盘区域截图（任务栏右下）
$trayW = 600; $trayH = 80
$tx = $sw - $trayW; $ty = $sh - $trayH
$shot3 = New-Object System.Drawing.Bitmap($sw, $sh)
$g3 = [System.Drawing.Graphics]::FromImage($shot3)
$g3.CopyFromScreen(0, 0, 0, 0, (New-Object System.Drawing.Size($sw, $sh)))
$g3.Dispose()
$tray = $shot3.Clone((New-Object System.Drawing.Rectangle($tx, $ty, $trayW, $trayH)), $shot3.PixelFormat)
$trayPath = Join-Path $out 'verify-tray.png'
$tray.Save($trayPath, [System.Drawing.Imaging.ImageFormat]::Png)
$tray.Dispose()
$shot3.Dispose()
Write-Host "托盘截图: $trayPath"

$p2 | Stop-Process -Force -ErrorAction SilentlyContinue
Write-Host '完成'
