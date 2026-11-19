# Dot-source from build.ps1 / flash.ps1. ESP-IDF rejects paths with spaces, and this workspace
# lives in "D:\M5Stack Tab5 IoT Development Kit (ESP32-P4)", so the workspace is mapped to a
# drive letter with `subst` for the duration of the command (Invoke-Idf removes it again).
$ErrorActionPreference = 'Stop'
$script:projectName = Split-Path (Split-Path $PSScriptRoot -Parent) -Leaf
$script:workspace = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent

function Invoke-Idf([string[]]$IdfArgs) {
    $drive = $null
    $created = $false
    $root = $workspace
    if ($workspace -match ' ') {
        # Reuse an existing mapping of this workspace, otherwise take a free letter.
        foreach ($line in (subst)) {
            if ($line -match '^([A-Z]:)\\: => (.+)$' -and $Matches[2].TrimEnd('\') -eq $workspace.TrimEnd('\')) {
                $drive = $Matches[1]
            }
        }
        if (!$drive) {
            $used = (Get-PSDrive -PSProvider FileSystem).Name
            $drive = ('T', 'U', 'V', 'W', 'X', 'Y', 'Z' | Where-Object { $used -notcontains $_ } | Select-Object -First 1) + ':'
            subst $drive $workspace
            if ($LASTEXITCODE -ne 0) { throw "subst $drive failed" }
            $created = $true
        }
        $root = "$drive\"
    }
    $projectRoot = Join-Path $root $projectName
    $toolsRoot = Join-Path $root '.tools'
    # A build tree configured under another drive letter cannot be reused by CMake.
    $cache = Join-Path $projectRoot 'build\CMakeCache.txt'
    if ((Test-Path $cache) -and !(Select-String -Path $cache -SimpleMatch -Quiet "CMAKE_HOME_DIRECTORY:INTERNAL=$($projectRoot.Replace('\','/'))")) {
        Write-Host "Build folder was configured from another path; reconfiguring."
        Remove-Item -Recurse -Force (Join-Path $projectRoot 'build')
    }
    $env:IDF_TOOLS_PATH = Join-Path $toolsRoot 'espressif'
    $env:IDF_PATH = Join-Path $toolsRoot 'esp-idf'
    $env:IDF_COMPONENT_CACHE_PATH = Join-Path $toolsRoot 'cache'
    $env:ESP_IDF_VERSION = '5.5' # normally set by ESP-IDF's export script; some Kconfig files need it
    # Build the environment from the installed tool folders. export.ps1 is not used: it resolves
    # the subst drive back to the real path (with spaces) and its tool registry still names the
    # workspace's old location.
    $tools = Join-Path $env:IDF_TOOLS_PATH 'tools'
    function Get-ToolDir([string]$name) {
        $dir = Get-ChildItem (Join-Path $tools $name) -Directory | Sort-Object Name | Select-Object -Last 1
        if (!$dir) { throw "ESP-IDF tool '$name' is not installed under $tools" }
        $dir.FullName
    }
    $paths = @(
        (Join-Path (Get-ToolDir 'riscv32-esp-elf') 'riscv32-esp-elf\bin'),
        (Join-Path (Get-ToolDir 'cmake') 'bin'),
        (Get-ToolDir 'ninja'),
        (Get-ChildItem (Get-ToolDir 'ccache') -Directory | Select-Object -First 1).FullName,
        (Get-ToolDir 'idf-exe')
    )
    $env:ESP_ROM_ELF_DIR = (Get-ToolDir 'esp-rom-elfs') + '\'
    $env:IDF_PYTHON_ENV_PATH = (Get-ChildItem (Join-Path $env:IDF_TOOLS_PATH 'python_env') -Directory |
        Where-Object Name -like 'idf5.5_*' | Select-Object -First 1).FullName
    $python = Join-Path $env:IDF_PYTHON_ENV_PATH 'Scripts\python.exe'
    $savedPath = $env:PATH
    $env:PATH = ((@(Join-Path $env:IDF_PYTHON_ENV_PATH 'Scripts') + $paths) -join ';') + ';' + $env:PATH
    Push-Location $projectRoot
    try {
        # Native tools print progress on stderr; Windows PowerShell 5.1 would treat that as fatal.
        $ErrorActionPreference = 'Continue'
        # CMake + Ninja are driven directly instead of through idf.py: idf.py calls realpath() on
        # the project, which turns the subst drive back into the path with spaces.
        $build = Join-Path $projectRoot 'build'
        if (!(Test-Path (Join-Path $build 'build.ninja'))) {
            & cmake -S $projectRoot -B $build -G Ninja "-DPYTHON=$python" -DPYTHON_DEPS_CHECKED=1 `
                -DESP_PLATFORM=1 -DIDF_TARGET=esp32p4 -DCCACHE_ENABLE=1
            if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed' }
        }
        $target = 'all'
        if ($IdfArgs -contains 'flash') {
            $target = 'flash'
            $env:ESPPORT = $IdfArgs[[array]::IndexOf($IdfArgs, '-p') + 1]
        }
        & cmake --build $build --target $target
        if ($LASTEXITCODE -ne 0) { throw "Firmware $target failed" }
        if ($IdfArgs -contains 'monitor') {
            & $python -m esp_idf_monitor -p $env:ESPPORT (Join-Path $build "$((Get-ChildItem $build -Filter *.elf | Select-Object -First 1).Name)")
        }
    } finally {
        Pop-Location
        $env:PATH = $savedPath
        if ($created) { subst $drive /D | Out-Null }
    }
}
