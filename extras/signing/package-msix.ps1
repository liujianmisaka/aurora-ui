# Build a signed-ready MSIX package for the Aurora UI Gallery demo.
#
# Requires the Windows SDK makeappx.exe. Produces a full-trust desktop MSIX with
# the static gallery executable plus WebView2Loader.dll when present.
param(
    [string]$BuildDir = "build/msvc-release",
    [string]$Output = "",
    [string]$Version = "0.5.0.0",
    [string]$CertificatePath = "",
    [string]$CertificatePassword = "",
    [string]$TimestampUrl = "http://timestamp.digicert.com"
)

$ErrorActionPreference = "Stop"

$makeappx = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin" -Recurse -Filter makeappx.exe -ErrorAction SilentlyContinue |
    Where-Object { $_.FullName -match '\\x64\\' } |
    Sort-Object FullName -Descending |
    Select-Object -First 1
if ($null -eq $makeappx) {
    throw "makeappx.exe not found in the Windows SDK"
}

$bin = Join-Path $BuildDir "bin"
$gallery = Join-Path $bin "gallery.exe"
if (-not (Test-Path $gallery)) {
    throw "gallery.exe not found at $gallery (build the msvc-release preset first)"
}
if ([string]::IsNullOrWhiteSpace($Output)) {
    $Output = Join-Path (Join-Path $BuildDir "package") "aurora-ui-gallery-$Version.msix"
}
$Output = [System.IO.Path]::GetFullPath($Output)
$stage = Join-Path ([System.IO.Path]::GetTempPath()) ("aurora-msix-" + [guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $stage -Force | Out-Null
New-Item -ItemType Directory -Path (Join-Path $stage "Assets") -Force | Out-Null

Copy-Item $gallery (Join-Path $stage "gallery.exe")
$loader = Join-Path $bin "WebView2Loader.dll"
if (Test-Path $loader) {
    Copy-Item $loader (Join-Path $stage "WebView2Loader.dll")
}

# 1x1 transparent PNG; MSIX only requires the asset files to exist for this demo.
$png = [Convert]::FromBase64String("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAusB9Y9Zl1sAAAAASUVORK5CYII=")
foreach ($asset in @("StoreLogo.png", "Square44x44Logo.png", "Square150x150Logo.png", "Wide310x150Logo.png")) {
    [System.IO.File]::WriteAllBytes((Join-Path (Join-Path $stage "Assets") $asset), $png)
}

$manifest = @"
<?xml version="1.0" encoding="utf-8"?>
<Package xmlns="http://schemas.microsoft.com/appx/manifest/foundation/windows10"
         xmlns:uap="http://schemas.microsoft.com/appx/manifest/uap/windows10"
         xmlns:rescap="http://schemas.microsoft.com/appx/manifest/foundation/windows10/restrictedcapabilities"
         IgnorableNamespaces="uap rescap">
  <Identity Name="AuroraUI.Gallery" Publisher="CN=AuroraUI" Version="$Version" ProcessorArchitecture="x64" />
  <Properties>
    <DisplayName>Aurora UI Gallery</DisplayName>
    <PublisherDisplayName>Aurora UI</PublisherDisplayName>
    <Logo>Assets\StoreLogo.png</Logo>
  </Properties>
  <Dependencies>
    <TargetDeviceFamily Name="Windows.Desktop" MinVersion="10.0.19041.0" MaxVersionTested="10.0.22621.0" />
  </Dependencies>
  <Resources>
    <Resource Language="en-us" />
  </Resources>
  <Applications>
    <Application Id="Gallery" Executable="gallery.exe" EntryPoint="Windows.FullTrustApplication">
      <uap:VisualElements DisplayName="Aurora UI Gallery" Description="Aurora UI control gallery"
                          BackgroundColor="transparent"
                          Square150x150Logo="Assets\Square150x150Logo.png"
                          Square44x44Logo="Assets\Square44x44Logo.png">
        <uap:DefaultTile Wide310x150Logo="Assets\Wide310x150Logo.png" />
      </uap:VisualElements>
    </Application>
  </Applications>
  <Capabilities>
    <rescap:Capability Name="runFullTrust" />
  </Capabilities>
</Package>
"@
$manifestPath = Join-Path $stage "AppxManifest.xml"
[System.IO.File]::WriteAllText($manifestPath, $manifest, [System.Text.UTF8Encoding]::new($false))

New-Item -ItemType Directory -Path ([System.IO.Path]::GetDirectoryName($Output)) -Force | Out-Null
& $makeappx.FullName pack /d $stage /p $Output /o
if ($LASTEXITCODE -ne 0) {
    throw "makeappx failed with exit code $LASTEXITCODE"
}
Remove-Item -Recurse -Force $stage
if (-not [string]::IsNullOrWhiteSpace($CertificatePath)) {
    $signtool = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin" -Recurse -Filter signtool.exe -ErrorAction SilentlyContinue |
        Where-Object { $_.FullName -match '\\x64\\' } |
        Sort-Object FullName -Descending |
        Select-Object -First 1
    if ($null -eq $signtool) {
        throw "signtool.exe not found in the Windows SDK"
    }
    $signArgs = @("sign", "/fd", "SHA256", "/a", "/f", $CertificatePath)
    if (-not [string]::IsNullOrWhiteSpace($TimestampUrl)) {
        $signArgs += @("/tr", $TimestampUrl, "/td", "SHA256")
    }
    if (-not [string]::IsNullOrWhiteSpace($CertificatePassword)) {
        $signArgs += @("/p", $CertificatePassword)
    }
    $signArgs += $Output
    & $signtool.FullName @signArgs
    if ($LASTEXITCODE -ne 0) {
        throw "signtool failed with exit code $LASTEXITCODE"
    }
    Write-Host "MSIX signed: $Output"
}
Write-Host "MSIX written: $Output"

