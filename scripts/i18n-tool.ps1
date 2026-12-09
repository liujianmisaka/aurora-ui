# Aurora i18n catalog helper: extract tr("...") keys and merge into key=value catalogs.
#
# Examples:
#   .\scripts\i18n-tool.ps1 -Extract -SourceDirs src,examples -Output build/i18n-template.en.lang
#   .\scripts\i18n-tool.ps1 -Merge -SourceDirs src,examples -Catalog app.fr.lang -Output app.fr.lang
#   .\scripts\i18n-tool.ps1 -SelfTest
param(
    [switch]$Extract,
    [switch]$Merge,
    [switch]$SelfTest,
    [string[]]$SourceDirs = @("src", "examples"),
    [string]$Catalog = "",
    [string]$Output = "",
    [string]$Language = "en"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $root

function Get-TrKeys([string[]]$dirs) {
    $keys = [System.Collections.Generic.SortedSet[string]]::new()
    foreach ($dir in $dirs) {
        if (-not (Test-Path $dir)) { continue }
        $files = Get-ChildItem $dir -Recurse -File -Include *.cpp, *.ixx, *.hpp -ErrorAction SilentlyContinue
        foreach ($file in $files) {
            $text = Get-Content $file.FullName -Raw
            foreach ($match in [regex]::Matches($text, '\btr\s*\(\s*"((?:[^"\\]|\\.)*)"')) {
                [void]$keys.Add($match.Groups[1].Value)
            }
        }
    }
    return $keys
}

function Read-Catalog([string]$path) {
    $entries = [ordered]@{}
    if ($path -and (Test-Path $path)) {
        foreach ($line in Get-Content $path) {
            $trimmed = $line.Trim()
            if ($trimmed.Length -eq 0 -or $trimmed.StartsWith("#")) { continue }
            $index = $trimmed.IndexOf("=")
            if ($index -le 0) { continue }
            $entries[$trimmed.Substring(0, $index).Trim()] = $trimmed.Substring($index + 1).Trim()
        }
    }
    return $entries
}

function Write-Catalog([string]$path, $entries) {
    $parent = Split-Path -Parent $path
    if ($parent) { New-Item -ItemType Directory -Force -Path $parent | Out-Null }
    $lines = @("# Aurora UI translation catalog ($Language)")
    foreach ($key in $entries.Keys) {
        $lines += "$key=$($entries[$key])"
    }
    Set-Content -Path $path -Value $lines -Encoding utf8
}

if ($SelfTest) {
    $temp = Join-Path ([System.IO.Path]::GetTempPath()) ("aurora-i18n-" + [guid]::NewGuid().ToString("N"))
    New-Item -ItemType Directory -Force -Path $temp | Out-Null
    try {
        $source = Join-Path $temp "sample.cpp"
        Set-Content $source 'const char* a = tr("hello"); const char* b = tr("world");' -Encoding utf8
        $catalog = Join-Path $temp "app.fr.lang"
        Set-Content $catalog "hello=Bonjour`n" -Encoding utf8
        $keys = Get-TrKeys @($temp)
        if ($keys.Count -ne 2) { throw "expected 2 extracted keys, got $($keys.Count)" }
        $entries = Read-Catalog $catalog
        foreach ($key in $keys) {
            if (-not $entries.Contains($key)) { $entries[$key] = "" }
        }
        $merged = Join-Path $temp "merged.lang"
        Write-Catalog $merged $entries
        $roundTrip = Read-Catalog $merged
        if ($roundTrip["hello"] -ne "Bonjour" -or -not $roundTrip.Contains("world")) {
            throw "catalog merge round-trip failed"
        }
        Write-Host "i18n tool self-test ok"
        exit 0
    } finally {
        Remove-Item -Recurse -Force $temp -ErrorAction SilentlyContinue
    }
}

if (-not $Extract -and -not $Merge) {
    throw "specify -Extract, -Merge or -SelfTest"
}
if (-not $Output) {
    throw "-Output is required"
}
$keys = Get-TrKeys $SourceDirs
$entries = if ($Merge) { Read-Catalog $Catalog } else { [ordered]@{} }
foreach ($key in $keys) {
    if (-not $entries.Contains($key)) { $entries[$key] = "" }
}
Write-Catalog $Output $entries
Write-Host "wrote $($entries.Count) keys to $Output"
