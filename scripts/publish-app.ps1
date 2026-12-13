# Ship a single CMake target without using the Aurora source checkout.
function Get-AuroraStageFile([string]$Root,[string]$Relative) {
    if (!$Relative -or $Relative -match '[:*?"<>|]' -or [IO.Path]::IsPathRooted($Relative)) {
        throw "Invalid relative path: $Relative"
    }
    $path = $Root
    foreach ($part in ($Relative -split '[\\/]')) {
        if (!$part -or $part -in '.','..' -or $part -match '[. ]$') {throw "Invalid asset path: $Relative"}
        $path = Join-Path $path $part
        if ((Test-Path -LiteralPath $path) -and
            ((Get-Item -Force -LiteralPath $path).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Linked asset paths are not supported: $path"
        }
    }
    return $path
}

function Invoke-AuroraSmoke([string]$Exe,[string]$Working,[string[]]$Arguments) {
    if (!$Arguments.Count) {throw 'Declare a non-interactive smoke command in aurora-app.json'}
    $start = [Diagnostics.ProcessStartInfo]::new($Exe)
    $start.WorkingDirectory = $Working
    $start.UseShellExecute = $false
    $start.CreateNoWindow = $true
    $start.Environment['PATH'] = "$env:SystemRoot\System32;$env:SystemRoot"
    $start.Environment['AURORA_SETTINGS_DIR'] = "$Working/data"
    $start.RedirectStandardOutput = $true
    $start.RedirectStandardError = $true
    foreach ($argument in $Arguments) {$start.ArgumentList.Add($argument)}
    $proc = [Diagnostics.Process]::Start($start)
    try {
        $output = $proc.StandardOutput.ReadToEndAsync()
        $err = $proc.StandardError.ReadToEndAsync()
        if (!$proc.WaitForExit(30000)) {
            $proc.Kill($true)
            throw "Application self-test timeout ($Arguments)"
        }
        if ($proc.ExitCode) {throw "Application self-test failed ($Arguments) code $($proc.ExitCode): $($err.Result)"}
        Write-Host $output.Result.Trim()
        return $output.Result
    } finally {$proc.Dispose()}
}

function Publish-AuroraApplication($App,[string]$Build,[string]$Dist) {
    $name = $App.target
    $zipName = "$name-win64.zip"
    $distPath = [IO.Path]::GetFullPath($Dist)
    $dest = [IO.Directory]::CreateDirectory($distPath)
    if ($dest.Attributes -band [IO.FileAttributes]::ReparsePoint) {throw 'Linked output directory'}
    $id = '.publish-' + [guid]::NewGuid().ToString('N')
    $stage = [IO.Directory]::CreateDirectory((Join-Path $distPath $id)).FullName
    $folder = "$stage/$name"
    $zipPath = "$stage/$zipName"
    $retain = $false
    try {
        [IO.Directory]::CreateDirectory($folder) | Out-Null
        $binaries = [Collections.Generic.Queue[string]]::new()
        $used = @{'manifest.json'=$true}
        $entries = @("$name.exe") + @($App.assets) + @($App.dlls)
        foreach ($rel in $entries) {
            $src = Get-AuroraStageFile $Build $rel
            $to = Get-AuroraStageFile $folder $rel
            $key = $rel.Replace('\','/')
            if ($used.ContainsKey($key)) {throw "Duplicate output: $key"}
            if (!(Test-Path -LiteralPath $src -PathType Leaf)) {throw "Missing application file: $rel"}
            if ($key -match '\.(cpp|h|ixx|pdb|obj|lib|preview|ini|ps1)$|\.aurora\.local\.json$') {throw "Development file: $rel"}
            if ($key -match '\.(dll|exe)$') {
                if ($key.Contains('/') -or $key -ieq 'aurora.dll') {throw "Invalid application binary: $rel"}
                $binaries.Enqueue($key)
            }
            $used[$key]=$true
            [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($to)) | Out-Null
            [IO.File]::Copy($src,$to)
        }
        $dump = Find-Dumpbin
        $runtime = Find-VCRuntimeDir
        while ($binaries.Count) {
            $file = $binaries.Dequeue()
            foreach ($dep in (Get-AuroraImports $dump "$folder/$file")) {
                if ($dep -match $systemPattern -or $used.ContainsKey($dep)) {continue}
                if ($dep -notmatch $vcRuntimePattern) {throw "Missing dependency $dep imported by $file. Declare it in dlls."}
                [IO.File]::Copy("$runtime/$dep","$folder/$dep")
                $used[$dep]=$true
                $binaries.Enqueue($dep)
            }
        }
        $files = @(foreach ($file in (Get-ChildItem -LiteralPath $folder -File -Recurse -Force | Sort-Object FullName)) {
            [ordered]@{path=[IO.Path]::GetRelativePath($folder,$file.FullName).Replace('\','/')
                size=$file.Length; sha256=(Get-FileHash -LiteralPath $file.FullName).Hash}
        })
        [ordered]@{schema='aurora-app/1'; target=$name; files=$files} | ConvertTo-Json -Depth 5 |
            Set-Content -LiteralPath "$folder/manifest.json" -Encoding utf8
        [IO.Compression.ZipFile]::CreateFromDirectory($folder,$zipPath)
        $hash=(Get-FileHash -LiteralPath $zipPath).Hash
        "$hash  $zipName" | Set-Content -LiteralPath "$zipPath.sha256" -Encoding ascii
        $check = "$stage/check"
        [IO.Compression.ZipFile]::ExtractToDirectory($zipPath,$check)
        $manifest = Get-Content -LiteralPath "$check/manifest.json" -Raw | ConvertFrom-Json
        if ($manifest.files.Count -ne $files.Count) {throw 'Manifest count mismatch'}
        foreach ($item in $manifest.files) {
            $file = Get-Item -LiteralPath (Get-AuroraStageFile $check $item.path)
            if ($file.Length -ne $item.size -or (Get-FileHash -LiteralPath $file.FullName).Hash -cne $item.sha256) {
                throw "Archive mismatch: $($item.path)"
            }
        }
        $cwd = [IO.Directory]::CreateDirectory("$stage/unrelated").FullName
        'invalid' | Set-Content -LiteralPath "$cwd/form.aurora.ui"
        $exe = "$check/$name.exe"
        $null = Invoke-AuroraSmoke $exe $cwd $App.smokeArgs
        if ($App.restartArgs) {
            $null = Invoke-AuroraSmoke $exe $cwd $App.saveArgs
            $restart = Invoke-AuroraSmoke $exe $cwd $App.restartArgs
            if (!$App.expectedAfterSave -or !$restart.Contains($App.expectedAfterSave)) {throw 'Restart value mismatch'}
        }
        # Keep the previous set until every replacement succeeds. Never remove an unmanaged directory.
        $artifacts = @($name,$zipName,"$zipName.sha256")
        $existing = @($artifacts | Where-Object {Test-Path -LiteralPath "$distPath/$_"})
        if ($existing.Count -gt 0 -and $existing.Count -ne $artifacts.Count) {throw "Incomplete previous output in $distPath"}
        foreach ($item in $artifacts) {
            $old = Get-AuroraStageFile $distPath $item
            if (!(Test-Path -LiteralPath $old)) {continue}
            if ($item -eq $name) {
                $prior=Get-Content -LiteralPath "$old/manifest.json" -Raw | ConvertFrom-Json
                if ($prior.schema -ne 'aurora-app/1' -or $prior.target -ne $name) {throw "Output conflict: $old"}
                if (@(Get-ChildItem -LiteralPath $old -Force -Recurse -File).Count -ne ($prior.files.Count+1)) {
                    throw "Unexpected files in $old"
                }
                foreach ($record in $prior.files) {
                    $path=Get-AuroraStageFile $old $record.path
                    if ((Get-FileHash -LiteralPath $path).Hash -cne $record.sha256) {throw "Modified output: $path"}
                }
            } elseif (!(Test-Path -LiteralPath $old -PathType Leaf)) {throw "Output conflict: $old"}
        }
        if ($existing.Count) {
            $expected = (Get-Content -Raw -LiteralPath "$distPath/$zipName.sha256").Trim()
            if ($expected -cne "$((Get-FileHash -LiteralPath "$distPath/$zipName").Hash)  $zipName") {
                throw "Modified previous ZIP: $zipName"
            }
        }
        [IO.Directory]::CreateDirectory("$stage/old") | Out-Null
        $backups = @()
        $moved = @()
        try {
            foreach ($item in $artifacts) {
                if (Test-Path -LiteralPath "$distPath/$item") {
                    Move-Item -LiteralPath "$distPath/$item" -Destination "$stage/old/$item"
                    $backups += $item
                }
            }
            foreach ($item in $artifacts) {
                Move-Item -LiteralPath "$stage/$item" -Destination "$distPath/$item"
                $moved += $item
            }
        } catch {
            $retain = $true
            Write-Warning "Restoring previous artifacts from $stage/old"
            foreach ($item in $moved) {Move-Item -LiteralPath "$distPath/$item" -Destination "$stage/$item"}
            foreach ($item in $backups) {Move-Item -LiteralPath "$stage/old/$item" -Destination "$distPath/$item"}
            $retain = $false
            throw
        }
        Write-Host "Verified $distPath/$zipName SHA256 $hash"
    } finally {
        $resolved = (Get-Item -LiteralPath $stage -Force).FullName
        if (!$retain -and [IO.Path]::GetDirectoryName($resolved) -eq $distPath -and [IO.Path]::GetFileName($resolved) -ceq $id) {
            Remove-Item -LiteralPath $resolved -Recurse -Force
        }
    }
}
