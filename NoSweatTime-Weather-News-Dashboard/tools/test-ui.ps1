$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
# Toolchain is shared by every firmware project in the workspace (one level up).
$toolsRoot = Join-Path (Split-Path $projectRoot -Parent) '.tools'
Push-Location $projectRoot
try {
    $zig = "$toolsRoot/host/ziglang/zig.exe"
    $cmake = "$toolsRoot/espressif/tools/cmake/3.30.2/bin/cmake.exe"
    $ninja = "$toolsRoot/espressif/tools/ninja/1.12.1/ninja.exe"
    if (!(Test-Path $zig)) { throw 'Install host dependencies: python -m pip install --target ..\.tools\host ziglang==0.17.1 pillow==13.0.0' }
    $env:ZIG_GLOBAL_CACHE_DIR = "$toolsRoot/zig-cache"
    & $cmake -S tests/host -B build/host -G Ninja "-DCMAKE_MAKE_PROGRAM=$ninja" "-DCMAKE_C_COMPILER=$zig" '-DCMAKE_C_COMPILER_ARG1=cc' "-DCMAKE_CXX_COMPILER=$zig" '-DCMAKE_CXX_COMPILER_ARG1=c++' "-DCMAKE_AR=$zig" '-DCMAKE_C_ARCHIVE_CREATE=<CMAKE_AR> ar qc <TARGET> <LINK_FLAGS> <OBJECTS>' '-DCMAKE_C_ARCHIVE_FINISH=' -DCMAKE_BUILD_TYPE=Debug
    if ($LASTEXITCODE -ne 0) { throw 'Host configure failed' }
    & $cmake --build build/host -j 6
    if ($LASTEXITCODE -ne 0) { throw 'Host build failed' }
    & "$projectRoot/build/host/parser_tests.exe"
    if ($LASTEXITCODE -ne 0) { throw 'Parser tests failed' }
    New-Item -ItemType Directory -Force docs/preview | Out-Null
    Push-Location docs/preview
    try {
        & "$projectRoot/build/host/dashboard_host.exe"
        if ($LASTEXITCODE -ne 0) { throw 'Host UI test failed' }
    } finally { Pop-Location }
    $env:PYTHONPATH = "$toolsRoot/host"
    python -c "from pathlib import Path; from PIL import Image; [Image.open(p).save(p.with_suffix('.png')) for p in Path('docs/preview').glob('*.ppm')]"
    if ($LASTEXITCODE -ne 0) { throw 'Screenshot conversion failed' }
} finally { Pop-Location }
