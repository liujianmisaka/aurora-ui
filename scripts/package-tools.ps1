# Keep all executable tools out of the library ZIP.
param([Parameter(Mandatory)][string]$BuildDir,[Parameter(Mandatory)][string]$OutputDir)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$v = & "$PSScriptRoot/release-version.ps1"
$stage = (New-Item -ItemType Directory -Path "$OutputDir/stage-$([guid]::NewGuid().ToString('N').Substring(0,8))").FullName
$kit = "$stage/aurora-tools-$v-win64"
New-Item -ItemType Directory "$kit/bin","$kit/cmake" | Out-Null
foreach ($exe in 'aurora_lsp','resource_compiler','designer_editor','designer_preview') {
    & "$PSScriptRoot/package-app-exe.ps1" -Target $exe -BuildDir $BuildDir -OutputDir $stage -SkipBuild -NoZip
    Copy-Item "$stage/$exe/*.exe","$stage/$exe/*.dll" -Destination "$kit/bin" -Force
}
Copy-Item "$root/cmake/msvc-toolchain.cmake" -Destination "$kit/cmake"
Copy-Item "$root/editors/vscode" -Destination $kit -Recurse
Copy-Item "$root/LICENSE","$root/templates/README.md" -Destination $kit
Copy-Item "$root/templates" -Destination $kit -Recurse
New-Item -ItemType Directory "$kit/scripts","$kit/tests" | Out-Null
Copy-Item "$PSScriptRoot/aurora.ps1" -Destination $kit
# Pair stripped SDK archives with the modules and libraries this tool build consumed.
$pair = [ordered]@{version=$v; commit=(git -C $root rev-parse HEAD)
    ui=(Get-FileHash "$BuildDir/lib/aurora_ui.lib").Hash
    core=(Get-FileHash "$BuildDir/lib/aurora_core.lib").Hash
    resources=(Get-FileHash "$root/src/resources.ixx").Hash}
$pair | ConvertTo-Json | Set-Content "$kit/sdk-identity.json" -Encoding utf8
foreach ($script in 'control-package','app-runtime','publish-app','install','uninstall','install-probe','install-state','aurora-pkg','check-release','release-artifacts','release-version') {
    Copy-Item "$PSScriptRoot/$script.ps1" -Destination "$kit/scripts"
}
Copy-Item "$root/tests/consumer_upgrade" -Destination "$kit/tests" -Recurse
New-Item -ItemType Directory "$kit/tests/fixtures" | Out-Null
Copy-Item -LiteralPath "$root/tests/fixtures/sdk-history.json" -Destination "$kit/tests/fixtures"
Set-Content -LiteralPath "$kit/version.txt" -Value $v -Encoding ascii
Compress-Archive -LiteralPath $kit -DestinationPath "$OutputDir/aurora-tools-$v-win64.zip" -Force
