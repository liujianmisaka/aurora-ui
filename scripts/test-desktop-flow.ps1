# Use unpacked SDK and tools. Keep the new workspace, logs and screenshots for review.
param([Parameter(Mandatory)][string]$Tools,[Parameter(Mandatory)][string]$Sdk,
      [Parameter(Mandatory)][string]$WorkRoot)
$ErrorActionPreference='Stop'
$kit=(Resolve-Path -LiteralPath $Tools).Path
$prefix=(Resolve-Path -LiteralPath $Sdk).Path
$scriptFile="$kit/aurora.ps1"
$work=(New-Item -ItemType Directory -Path "$WorkRoot/flow-$([guid]::NewGuid().ToString('N').Substring(0,8))").FullName
Write-Host "Work $work"
$project="$work/设备项目/Device Settings"
$cfg="$project/aurora-app.json"
$form="$project/form.aurora.ui"
$build="$project/out/Release"
$zip="$project/dist/settings-win64.zip"
$envBefore=$env:AURORA_SETTINGS_DIR
$windowModeBefore=$env:AURORA_TEST_WINDOW_MODE

function Invoke-FlowCheck([string]$Case,[string[]]$Options,[string]$Reject='') {
    $log="$work/$Case.log"
    pwsh -NoProfile -File $scriptFile @Options *> $log
    $status=$LASTEXITCODE
    if (($Reject -and (!$status -or !(Select-String -LiteralPath $log -Pattern $Reject))) -or (!$Reject -and $status)) {
        Get-Content -LiteralPath $log -Tail 9
        throw "Unexpected result in $Case ($status)"
    }
    Write-Host "PASS $Case (exit $status)"
}
function Assert-SettingsRun([string]$File,[string[]]$Options,[string]$Pattern,[int]$Code=0) {
    $text=(& $File @Options 2>&1 | Out-String)
    if ($LASTEXITCODE -ne $Code -or $text -notmatch $Pattern) {
        throw "Unexpected settings result $LASTEXITCODE for $Options expected $Pattern. $text"
    }
    Write-Host "PASS $($text.Trim())"
}
function Assert-PreviousArtifacts {
    foreach ($key in $protected.Keys) {
        if ((Get-FileHash -LiteralPath $key).Hash -cne $protected[$key]) {throw "Previous output modified: $key"}
    }
}
function Test-InvalidPackage([string]$Case,[hashtable]$Changes,[string]$Message) {
    $data=$profileText | ConvertFrom-Json -AsHashtable
    foreach ($key in $Changes.Keys) {$data[$key]=$Changes[$key]}
    $data | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $cfg
    try {
        Invoke-FlowCheck $Case @('publish','-Project',$project) $Message
        Assert-PreviousArtifacts
    } finally {[IO.File]::WriteAllText($cfg,$profileText)}
}
try {
    if ($windowModeBefore -cne 'interactive') { $env:AURORA_TEST_WINDOW_MODE = 'background' }
    Invoke-FlowCheck doctor @('doctor','-Sdk',$prefix)
    Invoke-FlowCheck 'missing-sdk' @('doctor','-Sdk',$work) 'Missing SDK'
    $new=@('new','-Project',$project,'-Sdk',$prefix,'-Template','desktop')
    Invoke-FlowCheck create $new
    Invoke-FlowCheck 'reject-nonempty' $new 'Refusing to overwrite'
    $broken="$work/incomplete"
    Copy-Item -LiteralPath $kit -Destination $broken -Recurse
    Rename-Item -LiteralPath "$broken/bin/designer_editor.exe" -NewName 'missing.exe'
    $scriptFile="$broken/aurora.ps1"
    Invoke-FlowCheck 'missing-tool' @('doctor','-Sdk',$prefix) 'Missing designer_editor'
    Rename-Item -LiteralPath "$broken/bin/missing.exe" -NewName 'designer_editor.exe'
    $meta=Get-Content "$broken/sdk-identity.json" -Raw | ConvertFrom-Json
    $meta.ui='wrong'
    $meta | ConvertTo-Json | Set-Content "$broken/sdk-identity.json"
    Invoke-FlowCheck 'wrong-batch' @('doctor','-Sdk',$prefix) 'SDK batch mismatch'
    $scriptFile="$kit/aurora.ps1"
    Invoke-FlowCheck 'build-debug' @('build','-Project',$project,'-Config','Debug')
    Invoke-FlowCheck 'run-debug' @('run','-Project',$project,'-Config','Debug','-SelfTest')
    $exercise="$work/design"
    & "$kit/bin/designer_editor.exe" --form $form --schema-dir "$project/out/Debug/schema" --exercise-settings $exercise
    if ($LASTEXITCODE) {throw "Designer $LASTEXITCODE"}
    Copy-Item -LiteralPath "$exercise/form.aurora.ui" -Destination $form -Force
    $sourceHash=(Get-FileHash -LiteralPath $form).Hash
    Invoke-FlowCheck 'run-nested' @('run','-Project',$project,'-SelfTest')
    # Same leaf, distinct parent directories. Packaging must not flatten these.
    $profileData=Get-Content -LiteralPath $cfg -Raw | ConvertFrom-Json
    foreach ($dir in 'dark','light') {
        [IO.Directory]::CreateDirectory("$build/resources/$dir") | Out-Null
        $dir | Set-Content -LiteralPath "$build/resources/$dir/icon.txt"
        $profileData.assets += "resources/$dir/icon.txt"
    }
    $profileText=$profileData | ConvertTo-Json
    [IO.File]::WriteAllText($cfg,$profileText)
    Invoke-FlowCheck publish @('publish','-Project',$project)
    $protected=@{}
    foreach ($file in Get-ChildItem -LiteralPath "$project/dist" -File -Recurse -Force) {$protected[$file.FullName]=(Get-FileHash -LiteralPath $file.FullName).Hash}
    $unpack="$work/解压验证"
    Expand-Archive -LiteralPath $zip -DestinationPath $unpack
    foreach ($dir in 'dark','light') {
        if ((Get-Content "$unpack/resources/$dir/icon.txt") -cne $dir) {throw 'Asset collision'}
    }
    if (Get-ChildItem $unpack -Recurse -Include *.cpp,*.preview,*.lib,*.ini,*.pdb) {throw 'Unexpected development or user file'}
    $foreign=[IO.Directory]::CreateDirectory("$work/other").FullName
    'bad form' | Set-Content "$foreign/form.aurora.ui"
    [IO.Directory]::CreateDirectory("$foreign/resources") | Out-Null
    'bad form' | Set-Content "$foreign/resources/form.aurora.ui"
    $env:AURORA_SETTINGS_DIR="$work/user"
    $app="$unpack/settings.exe"
    Push-Location -LiteralPath $foreign
    try {
        Assert-SettingsRun $app @('--inspect',"$work/before.png") 'heading=Device threshold \(%\) value=64 gauge=64'
        Assert-SettingsRun $app @('--save-test') 'value=85 gauge=85'
        Assert-SettingsRun $app @('--inspect',"$work/after.png") 'value=85 gauge=85'
        $ini="$work/user/settings.ini"
        $hash=(Get-FileHash $ini).Hash
        $lock=[IO.File]::Open($ini,'Open','Read','Read')
        try {Assert-SettingsRun $app @('--fail-save-test') 'draft preserved'} finally {$lock.Dispose()}
        if ((Get-FileHash $ini).Hash -cne $hash) {throw 'Old configuration was overwritten'}
        Assert-SettingsRun $app @('--inspect') 'value=85 gauge=85'
        $env:AURORA_SETTINGS_DIR="$work/user2"
        Assert-SettingsRun $app @('--inspect') 'value=64 gauge=64'
        $env:AURORA_SETTINGS_DIR="$work/user"
        'corrupt' | Set-Content $ini
        Assert-SettingsRun $app @('--inspect') 'Unreadable or invalid' 2
        $env:AURORA_SETTINGS_DIR="$work/user2"
        $ui="$unpack/resources/form.aurora.ui"
        if ((Get-FileHash $ui).Hash -cne $sourceHash) {throw 'Application mutated the form'}
        $content=[IO.File]::ReadAllText($ui)
        foreach ($pair in @(
            @('name=heading','name=editor','duplicate name'),
            @('textbox ','label ','wrong control type'),
            @('@{percent}','@{unknown}','missing value'),
            @('onClick=saveSettings','onClick=unknown','unknown command'),
            @('percent=${percent}','percent=125','\[0, 100\]'))) {
            [IO.File]::WriteAllText($ui,$content.Replace($pair[0],$pair[1]))
            Assert-SettingsRun $app @('--inspect') $pair[2] 2
        }
        [IO.File]::WriteAllText($ui,$content)
        Rename-Item $ui -NewName 'missing.ui'
        Assert-SettingsRun $app @('--inspect') 'cannot open UI resource' 2
        Rename-Item "$unpack/resources/missing.ui" -NewName 'form.aurora.ui'
    } finally {Pop-Location}
    Test-InvalidPackage 'missing-resource' @{assets=@('resources/gone.ui')} 'Missing application file'
    Test-InvalidPackage 'missing-dll' @{dlls=@('absent.dll')} 'Missing application file'
    Test-InvalidPackage 'duplicate' @{assets=@('resources/form.aurora.ui','resources/form.aurora.ui')} 'Duplicate output'
    Test-InvalidPackage 'escape' @{assets=@('../escape.txt')} 'Invalid asset path'
    Test-InvalidPackage 'stale-target' @{target='orphan'} 'Unknown or ambiguous CMake target'
    Test-InvalidPackage 'failed-smoke' @{smokeArgs=@('--fail-save-test')} 'self-test failed'
    $lock=[IO.File]::Open($zip,'Open','Read','Read')
    try {
        Invoke-FlowCheck 'locked-output' @('publish','-Project',$project) 'Restoring previous artifacts'
        Assert-PreviousArtifacts
    } finally {$lock.Dispose()}
    $schema="$build/schema/gauge.aurora.schema"
    $original=[IO.File]::ReadAllText($schema)
    [IO.File]::WriteAllText($schema,$original.Replace('0 100','9 0'))
    Invoke-FlowCheck 'bad-schema' @('publish','-Project',$project) 'invalid schema'
    Assert-PreviousArtifacts
    [IO.File]::WriteAllText($schema,$original)
    $source=[IO.File]::ReadAllText($form)
    [IO.File]::WriteAllText($form,$source.Replace('percent=${percent}','percent=125'))
    Invoke-FlowCheck 'bad-form' @('publish','-Project',$project) 'percent requires'
    Assert-PreviousArtifacts
    [IO.File]::WriteAllText($form,$source)
    Invoke-FlowCheck 'repair' @('publish','-Project',$project)
    if ((Get-FileHash -LiteralPath $form).Hash -cne $sourceHash) {throw 'Source changed'}
    $moved="$work/迁移后的工程"
    Copy-Item -Recurse -LiteralPath $project -Destination $moved
    Invoke-FlowCheck 'relocate' @('run','-Project',$moved,'-Sdk',$prefix,'-SelfTest')
    Write-Host "Desktop flow verified $work"
} finally {
    $env:AURORA_SETTINGS_DIR=$envBefore
    $env:AURORA_TEST_WINDOW_MODE=$windowModeBefore
}
