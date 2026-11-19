# Dot-source from build.ps1 / flash.ps1.
#
# ESP-IDF cannot build from a path with spaces, and this workspace lives in
# "D:\M5Stack Tab5 IoT Development Kit (ESP32-P4)". Aliases (subst drives, junctions) do not help:
# the component manager resolves the real path, and the camera stack's code generator then splits
# it at the spaces. So the project source is mirrored to a folder without spaces
# (D:\Tab5Build\<project>, on the workspace's drive) and built there; firmware files are copied back to
# <project>\build so flashing and Flash-Tool\make-catalog.py work as before.
# The shared toolchain in ..\.tools is reached through a temporary drive letter.
$ErrorActionPreference = 'Stop'
$script:projectRoot = Split-Path $PSScriptRoot -Parent
$script:projectName = Split-Path $projectRoot -Leaf
$script:workspace = Split-Path $projectRoot -Parent
# Short and on the same drive: the camera driver's headers exceed Windows' 260-character path limit
# under deep folders such as %LOCALAPPDATA%.
$script:staging = Join-Path ((Split-Path -Qualifier $workspace) + '\') "Tab5Build\$projectName"
if ($staging -match ' ') { throw "Staging folder has a space in it: $staging" }

function Sync-Staging {
    # /MIR keeps the copy exact; excluded folders (build output, downloads) are left in place.
    robocopy $projectRoot $staging /MIR /NFL /NDL /NJH /NJS /NP `
        /XD build build-host managed_components release backups logs docs nosweats_dashboard .git `
        /XF sdkconfig.old *.log | Out-Null
    # sdkconfig is copied too: it is the tested configuration. Regenerating it from
    # sdkconfig.defaults loses the ESP32-C6 coprocessor choice that esp_hosted needs.
    if ($LASTEXITCODE -ge 8) { throw "Copying the source to $staging failed (robocopy $LASTEXITCODE)" }
    $global:LASTEXITCODE = 0
}

function Copy-Outputs {
    # Only what flashing and packaging need.
    $from = Join-Path $staging 'build'
    $to = Join-Path $projectRoot 'build'
    robocopy $from $to *.bin *.elf *.map flasher_args.json project_description.json flash_args *-flash_args `
        /NFL /NDL /NJH /NJS /NP | Out-Null
    foreach ($sub in 'bootloader', 'partition_table') {
        robocopy (Join-Path $from $sub) (Join-Path $to $sub) *.bin /NFL /NDL /NJH /NJS /NP | Out-Null
    }
    $global:LASTEXITCODE = 0
}

# Runs `cmake --build` for $Target ('all' or 'flash') in the staging copy.
function Invoke-Firmware([string]$Target = 'all', [string]$Port) {
    Sync-Staging
    $used = (Get-PSDrive -PSProvider FileSystem).Name
    $drive = ('T', 'U', 'V', 'W', 'X', 'Y', 'Z' | Where-Object { $used -notcontains $_ } | Select-Object -First 1) + ':'
    subst $drive $workspace
    if ($LASTEXITCODE -ne 0) { throw "subst $drive failed" }
    $savedPath = $env:PATH
    try {
        $toolsRoot = "$drive\.tools"
        $env:IDF_TOOLS_PATH = "$toolsRoot\espressif"
        $env:IDF_PATH = "$toolsRoot\esp-idf"
        $env:IDF_COMPONENT_CACHE_PATH = "$toolsRoot\cache"
        # Normally set by ESP-IDF's export script; esp_wifi_remote's Kconfig uses it to pick
        # the ESP32-C6 coprocessor options (without it esp_hosted fails: "Unknown Slave Target").
        $env:ESP_IDF_VERSION = '5.5'
        $tools = "$env:IDF_TOOLS_PATH\tools"
        function Get-ToolDir([string]$name) {
            $dir = Get-ChildItem (Join-Path $tools $name) -Directory | Sort-Object Name | Select-Object -Last 1
            if (!$dir) { throw "ESP-IDF tool '$name' is not installed under $tools" }
            $dir.FullName
        }
        $env:ESP_ROM_ELF_DIR = (Get-ToolDir 'esp-rom-elfs') + '\'
        $env:IDF_PYTHON_ENV_PATH = (Get-ChildItem "$env:IDF_TOOLS_PATH\python_env" -Directory |
            Where-Object Name -like 'idf5.5_*' | Select-Object -First 1).FullName
        $python = "$env:IDF_PYTHON_ENV_PATH\Scripts\python.exe"
        $env:PATH = (@("$env:IDF_PYTHON_ENV_PATH\Scripts",
                (Join-Path (Get-ToolDir 'riscv32-esp-elf') 'riscv32-esp-elf\bin'),
                (Join-Path (Get-ToolDir 'cmake') 'bin'),
                (Get-ToolDir 'ninja'),
                (Get-ChildItem (Get-ToolDir 'ccache') -Directory | Select-Object -First 1).FullName,
                (Get-ToolDir 'idf-exe')) -join ';') + ';' + $savedPath
        $build = Join-Path $staging 'build'
        # A build tree configured with another toolchain drive letter must be reconfigured.
        $cache = Join-Path $build 'CMakeCache.txt'
        if ((Test-Path $cache) -and !(Select-String -Path $cache -SimpleMatch -Quiet "CMAKE_AR:FILEPATH=$drive/.tools/")) {
            Remove-Item -Recurse -Force $build
        }
        # Native tools print progress on stderr; Windows PowerShell 5.1 would treat that as fatal.
        $ErrorActionPreference = 'Continue'
        if (!(Test-Path (Join-Path $build 'build.ninja'))) {
            & cmake -S $staging -B $build -G Ninja "-DPYTHON=$python" -DPYTHON_DEPS_CHECKED=1 `
                -DESP_PLATFORM=1 -DIDF_TARGET=esp32p4 -DCCACHE_ENABLE=1
            if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed' }
        }
        if ($Port) { $env:ESPPORT = $Port }
        & cmake --build $build --target $Target
        if ($LASTEXITCODE -ne 0) { throw "Firmware $Target failed" }
        $ErrorActionPreference = 'Stop'
        Copy-Outputs
    } finally {
        $env:PATH = $savedPath
        subst $drive /D | Out-Null
    }
}
