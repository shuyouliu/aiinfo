$ErrorActionPreference = 'Stop'
Add-Type @"
using System;
using System.Text;
using System.Collections.Generic;
using System.Runtime.InteropServices;
public class WE {
    public delegate bool EnumProc(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern int GetWindowLong(IntPtr h, int i);

    public static List<string> List(uint target) {
        var res = new List<string>();
        EnumWindows((h, l) => {
            uint pid; GetWindowThreadProcessId(h, out pid);
            if (pid == target) {
                var sb = new StringBuilder(256);
                GetClassName(h, sb, 256);
                res.Add(string.Format("hwnd=0x{0:X} class={1} visible={2} ex=0x{3:X}",
                    h.ToInt64(), sb.ToString(), IsWindowVisible(h), GetWindowLong(h, -20)));
            }
            return true;
        }, IntPtr.Zero);
        return res;
    }
}
"@

$exe = 'D:\mywork\aiinfo\win32\bin\FloatClock.exe'
Get-Process FloatClock -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Milliseconds 300

$p = Start-Process -FilePath $exe -PassThru
for ($i = 1; $i -le 8; $i++) {
    Start-Sleep -Milliseconds 400
    if ($p.HasExited) {
        Write-Host ("[{0}] exited code={1}" -f $i, $p.ExitCode)
        break
    }
    $wins = [WE]::List([uint32]$p.Id)
    Write-Host ("[{0}] alive pid={1} windows={2}" -f $i, $p.Id, $wins.Count)
    if ($wins.Count -gt 0) { $wins | ForEach-Object { Write-Host "      $_" } }
}

if (-not $p.HasExited) {
    $p.Refresh()
    Write-Host ("threads={0} mem={1}MB" -f $p.Threads.Count, [math]::Round($p.WorkingSet64/1MB,1))
    $p | Stop-Process -Force
}
