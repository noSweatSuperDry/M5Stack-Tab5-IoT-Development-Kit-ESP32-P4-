# One-time: create a private Python environment for the agent and install its packages.
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    if (!(Test-Path '.venv\Scripts\python.exe')) {
        python -m venv .venv
        if ($LASTEXITCODE -ne 0) { throw 'Creating the Python environment failed (is Python 3.10+ installed?)' }
    }
    & '.venv\Scripts\python.exe' -m pip install --disable-pip-version-check -q -r requirements.txt
    if ($LASTEXITCODE -ne 0) { throw 'Installing packages failed' }
    Write-Host 'PC agent ready. Start it with start-agent.cmd'
} finally { Pop-Location }
