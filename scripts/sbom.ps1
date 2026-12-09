# Generates a lightweight SBOM/dependency inventory for Aurora UI.
param(
    [string]$Output = "build/aurora-sbom.json",
    [string]$Version = "0.5.0"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $root

$sbom = [ordered]@{
    schema = "aurora-sbom/1"
    package = "aurora-ui"
    version = $Version
    generatedAt = (Get-Date -Format o)
    components = @(
        @{ name = "Aurora UI modules"; type = "first-party"; version = $Version },
        @{ name = "WebView2 SDK (optional)"; type = "build-dependency"; version = "1.0.3719.77" },
        @{ name = "WebView2Loader.dll"; type = "runtime-dependency"; optional = $true },
        @{ name = "Windows SDK"; type = "toolchain" },
        @{ name = "MSVC"; type = "toolchain" },
        @{ name = "CMake"; type = "build-tool" },
        @{ name = "Ninja"; type = "build-tool" }
    )
    systemDependencies = @(
        @{ name = "WinHTTP"; component = "winhttp.dll" },
        @{ name = "Direct2D"; component = "d2d1.dll" },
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
