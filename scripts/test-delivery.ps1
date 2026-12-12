# Verify the installed tools without importing any code from the checkout.
param([Parameter(Mandatory)][string]$Batch,[Parameter(Mandatory)][string]$ExpectedCommit,
      [string]$LegacyZip,[string]$WorkRoot='build')
$ErrorActionPreference = 'Stop'
$work = (New-Item -ItemType Directory -Path "$WorkRoot/kit-$([guid]::NewGuid().ToString('N').Substring(0,8))").FullName
$batchDir = (Resolve-Path -LiteralPath $Batch).Path
if ($LegacyZip) {$LegacyZip=(Resolve-Path -LiteralPath $LegacyZip).Path}
$manifest = "$batchDir/release-manifest.json"
$info = Get-Content -LiteralPath $manifest -Raw | ConvertFrom-Json
$v = $info.version
if ($info.commit -cne $ExpectedCommit -or $v -cnotmatch '^\d+\.\d+\.\d+$') {throw 'wrong batch'}
$package = "aurora-tools-$v-win64"
$tool = @($info.artifacts | Where-Object name -CEQ "$package.zip")
if ($tool.Count -ne 1 -or $tool[0].sha256 -cne (Get-FileHash "$batchDir/$package.zip").Hash) {throw 'unverified tools'}
Expand-Archive -LiteralPath "$batchDir/$package.zip" -DestinationPath $work
$kit = "$work/$package"
Write-Host "Standalone tools $kit"
Push-Location -LiteralPath $kit
try {
    if ((Test-Path ./src) -or (Test-Path ./CMakeLists.txt)) {throw 'checkout contamination'}
    & ./scripts/check-release.ps1 -Manifest $manifest -PackageDir $batchDir -ExpectedCommit $ExpectedCommit -ExpectedKind release
    if ($LegacyZip) {
        $prior = Get-Item -LiteralPath $LegacyZip
        Expand-Archive -LiteralPath $prior.FullName -DestinationPath "$work/old"
        $legacy = "$work/old/$($prior.BaseName)"
        @{package=$prior.Name;prefix=$legacy} | ConvertTo-Json | Set-Content "$legacy/install-manifest.json"
        $record = & ./scripts/aurora-pkg.ps1 list $legacy -LegacyZip $LegacyZip | ConvertFrom-Json
        if ($record.sha256 -cne (Get-FileHash -LiteralPath $LegacyZip).Hash) {throw 'legacy identity'}
        Write-Host "Verified legacy SDK $($record.version) $($record.commit)"
    }
    $sdk = "aurora-ui-$v-win64"
    Expand-Archive -LiteralPath "$batchDir/$sdk.zip" -DestinationPath "$work/中文 SDK"
    $prefix = "$work/中文 SDK/$sdk"
    foreach ($example in 'minimal','monitor','settings') {
        $build = "$kit/out/$example"
        cmake -S "templates/$example" -B $build -G Ninja "-DCMAKE_TOOLCHAIN_FILE=$kit/cmake/msvc-toolchain.cmake" `
            "-DCMAKE_PREFIX_PATH=$prefix" -DCMAKE_BUILD_TYPE=Release -DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF `
            -DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=OFF *> "$work/$example-config.log"
        if ($LASTEXITCODE) {throw "$example configure"}
        $found = (Select-String -LiteralPath "$build/CMakeCache.txt" -Pattern '^Aurora_DIR:[^=]+=(.*)$').Matches.Groups[1].Value
        if ([IO.Path]::GetFullPath($found) -ne [IO.Path]::GetFullPath("$prefix/lib/cmake/Aurora")) {throw "$found unexpected"}
        cmake --build $build --parallel 6 *> "$work/$example-build.log"
        if ($LASTEXITCODE) {throw "$example build"}
        $app = if ($example -eq 'minimal') {'hello'} else {$example}
        Push-Location -LiteralPath $build
        try {
            & "./$app.exe" --self-test
            if ($LASTEXITCODE) {throw "$app self-test"}
        } finally {Pop-Location}
        Write-Host "PASS $example $found"
    }
    foreach ($example in 'monitor','settings') {
        $file = "templates/$example/form.aurora.ui"
        $extra = @('--schema-dir','out/monitor/schema')
        & ./bin/resource_compiler.exe --validate $file @extra
        if ($LASTEXITCODE) {throw 'validation'}
        & ./bin/resource_compiler.exe $file "out/$example/form.auroraui" @extra
        if ($LASTEXITCODE) {throw 'compile'}
        & ./bin/designer_editor.exe --form $file --check @extra
        if ($LASTEXITCODE) {throw 'editor'}
        & ./bin/designer_preview.exe --form $file --screenshot "out/$example/check.png" @extra
        if ($LASTEXITCODE) {throw 'preview'}
    }
} finally {Pop-Location}
Write-Host "Standalone delivery verified $work"
