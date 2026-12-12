# Single build identity and layout for both gates. No hashes of the manifest itself.
function Get-ArtifactRecord([string]$Path) {
    $file = Get-Item -LiteralPath $Path
    [ordered]@{name=$file.Name;size=$file.Length;sha256=(Get-FileHash -LiteralPath $file.FullName).Hash}
}

function Get-BuildIdentity([string]$BuildDir, [string]$Commit) {
    $version = & "$PSScriptRoot/release-version.ps1"
    $cache = Get-Content "$BuildDir/CMakeCache.txt" -Raw
    $config = Get-Content "$BuildDir/AuroraConfig.cmake" -Raw
    $compiler = Get-Content "$BuildDir/CMakeFiles/*/CMakeCXXCompiler.cmake" -Raw
    if ($Commit -cnotmatch '^[0-9a-f]{40}$') {throw 'commit'}
    if ($cache -notmatch '(?m)^CMAKE_PROJECT_VERSION:STATIC=([^\r\n]+)' -or $Matches[1] -cne $version) {throw 'cache version'}
    if ($cache -notmatch '(?m)^CMAKE_BUILD_TYPE:STRING=(\w+)') {throw 'configuration'}
    $mode = $Matches[1]
    if ($cache -notmatch 'Windows Kits[\\/]10[\\/](?:include|bin)[\\/]([0-9.]+)') {throw 'Windows SDK'}
    $sdk = $Matches[1]
    if ($cache -notmatch 'CMAKE_GENERATOR:INTERNAL=Ninja' -or $compiler -notmatch 'CMAKE_CXX_COMPILER_ID "MSVC"' -or
        $compiler -notmatch 'CMAKE_CXX_COMPILER_ARCHITECTURE_ID "x64"' -or
        $compiler -notmatch 'CMAKE_CXX_COMPILER_VERSION "([0-9.]+)"') {throw 'MSVC x64 / Ninja toolchain'}
    $tools = "MSVC $($Matches[1]) x64 / Windows SDK $sdk / Ninja"
    if ($config -cnotmatch 'set\(Aurora_WEBVIEW2_ENABLED (ON|OFF)\)') {throw 'webview2 configuration'}
    [ordered]@{product='aurora-ui';version=$version;commit=$Commit;configuration=$mode;toolchain=$tools;webview2=$Matches[1]}
}

function Compare-AuroraArchive([string]$First,[string]$Second) {
    function Get-Contents($Path) {
        $archive = [IO.Compression.ZipFile]::OpenRead((Resolve-Path -LiteralPath $Path).Path)
        try {
            foreach ($item in $archive.Entries | Sort-Object FullName -CaseSensitive) {
                if (!$item.Name) {continue}
                $stream = $item.Open()
                try {$item.FullName + '=' + [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($stream))}
                finally {$stream.Dispose()}
            }
        } finally {$archive.Dispose()}
    }
    $before = @(Get-Contents $First)
    $after = @(Get-Contents $Second)
    $diff = @(Compare-Object $before $after -CaseSensitive)
    [ordered]@{first=(Get-ArtifactRecord $First);second=(Get-ArtifactRecord $Second)
        archiveEqual=((Get-FileHash $First).Hash -ceq (Get-FileHash $Second).Hash)
        contentsEqual=($diff.Count -eq 0);files=$after.Count;differences=$diff}
}

function New-AuroraBatch($BuildDir, $Kind, $Commit, $PortableDir, $Reference) {
    $id = Get-BuildIdentity $BuildDir $Commit
    $v = $id.version
    $folder = "$BuildDir/delivery/$Commit/$($id.webview2)/$Kind-$([guid]::NewGuid().ToString('N').Substring(0,8))"
    $batch = (New-Item -ItemType Directory -Path $folder).FullName
    $sdk = "aurora-ui-$v-win64.zip"
    $zip = "$batch/$sdk"
    Copy-Item -LiteralPath "$BuildDir/package/$sdk" -Destination $zip
    if ($Reference) {
        $comparison = Compare-AuroraArchive $Reference $zip
        $comparison | ConvertTo-Json -Depth 5 | Set-Content "$batch/comparison.json"
        Write-Host "SDK archiveEqual=$($comparison.archiveEqual) contentsEqual=$($comparison.contentsEqual)"
        if (!$comparison.contentsEqual) {throw "changed SDK contents in $batch/comparison.json"}
    }
    $bom = "$batch/aurora-sbom.json"
    & "$PSScriptRoot/sbom.ps1" -Output $bom -Commit $Commit -BuildDir $BuildDir -ZipPath $zip
    $data = $id + [ordered]@{schema='aurora-manifest/2';kind=$Kind;generatedAt=(Get-Date -Format o)
        artifacts=@((Get-ArtifactRecord $zip),(Get-ArtifactRecord $bom));portableArtifacts=@()}
    if ($Kind -eq 'release') {
        foreach ($name in 'gallery-win64.zip','sticky_notes-win64.zip',"aurora-tools-$v-win64.zip") {
            Copy-Item -LiteralPath "$PortableDir/$name" -Destination $batch
            $item = Get-ArtifactRecord "$batch/$name"
            if ($name.StartsWith('aurora-tools-')) {$data.artifacts += $item}
            else {$data.portableArtifacts += $item}
        }
    }
    $manifest = "$batch/$Kind-manifest.json"
    $data | ConvertTo-Json -Depth 6 | Set-Content $manifest
    & "$PSScriptRoot/check-release.ps1" -Manifest $manifest -PackageDir $batch -ExpectedCommit $Commit `
        -BuildDir $BuildDir -ExpectedKind $Kind -TestMismatch
    Write-Host "Delivery $batch"
    return $batch
}

function Complete-AuroraGate($BuildDir, $Kind, $Gate, $PortableDir, $Reference) {
    $batch = New-AuroraBatch $BuildDir $Kind $Gate.commit $PortableDir $Reference
    $manifest = Get-Content -Raw "$batch/$Kind-manifest.json" | ConvertFrom-Json
    foreach ($key in $manifest.PSObject.Properties.Name) {
        if ($key -ne 'schema') {$Gate[$key] = $manifest.$key}
    }
    $Gate.batch = $batch
    $Gate.finishedAt = Get-Date -Format o
    $Gate | ConvertTo-Json -Depth 6 | Set-Content "$batch/$Kind-gate.json"
    foreach ($file in "$Kind-gate.json","$Kind-manifest.json",'aurora-sbom.json') {
        Copy-Item "$batch/$file" -Destination "$PSScriptRoot/../build/$file" -Force
    }
    Set-Content -LiteralPath "$BuildDir/$Kind-batch.txt" -Value $batch
    Write-Host "$Kind gate passed: $batch"
}
