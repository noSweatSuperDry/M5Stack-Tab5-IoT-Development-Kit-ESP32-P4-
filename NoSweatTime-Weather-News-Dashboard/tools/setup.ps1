$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
# Toolchain is shared by every firmware project in the workspace (one level up).
$toolsRoot = Join-Path (Split-Path $projectRoot -Parent) '.tools'
Push-Location $projectRoot
try {
    $env:IDF_TOOLS_PATH = Join-Path $toolsRoot 'espressif'
    if (!(Test-Path (Join-Path $toolsRoot 'esp-idf\tools\idf.py'))) {
        git clone --branch v5.5.2 --depth 1 --shallow-submodules --recursive https://github.com/espressif/esp-idf.git "$toolsRoot/esp-idf"
        if ($LASTEXITCODE -ne 0) { throw 'ESP-IDF download failed' }
    }
    python "$toolsRoot/esp-idf/tools/idf_tools.py" install --targets esp32p4
    if ($LASTEXITCODE -ne 0) { throw 'Tool installation failed' }
    python "$toolsRoot/esp-idf/tools/idf_tools.py" install-python-env
    if ($LASTEXITCODE -ne 0) { throw 'Python environment installation failed' }
} finally { Pop-Location }
