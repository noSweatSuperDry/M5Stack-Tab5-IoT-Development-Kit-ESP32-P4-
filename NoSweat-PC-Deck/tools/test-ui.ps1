# Renders the deck UI on the PC with a fake PC link, checks touch behaviour and writes
# screenshots to docs\preview. Needs a firmware build first (for LVGL) and the host compiler:
#   python -m pip install --target ..\.tools\host ziglang==0.17.1 pillow==13.0.0
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
$toolsRoot = Join-Path (Split-Path $projectRoot -Parent) '.tools'
$zig = "$toolsRoot\host\ziglang\zig.exe"
$cmake = (Get-ChildItem "$toolsRoot\espressif\tools\cmake" -Directory | Select-Object -Last 1).FullName + '\bin\cmake.exe'
$ninja = (Get-ChildItem "$toolsRoot\espressif\tools\ninja" -Directory | Select-Object -Last 1).FullName + '\ninja.exe'
if (!(Test-Path $zig)) { throw 'Host compiler missing; see the comment at the top of this script.' }
if (!(Test-Path "$projectRoot\managed_components\lvgl__lvgl")) { throw 'Run tools\build.ps1 first (downloads LVGL).' }
$env:ZIG_GLOBAL_CACHE_DIR = "$toolsRoot\zig-cache"
Push-Location $projectRoot
try {
    $ErrorActionPreference = 'Continue'
    & $cmake -S tests/host -B build-host -G Ninja "-DCMAKE_MAKE_PROGRAM=$ninja" "-DCMAKE_C_COMPILER=$zig" '-DCMAKE_C_COMPILER_ARG1=cc' "-DCMAKE_CXX_COMPILER=$zig" '-DCMAKE_CXX_COMPILER_ARG1=c++' "-DCMAKE_AR=$zig" -DCMAKE_BUILD_TYPE=Debug
    if ($LASTEXITCODE -ne 0) { throw 'Host configure failed' }
    & $cmake --build build-host -j 6
    if ($LASTEXITCODE -ne 0) { throw 'Host build failed' }
    New-Item -ItemType Directory -Force docs\preview | Out-Null
    Push-Location docs\preview
    try {
        & "$projectRoot\build-host\deck_host.exe"
        if ($LASTEXITCODE -ne 0) { throw 'Host UI test failed' }
        $env:PYTHONPATH = "$toolsRoot\host"
        python -c "from pathlib import Path; from PIL import Image; [(Image.open(p).save(p.with_suffix('.png')), p.unlink()) for p in Path('.').glob('*.ppm')]"
    } finally { Pop-Location }
} finally { Pop-Location }
