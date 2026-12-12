# Validate public docs, including historical pages that are still linked.
param([string]$ResultsDir)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$expected = & "$PSScriptRoot/release-version.ps1"
$files = @(Get-Item "$root/README.md", "$root/CHANGELOG.md") +
    @(Get-ChildItem "$root/docs" -File -Recurse -Filter "*.md" |
        Where-Object { $_.FullName -notmatch '[\\/]archive[\\/]' })
$links = 0
$errors = [Collections.Generic.List[string]]::new()
function Read-DocText([string]$file) {
    return [IO.File]::ReadAllText($file).Replace("`r`n","`n")
}
function Get-MarkdownProse([string]$text) {
    # Lines in fenced snippets and inline code may deliberately contain placeholders.
    $text = $text -replace '(?ms)^[ \t]*(`{3,}|~{3,})[^\n]*\n.*?^[ \t]*\1[ \t]*$', ''
    return $text -replace '(?<!`)(`+)(?!`).*?\1(?!`)', ''
}
if ((Get-MarkdownProse "``````md`n[fake](missing)`n```````n``[fake](ignored)``") -match '\[fake\]') {
    throw "Markdown code fence control failed"
}
foreach ($file in $files) {
    $text = Read-DocText $file.FullName
    $prose = Get-MarkdownProse $text
    foreach ($link in [regex]::Matches($prose,'\[[^\]\n]*\]\(([^)\n]+)\)')) {
        $target = ($link.Groups[1].Value -split '[#?]')[0].Trim('<','>')
        if (!$target -or $target -match '^(?:[a-z]+:|//)') { continue }
        $path = Join-Path $file.DirectoryName ([Uri]::UnescapeDataString($target))
        ++$links
        if (!(Test-Path -LiteralPath $path)) { $errors.Add("$($file.Name) missing $target") }
    }
    if ($text -match '\\n\| \[docs/') { $errors.Add("$($file.Name) literal newline in table") }
}
$readme = Read-DocText "$root/README.md"
$changelog = Read-DocText "$root/CHANGELOG.md"
$abi = Read-DocText (Get-Item "$root/docs/07-*.md").FullName
if (!$readme.Contains("``v$expected``") -or !$readme.Contains("aurora-ui-$expected-win64.zip") -or
    !$abi.Contains("aurora-ui-$expected-win64.zip") -or !$changelog.Contains("## $expected ")) {
    $errors.Add("release documentation does not agree on $expected")
}
$api = Read-DocText (Get-Item "$root/docs/60-*.md").FullName
$sample = (Read-DocText "$root/tests/consumer_upgrade/main.cpp") -replace '(?ms)^#ifdef AURORA_SMOKE_TEST\n.*?^#endif\n',''
$shot = Read-DocText "$root/tests/consumer_upgrade/screenshot.inc"
if (!$api.Contains("``````cpp`n$sample``````") -or !$sample.Contains("window.show();")) {
    $errors.Add("API example diverged from consumer_upgrade")
}
if (!$readme.Contains("``````cpp`n$shot``````")) { $errors.Add("README screenshot example diverged") }
if ($ResultsDir) {
    $unit = Get-Content "$ResultsDir/unit-results.log" -Raw
    [xml]$ctest = Get-Content "$ResultsDir/ctest-results.xml" -Raw
    if ($unit -notmatch '(\d+) test cases ran, (\d+) checks, (\d+) skipped') { throw "unit results missing" }
    $counts = $Matches
    $suite = $ctest.testsuite
    if ([int]$suite.failures -or [int]$suite.tests -le 0 -or $unit -match '\[  FAILED  \]') {
        $errors.Add("failing or missing tests in gate results")
    }
    if ($unit -match '(?im)^\[.*SKIP.*\].*\.p1[89]\.' -or
        @($suite.testcase | Where-Object { $_.status -eq 'notrun' -and $_.name -ne 'aurora_ole_clipboard' }).Count) {
        $errors.Add("unexpected skip in P18/P19 results")
    }
    Write-Host "Current run: $($counts[1]) cases, $($counts[2]) checks, $($counts[3]) unit skips. CTest $($suite.tests) total, $($suite.skipped) skipped"
}
if ($errors.Count) { throw ($errors -join "`n") }
Write-Host "Docs ok: $($files.Count) files, $links local links, $expected, verified examples"
