# Aurora UI package helper: install/list/remove portable packages.
param(
    [Parameter(Mandatory = $true, Position = 0)]
    [ValidateSet("install", "list", "remove")]
    [string]$Action,
    [Parameter(Position = 1)]
    [string]$Source = "",
    [Parameter(Position = 2)]
    [string]$Prefix = ""
)

$ErrorActionPreference = "Stop"
if ($Action -ne "install" -and [string]::IsNullOrWhiteSpace($Prefix)) {
    $Prefix = $Source
    $Source = ""
}
$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$installScript = Join-Path $scriptDir "install.ps1"
$uninstallScript = Join-Path $scriptDir "uninstall.ps1"
$manifestName = "install-manifest.json"

function Get-ManifestPath([string]$root) {
    return Join-Path $root $manifestName
}

switch ($Action) {
    "install" {
        if ([string]::IsNullOrWhiteSpace($Source) -or [string]::IsNullOrWhiteSpace($Prefix)) {
            throw "usage: aurora-pkg.ps1 install <zip-or-dir> <prefix>"
        }
        & $installScript -ZipPath $Source -InstallDir $Prefix -Force
        if (-not (Test-Path (Join-Path $Prefix "include"))) {
            throw "install failed: $Prefix\include missing"
        }
        $manifest = Get-ManifestPath $Prefix
        $record = [ordered]@{
            package = Split-Path -Leaf $Source
            prefix = [System.IO.Path]::GetFullPath($Prefix)
            installedAt = (Get-Date -Format o)
        }
        $record | ConvertTo-Json | Set-Content -Path $manifest -Encoding utf8
        Write-Host "installed package into $Prefix"
    }
    "list" {
        if ([string]::IsNullOrWhiteSpace($Prefix)) {
            throw "usage: aurora-pkg.ps1 list <prefix>"
        }
        $manifest = Get-ManifestPath $Prefix
        if (-not (Test-Path $manifest)) {
            throw "no Aurora package at $Prefix"
        }
        Get-Content $manifest -Raw
    }
    "remove" {
        if ([string]::IsNullOrWhiteSpace($Prefix)) {
            throw "usage: aurora-pkg.ps1 remove <prefix>"
        }
        & $uninstallScript -InstallDir $Prefix
        if (Test-Path $Prefix) {
            throw "uninstall failed: $Prefix still exists"
        }
        Write-Host "removed package from $Prefix"
    }
}
