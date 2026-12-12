# Preserve exact old inputs in a fresh local directory. Never build against the original copies.
param([string]$Evidence = 'build', [string]$Output = 'build/p25/history')
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$fixtures = Get-Content "$root/tests/fixtures/sdk-history.json" -Raw | ConvertFrom-Json -AsHashtable
$folder = New-Item -ItemType Directory -Path $Output
foreach ($id in $fixtures.Keys) {
    $ref = $fixtures[$id]
    $version = $ref.version
    $name = "aurora-ui-$version-win64.zip"
    $inputDir = Join-Path $Evidence "$id-acceptance/library"
    $manifest = Get-Content "$inputDir/library-manifest.json" -Raw | ConvertFrom-Json
    $file = Get-Item -LiteralPath "$inputDir/$name"
    if ($manifest.commit -cne $ref.commit -or $manifest.version -cne $version -or
        (Get-FileHash -LiteralPath $file.FullName).Hash -cne $ref.sha256) { throw "incorrect $id SDK" }
    $dest = New-Item -ItemType Directory -Path "$folder/$id"
    Copy-Item -LiteralPath $file.FullName,"$inputDir/library-manifest.json","$inputDir/aurora-sbom.json" -Destination $dest
    $sources = @('tests/consumer_upgrade','tests/consumer_abi','cmake/msvc-toolchain.cmake')
    if ($id -ne 'p18') { $sources += 'tests/consumer_extensions' }
    git -C $root archive --format=zip --output="$dest/originals.zip" $ref.commit -- @sources
    if ($LASTEXITCODE) { throw "missing $id source commit" }
    Expand-Archive -LiteralPath "$dest/originals.zip" -DestinationPath "$dest/originals"
    Get-ChildItem -LiteralPath $dest -File -Recurse | ForEach-Object { $_.IsReadOnly = $true }
    Write-Host "Frozen $id $version $($ref.sha256)"
}
