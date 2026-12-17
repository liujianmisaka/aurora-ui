#requires -Version 7.0
# Project-owned files only. DeviceControls deploys its own forms.
param([string]$Source, [string]$Build, [string]$Compiler)
$ErrorActionPreference = 'Stop'
$index = 'aurora.resources'
function Assert-PlainFilePath([string]$Path) {
    if ([IO.Path]::Exists($Path) -and ((Get-Item -LiteralPath $Path -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Linked resource path: $Path"
    }
}
$dest = Join-Path $Build 'resources'
$manifest = Join-Path $Source $index
Assert-PlainFilePath $manifest
Assert-PlainFilePath $dest
Assert-PlainFilePath "$dest/$index"
$files = [ordered]@{}
$line = 0
foreach ($rel in [IO.File]::ReadAllLines($manifest)) {
    ++$line
    if (!$rel -or $rel.StartsWith('#')) { continue }
    if ($rel -cnotmatch '^(forms/[A-Za-z][A-Za-z0-9_-]*\.aurora\.ui|images/[A-Za-z][A-Za-z0-9_-]*\.(png|jpg|jpeg|bmp|ico))$') {
        throw "${manifest}:${line}: Invalid relative resource: $rel"
    }
    $name = [IO.Path]::GetFileName($rel)
    $file = Join-Path $Source $rel
    if ($name -match '^(endpointeditor\.aurora\.ui|(?:con|aux|prn|nul|com[1-9]|lpt[1-9])\..*)$' -or $files.Contains($name) -or
        (Test-Path -LiteralPath "$Source/$name")) { throw "${manifest}:${line}: Duplicate or reserved resource $name" }
    Assert-PlainFilePath (Split-Path -Parent $file)
    Assert-PlainFilePath $file
    Assert-PlainFilePath "$dest/$name"
    if (![IO.File]::Exists($file)) { throw "${manifest}:${line}: Missing resource $file" }
    if ($rel.StartsWith('forms/') -and $Compiler) {
        & $Compiler --validate $file --schema-dir "$Build/schema"
        if ($LASTEXITCODE) { throw "Form validation failed: $file" }
    }
    $files[$name] = $file
}
# Never remove an untracked file or a modified previous copy.
$ledger = Join-Path $Build 'aurora-staged.json'
Assert-PlainFilePath $ledger
$old = if (Test-Path -LiteralPath $ledger) { Get-Content -LiteralPath $ledger -Raw | ConvertFrom-Json -AsHashtable } else { @{} }
$next = [ordered]@{}
foreach ($name in $files.Keys) { $next[$name]=(Get-FileHash -LiteralPath $files[$name]).Hash }
$stale = @()
foreach ($name in $old.Keys) {
    if ($name -cnotmatch '^[A-Za-z][A-Za-z0-9_-]*\.(aurora\.ui|png|jpg|jpeg|bmp|ico)$' -or $name -eq 'endpointeditor.aurora.ui') {
        throw "Invalid staged name $name"
    }
    $path = Join-Path $dest $name
    if ($next.Contains($name) -or ![IO.File]::Exists($path)) { continue }
    Assert-PlainFilePath $path
    if ((Get-FileHash -LiteralPath $path).Hash -cne $old[$name]) {throw "Modified stale output: $path"}
    $stale += $path
}
[IO.Directory]::CreateDirectory($dest) | Out-Null
foreach ($name in $files.Keys) {
    $out = Join-Path $dest $name
    if (![IO.File]::Exists($out) -or (Get-FileHash -LiteralPath $out).Hash -cne $next[$name]) {
        [IO.File]::Copy($files[$name],$out,$true)
    }
}
foreach ($path in $stale) { Remove-Item -LiteralPath $path }
[IO.File]::Copy($manifest,"$dest/$index",$true)
$next | ConvertTo-Json | Set-Content -LiteralPath $ledger -Encoding utf8
