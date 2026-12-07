# Removes a portable Aurora UI installation created by scripts/install.ps1.
param(
    [string]$InstallDir = (Join-Path $env:LOCALAPPDATA 'Programs\AuroraUI')
)

$ErrorActionPreference = 'Stop'
$target = [System.IO.Path]::GetFullPath($InstallDir)
if (-not $target.StartsWith([System.IO.Path]::GetFullPath((Join-Path $env:LOCALAPPDATA 'Programs'))) ) {
    throw "refusing to remove an installation outside LOCALAPPDATA\Programs: $target"
}
if (-not (Test-Path -LiteralPath $target -PathType Container)) {
    Write-Host "not installed: $target"
    return
}
Remove-Item -LiteralPath $target -Recurse -Force
Write-Host "removed $target"
