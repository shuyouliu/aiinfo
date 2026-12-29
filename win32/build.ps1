$ErrorActionPreference = 'Stop'

# NOTE: keep this file ASCII-only. Windows PowerShell 5.1 parses scripts
# without a BOM using the ANSI code page, so non-ASCII text here breaks parsing.

$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Definition)
if (-not (Test-Path (Join-Path $root 'win32\src\common.h'))) {
    $root = Split-Path -Parent $MyInvocation.MyCommand.Definition
}

$srcDir = Join-Path $root 'win32\src'
$resDir = Join-Path $root 'win32\res'
$binDir = Join-Path $root 'win32\bin'
$objDir = Join-Path $root 'win32\obj'
$outExe = Join-Path $binDir 'AsanInfo.exe'

$gxx = $null
$windres = $null

# 0) portable toolchain shipped inside the repo
$local = Join-Path $root 'toolchain\mingw\mingw64\bin\g++.exe'
if (Test-Path $local) {
    $gxx = $local
    $windres = Join-Path (Split-Path -Parent $local) 'windres.exe'
}

# 1) WinLibs installed by winget
$pkgRoot = Join-Path $env:LOCALAPPDATA 'Microsoft\WinGet\Packages'
if (-not $gxx -and (Test-Path $pkgRoot)) {
    $cand = Get-ChildItem $pkgRoot -Directory -Filter 'BrechtSanders.WinLibs*' -ErrorAction SilentlyContinue |
            ForEach-Object { Get-ChildItem $_.FullName -Recurse -Filter 'g++.exe' -ErrorAction SilentlyContinue } |
            Select-Object -First 1
    if ($cand) {
        $gxx = $cand.FullName
        $windres = Join-Path $cand.DirectoryName 'windres.exe'
    }
}

# 2) g++ on PATH
if (-not $gxx) {
    $cmd = Get-Command g++ -ErrorAction SilentlyContinue
    if ($cmd) {
        $gxx = $cmd.Source
        $windres = Join-Path (Split-Path -Parent $gxx) 'windres.exe'
    }
}

if (-not $gxx -or -not (Test-Path $gxx)) {
    throw 'g++ not found. Install MinGW-w64 first: winget install BrechtSanders.WinLibs.POSIX.UCRT'
}

Write-Host ('g++     = ' + $gxx)
Write-Host ('windres = ' + $windres)

New-Item -ItemType Directory -Force -Path $binDir, $objDir | Out-Null

$resObj = Join-Path $objDir 'app.res.o'
Write-Host 'Compiling resources ...'
& $windres -I $resDir -i (Join-Path $resDir 'app.rc') -o $resObj -O coff
if ($LASTEXITCODE -ne 0) { throw 'resource compile failed' }

$sources = Get-ChildItem (Join-Path $srcDir '*.cpp') | ForEach-Object { $_.FullName }
Write-Host ('Source files: ' + $sources.Count)
$sources | ForEach-Object { '  ' + (Split-Path -Leaf $_) }

Write-Host 'Compiling exe ...'
$flags = @(
    $sources,
    $resObj,
    '-o', $outExe,
    '-std=c++17',
    '-Os',
    '-s',
    '-mwindows',
    '-DNDEBUG',
    '-DUNICODE',
    '-D_UNICODE',
    '-static',
    '-static-libgcc',
    '-static-libstdc++',
    '-fno-rtti',
    '-fno-exceptions',
    '-fno-asynchronous-unwind-tables',
    '-ld2d1',
    '-ldwrite',
    '-lwindowscodecs',
    '-lcomctl32',
    '-limm32',
    '-lcomdlg32',
    '-lshell32',
    '-luxtheme',
    '-luser32',
    '-lgdi32',
    '-lole32',
    '-luuid',
    '-ladvapi32',
    '-lws2_32',
    '-Wl,--gc-sections',
    '-ffunction-sections',
    '-fdata-sections'
)

& $gxx @flags
if ($LASTEXITCODE -ne 0) { throw ('compile failed, exit code ' + $LASTEXITCODE) }

$size = (Get-Item $outExe).Length
Write-Host ''
Write-Host ('Done: ' + $outExe)
Write-Host ('Size: ' + $size + ' bytes (' + [math]::Round($size / 1KB, 1) + ' KB)')
