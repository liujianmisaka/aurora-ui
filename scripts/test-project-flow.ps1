#requires -Version 7.0
# Run from source, using the packaged editor and SDK in an unused directory.
param([Parameter(Mandatory)][string]$Tools, [Parameter(Mandatory)][string]$Sdk,
      [Parameter(Mandatory)][string]$WorkRoot)
$ErrorActionPreference='Stop'
$kit=(Resolve-Path -LiteralPath $Tools).Path
$sdkPath=(Resolve-Path -LiteralPath $Sdk).Path
$work=(New-Item -ItemType Directory -Path "$WorkRoot/project-$([guid]::NewGuid().ToString('N').Substring(0,8))").FullName
$prev=$env:AURORA_SETTINGS_DIR
$mode=$env:AURORA_TEST_WINDOW_MODE
try {
    $env:AURORA_SETTINGS_DIR="$work/profile"
    $env:AURORA_TEST_WINDOW_MODE='background'
    Write-Host "Work $work"
    $target="$work/独立 工程"
    & "$kit/bin/designer_editor.exe" --exercise-project $target --sdk $sdkPath
    if ($LASTEXITCODE) {throw "Project editor exercise failed in $target"}
    $app="$target/Test application"
    $zip="$app/dist/DeviceManager-win64.zip"
    $hash=(Get-FileHash -LiteralPath $zip).Hash
    $copy="$work/独立 运行"
    Expand-Archive -LiteralPath $zip -DestinationPath $copy
    # The editor detached both files from source after publishing. This ZIP must keep the renamed versions.
    foreach ($name in 'renamed.aurora.ui','saved.png') {
        if (!(Test-Path -LiteralPath "$copy/resources/$name")) {throw "Missing $name"}
    }
    foreach ($name in 'limits.aurora.ui','trial.png') {
        if (Test-Path -LiteralPath "$copy/resources/$name") {throw "Stale $name"}
    }
    & "$copy/DeviceManager.exe" --self-test "$work/app.png"
    if ($LASTEXITCODE -or (Test-Path "$work/profile/devices.json")) {throw 'Portable preview changed data'}
    $index="$app/aurora.resources"
    $baseline=[IO.File]::ReadAllBytes($index)
    foreach ($item in @(
        @('missing','forms/missing.aurora.ui','Missing resource'),
        @('duplicate','forms/MAIN.aurora.ui','Duplicate or reserved'),
        @('escape','images/../outside.png','Invalid relative resource'),
        @('library','forms/endpointeditor.aurora.ui','Duplicate or reserved'))) {
        $case,$entry,$why=$item
        try {
            [IO.File]::AppendAllText($index,"$entry`n")
            pwsh -NoProfile -File "$kit/aurora.ps1" publish -Project $app *> "$work/$case.log"
            if (!$LASTEXITCODE -or !(Select-String -LiteralPath "$work/$case.log" -Pattern $why) -or
                (Get-FileHash -LiteralPath $zip).Hash -cne $hash) {throw "Rejection failed: $case"}
            Write-Host "PASS $case rejected"
        } finally { [IO.File]::WriteAllBytes($index,$baseline) }
    }
    # A relocated project may have an obsolete SDK setting. Choose it once, then build with no override.
    $moved="$target/新 位置"
    Rename-Item -LiteralPath $app -NewName '新 位置'
    @{sdk="$work/missing";keep='mine'} | ConvertTo-Json | Set-Content "$moved/.aurora.local.json"
    pwsh -NoProfile -File "$kit/aurora.ps1" build -Project $moved -Sdk $sdkPath -RememberSdk *> "$work/relocate.log"
    if ($LASTEXITCODE) {throw 'Relocation failed'}
    $prefs=Get-Content "$moved/.aurora.local.json" -Raw | ConvertFrom-Json
    if ($prefs.sdk -ne $sdkPath -or $prefs.keep -ne 'mine') {throw 'Local SDK selection'}
    pwsh -NoProfile -File "$kit/aurora.ps1" publish -Project $moved *> "$work/publish.log"
    if ($LASTEXITCODE) {throw 'Republish after move'}
    Expand-Archive "$moved/dist/DeviceManager-win64.zip" "$work/clean"
    if ((Test-Path "$work/clean/resources/renamed.aurora.ui") -or (Test-Path "$work/clean/resources/saved.png")) {
        throw 'Detached files still packaged'
    }
    Write-Host "PASS relocate, reselect SDK and republish"
    Write-Host "Project flow verified $work"
} finally {
    $env:AURORA_SETTINGS_DIR=$prev
    $env:AURORA_TEST_WINDOW_MODE=$mode
}
