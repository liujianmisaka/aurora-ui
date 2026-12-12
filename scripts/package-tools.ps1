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
Copy-Item "$root/LICENSE" -Destination $kit
Compress-Archive -LiteralPath $kit -DestinationPath "$OutputDir/aurora-tools-$v-win64.zip" -Force
