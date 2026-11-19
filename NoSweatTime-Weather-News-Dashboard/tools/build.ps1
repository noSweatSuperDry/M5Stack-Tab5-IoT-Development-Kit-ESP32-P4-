param([switch]$Package)
. "$PSScriptRoot\idf-env.ps1"
Invoke-Firmware 'all'
if ($Package) {
    $python = (Get-ChildItem (Join-Path $workspace '.tools\espressif\python_env') -Directory |
        Where-Object Name -like 'idf5.5_*' | Select-Object -First 1).FullName + '\Scripts\python.exe'
    Push-Location $projectRoot
    try {
        & $python tools/package_release.py
        if ($LASTEXITCODE -ne 0) { throw 'Release packaging failed' }
        & $python tools/verify_release.py
        if ($LASTEXITCODE -ne 0) { throw 'Release verification failed' }
    } finally { Pop-Location }
}
