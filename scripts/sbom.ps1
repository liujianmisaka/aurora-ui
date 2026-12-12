# Generates a lightweight SBOM/dependency inventory for Aurora UI.
param(
    [string]$Output = "build/aurora-sbom.json",
    [string]$Version,
    [string]$BuildDir = "build/msvc-release",
    [string]$ZipPath,
    [string]$Commit
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $root

$expected = & "$PSScriptRoot/release-version.ps1"
if (!$Version) { $Version = $expected }
if ($Version -cne $expected) { throw "SBOM version mismatch: $Version, expected $expected" }
. "$PSScriptRoot/release-artifacts.ps1"
if (!$Commit) { $Commit = git -C $root rev-parse --verify HEAD }
if (!$ZipPath) { $ZipPath = "$BuildDir/package/aurora-ui-$Version-win64.zip" }
$identity = Get-BuildIdentity $BuildDir $Commit
$optional = @()
if ($identity.webview2 -eq 'ON') {
    $dll = Get-Item "$BuildDir/bin/WebView2Loader.dll"
    $optional += @{ name = "WebView2 SDK"; type = "build-dependency"; version = $dll.VersionInfo.FileVersion }
    $optional += @{ name = "WebView2Loader.dll"; type = "runtime-dependency"; optional = $true
        version = $dll.VersionInfo.FileVersion; sha256 = (Get-FileHash $dll.FullName).Hash }
}
$sbom = $identity + [ordered]@{
    schema = "aurora-sbom/2"
    package = "aurora-ui"
    sdk = Get-ArtifactRecord $ZipPath
    generatedAt = (Get-Date -Format o)
    components = @(
        @{ name = "Aurora UI modules"; type = "first-party"; version = $Version },
        @{ name = "Windows SDK"; type = "toolchain" },
        @{ name = "MSVC"; type = "toolchain" },
        @{ name = "CMake"; type = "build-tool" },
        @{ name = "Ninja"; type = "build-tool" }
    ) + $optional
    systemDependencies = @(
        @{ name = "WinHTTP"; component = "winhttp.dll" },
        @{ name = "Direct2D"; component = "d2d1.dll" },
        @{ name = "Windows ICU"; component = "icu.dll" },
        @{ name = "DirectWrite"; component = "dwrite.dll" },
        @{ name = "D3D11"; component = "d3d11.dll" },
        @{ name = "Winsqlite3"; component = "winsqlite3.dll" },
        @{ name = "MCIWnd"; component = "msvfw32.dll" }
    )
    license = "See repository LICENSE"
}

New-Item -ItemType Directory -Path (Split-Path -Parent $Output) -Force | Out-Null
$sbom | ConvertTo-Json -Depth 5 | Set-Content -Path $Output -Encoding utf8
Write-Host "SBOM written: $Output"
