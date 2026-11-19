param([switch]$Package)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
# Toolchain is shared by every firmware project in the workspace (one level up).
$toolsRoot = Join-Path (Split-Path $projectRoot -Parent) '.tools'
$env:IDF_TOOLS_PATH = Join-Path $toolsRoot 'espressif'
$env:IDF_PATH = Join-Path $toolsRoot 'esp-idf'
$env:IDF_COMPONENT_CACHE_PATH = Join-Path $toolsRoot 'cache'
Push-Location $projectRoot
try {
    . "$env:IDF_PATH\export.ps1"
    if ($LASTEXITCODE -ne 0) { throw 'ESP-IDF environment setup failed' }
    python "$env:IDF_PATH\tools\idf.py" build
    if ($LASTEXITCODE -ne 0) { throw 'Firmware build failed' }
    if ($Package) {
        python tools/package_release.py
        if ($LASTEXITCODE -ne 0) { throw 'Release packaging failed' }
        python tools/verify_release.py
        if ($LASTEXITCODE -ne 0) { throw 'Release verification failed' }
    }
} finally { Pop-Location }
