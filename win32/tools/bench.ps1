$ErrorActionPreference = 'Stop'
Add-Type @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class P {
    public delegate bool EnumProc(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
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

$exe = 'D:\mywork\aiinfo\win32\bin\FloatClock.exe'
Get-Process FloatClock -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Milliseconds 500

# 启动耗时：从 CreateProcess 到窗口可枚举
$sw = [System.Diagnostics.Stopwatch]::StartNew()
$p = Start-Process -FilePath $exe -PassThru
$found = $false
while ($sw.ElapsedMilliseconds -lt 8000) {
    if ([P]::FindByPid([uint32]$p.Id, 'FloatClockWnd') -ne [IntPtr]::Zero) { $found = $true; break }
    Start-Sleep -Milliseconds 10
}
$sw.Stop()
Write-Host ("启动到窗口出现: {0} ms  (found={1})" -f $sw.ElapsedMilliseconds, $found)

Start-Sleep -Seconds 2
$p.Refresh()
$c1 = $p.TotalProcessorTime.TotalMilliseconds
$m1 = [math]::Round($p.WorkingSet64/1MB,1)
Start-Sleep -Seconds 10
$p.Refresh()
$c2 = $p.TotalProcessorTime.TotalMilliseconds
$m2 = [math]::Round($p.WorkingSet64/1MB,1)

$cpuPct = ($c2 - $c1) / 10000.0 * 100.0
Write-Host ("空闲 10s CPU 时间: {0} ms  -> 平均 {1:F2}% 单核" -f [int]($c2-$c1), $cpuPct)
Write-Host ("内存: WorkingSet {0}MB -> {1}MB   Private {2}MB" -f $m1, $m2, [math]::Round($p.PrivateMemorySize64/1MB,1))
Write-Host ("线程={0} 句柄={1}" -f $p.Threads.Count, $p.HandleCount)

$p | Stop-Process -Force
Write-Host '完成'
