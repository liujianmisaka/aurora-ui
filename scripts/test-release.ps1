# Synthetic files make every negative control runnable without an archived release.
param([string]$WorkRoot = 'build')
$ErrorActionPreference = 'Stop'
$fixtureRoot = (New-Item -ItemType Directory -Path "$WorkRoot/check-$([guid]::NewGuid().ToString('N').Substring(0,8))").FullName
$v = & "$PSScriptRoot/release-version.ps1"
$ref = '1' * 40
$id = [ordered]@{product='aurora-ui';version=$v;commit=$ref;configuration='Release';webview2='OFF'
    toolchain='MSVC 19 x64 / Windows SDK 10 / Ninja'}
function Write-Fixture($Name, $Data) {
    $Data | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath "$dir/$Name"
}
function Get-Entry($Name) {
    @{name=$Name;size=(Get-Item "$dir/$Name").Length;sha256=(Get-FileHash "$dir/$Name").Hash}
}
$sdk = "aurora-ui-$v-win64.zip"
$tools = "aurora-tools-$v-win64.zip"
$inventory = 'aurora-sbom.json'
function Test-Check([string]$Label, [string]$Field, [scriptblock]$Change) {
    $dir = (New-Item -ItemType Directory -Path "$fixtureRoot/$Label").FullName
    foreach ($name in $tools,'gallery-win64.zip','sticky_notes-win64.zip') {
        $name | Set-Content "$dir/$name"
    }
    $stage = "$dir/fixture/aurora-ui-$v-win64/lib/cmake/Aurora"
    $null = New-Item -ItemType Directory -Path $stage -Force
    @("set(Aurora_VERSION `"$v`")","set(Aurora_WEBVIEW2_ENABLED OFF)") | Set-Content "$stage/AuroraConfig.cmake"
    [IO.Compression.ZipFile]::CreateFromDirectory("$dir/fixture","$dir/$sdk")
    $bom = $id + @{schema='aurora-sbom/2';package='aurora-ui';sdk=(Get-Entry $sdk)
        components=@(@{type='first-party';version=$v});systemDependencies=@(@{component='icu.dll'})}
    Write-Fixture $inventory $bom
    $data = $id + @{schema='aurora-manifest/2';kind='release'
        artifacts=@((Get-Entry $sdk),(Get-Entry $inventory),(Get-Entry $tools))
        portableArtifacts=@((Get-Entry 'gallery-win64.zip'),(Get-Entry 'sticky_notes-win64.zip'))}
    & $Change
    Write-Fixture 'manifest.json' $data
    $out = pwsh -NoProfile -File "$PSScriptRoot/check-release.ps1" -Manifest "$dir/manifest.json" -PackageDir $dir `
        -Sbom "$dir/$inventory" -ExpectedCommit $ref -ExpectedWebView OFF 2>&1 | Out-String
    if ((!$Field -and $LASTEXITCODE) -or ($Field -and (!$LASTEXITCODE -or $out -notmatch $Field))) {
        throw "$Label expected [$Field] actual $out"
    }
    Write-Host "PASS $Label"
}
Test-Check valid '' {}
Test-Check old-inventory 'aurora-sbom.json.*commit' {$bom.commit = '2'*40; Write-Fixture $inventory $bom}
Test-Check commit 'manifest.json.*commit' {$data.commit='2'*40}
Test-Check sdk-mode 'manifest.json.*webview2' {$data.webview2='ON'}
Test-Check mixed-mode 'aurora-sbom.json.*webview2' {$bom.webview2='ON'; Write-Fixture $inventory $bom}
Test-Check no-icu 'aurora-sbom.json.*icu.dll' {$bom.systemDependencies=@(); Write-Fixture $inventory $bom}
Test-Check missing 'gallery-win64.zip.*missing' {Remove-Item -LiteralPath "$dir/gallery-win64.zip"}
Test-Check replaced 'gallery-win64.zip.*sha256' {'GALLERY-win64.zip' | Set-Content "$dir/gallery-win64.zip"}
Test-Check duplicate 'sticky_notes-win64.zip.*count' {$data.portableArtifacts+=$data.portableArtifacts[1]}
Test-Check size 'aurora-tools-.*size' {$data.artifacts[2].size++}
Test-Check hash 'aurora-ui-.*sha256' {$data.artifacts[0].sha256='F'*64}
Test-Check missing-record 'gallery-win64.zip.*count' {$data.portableArtifacts=@($data.portableArtifacts[1])}
Test-Check toolkit 'aurora-sbom.json.*toolchain' {$bom.toolchain='Other'; Write-Fixture $inventory $bom}
Test-Check mixed-sdk 'aurora-sbom.json.*sdk.sha256' {$bom.sdk.sha256='0'*64; Write-Fixture $inventory $bom}

Test-Check wrong-zip-mode 'aurora-ui-.*webview2' {
    (Get-Content "$stage/AuroraConfig.cmake") -replace ' OFF',' ON' | Set-Content "$stage/AuroraConfig.cmake"
    Remove-Item -LiteralPath "$dir/$sdk"
    [IO.Compression.ZipFile]::CreateFromDirectory("$dir/fixture","$dir/$sdk")
    $bom.sdk = Get-Entry $sdk
    Write-Fixture $inventory $bom
    $data.artifacts[0] = Get-Entry $sdk
    $data.artifacts[1] = Get-Entry $inventory
}
