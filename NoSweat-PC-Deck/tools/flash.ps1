param([Parameter(Mandatory=$true)][ValidatePattern('^COM[0-9]+$')][string]$Port, [switch]$Monitor)
# Quit the PC agent first (tray icon > Quit): it holds the COM port open.
. "$PSScriptRoot\idf-env.ps1"
if (!(Test-Path (Join-Path (Split-Path $PSScriptRoot -Parent) 'build\nosweat_pc_deck.bin'))) {
    throw 'Build firmware first: tools\build.ps1'
}
$idfArgs = @('-p', $Port, 'flash')
if ($Monitor) { $idfArgs += 'monitor' }
Invoke-Idf $idfArgs
