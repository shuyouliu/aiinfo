# Build everything into out\ (AsanInfo + two standalone tools)
#
# ASCII-only on purpose: Windows PowerShell 5.1 parses BOM-less scripts with
# the ANSI code page, so non-ASCII characters here would break parsing.
#
# Layout produced:
#   out\AsanInfo.exe
#   out\tools\asancast\<screen share>.exe
#   out\tools\asanshell\ (asanshell.exe + Qt6 runtime)
#
# The three binaries are separate processes. AsanInfo only CreateProcess()es
# the two tools, so its own memory footprint and startup time stay unchanged.

param(
    [switch]$SkipShell   # skip the Qt6 tool when MSYS2 is not available
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Definition
$out  = Join-Path $root 'out'

Write-Host '=== 1/3 AsanInfo core ==='
& (Join-Path $root 'win32\build.ps1')

Write-Host '=== 2/3 asancast (screen share, static, same mingw) ==='
& (Join-Path $root 'tools\asancast\build.ps1')

Write-Host '=== 3/3 asanshell (Qt6 via MSYS2) ==='
$bash = 'D:\msys64\usr\bin\bash.exe'
if ($SkipShell) {
    Write-Host 'skipped (-SkipShell)'
} elseif (-not (Test-Path $bash)) {
    Write-Host 'MSYS2 not found at D:\msys64, skipped. Install MSYS2 UCRT64 + qt6 to build asanshell.'
} else {
    & (Join-Path $root 'tools\asanshell\build.ps1')
}

Write-Host '=== assembling out ==='
New-Item -ItemType Directory -Force -Path $out | Out-Null
Copy-Item (Join-Path $root 'win32\bin\AsanInfo.exe') (Join-Path $out 'AsanInfo.exe') -Force

$castBin = Join-Path $root 'tools\asancast\bin'
$castExe = Get-ChildItem -Path $castBin -Filter '*.exe' -ErrorAction SilentlyContinue | Select-Object -First 1
if ($castExe) {
    $castOut = Join-Path $out 'tools\asancast'
    New-Item -ItemType Directory -Force -Path $castOut | Out-Null
    Copy-Item $castExe.FullName (Join-Path $castOut $castExe.Name) -Force
} else {
    Write-Host 'asancast exe not found, skipped'
}

$shellDist = Join-Path $root 'tools\asanshell\dist'
if (Test-Path (Join-Path $shellDist 'asanshell.exe')) {
    $shellOut = Join-Path $out 'tools\asanshell'
    New-Item -ItemType Directory -Force -Path $shellOut | Out-Null
    Copy-Item (Join-Path $shellDist '*') $shellOut -Recurse -Force
} else {
    Write-Host 'asanshell dist not found, skipped'
}

$files = Get-ChildItem $out -Recurse -File
$mb = [math]::Round((($files | Measure-Object Length -Sum).Sum / 1MB), 1)
Write-Host ''
Write-Host ('out ready: ' + $files.Count + ' files, ' + $mb + ' MB')
Write-Host ('  AsanInfo.exe : ' + (Get-Item (Join-Path $out 'AsanInfo.exe')).Length + ' B')
