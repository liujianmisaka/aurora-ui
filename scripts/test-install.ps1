# Installs, upgrades and uninstalls a portable Aurora UI package.
param(
    [Parameter(Mandatory = $true)]
    [string]$ZipPath,
    [string]$Prefix = (Join-Path $env:LOCALAPPDATA 'Programs\AuroraUI-P7-Test')
)

$ErrorActionPreference = "Stop"
$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$zip = (Resolve-Path -LiteralPath $ZipPath).Path
foreach ($step in @('first install', 'upgrade install')) {
    & (Join-Path $scriptDir 'install.ps1') -ZipPath $zip -InstallDir $Prefix -Force
    if (-not (Test-Path (Join-Path $Prefix 'include'))) {
        throw "$step failed: include directory missing"
    }
    if (-not (Test-Path (Join-Path $Prefix 'lib\cmake\Aurora\AuroraConfig.cmake'))) {
        throw "$step failed: AuroraConfig.cmake missing"
    }
}
& (Join-Path $scriptDir 'uninstall.ps1') -InstallDir $Prefix
if (Test-Path $Prefix) {
    throw "uninstall failed: prefix still exists"
}
Write-Host "install/upgrade/uninstall verified: $zip"
