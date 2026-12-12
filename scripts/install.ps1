param([Parameter(Mandatory)][string]$ZipPath,
      [string]$InstallDir = (Join-Path $env:LOCALAPPDATA 'Programs\AuroraUI'),
      [switch]$Force,[string]$Manifest,[string]$ExpectedCommit,[string]$LegacyZip)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/install-state.ps1"
Invoke-AuroraInstall -Prefix $InstallDir -Zip $ZipPath -Force:$Force -Manifest $Manifest `
    -ExpectedCommit $ExpectedCommit -LegacyZip $LegacyZip
