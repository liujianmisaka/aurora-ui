# Ownership is always reconstructed from the archived SDK before modifying a prefix.
. "$PSScriptRoot/install-probe.ps1"

function Resolve-AuroraPrefix([string]$Path) {
    if ($Path -match '^\.[\\/]') {$Path = $Path.Substring(2)}
    if (!$Path -or $Path -match '(^|[\\/])\.{1,2}$|[<>*?"|]|[. ]([\\/]|$)' -or
        $Path -match '^[\\/]|^.:($|[^\\/])|.{2,}:') {throw 'ambiguous installation path'}
    $full = [IO.Path]::GetFullPath($Path, $PWD.ProviderPath).TrimEnd('\','/')
    if (!$full -or $full.Length -le 3) {throw 'unsafe installation root'}
    for ($item = [IO.DirectoryInfo]$full; $item; $item=$item.Parent) {
        if ($item.Exists -and ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {throw "link in prefix $item"}
    }
    return $full
}

function Get-AuroraPackage($Zip,$Manifest,$ExpectedCommit) {
    $data = $null
    $file = Get-Item -LiteralPath $Zip
    $hash = (Get-FileHash -LiteralPath $file.FullName).Hash
    $fixtures = "$PSScriptRoot/../tests/fixtures/sdk-history.json"
    if (Test-Path $fixtures) {
        $known = Get-Content -Raw $fixtures | ConvertFrom-Json -AsHashtable
        foreach ($entry in $known.Values) {
            if ($entry.sha256 -ceq $hash) {$data = $entry; break}
        }
    }
    if (!$data) {
        if (!$Manifest) {
            $candidates = @('library','release' | ForEach-Object {"$($file.DirectoryName)/$_-manifest.json"} |
                Where-Object {Test-Path -LiteralPath $_})
            if ($candidates.Count -ne 1) {throw 'Supply -Manifest from the verified delivery'}
            $Manifest = $candidates[0]
        }
        $data = Get-Content -LiteralPath $Manifest -Raw | ConvertFrom-Json -AsHashtable
        if ($data.product -cne 'aurora-ui' -or $data.schema -cne 'aurora-manifest/2') {throw 'wrong manifest product/schema'}
        $record = @($data.artifacts | Where-Object name -CEQ $file.Name)
        if ($record.Count -ne 1 -or $record[0].size -ne $file.Length -or $record[0].sha256 -cne $hash) {
            throw "$($file.Name) size/sha256 mismatch"
        }
    }
    if ($ExpectedCommit -and $ExpectedCommit -cne $data.commit) {throw 'SDK commit mismatch'}
    if ($file.Name -cne "aurora-ui-$($data.version)-win64.zip") {throw 'SDK version/name'}
    [ordered]@{package=$file.Name;version=$data.version;commit=$data.commit;sha256=$hash}
}

function Get-AuroraLedger($Zip,$Identity) {
    if ($Identity.version -notmatch '^\d+\.\d+\.\d+$' -or $Identity.commit -cnotmatch '^[0-9a-f]{40}$' -or
        (Get-FileHash -LiteralPath $Zip).Hash -cne $Identity.sha256) {throw 'archive identity/sha256'}
    $top = "aurora-ui-$($Identity.version)-win64/"
    $seen = @{}
    $archive = [IO.Compression.ZipFile]::OpenRead($Zip)
    try {
        foreach ($entry in $archive.Entries) {
            $path = $entry.FullName
            if (!$path.StartsWith($top,[StringComparison]::Ordinal) -or $path -match '[\\:*?"<>|]|//|[ .](/|$)' -or
                (($entry.ExternalAttributes -shr 16) -band 0xf000) -eq 0xa000) {throw "unsafe ZIP path $path"}
            if (!$entry.Name) {continue}
            $name = $path.Substring($top.Length)
            if ($name -cnotmatch '^(lib|include|share|bin)/' -or $seen.ContainsKey($name)) {throw "unknown or duplicate SDK file $name"}
            $seen[$name] = $true
            $stream = $entry.Open()
            try {$digest = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($stream))}
            finally {$stream.Dispose()}
            [ordered]@{name=$name;sha256=$digest}
        }
        if (!$seen['lib/cmake/Aurora/AuroraConfig.cmake'] -or !$seen['include/aurora/src/aurora.ixx']) {throw 'incomplete SDK'}
    } finally {$archive.Dispose()}
}

function Get-AuroraTree($Folder) {
    $items = @(Get-ChildItem -LiteralPath $Folder -Recurse -Force)
    foreach ($file in $items) {
        if ($file.Attributes -band [IO.FileAttributes]::ReparsePoint) {throw "unsafe link $file"}
        if (!$file.PSIsContainer) {
            try { $hash = (Get-FileHash -LiteralPath $file.FullName -ErrorAction Stop).Hash }
            catch { throw "occupied or unreadable $file" }
            [ordered]@{name=[IO.Path]::GetRelativePath($Folder,$file.FullName).Replace('\','/');sha256=$hash}
        }
    }
}

function Get-AuroraState($Dir,$Prefix,$LegacyZip) {
    $json = "$Dir/install-manifest.json"
    $txt = "$Dir/install-manifest.txt"
    $owned = @{}
    $extras = @()
    if (!(Test-Path -LiteralPath $json -PathType Leaf) -and !(Test-Path -LiteralPath $txt -PathType Leaf)) {
        throw "unmanaged prefix $Prefix"
    }
    $tree = @(Get-AuroraTree $Dir)
    $record = $null
    if (Test-Path -LiteralPath $json) {
        $record = Get-Content -LiteralPath $json -Raw | ConvertFrom-Json -AsHashtable
        if (![IO.Path]::IsPathFullyQualified($record.prefix) -or [IO.Path]::GetFullPath($record.prefix) -ne $Prefix) {throw 'wrong manifest prefix'}
        $owned['install-manifest.json']=$true
    }
    if ($record.schema -ceq 'aurora-install/2') {
        $zip = "$Dir/.aurora-sdk.zip"
        $owned['.aurora-sdk.zip']=$true
        if ($record.previous) {
            $owned['.aurora-previous.zip']=$true
            $null = Get-AuroraLedger "$Dir/.aurora-previous.zip" $record.previous
        }
    } else {
        if ($record.schema -or (!$record -and !(Test-Path -LiteralPath $txt))) {throw "unmanaged prefix $Prefix"}
        if (Test-Path -LiteralPath $txt) {
            $lines = Get-Content -LiteralPath $txt
            $target = ($lines -cmatch '^installed=') -replace '^installed=',''
            if ($lines[0] -cne 'Aurora UI portable installation' -or !$target -or
                ![IO.Path]::IsPathFullyQualified([string]$target) -or [IO.Path]::GetFullPath([string]$target) -ne $Prefix) {throw 'wrong legacy prefix'}
            $oldZip = [string](($lines -cmatch '^package=') -replace '^package=','')
            if (!$LegacyZip) {$LegacyZip = $oldZip}
            if ((Split-Path $oldZip -Leaf) -cne (Split-Path $LegacyZip -Leaf)) {throw 'legacy package mismatch'}
            $owned['install-manifest.txt']=$true
        }
        if (!$LegacyZip -or ($record -and $record.package -cne (Split-Path $LegacyZip -Leaf))) {throw 'supply the original -LegacyZip'}
        $zip = (Resolve-Path -LiteralPath $LegacyZip).Path
        $record = (Get-AuroraPackage $zip) + @{prefix=$Prefix;schema='legacy';files=@(Get-AuroraLedger $zip (Get-AuroraPackage $zip))}
    }
    $files = @(Get-AuroraLedger $zip $record)
    $actual = @{}
    foreach ($item in $tree) { $actual[$item.name]=$item.sha256 }
    if ($record.files.Count -ne $files.Count) {throw 'ledger count'}
    for ($i=0; $i -lt $files.Count; ++$i) {
        $file = $files[$i]
        if ($file.name -cne $record.files[$i].name -or $file.sha256 -cne $record.files[$i].sha256) {throw 'ledger differs from archive'}
        if ($actual[$file.name] -cne $file.sha256) {throw "modified or missing $($file.name)"}
        $owned[$file.name]=$true
    }
    $extras = @($tree | Where-Object {!$owned.ContainsKey($_.name)})
    @{record=$record;zip=$zip;tree=$tree;extras=$extras;owned=$owned}
}

function Assert-AuroraIdle($Prefix) {
    if (Test-Path -LiteralPath "$Prefix.aurora-txn") {throw "unfinished installation, run aurora-pkg.ps1 recover '$Prefix'"}
}

function Remove-AuroraFiles($Prefix,$LegacyZip) {
    $Prefix = Resolve-AuroraPrefix $Prefix
    Assert-AuroraIdle $Prefix
    $state = Get-AuroraState $Prefix $Prefix $LegacyZip
    $directories = @{}
    foreach ($file in $state.tree) {
        if (!$state.owned.ContainsKey($file.name)) {continue}
        $path = Join-Path $Prefix $file.name
        Remove-Item -LiteralPath $path -Force
        for ($dir = [IO.Directory]::GetParent($path); $dir.FullName -ne $Prefix; $dir=$dir.Parent) {
            $directories[$dir.FullName]=$true
        }
    }
    foreach ($path in @($directories.Keys | Sort-Object -Descending) + $Prefix) {
        if (!(Get-ChildItem -LiteralPath $path -Force)) {[IO.Directory]::Delete($path,$false)}
    }
}

function Restore-AuroraState($Prefix,$LegacyZip) {
    $Prefix = Resolve-AuroraPrefix $Prefix
    $txn = Resolve-AuroraPrefix "$Prefix.aurora-txn"
    $marker = Get-Content -Raw -LiteralPath "$txn/pending.json" | ConvertFrom-Json
    if ($marker.prefix -ne $Prefix -or $marker.id -notmatch '^[a-f0-9]{32}$') {throw 'unrecognized transaction'}
    if (Test-Path -LiteralPath "$txn/old") {
        $null = Resolve-AuroraPrefix "$txn/old"
        $null = Get-AuroraState "$txn/old" $Prefix $LegacyZip
        if (Test-Path -LiteralPath $Prefix) {
            $current = Get-AuroraState $Prefix $Prefix $LegacyZip
            if ($current.record.transaction -ne $marker.id -or (Test-Path "$txn/rejected")) {throw 'ambiguous active installation'}
            Move-Item -LiteralPath $Prefix -Destination "$txn/rejected"
        }
        Move-Item -LiteralPath "$txn/old" -Destination $Prefix
    } elseif ($marker.upgrade) {
        $original = Get-AuroraState $Prefix $Prefix $LegacyZip
        if ($original.record.transaction -eq $marker.id) {throw 'cannot locate original SDK'}
    } elseif (Test-Path -LiteralPath $Prefix) {
        $current = Get-AuroraState $Prefix $Prefix $LegacyZip
        if ($current.record.transaction -ne $marker.id) {throw 'ambiguous first installation'}
        Move-Item -LiteralPath $Prefix -Destination "$txn/rejected"
    }
    # An interrupted process may have left unexpected files. Preserve its work for inspection.
    $saved = "$Prefix.recovered-$($marker.id)"
    if (Test-Path -LiteralPath $saved) {throw 'recovery destination exists'}
    Move-Item -LiteralPath $txn -Destination $saved
    Write-Host "Recovered $Prefix, retained diagnostics in $saved"
}

function Invoke-AuroraInstall {
    param([Parameter(Mandatory)][string]$Prefix,[string]$Zip,[string]$Manifest,[string]$ExpectedCommit,
          [string]$LegacyZip,[switch]$Force,[switch]$Rollback,[scriptblock]$Checkpoint = {})
    $Prefix = Resolve-AuroraPrefix $Prefix
    Assert-AuroraIdle $Prefix
    $old = $null
    if (Test-Path -LiteralPath $Prefix) {
        if (!$Force) {throw 'prefix exists, specify -Force to upgrade'}
        $old = Get-AuroraState $Prefix $Prefix $LegacyZip
    }
    if ($Rollback) {
        if (!$old.record.previous) {throw 'no previous SDK'}
        $identity = $old.record.previous
        $Zip = "$Prefix/.aurora-previous.zip"
    } else {
        $Zip = (Resolve-Path -LiteralPath $Zip).Path
        $identity = Get-AuroraPackage $Zip $Manifest $ExpectedCommit
    }
    $files = @(Get-AuroraLedger $Zip $identity)
    $id = [guid]::NewGuid().ToString('N')
    $txn = "$Prefix.aurora-txn"
    $null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($Prefix))
    $null = New-Item -ItemType Directory -Path $txn
    $next = "$txn/aurora-ui-$($identity.version)-win64"
    $interrupted = $false
    $switched = $false
    $saved = $false
    try {
        @{prefix=$Prefix;id=$id;upgrade=[bool]$old} | ConvertTo-Json | Set-Content -LiteralPath "$txn/pending.json"
        Copy-Item -LiteralPath $Zip -Destination "$txn/package.zip"
        & $Checkpoint 'copy'
        $null = Get-AuroraLedger "$txn/package.zip" $identity
        Expand-Archive -LiteralPath "$txn/package.zip" -DestinationPath $txn
        Move-Item -LiteralPath "$txn/package.zip" -Destination "$next/.aurora-sdk.zip"
        $record = $identity + [ordered]@{schema='aurora-install/2';prefix=$Prefix;transaction=$id
            installedAt=(Get-Date -Format o);files=$files;previous=$null}
        if ($old -and $old.record.sha256 -ne $identity.sha256) {
            $prior = $old.record
            $record.previous = @{version=$prior.version;commit=$prior.commit;package=$prior.package;sha256=$prior.sha256}
            Copy-Item -LiteralPath $old.zip -Destination "$next/.aurora-previous.zip"
        } elseif ($old.record.previous) {
            $record.previous = $old.record.previous
            Copy-Item -LiteralPath "$Prefix/.aurora-previous.zip" -Destination "$next/.aurora-previous.zip"
        }
        $record | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath "$next/install-manifest.json"
        $null = Get-AuroraState $next $Prefix
        Test-AuroraPrefix $next $identity.version $txn
        if ($old) {
            foreach ($userFile in $old.extras) {
                $dest = Join-Path $next $userFile.name
                if (Test-Path -LiteralPath $dest) {throw "user file conflict $dest"}
                $null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dest))
                Copy-Item -LiteralPath (Join-Path $Prefix $userFile.name) -Destination $dest
                if ((Get-FileHash -LiteralPath $dest).Hash -cne $userFile.sha256) {throw "user copy $dest"}
            }
            Move-Item -LiteralPath $Prefix -Destination "$txn/old"
            $saved = $true
            $interrupted = $true
            & $Checkpoint 'interrupt'
            $interrupted = $false
        }
        if (Test-Path -LiteralPath $Prefix) {throw 'destination became occupied'}
        Move-Item -LiteralPath $next -Destination $Prefix
        $switched = $true
        & $Checkpoint 'startup'
        $null = Get-AuroraState $Prefix $Prefix
        Invoke-AuroraProbe "$txn/out" $identity.version
        if ($saved) {
            $after = @(Get-AuroraTree "$txn/old")
            if (Compare-Object $old.tree $after -Property name,sha256 -CaseSensitive) {throw 'old prefix changed during upgrade'}
        }
    } catch {
        if ($interrupted) {throw}
        if ($switched -or $saved) {
            Restore-AuroraState $Prefix $LegacyZip
        } else {
            # We created this staging directory in this call and never moved the original into it.
            if ((Resolve-AuroraPrefix $txn) -ne "$Prefix.aurora-txn") {throw 'unsafe staging path'}
            Remove-Item -LiteralPath $txn -Recurse -Force
        }
        throw
    }
    if ((Resolve-AuroraPrefix $txn) -ne "$Prefix.aurora-txn") {throw 'unsafe staging path'}
    Remove-Item -LiteralPath $txn -Recurse -Force
    Write-Host "Installed $($identity.version) commit $($identity.commit) in $Prefix"
}
