param([Parameter(Mandatory=$true)][ValidatePattern('^COM[0-9]+$')][string]$Port)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
# Toolchain is shared by every firmware project in the workspace (one level up).
$toolsRoot = Join-Path (Split-Path $projectRoot -Parent) '.tools'
if (!(Test-Path "$projectRoot\build\nosweat_dashboard.bin")) { throw 'Build firmware first: tools\build.ps1' }
$env:IDF_TOOLS_PATH = Join-Path $toolsRoot 'espressif'
$env:IDF_PATH = Join-Path $toolsRoot 'esp-idf'
Push-Location $projectRoot
try {
    . "$env:IDF_PATH\export.ps1"
    if ($LASTEXITCODE -ne 0) { throw 'ESP-IDF environment setup failed' }
    python "$env:IDF_PATH\tools\idf.py" -p $Port flash monitor
    if ($LASTEXITCODE -ne 0) { throw 'Flash or monitor failed' }
} finally { Pop-Location }
