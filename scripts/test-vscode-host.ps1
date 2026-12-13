# Isolated extension development host. Does not install or update any extensions.
param([Parameter(Mandatory)][string]$Bin,[Parameter(Mandatory)][string]$Schema,
    [string]$Extension = 'editors/vscode',[string]$Templates = 'templates',
    [string]$Code = "$env:LOCALAPPDATA/Programs/Microsoft VS Code/Code.exe")
$ErrorActionPreference = 'Stop'
$dir = (New-Item -ItemType Directory -Path "$PSScriptRoot/../build/host-$([guid]::NewGuid().ToString('N').Substring(0,8))").FullName
$work = "$dir/work"
New-Item -ItemType Directory "$work/.vscode","$work/control metadata","$dir/user/User","$dir/extensions" | Out-Null
@{'aurora.toolsDirectory'=(Resolve-Path $Bin).Path;'aurora.schemaDirectory'='control metadata'} |
    ConvertTo-Json | Set-Content "$work/.vscode/settings.json"
@{'telemetry.telemetryLevel'='off';'update.mode'='none';'extensions.autoCheckUpdates'=$false;
    'extensions.autoUpdate'=$false;'workbench.startupEditor'='none';'git.enabled'=$false} |
    ConvertTo-Json | Set-Content "$dir/user/User/settings.json"
Copy-Item -LiteralPath $Schema -Destination "$work/control metadata/gauge.aurora.schema"
foreach ($name in 'monitor','settings') {
    Copy-Item "$Templates/$name/form.aurora.ui" "$work/$name.aurora.ui"
    Copy-Item "$Templates/$name/form.aurora.ui.preview" "$work/$name.aurora.ui.preview"
}
$dev = (Resolve-Path $Extension).Path
$test = (Resolve-Path "$PSScriptRoot/../tests/vscode/run.js").Path
Write-Host "Extension host $dir"
$parameters = @('--new-window','--disable-extensions','--disable-telemetry','--disable-workspace-trust',
    '--disable-updates','--skip-welcome','--skip-release-notes','--disable-gpu','--disable-background-networking',
    "--user-data-dir=`"$dir/user`"","--extensions-dir=`"$dir/extensions`"","--extensionDevelopmentPath=`"$dev`"",
    "--extensionTestsPath=`"$test`"","`"$work`"")
$application = (Resolve-Path -LiteralPath $Code).Path
$hostProcess = Start-Process -FilePath $application -ArgumentList $parameters -WindowStyle Hidden -PassThru `
    -RedirectStandardOutput "$dir/out.log" -RedirectStandardError "$dir/err.log"
if (!$hostProcess.WaitForExit(120000)) {throw "Extension host timeout $dir"}
Write-Host "Test exit $($hostProcess.ExitCode)"
if ($hostProcess.ExitCode) {Get-Content "$dir/out.log","$dir/err.log" -Tail 6}
if (Test-Path "$work/host.log") {Get-Content "$work/host.log"}
if ($hostProcess.ExitCode -or !(Test-Path "$work/host.log") -or
    !(Select-String -LiteralPath "$work/host.log" -Pattern '^HOST VERIFIED$')) {throw "Extension host failed $dir"}
