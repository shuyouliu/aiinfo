# Build asanShell (C++/Qt6) and deploy to dist\
# Requires MSYS2 UCRT64 toolchain at D:\msys64 (gcc, cmake, ninja, qt6-base, qt6-tools, qt6-translations, libssh)
#
# Usage:
#   .\build.ps1              # build + deploy
#   .\build.ps1 -Clean       # wipe build dir first
#   .\build.ps1 -NoDeploy    # build only

param(
    [switch]$Clean,
    [switch]$NoDeploy
)

$ErrorActionPreference = 'Stop'
$Root   = $PSScriptRoot
$Bash   = 'D:\msys64\usr\bin\bash.exe'
$Build  = Join-Path $Root 'build'
$Dist   = Join-Path $Root 'dist'
$Log    = Join-Path $env:TEMP 'asanshell-build.log'

if (-not (Test-Path $Bash)) {
    throw "MSYS2 bash not found: $Bash"
}

if ($Clean -and (Test-Path $Build)) {
    Write-Host "Removing $Build"
    Remove-Item $Build -Recurse -Force
}

# MSYS2 path form: D:\mywork\asanshell -> /d/mywork/asanshell
$winPath = $Root -replace '\\', '/'
$posix = '/' + $winPath.Substring(0, 1).ToLower() + $winPath.Substring(2)

$cmd = "export PATH=/ucrt64/bin:`$PATH; cd $posix; " +
       "cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && " +
       "cmake --build build"

Write-Host "Building..."
$p = Start-Process -FilePath $Bash `
        -ArgumentList @('-c', $cmd) `
        -Wait -NoNewWindow -PassThru `
        -RedirectStandardOutput $Log -RedirectStandardError "$Log.err"

# Only surface real build output; the MSYS2 shell dumps its whole environment first
Get-Content $Log -Encoding UTF8 |
    Where-Object { $_ -match '^\[\d+/\d+\]|error:|Error|warning:|APP=' } |
    Write-Host
if ($p.ExitCode -ne 0) {
    Get-Content "$Log.err" -Encoding UTF8 | Write-Host
    throw "Build failed, see $Log"
}

$exe = Join-Path $Build 'asanshell.exe'
if (-not (Test-Path $exe)) { throw "Build produced no asanshell.exe" }

if ($NoDeploy) {
    Write-Host "Built: $exe"
    return
}

# Deploy
Write-Host "Deploying to $Dist"
New-Item -ItemType Directory -Force $Dist | Out-Null
Copy-Item $exe (Join-Path $Dist 'asanshell.exe') -Force

$deploy = "export PATH=/ucrt64/bin:`$PATH; cd $posix; " +
          "windeployqt --release --no-system-d3d-compiler --no-opengl-sw --no-quick-import dist/asanshell.exe"
Start-Process -FilePath $Bash -ArgumentList @('-c', $deploy) -Wait -NoNewWindow `
    -RedirectStandardOutput "$Log.deploy" -RedirectStandardError "$Log.deploy.err" | Out-Null

# gcc runtime DLLs that windeployqt does not copy
foreach ($dll in 'libstdc++-6.dll', 'libgcc_s_seh-1.dll', 'libwinpthread-1.dll') {
    $src = Join-Path 'D:\msys64\ucrt64\bin' $dll
    if (Test-Path $src) { Copy-Item $src (Join-Path $Dist $dll) -Force }
}

# Keep only Chinese + English Qt translations
$tr = Join-Path $Dist 'translations'
if (Test-Path $tr) {
    Get-ChildItem $tr | Where-Object { $_.Name -notin 'qt_zh_CN.qm', 'qt_en.qm' } | Remove-Item -Force
}

$files = Get-ChildItem $Dist -Recurse -File
$mb = [math]::Round((($files | Measure-Object Length -Sum).Sum / 1MB), 1)
Write-Host ""
Write-Host "Done. $($files.Count) files, $mb MB"
Write-Host "Run: $Dist\asanshell.exe"
