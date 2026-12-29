$ErrorActionPreference = 'Stop'

# 阿三投屏 电脑端编译脚本（MinGW-w64 g++，静态链接，无第三方运行库）
#
# 两个坑，别改：
# 1) 本文件含中文，必须存为 UTF-8 with BOM，否则 Windows PowerShell 按 ANSI 解析会乱码。
# 2) MinGW 的 g++/windres 拿到中文绝对路径会按 ANSI 转码成乱码，所以一律先切工作目录，
#    再用相对路径传参；产物先出 ASCII 名，最后由 PowerShell 改名成中文。

$root = Split-Path -Parent $MyInvocation.MyCommand.Definition
$srcDir = Join-Path $root 'src'
$resDir = Join-Path $root 'res'
$binDir = Join-Path $root 'bin'
$objDir = Join-Path $root 'obj'
$tmpExe = Join-Path $binDir 'AsanCast.exe'
$outExe = Join-Path $binDir '阿三投屏.exe'

$gxx = $null
$candidates = @(
    (Join-Path $root 'toolchain\mingw\mingw64\bin\g++.exe'),
    'D:\mywork\aiinfo\toolchain\mingw\mingw64\bin\g++.exe'
)
foreach ($c in $candidates) {
    if ((Test-Path -LiteralPath $c)) { $gxx = $c; break }
}
if (-not $gxx) {
    $cmd = Get-Command g++ -ErrorAction SilentlyContinue
    if ($cmd) { $gxx = $cmd.Source }
}
if (-not $gxx) { throw 'g++ 未找到：把 MinGW 放到 toolchain\mingw\mingw64\bin\ 或装到 PATH' }

$windres = Join-Path (Split-Path -Parent $gxx) 'windres.exe'

Write-Host ('g++     = ' + $gxx)
Write-Host ('windres = ' + $windres)

New-Item -ItemType Directory -Force -Path $binDir, $objDir | Out-Null
Remove-Item -LiteralPath $tmpExe -Force -ErrorAction SilentlyContinue
Remove-Item -LiteralPath $outExe -Force -ErrorAction SilentlyContinue

$log = Join-Path $root 'build.log'
Remove-Item -LiteralPath $log -Force -ErrorAction SilentlyContinue

# 1) 不打包 manifest：MinGW 会自带 default-manifest.o，两份会冲突（multiple non-default manifests）。
#    DPI 感知在 wWinMain 里用 SetProcessDPIAware() 完成，够用。

# 2) 编译 + 链接
Push-Location $srcDir
try {
    $sources = Get-ChildItem -Name '*.cpp'
    Write-Host ('源文件：' + ($sources -join ', '))

    $flags = @(
        $sources,
        '-o', '..\bin\AsanCast.exe',
        '-std=c++17',
        '-Os',
        '-s',
        '-mwindows',
        '-municode',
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
        '-lcomdlg32',
        '-lcomctl32',
        '-lwinmm',
        '-lws2_32',
        '-liphlpapi',
        '-lwlanapi',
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

    Write-Host '编译 exe ...'
    & $gxx @flags 2>&1 | Out-File -FilePath $log -Append -Encoding UTF8
    if ($LASTEXITCODE -ne 0) {
        Write-Host '---- build.log ----'
        Get-Content -LiteralPath $log -Encoding UTF8 | Select-Object -Last 40 | ForEach-Object { Write-Host $_ }
        throw ('编译失败，退出码 ' + $LASTEXITCODE)
    }
} finally {
    Pop-Location
}

# 3) 改中文名
if ((Test-Path -LiteralPath $tmpExe)) {
    Move-Item -LiteralPath $tmpExe -Destination $outExe -Force
}

$size = (Get-Item -LiteralPath $outExe).Length
Write-Host ''
Write-Host ('完成：' + $outExe)
Write-Host ('体积：' + $size + ' 字节 (' + [math]::Round($size / 1KB, 1) + ' KB)')
