# Never run fault injection in an existing installation.
param([Parameter(Mandatory)][string]$ZipPath,[string]$Prefix,[string]$History,[string]$Manifest)
$ErrorActionPreference = 'Stop'
$base = (New-Item -ItemType Directory -Path "$PSScriptRoot/../build/i-$([guid]::NewGuid().ToString('N').Substring(0,8))").FullName
if (!$Prefix) { $Prefix = "$base/sdk" }
if (Test-Path -LiteralPath $Prefix) {throw 'test prefix must be absent'}
$Prefix = [IO.Path]::GetFullPath($Prefix)
$zip = (Resolve-Path -LiteralPath $ZipPath).Path
if (!$Manifest) {$Manifest = Join-Path (Split-Path $zip -Parent) 'library-manifest.json'}
$cli = "$PSScriptRoot/aurora-pkg.ps1"
$version = & "$PSScriptRoot/release-version.ps1"
function Expect-Rejection($Case,$Message,[scriptblock]$Action) {
    try { & $Action } catch {
        if ($_.Exception.Message -notmatch $Message) {throw}
        Write-Host "PASS rejected $Case"
        return
    }
    throw "unexpected success $Case"
}
$foreign = New-Item -ItemType Directory "$base/foreign"
'stay' | Set-Content "$foreign/notes"
Expect-Rejection unmanaged 'unmanaged' { & "$PSScriptRoot/uninstall.ps1" -InstallDir $foreign.FullName }
Expect-Rejection missing 'unmanaged' { & "$PSScriptRoot/install.ps1" -ZipPath $zip -InstallDir $foreign.FullName -Force }
if ((Get-Content "$foreign/notes") -ne 'stay') {throw 'lost foreign data'}
. "$PSScriptRoot/install-state.ps1"
function Assert-Installed($Expected) {
    $record = & $cli list $Prefix | ConvertFrom-Json
    if ($record.version -cne $Expected -or $record.prefix -ne $Prefix -or !$record.files.Count -or
        $record.commit -cnotmatch '^[a-f0-9]{40}$') {throw "wrong installation $Expected"}
    foreach ($key in $sentinels.Keys) {
        if ((Get-FileHash -LiteralPath "$Prefix/$key").Hash -cne $sentinels[$key]) {throw "lost $key"}
    }
    $dir = New-Item -ItemType Directory "$base/test-$([guid]::NewGuid().ToString('N').Substring(0,8))"
    Test-AuroraPrefix $Prefix $Expected $dir.FullName
    Write-Host "PASS active $Expected $($record.commit) $($record.sha256) $dir"
}
$sentinels = @{}
if ($History) {
    $first = (Resolve-Path "$History/p18/aurora-ui-0.7.1-win64.zip").Path
    $prior = (Resolve-Path "$History/p19/aurora-ui-0.7.2-win64.zip").Path
    foreach ($legacy in 'txt','json') {
        $legacyDir = "$base/legacy-$legacy"
        Expand-Archive -LiteralPath $prior -DestinationPath $legacyDir
        $old = "$legacyDir/aurora-ui-0.7.2-win64"
        if ($legacy -eq 'txt') {
            @('Aurora UI portable installation',"package=$prior","installed=$old") | Set-Content "$old/install-manifest.txt"
        } else {
            @{prefix=$old;package=(Split-Path $prior -Leaf)} | ConvertTo-Json | Set-Content "$old/install-manifest.json"
        }
        $info = & $cli list $old -LegacyZip $prior | ConvertFrom-Json
        if ($info.version -ne '0.7.2') {throw 'legacy version'}
        & $cli remove $old -LegacyZip $prior
        if (Test-Path $old) {throw "legacy $legacy uninstall"}
        Write-Host "PASS legacy $legacy"
    }
    & "$PSScriptRoot/install.ps1" -ZipPath $first -InstallDir $Prefix
    Assert-Installed '0.7.1'
} else {
    & "$PSScriptRoot/install.ps1" -ZipPath $zip -InstallDir $Prefix -Manifest $Manifest
    Assert-Installed $version
}
foreach ($key in 'settings.json','lib/custom.form','include/user notes.txt') {
    [guid]::NewGuid().ToString() | Set-Content -LiteralPath "$Prefix/$key"
    $sentinels[$key] = (Get-FileHash -LiteralPath "$Prefix/$key").Hash
}
if ($History) {
    & $cli install $prior $Prefix
    Assert-Installed '0.7.2'
}
& $cli install $zip $Prefix -Manifest $Manifest
Assert-Installed $version
& "$PSScriptRoot/install.ps1" -ZipPath $zip -InstallDir $Prefix -Manifest $Manifest -Force
Assert-Installed $version
$expected = $version
if ($History) {
    & $cli rollback $Prefix
    $expected = '0.7.2'
    Assert-Installed $expected
}
$bad = "$base/$(Split-Path $zip -Leaf)"
Copy-Item -LiteralPath $zip -Destination $bad
Add-Content $bad 'invalid'
Expect-Rejection corrupt 'sha256|size' { & $cli install $bad $Prefix -Manifest $Manifest }
Assert-Installed $expected
$locked = [IO.File]::Open("$Prefix/lib/cmake/Aurora/AuroraConfig.cmake",'Open','Read','None')
try {Expect-Rejection occupied 'occupied' { & $cli install $zip $Prefix -Manifest $Manifest }}
finally {$locked.Dispose()}
Assert-Installed $expected
foreach ($fault in 'copy','interrupt','startup') {
    Expect-Rejection $fault "injected $fault" {
        Invoke-AuroraInstall -Prefix $Prefix -Zip $zip -Manifest $Manifest -Force -Checkpoint {
            param($phase)
            if ($phase -eq $fault) { throw "injected $fault" }
        }
    }
    if ($fault -eq 'interrupt') {
        Expect-Rejection pending 'recover' { & $cli list $Prefix }
        & $cli recover $Prefix
    }
    Assert-Installed $expected
}
$recordPath = "$Prefix/install-manifest.json"
$original = Get-Content $recordPath -Raw
$data = $original | ConvertFrom-Json
$data.files[0].name = '../foreign/notes'
$data | ConvertTo-Json -Depth 6 | Set-Content $recordPath
Expect-Rejection tamper 'ledger' { & $cli remove $Prefix }
$original | Set-Content $recordPath
& $cli remove $Prefix
foreach ($key in $sentinels.Keys) {
    if ((Get-FileHash -LiteralPath "$Prefix/$key").Hash -cne $sentinels[$key]) {throw "uninstall removed $key"}
}
if (@(Get-ChildItem -LiteralPath $Prefix -Recurse -File -Force).Count -ne $sentinels.Count) {throw 'incomplete cleanup'}
Write-Host "PASS uninstall, user hashes, recovery and rollback controls $base"
