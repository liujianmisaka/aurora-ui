param([string]$InstallDir = (Join-Path $env:LOCALAPPDATA 'Programs\AuroraUI'), [string]$LegacyZip)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/install-state.ps1"
Remove-AuroraFiles $InstallDir $LegacyZip
