param(
    [Parameter(Mandatory)][string]$Manifest,
    [Parameter(Mandatory)][string]$PackageDir,
    [string]$Sbom = "build/aurora-sbom.json",
    [switch]$TestMismatch
)
$ErrorActionPreference = "Stop"
$expected = & "$PSScriptRoot/release-version.ps1"
$release = Get-Content $Manifest -Raw | ConvertFrom-Json
if (!$release.commit -or $release.commit -notmatch '^[0-9a-f]{40}$') {
    throw "Missing or invalid source commit in release manifest"
}
$inventory = Get-Content $Sbom -Raw | ConvertFrom-Json
function Test-InventoryVersion($data) {
    $product = @($data.components | Where-Object { $_.type -eq "first-party" })
    if ($data.version -cne $expected -or $product.Count -ne 1 -or $product[0].version -cne $expected) {
        throw "SBOM version mismatch"
    }
}
Test-InventoryVersion $inventory
if ($TestMismatch) {
    $inventory.version = "0.0.0-invalid"
    try {
        Test-InventoryVersion $inventory
        throw "accepted invalid SBOM"
    } catch {
        if ($_.Exception.Message -ne "SBOM version mismatch") { throw }
    }
    Write-Host "Rejected incorrect SBOM version"
}
$zip = "aurora-ui-$expected-win64.zip"
$artifact = @($release.artifacts | Where-Object { $_.name -ceq $zip })
if ($release.version -cne $expected -or $artifact.Count -ne 1 -or
    $artifact[0].sha256 -cne (Get-FileHash "$PackageDir/$zip").Hash) {
    throw "manifest / package version or hash mismatch"
}
Write-Host "ZIP, SBOM and manifest agree on $expected"
