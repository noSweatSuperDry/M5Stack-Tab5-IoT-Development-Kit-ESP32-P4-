param([Parameter(Mandatory=$true)][ValidatePattern('^COM[0-9]+$')][string]$Port)
# Builds if needed, then flashes bootloader, partition table and app. Close serial monitors first.
. "$PSScriptRoot\idf-env.ps1"
Invoke-Firmware 'flash' $Port
