# Local source packages. A project selects one version of each named library.
function Test-ControlPath([string]$Name) {
    if ($Name.Length -gt 180 -or $Name -cnotmatch '^[A-Za-z0-9_][A-Za-z0-9_.-]*(/[A-Za-z0-9_][A-Za-z0-9_.-]*)*$' -or
        $Name -match '\.(/|$)|(^|/)(con|aux|prn|nul|com[0-9]|lpt[0-9])(\.|/|$)') { throw "Invalid package path $Name" }
}
function Test-ControlDefinition($Data) {
    if ($Data.name -cnotmatch '^[A-Za-z][A-Za-z0-9_]{0,60}$' -or
        $Data.version -cnotmatch '^\d+\.\d+\.\d+$' -or $Data.sdk -cne (Get-Content "$kit/version.txt" -Raw).Trim()) {
        throw 'Invalid control name, version or SDK'
    }
    if (!$Data.types.Count -or @($Data.types | Sort-Object -Unique).Count -ne $Data.types.Count) {
        throw 'Missing or duplicate control type'
    }
    foreach ($type in $Data.types) {
        if ($type -cnotmatch '^[A-Za-z_][A-Za-z0-9_-]*$') {throw "Invalid type $type"}
    }
    foreach ($rel in $Data.resources) {Test-ControlPath $rel}
}
function Test-ControlInstall($Path) {
    $manifest = Get-Content -LiteralPath "$Path/manifest.json" -Raw | ConvertFrom-Json
    if ($manifest.format -ne 'aurora-controls/1' -or $manifest.ui -cne (Get-FileHash "$Sdk/lib/aurora_ui.lib").Hash) {
        throw 'Control SDK mismatch'
    }
    $names=@{}
    foreach ($item in $manifest.files) {
        Test-ControlPath $item.path
        if ($names.ContainsKey($item.path) -or $item.hash -cne (Get-FileHash -LiteralPath "$Path/$($item.path)").Hash) {
            throw "Invalid control file $($item.path)"
        }
        $names[$item.path]=$true
    }
    if ($names.Count+1 -ne @(Get-ChildItem -LiteralPath $Path -Recurse -File -Force).Count) {throw 'Extra control files'}
    $data = Get-Content -LiteralPath "$Path/controls.json" -Raw | ConvertFrom-Json
    Test-ControlDefinition $data
    foreach ($rel in @("cmake/$($data.name)Config.cmake",'CMakeLists.txt') + $data.resources) {
        if (!$names[$rel]) {throw "Missing control file $rel"}
    }
    foreach ($type in $data.types) {
        if (!$names["schema/$type.aurora.schema"] -or
            !(Get-Content "$Path/schema/$type.aurora.schema" -First 1).StartsWith("AuroraSchema 3 $type ")) {
            throw "Missing control metadata $type"
        }
    }
    return $data
}
function New-ControlArchive($Root,$Output) {
    $data=Get-Content "$Root/controls.json" -Raw | ConvertFrom-Json
    Test-ControlDefinition $data
    $dist=[IO.Directory]::CreateDirectory("$Root/dist").FullName
    $stage=[IO.Directory]::CreateDirectory("$Output/pack-$([guid]::NewGuid().ToString('N'))").FullName
    $files=@()
    foreach ($item in Get-ChildItem -LiteralPath $Root -Force) {
        if ($item.Name -in 'out','dist','schema','manifest.json' -or $item.Name.StartsWith('.')) {continue}
        if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) {throw 'Links cannot be packaged'}
        Copy-Item -Recurse -LiteralPath $item.FullName -Destination $stage
    }
    Copy-Item -Recurse -LiteralPath "$Output/schema" -Destination $stage
    foreach ($item in Get-ChildItem -LiteralPath $stage -File -Recurse) {
        $name=[IO.Path]::GetRelativePath($stage,$item.FullName).Replace('\','/')
        Test-ControlPath $name
        if ($name -match '\.(exe|dll|obj|pdb|lib|ifc)$') {throw "Source packages only: $name"}
        $files+=@{path=$name;hash=(Get-FileHash -LiteralPath $item.FullName).Hash}
    }

@{format='aurora-controls/1';ui=(Get-FileHash "$Sdk/lib/aurora_ui.lib").Hash;
        compiler='MSVC x64 C++23';files=$files} | ConvertTo-Json -Depth 6 | Set-Content "$stage/manifest.json"
    $null=Test-ControlInstall $stage
    $zip="$dist/$($data.name)-$($data.version).zip"
    $candidate="$stage.zip"
    [IO.Compression.ZipFile]::CreateFromDirectory($stage,$candidate)
    [IO.File]::Move($candidate,$zip,$true)
    "$((Get-FileHash $zip).Hash)  $([IO.Path]::GetFileName($zip))" | Set-Content "$zip.sha256" -Encoding ascii
    Write-Host "Packed $zip"
}

function Set-ControlPackage($Project,$Package,$Remove) {
    $root=[IO.Directory]::CreateDirectory("$Project/.aurora").FullName
    $lock="$root/controls.lock.json"
    $active=if (Test-Path -LiteralPath $lock) {Get-Content -LiteralPath $lock -Raw | ConvertFrom-Json -AsHashtable} else {@{}}
    if ($Remove) {
        if (!$active.ContainsKey($Package)) {throw 'Package is not active'}
        $active.Remove($Package)
    } else {
        $zip=(Resolve-Path -LiteralPath $Package).Path
        $hash=(Get-FileHash -LiteralPath $zip).Hash
        $sidecar="$zip.sha256"
        if ((Test-Path -LiteralPath $sidecar) -and !(Get-Content -LiteralPath $sidecar -Raw).StartsWith("$hash  ")) {
            throw 'Package checksum mismatch'
        }
        $dir=[guid]::NewGuid().ToString("N")
        $stage=[IO.Directory]::CreateDirectory("$root/$dir").FullName
        $archive=[IO.Compression.ZipFile]::OpenRead($zip)
        try {
            $seen=@{}
            [long]$bytes=0
            foreach ($entry in $archive.Entries) {
                $rel=$entry.FullName.Replace('\','/')
                Test-ControlPath $rel
                $bytes+=$entry.Length
                if ($seen.ContainsKey($rel) -or $seen.Count -gt 1024 -or $bytes -gt 64MB) {throw 'Invalid archive'}
                $seen[$rel]=$true
                $destination=Join-Path $stage $rel
                $null=[IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($destination))
                [IO.Compression.ZipFileExtensions]::ExtractToFile($entry,$destination)
            }
        } finally { $archive.Dispose() }
        $data=Test-ControlInstall $stage
        foreach ($name in $active.Keys) {
            if ($name -ne $data.name -and @($data.types | Where-Object {$_ -in $active[$name].types}).Count) {
                throw 'Duplicate control type'
            }
        }
        $active[$data.name]=@{version=$data.version;folder=$dir;types=$data.types;sha256=$hash;
            manifest=(Get-FileHash "$stage/manifest.json").Hash}
    }
    $new="$root/$([guid]::NewGuid()).json"
    $active | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $new
    [IO.File]::Move($new,$lock,$true)
    Write-Host "Updated $lock. Rebuild to apply changes."
}
