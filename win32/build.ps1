$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Definition)
if (-not (Test-Path (Join-Path $root 'win32\src\main.cpp'))) {
    $root = Split-Path -Parent $MyInvocation.MyCommand.Definition
}

$src     = Join-Path $root 'win32\src\main.cpp'
$resDir  = Join-Path $root 'win32\res'
$binDir  = Join-Path $root 'win32\bin'
$objDir  = Join-Path $root 'win32\obj'
$outExe  = Join-Path $binDir 'FloatClock.exe'

Write-Host '定位 MinGW-w64 ...'
$gxx = $null
$windres = $null

# 0) 仓库内便携工具链
$local = Join-Path $root 'toolchain\mingw\mingw64\bin\g++.exe'
if (Test-Path $local) {
    $gxx = $local
    $windres = Join-Path (Split-Path -Parent $local) 'windres.exe'
}

# 1) 已装 WinLibs（winget 安装）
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

# 2) PATH 里的 g++
if (-not $gxx) {
    $cmd = Get-Command g++ -ErrorAction SilentlyContinue
    if ($cmd) {
        $gxx = $cmd.Source
        $windres = Join-Path (Split-Path -Parent $gxx) 'windres.exe'
    }
}

if (-not $gxx -or -not (Test-Path $gxx)) {
    throw '未找到 g++，请先安装 MinGW-w64（winget install BrechtSanders.WinLibs.POSIX.UCRT）'
}

Write-Host ('g++     = ' + $gxx)
Write-Host ('windres = ' + $windres)

New-Item -ItemType Directory -Force -Path $binDir, $objDir | Out-Null

$resObj = Join-Path $objDir 'app.res.o'
Write-Host '编译资源 ...'
& $windres -I $resDir -i (Join-Path $resDir 'app.rc') -o $resObj -O coff
if ($LASTEXITCODE -ne 0) { throw '资源编译失败' }

Write-Host '编译 exe ...'
$flags = @(
    $src,
    $resObj,
    '-o', $outExe,
    '-std=c++17',
    '-O2',
    '-s',
    '-mwindows',
    '-DNDEBUG',
    '-DUNICODE',
    '-D_UNICODE',
    '-static',
    '-static-libgcc',
    '-static-libstdc++',
    '-fno-exceptions',
    '-fno-rtti',
    '-ld2d1',
    '-ldwrite',
    '-lshell32',
    '-luser32',
    '-lgdi32',
    '-lole32',
    '-luuid',
    '-ladvapi32',
    '-Wl,--gc-sections',
    '-ffunction-sections',
    '-fdata-sections'
)

& $gxx @flags
if ($LASTEXITCODE -ne 0) { throw "编译失败，退出码 $LASTEXITCODE" }

$size = (Get-Item $outExe).Length
Write-Host ''
Write-Host ('完成: ' + $outExe)
Write-Host ('体积: ' + $size + ' 字节 (' + [math]::Round($size / 1KB, 1) + ' KB)')
