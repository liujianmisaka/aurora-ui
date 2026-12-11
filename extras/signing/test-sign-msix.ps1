# Creates a self-signed test certificate, signs the MSIX, verifies the
# Authenticode signature exists, then removes the temporary certificate.
param(
    [string]$BuildDir = "build/msvc-release",
    [string]$Output = "build/msvc-release/package/aurora-ui-gallery-signed.msix"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $root
$Output = [System.IO.Path]::GetFullPath($Output)
$pfx = Join-Path ([System.IO.Path]::GetTempPath()) ("aurora-msix-" + [guid]::NewGuid().ToString("N") + ".pfx")
$password = "Aurora-Test-" + [guid]::NewGuid().ToString("N")
$secure = ConvertTo-SecureString -String $password -AsPlainText -Force

$cert = New-SelfSignedCertificate -Type Custom -Subject "CN=Aurora UI Test" `
    -KeyUsage DigitalSignature -CertStoreLocation "Cert:\CurrentUser\My" `
    -TextExtension @("2.5.29.37={text}1.3.6.1.5.5.7.3.3") -FriendlyName "Aurora UI Test Signing"
try {
    Export-PfxCertificate -Cert $cert -FilePath $pfx -Password $secure | Out-Null
    & (Join-Path $root "scripts/package-msix.ps1") -BuildDir $BuildDir -Output $Output `
        -CertificatePath $pfx -CertificatePassword $password -TimestampUrl ""
    if ($LASTEXITCODE -ne 0) {
        throw "MSIX signing failed with exit code $LASTEXITCODE"
    }
    $signature = Get-AuthenticodeSignature -FilePath $Output
    if ($null -eq $signature.SignerCertificate) {
        throw "MSIX has no Authenticode signer certificate"
    }
    Write-Host "self-signed MSIX verified: $Output"
    Write-Host "signer: $($signature.SignerCertificate.Subject)"
} finally {
    Remove-Item -LiteralPath $pfx -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath ("Cert:\CurrentUser\My\" + $cert.Thumbprint) -Force -ErrorAction SilentlyContinue
}
