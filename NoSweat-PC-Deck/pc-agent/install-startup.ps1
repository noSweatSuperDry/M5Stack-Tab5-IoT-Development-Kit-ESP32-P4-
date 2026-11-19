# Start the agent automatically when you sign in to Windows (a shortcut in your Startup folder).
# Run with -Remove to undo.
param([switch]$Remove)
$ErrorActionPreference = 'Stop'
$shortcut = Join-Path ([Environment]::GetFolderPath('Startup')) 'NoSweat PC Deck agent.lnk'
if ($Remove) {
    if (Test-Path $shortcut) { Remove-Item $shortcut; Write-Host "Removed $shortcut" } else { Write-Host 'Not installed.' }
    return
}
$pythonw = Join-Path $PSScriptRoot '.venv\Scripts\pythonw.exe'
if (!(Test-Path $pythonw)) { throw 'Run setup-agent.ps1 first.' }
$shell = New-Object -ComObject WScript.Shell
$link = $shell.CreateShortcut($shortcut)
$link.TargetPath = $pythonw
$link.Arguments = '"' + (Join-Path $PSScriptRoot 'deck_agent.py') + '"'
$link.WorkingDirectory = $PSScriptRoot
$link.Description = 'NoSweat PC Deck agent (Tab5 volume, apps, clock and weather)'
$link.Save()
Write-Host "Installed: $shortcut"
