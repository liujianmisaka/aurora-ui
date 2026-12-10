# Signs Aurora UI release artifacts with a trusted code-signing certificate.
#
# Examples:
#   .\scripts\sign-artifacts.ps1 -Paths dist\gallery\gallery.exe `
#       -PfxPath C:\secure\aurora.pfx -PfxPassword $env:AURORA_PFX_PASSWORD
#
#   .\scripts\sign-artifacts.ps1 -Paths build\portable-apps\gallery-win64.zip `
#       -Thumbprint 0123456789ABCDEF...
param(
    [Parameter(Mandatory = $true)]
    [string[]]$Paths,
    [string]$PfxPath = "",
    [string]$PfxPassword = "",
    [string]$Thumbprint = "",
    [string]$TimestampUrl = "http://timestamp.digicert.com",
    [switch]$SkipVerify
)

$ErrorActionPreference = "Stop"
if (-not $PfxPath -and -not $Thumbprint) {
    throw "provide -PfxPath or -Thumbprint"
}

function Find-SignTool {
    $roots = @(
        "$env:ProgramFiles\Windows Kits\10\bin",
        "${env:ProgramFiles(x86)}\Windows Kits\10\bin"
    )
    foreach ($root in $roots) {
        if (-not (Test-Path $root)) { continue }
        $tool = Get-ChildItem $root -Recurse -Filter signtool.exe -ErrorAction SilentlyContinue |
            Where-Object { $_.FullName -match "\\x64\\" } |
            Sort-Object FullName -Descending |
            Select-Object -First 1
        if ($tool) { return $tool.FullName }
    }
    $command = Get-Command signtool.exe -ErrorAction SilentlyContinue
    if ($command) { return $command.Source }
    throw "signtool.exe not found; install Windows SDK"
}

$signtool = Find-SignTool
foreach ($path in $Paths) {
    if (-not (Test-Path $path)) { throw "artifact not found: $path" }
    Write-Host "signing $path"
    $arguments = @("sign", "/fd", "SHA256", "/tr", $TimestampUrl, "/td", "SHA256")
    if ($Thumbprint) {
        $arguments += @("/sha1", $Thumbprint)
    } else {
        $arguments += @("/f", $PfxPath)
        if ($PfxPassword) {
            $arguments += @("/p", $PfxPassword)
        }
    }
    $arguments += (Resolve-Path $path).Path
    & $signtool @arguments
    if ($LASTEXITCODE -ne 0) { throw "sign failed: $path" }
    if (-not $SkipVerify) {
        & $signtool verify /pa /all (Resolve-Path $path).Path
        if ($LASTEXITCODE -ne 0) { throw "signature verify failed: $path" }
    }
}
Write-Host "signed $($Paths.Count) artifact(s)"
