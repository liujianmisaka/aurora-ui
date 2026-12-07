# Portable Aurora UI installer.
#
#   .\scripts\install.ps1 -ZipPath .\build\msvc-release\package\aurora-ui-0.4.0-win64.zip
#   .\scripts\install.ps1 -ZipPath ... -InstallDir "$env:LOCALAPPDATA\Programs\AuroraUI" -Force
#
param(
    [Parameter(Mandatory = $true)]
    [string]$ZipPath,
    [string]$InstallDir = (Join-Path $env:LOCALAPPDATA 'Programs\AuroraUI'),
    [switch]$Force
)

$ErrorActionPreference = 'Stop'

$zip = (Resolve-Path -LiteralPath $ZipPath).Path
if (-not (Test-Path -LiteralPath $zip -PathType Leaf)) {
    throw "package not found: $zip"
}
if ([System.IO.Path]::GetExtension($zip) -ne '.zip') {
    throw "expected a .zip package: $zip"
}

if ((Test-Path -LiteralPath $InstallDir) -and -not $Force) {
    throw "install directory already exists: $InstallDir (pass -Force to overwrite)"
}

$staging = Join-Path ([System.IO.Path]::GetTempPath()) ("aurora-install-" + [guid]::NewGuid().ToString('N'))
try {
    Expand-Archive -LiteralPath $zip -DestinationPath $staging -Force
    $roots = Get-ChildItem -LiteralPath $staging -Directory
    if ($roots.Count -ne 1) {
        throw "unexpected package layout: expected one top-level directory"
    }
    $source = $roots[0].FullName
    foreach ($required in @('include', 'lib')) {
        if (-not (Test-Path -LiteralPath (Join-Path $source $required))) {
            throw "package is missing '$required': $zip"
        }
    }
    Remove-Item -LiteralPath $InstallDir -Recurse -Force -ErrorAction SilentlyContinue
    New-Item -ItemType Directory -Path (Split-Path -Parent $InstallDir) -Force | Out-Null
    Copy-Item -LiteralPath $source -Destination $InstallDir -Recurse -Force

    $manifest = Join-Path $InstallDir 'install-manifest.txt'
    @(
        "Aurora UI portable installation"
        "package=$zip"
        "installed=$InstallDir"
        "date=$([DateTime]::UtcNow.ToString('o'))"
    ) | Set-Content -LiteralPath $manifest -Encoding UTF8
    Write-Host "installed Aurora UI to $InstallDir"
    Write-Host "use -DCMAKE_PREFIX_PATH=$InstallDir when configuring a consumer"
} finally {
    Remove-Item -LiteralPath $staging -Recurse -Force -ErrorAction SilentlyContinue
}

