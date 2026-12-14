#requires -Version 7.0
# Run only copies of the unpacked tools and SDK. Retain all projects and logs.
param([Parameter(Mandatory)][string]$Tools,[Parameter(Mandatory)][string]$Sdk,
      [Parameter(Mandatory)][string]$WorkRoot)
$ErrorActionPreference='Stop'
$tool=(Resolve-Path -LiteralPath $Tools).Path
$cli="$tool/aurora.ps1"
$prefix=(Resolve-Path -LiteralPath $Sdk).Path
$work=(New-Item -ItemType Directory -Path "$WorkRoot/controls-$([guid]::NewGuid().ToString('N').Substring(0,8))").FullName
$lib="$work/控件 Package"
$project="$work/应用 A"
$second="$work/应用 B"
$build="$lib/out/Release"
$exe="$build/control_preview.exe"
$zip="$lib/dist/DeviceControls-1.0.0.zip"
$lock="$project/.aurora/controls.lock.json"
$oldMode=$env:AURORA_TEST_WINDOW_MODE
function Invoke-ControlStep([string]$Case,[string[]]$Options,[string]$ErrorPattern='') {
    $log="$work/$Case.log"
    pwsh -NoProfile -File $cli @Options *> $log
    $code=$LASTEXITCODE
    if (($ErrorPattern -and (!$code -or !(Select-String -LiteralPath $log -Pattern $ErrorPattern))) -or
        (!$ErrorPattern -and $code)) {
        Get-Content -LiteralPath $log -Tail 12
        throw "Unexpected result $code in $Case"
    }
    Write-Host "PASS $Case"
}
function Test-PreviewProcess([string]$Case,[string]$Program,[int]$Expected) {
    & "$tool/bin/designer_editor.exe" --form "$lib/examples/pair.aurora.ui" --schema-dir "$build/schema" `
        --preview-host $Program --probe-host "$work/$Case" *> "$work/$Case.log"
    if ($LASTEXITCODE -ne $Expected) {Get-Content "$work/$Case.log";throw "Unexpected preview result $Case"}
    if ($Expected -and !(Select-String -LiteralPath "$work/$Case.log" -Pattern 'metadata preview retained')) {
        throw 'No fallback'
    }
    Write-Host "PASS $Case"
}
try {
    $env:AURORA_TEST_WINDOW_MODE='background'
    Write-Host "Work $work"
    Invoke-ControlStep create @('new','-Template','controls','-Project',$lib,'-Sdk',$prefix)
    Invoke-ControlStep pack @('pack','-Project',$lib)
    Invoke-ControlStep instances @('run','-Project',$lib,'-SelfTest')
    Test-PreviewProcess render $exe 0
    $geo=Get-Content -LiteralPath "$work/render/geometry.txt" -Raw
    if ($geo -notmatch 'Panel draftSnapshot' -or $geo -notmatch 'Panel first' -or $geo -notmatch 'Panel second' -or
        $geo -notmatch 'TextBox port' -or !(Test-Path "$work/render/preview.png")) {throw 'Not a real preview'}
    Test-PreviewProcess missing "$work/missing.exe" 91
    Test-PreviewProcess wrong "$tool/bin/resource_compiler.exe" 91
    Rename-Item -LiteralPath "$build/resources/endpointeditor.aurora.ui" -NewName 'hidden.ui'
    try {Test-PreviewProcess missingAsset $exe 91}
    finally {Rename-Item -LiteralPath "$build/resources/hidden.ui" -NewName 'endpointeditor.aurora.ui'}
    foreach ($set in @(@('devices',$project), @('monitor',$second))) {
        $kind,$dir=$set
        Invoke-ControlStep "$kind-new" @('new','-Template',$kind,'-Project',$dir,'-Sdk',$prefix)
        Invoke-ControlStep "$kind-add" @('add-controls','-Project',$dir,'-Package',$zip)
        Invoke-ControlStep "$kind-publish" @('publish','-Project',$dir)
        $setting=Get-Content -Raw -LiteralPath "$dir/.vscode/settings.json" | ConvertFrom-Json
        if ($setting.'aurora.schemaDirectory' -ne 'out/Release/schema' -or
            !(Test-Path "$dir/out/Release/schema/endpointeditor.aurora.schema")) {throw 'Bad metadata path'}
        if (!(Test-Path "$dir/dist/$kind/resources/endpointeditor.aurora.ui")) {throw 'Missing package resource'}
    }

$baseline=(Get-FileHash -LiteralPath $lock).Hash
    $broken="$work/broken"
    Expand-Archive -LiteralPath $zip -DestinationPath $broken
    Add-Content -LiteralPath "$broken/registry.cpp" -Value '// tamper'
    [IO.Compression.ZipFile]::CreateFromDirectory($broken,"$work/tampered.zip")
    Invoke-ControlStep corrupt @('add-controls','-Project',$project,'-Package',"$work/tampered.zip") 'Invalid control file'
    $manifest=Get-Content "$broken/manifest.json" -Raw | ConvertFrom-Json
    $manifest.ui='other'
    $manifest | ConvertTo-Json -Depth 6 | Set-Content "$broken/manifest.json"
    [IO.Compression.ZipFile]::CreateFromDirectory($broken,"$work/mismatch.zip")
    Invoke-ControlStep mismatch @('add-controls','-Project',$project,'-Package',"$work/mismatch.zip") 'SDK mismatch'
    if ((Get-FileHash $lock).Hash -ne $baseline) {throw 'Failed update changed lock'}
    $meta=Get-Content -Raw "$lib/controls.json" | ConvertFrom-Json
    $meta.version='1.0.1'
    $meta | ConvertTo-Json -Depth 6 | Set-Content "$lib/controls.json"
    Invoke-ControlStep repack @('pack','-Project',$lib)
    Invoke-ControlStep upgrade @('add-controls','-Project',$project,'-Package',"$lib/dist/DeviceControls-1.0.1.zip")
    $record=(Get-Content -Raw $lock | ConvertFrom-Json).DeviceControls
    if ($record.version -ne '1.0.1') {throw 'Control version mismatch'}
    Invoke-ControlStep upgraded @('run','-SelfTest','-Project',$project)
    $resource="$project/.aurora/$($record.folder)/forms/endpointeditor.aurora.ui"
    Add-Content -LiteralPath $resource -Value '# changed'
    Invoke-ControlStep changed @('build','-Project',$project) 'Invalid control file'
    Invoke-ControlStep remove @('remove-controls','-Project',$project,'-Package','DeviceControls')
    Invoke-ControlStep fallback @('run','-Project',$project,'-SelfTest')
    Write-Host "Control flow verified $work"
} finally {
    $env:AURORA_TEST_WINDOW_MODE=$oldMode
}
