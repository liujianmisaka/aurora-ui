#requires -Version 7.0
# Use only paired archives. Keep failure evidence in the new directory.
param([Parameter(Mandatory)][string]$Tools,[Parameter(Mandatory)][string]$Sdk,
      [Parameter(Mandatory)][string]$WorkRoot)
$ErrorActionPreference='Stop'
$tool=(Resolve-Path -LiteralPath $Tools).Path
$prefix=(Resolve-Path -LiteralPath $Sdk).Path
$cli="$tool/aurora.ps1"
$work=(New-Item -ItemType Directory -Path "$WorkRoot/manager-$([guid]::NewGuid().ToString('N').Substring(0,8))").FullName
$project="$work/设备 管理"
$lib="$work/外部 控件"
$forms="$project/forms"
$bin="$project/out/Release"
$archive="$project/dist/DeviceManager-win64.zip"
$settings=$env:AURORA_SETTINGS_DIR
$windowMode=$env:AURORA_TEST_WINDOW_MODE
function Invoke-ManagerStep([string]$Case,[string[]]$Options,[string]$Expected='') {
    $log="$work/$Case.log"
    pwsh -NoProfile -File $cli @Options *> $log
    $code=$LASTEXITCODE
    if (($Expected -and (!$code -or !(Select-String -LiteralPath $log -Pattern $Expected))) -or
        (!$Expected -and $code)) {
        Get-Content -LiteralPath $log -Tail 12
        throw "Unexpected CLI result $code in $Case"
    }
    Write-Host "PASS $Case"
}
try {
    $env:AURORA_TEST_WINDOW_MODE='background'
    $env:AURORA_SETTINGS_DIR="$work/profile"
    Write-Host "Work $work"
    Invoke-ManagerStep doctor @('doctor','-Sdk',$prefix)
    Invoke-ManagerStep library @('new','-Template','controls','-Project',$lib,'-Sdk',$prefix)
    Invoke-ManagerStep pack @('pack','-Project',$lib)
    Invoke-ManagerStep create @('new','-Template','device-manager','-Project',$project,'-Sdk',$prefix)
    Invoke-ManagerStep attach @('add-controls','-Project',$project,'-Package',"$lib/dist/DeviceControls-1.0.0.zip")
    Invoke-ManagerStep debug @('run','-Project',$project,'-Config','Debug','-SelfTest')
    Invoke-ManagerStep build @('build','-Project',$project)
    & "$bin/DeviceManager.exe" --rules-test
    if($LASTEXITCODE){throw 'Catalog rules'}
    & "$bin/DeviceManager.exe" --self-test "$work/default.png"
    if($LASTEXITCODE){throw 'Template self-test'}
    $designer="$tool/bin/designer_editor.exe"
    $schema="$bin/schema"
    $invalid="$work/invalid.aurora.ui"
    $compiler="$tool/bin/resource_compiler.exe"
    [IO.File]::WriteAllText($invalid, 'panel fields=limit:int:ro' + "`n  textbox text=@{limit}`n")
    & $compiler --validate $invalid *> "$work/invalid.log"
    if (!$LASTEXITCODE -or !(Select-String -LiteralPath "$work/invalid.log" -SimpleMatch -Pattern 'invalid.aurora.ui:2: textbox.text -> limit: write-back')) {
        throw 'Missing field access diagnostic'
    }
    Write-Host 'PASS compiler rejects read-only edits at source line'
    & $designer --form "$forms/main.aurora.ui" --schema-dir $schema --exercise-forms
    if($LASTEXITCODE){throw 'Collection editor failed'}
    foreach ($name in 'main','device','settings','group','about','batch') {
        $file="$forms/$name.aurora.ui"
        & $designer --form $file --schema-dir $schema --inspect-layout "$work/$name.png" *> "$work/$name.log"
        if($LASTEXITCODE){Get-Content "$work/$name.log"; throw "Layout failed $name"}
        if($name -in 'main','device','settings'){
            $output="$work/$name.aurora.ui"
            & $designer --form $file --schema-dir $schema --exercise-manager $output
            if($LASTEXITCODE){throw "Cannot edit $name"}
            Copy-Item -LiteralPath $output -Destination $file -Force
        }
        Write-Host "PASS form $name"
    }
    & $designer --form "$forms/main.aurora.ui" --schema-dir $schema --preview-host "$lib/out/Release/control_preview.exe" --probe-host "$work/render"
    if($LASTEXITCODE -or !(Select-String "$work/render/geometry.txt" -Pattern 'TreeView navigation')){throw 'Preview failed'}
    Write-Host 'PASS preview host'
    Invoke-ManagerStep publish @('publish','-Project',$project)
    $hash=(Get-FileHash $archive).Hash
    if((Get-Content "$archive.sha256" -Raw).Trim() -cne "$hash  DeviceManager-win64.zip"){throw 'Checksum'}
    $unpacked="$work/独立 运行"
    Expand-Archive -LiteralPath $archive -DestinationPath $unpacked
    if((Get-ChildItem "$unpacked/resources" -File).Count -ne 9 -or
       (Get-ChildItem $unpacked -Recurse -File | Where-Object Extension -in '.preview','.cpp','.ixx','.hpp','.pdb')){throw 'Unexpected archive layout'}
    if(!(Select-String "$unpacked/resources/main.aurora.ui" -Pattern 'Production devices')){throw 'Wrong form'}
    $exe="$unpacked/DeviceManager.exe"
    Push-Location -LiteralPath $work
    try {
        New-Item -ItemType Directory "$work/resources" | Out-Null
        'broken'|Set-Content "$work/resources/main.aurora.ui"
        & $exe --self-test "$work/application.png"
        if($LASTEXITCODE -or (Test-Path "$work/profile/devices.json")){throw 'Self-test modified data'}
        & $exe --save-test
        if($LASTEXITCODE){throw 'Save/reopen'}
        $names=& $exe --inspect
        if($LASTEXITCODE -or 'P35-Verified' -notin $names){throw 'Restart'}
        $data="$work/profile/devices.json"
        $json=Get-Content $data -Raw | ConvertFrom-Json
        if($json.devices.Count -ne 5 -or !(Test-Path "$data.bak")){throw 'Wrong data or missing backup'}
        $overrides = @($json.devices | Where-Object { $null -ne $_.threshold })
        if ($overrides.Count -ne 1 -or $overrides[0].name -ne 'P35-Verified' -or $overrides[0].threshold -ne 1) {
            throw 'Batch save lost device override or changed an unrelated device'
        }
        Write-Host 'PASS persisted device override and inherited defaults'
        $layout = Get-Content "$work/profile/layout.json" -Raw | ConvertFrom-Json
        if (!$layout.columns -or $layout.columns -notmatch 'threshold') { throw 'Missing saved threshold column' }
        Write-Host 'PASS portable restart, draft, backup, layout and write failure'
        'invalid' | Set-Content "$work/profile/layout.json"
        & $exe --verify-restart
        if($LASTEXITCODE){throw 'Layout recovery'}
        'invalid' | Set-Content $data
        $old=(Get-FileHash $data).Hash
        & $exe --inspect *> "$work/corrupt.log"
        if(!$LASTEXITCODE -or (Get-FileHash $data).Hash -ne $old){throw 'Corrupted file not protected'}
        $env:AURORA_SETTINGS_DIR="$work/old"
        'Aurora devices 1','"1" "plc" "Legacy" "502" "192.168.1.10" "true"' | Set-Content "$work/旧设备.txt" -Encoding utf8NoBOM
        & $exe --import "$work/旧设备.txt"
        if($LASTEXITCODE){throw 'Import'}
        $legacy=Get-Content "$work/old/devices.json" -Raw | ConvertFrom-Json
        if($legacy.devices[0].protocol -ne 'tcp'){throw 'Missing default protocol'}
        & $exe --import "$work/旧设备.txt" *> "$work/overwrite.log"
        if(!$LASTEXITCODE){throw 'Overwritten catalog'}
        Write-Host 'PASS corrupt data, layout fallback and P33 migration'
        Rename-Item "$unpacked/resources/device.aurora.ui" 'missing.ui'
        try {
            & $exe --self-test *> "$work/missing.log"
            if(!$LASTEXITCODE -or !(Select-String "$work/missing.log" -Pattern 'device:')){throw 'Missing form diagnostic'}
        } finally {Rename-Item "$unpacked/resources/missing.ui" 'device.aurora.ui'}
        Write-Host 'PASS missing resource'
    } finally { Pop-Location }
    $form="$forms/main.aurora.ui"
    Copy-Item -LiteralPath $form -Destination "$work/main.aurora.ui.saved"
    try {
        'bogus_control' | Set-Content $form
        Invoke-ManagerStep broken @('publish','-Project',$project) 'validation failed|unknown'
        if((Get-FileHash $archive).Hash -ne $hash){throw 'Lost previous release'}
    } finally {Copy-Item -LiteralPath "$work/main.aurora.ui.saved" -Destination $form -Force}
    Write-Host "Manager flow verified $archive $hash"
} finally {
    $env:AURORA_SETTINGS_DIR=$settings
    $env:AURORA_TEST_WINDOW_MODE=$windowMode
}
