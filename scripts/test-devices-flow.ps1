#requires -Version 7.0
# Exercise only the unpacked tools and SDK. Preserve the isolated project for inspection.
param([Parameter(Mandatory)][string]$Tools,[Parameter(Mandatory)][string]$Sdk,
      [Parameter(Mandatory)][string]$WorkRoot)
$ErrorActionPreference='Stop'
$cli=(Resolve-Path -LiteralPath "$Tools/aurora.ps1").Path
$prefix=(Resolve-Path -LiteralPath $Sdk).Path
$work=(New-Item -ItemType Directory -Path "$WorkRoot/devices-$([guid]::NewGuid().ToString('N').Substring(0,8))").FullName
$project="$work/设备 目录"
$dirBefore=$env:AURORA_SETTINGS_DIR
$modeBefore=$env:AURORA_TEST_WINDOW_MODE
function Invoke-DevicesStep([string]$Case,[string[]]$Options) {
    pwsh -NoProfile -File $cli @Options *> "$work/$Case.log"
    if ($LASTEXITCODE) {
        Get-Content -LiteralPath "$work/$Case.log" -Tail 15
        throw "Failed $Case in $work"
    }
    Write-Host "PASS $Case"
}
try {
    $env:AURORA_TEST_WINDOW_MODE='background'
    $env:AURORA_SETTINGS_DIR="$work/profile"
    Write-Host "Work $work"
    Invoke-DevicesStep doctor @('doctor','-Sdk',$prefix)
    Invoke-DevicesStep create @('new','-Template','devices','-Project',$project,'-Sdk',$prefix)
    Invoke-DevicesStep debug @('build','-Project',$project,'-Config','Debug')
    $config=Get-Content -LiteralPath "$project/.vscode/settings.json" -Raw | ConvertFrom-Json
    if ($config.'aurora.schemaDirectory' -ne 'out/Debug/schema' -or
        !(Test-Path "$project/out/Debug/schema/endpointeditor.aurora.schema")) {throw 'Debug metadata directory'}
    Invoke-DevicesStep run @('run','-Project',$project,'-Config','Debug','-SelfTest')
    Invoke-DevicesStep publish @('publish','-Project',$project)
    $config=Get-Content -LiteralPath "$project/.vscode/settings.json" -Raw | ConvertFrom-Json
    if ($config.'aurora.schemaDirectory' -ne 'out/Release/schema' -or
        !(Test-Path "$project/out/Release/schema/endpointeditor.aurora.schema")) {throw 'Release metadata directory'}
    $zip="$project/dist/devices-win64.zip"
    if ((Get-Content -LiteralPath "$zip.sha256" -Raw).Trim() -cne "$((Get-FileHash -LiteralPath $zip).Hash)  devices-win64.zip") {
        throw 'ZIP checksum mismatch'
    }
    $unpacked="$work/独立 运行"
    Expand-Archive -LiteralPath $zip -DestinationPath $unpacked
    if (Get-ChildItem -LiteralPath $unpacked -File -Recurse -Filter '*.preview') {throw 'Preview data leaked'}
    $exe="$unpacked/devices.exe"
    Push-Location -LiteralPath $work
    try {
        & $exe --self-test
        if ($LASTEXITCODE -or (Test-Path "$env:AURORA_SETTINGS_DIR/devices.txt")) {throw 'Self-test failed or wrote data'}
        & $exe --save-test
        if ($LASTEXITCODE) {throw 'Save failed'}
        $output=@(& $exe --inspect)
        if ($LASTEXITCODE -or ($output -join ',') -cne 'Device-085,Device-002') {throw "Restart mismatch $output"}
        Write-Host "PASS ZIP and restart $output"
        & $exe --save-test
        if ($LASTEXITCODE -ne 5) {throw 'Save probe must refuse existing files'}
        $form="$unpacked/resources/edit.aurora.ui"
        Rename-Item -LiteralPath $form -NewName 'offline.ui'
        try {
            $message=(& $exe --self-test 2>&1 | Out-String)
            if (!$LASTEXITCODE -or $message -notmatch 'edit') {throw "Missing form diagnostic $message"}
            Write-Host 'PASS missing form'
        } finally {Rename-Item -LiteralPath "$unpacked/resources/offline.ui" -NewName 'edit.aurora.ui'}
    } finally {Pop-Location}
} finally {
    $env:AURORA_SETTINGS_DIR=$dirBefore
    $env:AURORA_TEST_WINDOW_MODE=$modeBefore
}
