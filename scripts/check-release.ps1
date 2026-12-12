param(
    [Parameter(Mandatory)][string]$Manifest,
    [Parameter(Mandatory)][string]$PackageDir,
    [string]$Sbom,
    [string]$ExpectedCommit,
    [ValidateSet('ON','OFF')][string]$ExpectedWebView,
    [string]$BuildDir,
    [ValidateSet('library','release')][string]$ExpectedKind,
    [switch]$TestMismatch
)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/release-artifacts.ps1"
if (!$ExpectedCommit) { $ExpectedCommit = git -C "$PSScriptRoot/.." rev-parse --verify HEAD }
if ($ExpectedCommit -cnotmatch '^[a-f0-9]{40}$') {throw 'ExpectedCommit must identify a complete revision'}
$version = & "$PSScriptRoot/release-version.ps1"
$wanted = @{product='aurora-ui';version=$version;commit=$ExpectedCommit}
if ($BuildDir) { $wanted = Get-BuildIdentity $BuildDir $ExpectedCommit }
$release = Get-Content -Raw -LiteralPath $Manifest | ConvertFrom-Json -AsHashtable
$label = Split-Path $Manifest -Leaf
if ($release.schema -cne 'aurora-manifest/2') {throw "$label schema"}
if ($release.kind -cnotin 'release','library' -or ($ExpectedKind -and $ExpectedKind -cne $release.kind)) {throw "$label kind"}
if ($release.webview2 -cnotin 'ON','OFF' -or ($ExpectedWebView -and $ExpectedWebView -cne $release.webview2)) {throw "$label webview2"}
foreach ($key in 'product','version','commit','configuration','toolchain','webview2') {
    if ($release[$key] -isnot [string] -or !$release[$key] -or
        ($wanted[$key] -and $release[$key] -cne $wanted[$key])) {throw "$label $key"}
}
$sdk = "aurora-ui-$version-win64.zip"
$bom = 'aurora-sbom.json'
if (!$Sbom) {
    $Sbom = Join-Path (Split-Path (Resolve-Path -LiteralPath $Manifest) -Parent) $bom
}
if (!(Test-Path -LiteralPath $Sbom -PathType Leaf)) {throw "$bom missing"}
$inventory = Get-Content -LiteralPath $Sbom -Raw | ConvertFrom-Json -AsHashtable
function Test-Inventory {
    if ($inventory.schema -cne 'aurora-sbom/2' -or $inventory.package -cne 'aurora-ui') {throw "$bom schema/package"}
    foreach ($key in 'product','version','commit','configuration','toolchain','webview2') {
        if ($inventory[$key] -isnot [string] -or $inventory[$key] -cne $release[$key]) {throw "$bom $key"}
    }
    $product = @($inventory.components | Where-Object type -CEQ 'first-party')
    if ($product.Count -ne 1 -or $product[0].version -cne $version) {throw "$bom components.version"}
    if ('icu.dll' -cnotin $inventory.systemDependencies.component) {throw "$bom missing icu.dll"}
    $loader = @($inventory.components | Where-Object name -CEQ 'WebView2Loader.dll')
    if ($loader.Count -ne [int]($release.webview2 -ceq 'ON')) {throw "$bom WebView2Loader.dll count"}
    $record = @($release.artifacts | Where-Object name -CEQ $sdk)
    if ($record.Count -ne 1) {throw "$sdk count"}
    foreach ($key in 'name','size','sha256') {
        if ($inventory.sdk[$key] -cne $record[0][$key]) {throw "$sdk $bom sdk.$key"}
    }
}
Test-Inventory
if ($TestMismatch) {
    $inventory.version = '0.0.0-invalid'
    try {Test-Inventory; throw 'accepted invalid SBOM'} catch {
        if ($_.Exception.Message -cne "$bom version") {throw}
    }
    $inventory.version = $version
}
$sets = @{artifacts=@($sdk,$bom);portableArtifacts=@()}
if ($release.kind -ceq 'release') {
    $sets.artifacts += "aurora-tools-$version-win64.zip"
    $sets.portableArtifacts = @('gallery-win64.zip','sticky_notes-win64.zip')
}
foreach ($set in $sets.Keys) {
    foreach ($name in $sets[$set]) {
        $match = @($release[$set] | Where-Object name -CEQ $name)
        if ($match.Count -ne 1) {throw "$name count $($match.Count)"}
        $path = if ($name -ceq $bom) {$Sbom} else {Join-Path $PackageDir $name}
        if (!(Test-Path -LiteralPath $path -PathType Leaf)) {throw "$name missing"}
        $file = Get-ArtifactRecord $path
        foreach ($key in 'name','size','sha256') {
            if ($file[$key] -cne $match[0][$key]) {throw "$name $key"}
        }
    }
    if ($release[$set].Count -ne $sets[$set].Count) {throw "$label $set unexpected entry"}
}
Write-Host "Verified $($release.kind) $version $ExpectedCommit WebView2=$($release.webview2)"
