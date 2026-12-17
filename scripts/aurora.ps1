#requires -Version 7.0
[CmdletBinding()]
param(
    [Parameter(Mandatory,Position=0)][ValidateSet('doctor','new','build','run','publish','pack','add-controls','remove-controls')][string]$Action,
    [string]$Project, [string]$Sdk, [ValidateSet('desktop','devices','controls','monitor','device-manager')][string]$Template='desktop',
    [ValidateSet('Debug','Release')][string]$Config='Release',
    [string]$Package, [switch]$SelfTest,[switch]$RememberSdk
)
$ErrorActionPreference='Stop'
if ([Console]::IsOutputRedirected) { [Console]::OutputEncoding = [Text.UTF8Encoding]::new($false) }
$kit = $PSScriptRoot
. "$kit/scripts/control-package.ps1"
. "$kit/scripts/app-runtime.ps1"
. "$kit/scripts/publish-app.ps1"

function Test-AuroraEnvironment {
    if (!$IsWindows -or ![Environment]::Is64BitProcess) {throw 'Use Windows x64 PowerShell 7.'}
    foreach ($cmd in 'cmake','ninja') {
        if (!(Get-Command $cmd -CommandType Application -ErrorAction SilentlyContinue)) {
            throw "Install $cmd and add it to PATH."
        }
        Write-Host "$cmd $((Get-Command $cmd).Source)"
    }
    $version = (& cmake --version)[0]
    if ($version -notmatch 'cmake version (\d+\.\d+\.\d+)' -or [version]$Matches[1] -lt [version]'4.2') {
        throw "CMake 4.2+ required. Found $version"
    }
    Write-Host $version
    $probe = & cmake -DCMAKE_GENERATOR=Ninja -P "$kit/cmake/msvc-toolchain.cmake" 2>&1 | Out-String
    if ($LASTEXITCODE -or $probe -notmatch 'MSVC (.+) \(SDK (.+)\)') {
        throw "Install MSVC x64 and the Windows SDK. $probe"
    }
    $msvc = $Matches[1]
    if (!(Test-Path -LiteralPath "$msvc/modules/std.ixx")) {throw "Install C++ standard library modules for $msvc"}
    Write-Host $probe.Trim()
    foreach ($tool in 'resource_compiler','designer_editor','designer_preview','aurora_lsp') {
        if (!(Test-Path -LiteralPath "$kit/bin/$tool.exe" -PathType Leaf)) {throw "Missing $tool. Re-extract the tools ZIP."}
    }
    foreach ($item in 'lib/cmake/Aurora/AuroraConfig.cmake','include/aurora/src/resources.ixx',
                       'lib/aurora_core.lib','lib/aurora_ui.lib','lib/aurora_models.lib') {
        if (!(Test-Path -LiteralPath "$Sdk/$item" -PathType Leaf)) {throw "Missing SDK file $item. Check -Sdk $Sdk"}
    }
    $v = (Get-Content -LiteralPath "$kit/version.txt" -Raw).Trim()
    Write-Host "Tools $v $kit   SDK $Sdk"
    if (!(Select-String -SimpleMatch -LiteralPath "$Sdk/lib/cmake/Aurora/AuroraConfig.cmake" -Pattern ('set(Aurora_VERSION "' + $v + '")'))) {
        throw "SDK version mismatch. Use tools and SDK from the same release."
    }
    if (Test-Path -LiteralPath "$kit/sdk-identity.json") {
        $pair = Get-Content -Raw -LiteralPath "$kit/sdk-identity.json" | ConvertFrom-Json
        foreach ($part in 'core','ui','resources') {
            $file = if ($part -eq 'resources') {'include/aurora/src/resources.ixx'} else {"lib/aurora_$part.lib"}
            if ((Get-FileHash -LiteralPath "$Sdk/$file").Hash -cne $pair.$part) {
                throw "SDK batch mismatch ($file). Use the SDK paired with tools $($pair.commit)."
            }
        }
        Write-Host "Component hashes verified for $($pair.commit)"
    } else {Write-Warning 'SDK batch not verified. Check the original release manifest.'}
    Write-Host 'Build ready'
    if ($Action -in 'doctor','publish') {
        try {
            $dump = Find-Dumpbin
            $runtime = Find-VCRuntimeDir
            Write-Host "Publish ready   dumpbin $dump   CRT $runtime"
        } catch {
            if ($Action -eq 'publish') {throw}
            Write-Warning "Publish unavailable. Install the x64 MSVC tools and redist. $_"
        }
    }
}

if ($Action -ne 'doctor') {
    if (!$Project) {throw 'Specify -Project <directory>'}
    $Project = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Project)
    $local = "$Project/.aurora.local.json"
    if (!$Sdk -and (Test-Path -LiteralPath $local -PathType Leaf)) {
        $Sdk = (Get-Content -LiteralPath $local -Raw | ConvertFrom-Json).sdk
    }
}
if (!$Sdk) {throw 'Specify -Sdk <unpacked SDK directory>'}
$Sdk = (Resolve-Path -LiteralPath $Sdk).Path
Test-AuroraEnvironment
if ($Action -eq 'doctor') {return}
if ($Action -eq 'new') {
    if ((Test-Path -LiteralPath $Project) -and
        (!(Test-Path -LiteralPath $Project -PathType Container) -or (Get-ChildItem -Force -LiteralPath $Project))) {
        throw "Refusing to overwrite $Project. Choose an empty directory."
    }
    [IO.Directory]::CreateDirectory($Project) | Out-Null
    $source = if ($Template -eq "desktop") { "settings" } elseif ($Template -eq "device-manager") { "device_manager" } else { $Template }
    Get-ChildItem -Force -LiteralPath "$kit/templates/$source" | Copy-Item -Recurse -Destination $Project
    if ($Template -ne 'controls') {
        Copy-Item -Recurse -LiteralPath "$kit/templates/controls","$kit/templates/support" -Destination $Project
    }
    @{sdk=$Sdk} | ConvertTo-Json | Set-Content -LiteralPath $local -Encoding utf8
    [IO.Directory]::CreateDirectory("$Project/.vscode") | Out-Null
    @{'aurora.toolsDirectory'="$kit/bin"} |
        ConvertTo-Json | Set-Content -LiteralPath "$Project/.vscode/settings.json"
    "out/","dist/",".vscode/",".aurora.local.json" | Set-Content -LiteralPath "$Project/.gitignore"
    Write-Host "Created $Template project $Project. Build $Config once before opening the designer."
    return
}
if ($Action -in 'add-controls','remove-controls') {
    if (!$Package -or !(Test-Path -LiteralPath "$Project/aurora-app.json")) {throw 'Specify -Package and an application project'}
    Set-ControlPackage $Project $Package ($Action -eq 'remove-controls')
    return
}
if ($Action -eq 'pack' -and !(Test-Path -LiteralPath "$Project/controls.json")) {throw 'Expected controls project'}
if ($Action -eq 'publish' -and $Config -ne 'Release') {throw 'Publish requires Release.'}
$app = Get-Content -LiteralPath "$Project/aurora-app.json" -Raw | ConvertFrom-Json
if ($app.target -notmatch '^[a-zA-Z][a-zA-Z0-9_-]*$') {throw 'Invalid application target.'}
$target = $app.target
$build = "$Project/out/$Config"
$package = "$Sdk/lib/cmake/Aurora"
$cmakeConfig = if ($Config -eq 'Debug') {'RelWithDebInfo'} else {'Release'}
$opts = @('-S',$Project,'-B',$build,'-G','Ninja',"-DCMAKE_BUILD_TYPE=$cmakeConfig",
    "-DCMAKE_TOOLCHAIN_FILE=$kit/cmake/msvc-toolchain.cmake","-DAurora_DIR=$package",
    "-DAURORA_RESOURCE_COMPILER=$kit/bin/resource_compiler.exe",'-DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF',
    '-DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=OFF')
if ($Config -eq 'Debug') {
    # The distributed libraries use the release CRT. Keep debug symbols and disable optimization.
    Write-Host 'Debug application: /Zi /Od with the Release SDK CRT (/MD).'
    $opts += '-DCMAKE_CXX_FLAGS_RELWITHDEBINFO=/Zi /Od /Ob0'
}
$identity = "$Project|$Sdk|$kit|$((Get-FileHash "$Sdk/lib/aurora_ui.lib").Hash)"
$attached=@{}
$lock="$Project/.aurora/controls.lock.json"
if (Test-Path -LiteralPath $lock) {
    $active=Get-Content -LiteralPath $lock -Raw | ConvertFrom-Json -AsHashtable
    $identity+="|$((Get-FileHash $lock).Hash)"
    foreach ($name in $active.Keys) {
        $record=$active[$name]
        if ($record.folder -cnotmatch '^[a-f0-9]{32}$') {throw 'Invalid controls lock'}
        $path="$Project/.aurora/$($record.folder)"
        if ($record.manifest -cne (Get-FileHash "$path/manifest.json").Hash) {throw 'Modified control manifest'}
        $definition=Test-ControlInstall $path
        if ($definition.name -cne $name) {throw 'Wrong control package'}
        $attached[$path]=$definition
        $opts+="-D${name}_DIR=$path/cmake"
    }
}
if (Test-Path -LiteralPath "$build/CMakeCache.txt") {
    if (!(Test-Path -LiteralPath "$build/aurora-build.txt")) {throw "Unexpected build directory $build. Move it aside first."}
    if ((Get-Content -LiteralPath "$build/aurora-build.txt" -Raw).Trim() -cne $identity) { $opts += '--fresh' }
}
# Request the current build graph so an orphaned EXE cannot pass for a live target.
$query = [IO.Directory]::CreateDirectory("$build/.cmake/api/v1/query/client-aurora")
[IO.File]::WriteAllText("$($query.FullName)/codemodel-v2",'')
& cmake @opts
if ($LASTEXITCODE) {throw "Configure failed for $Project"}
$selected = (Select-String -LiteralPath "$build/CMakeCache.txt" -Pattern '^Aurora_DIR:[^=]+=(.+)$').Matches.Groups[1].Value
if ([IO.Path]::GetFullPath($selected) -ne [IO.Path]::GetFullPath($package)) {throw "Unexpected Aurora_DIR $selected"}
$reply="$build/.cmake/api/v1/reply"
$index=@(Get-ChildItem -LiteralPath $reply -Filter 'index-*.json' -File)
if ($index.Count -ne 1) {throw 'Ambiguous CMake reply. Use an empty build directory.'}
$answer=Get-Content -LiteralPath $index[0].FullName -Raw | ConvertFrom-Json
$modelFile=$answer.reply.'client-aurora'.'codemodel-v2'.jsonFile
$model=Get-Content -LiteralPath "$reply/$modelFile" -Raw | ConvertFrom-Json
$item=@($model.configurations.targets | Where-Object name -CEQ $target)
if ($item.Count -ne 1) {throw "Unknown or ambiguous CMake target $target"}
$graph=Get-Content -LiteralPath "$reply/$($item[0].jsonFile)" -Raw | ConvertFrom-Json
if ($graph.type -cne 'EXECUTABLE' -or $graph.artifacts[0].path -cne "$target.exe") {
    throw "Expected an executable target at the build root: $target.exe"
}
$identity | Set-Content -LiteralPath "$build/aurora-build.txt"
& cmake --build $build --parallel 6
if ($LASTEXITCODE) {throw "Build or form validation failed for $target"}
if ($app.resourceIndex) {
    if ($app.resourceIndex -cne 'aurora.resources') {throw 'Invalid resource index'}
    $index=Get-AuroraStageFile $build 'resources/aurora.resources'
    if ((Get-FileHash -LiteralPath $index).Hash -cne (Get-FileHash -LiteralPath "$Project/aurora.resources").Hash) {
        throw 'Resource list changed during build. Retry.'
    }
    $app.assets += @('resources/aurora.resources')
    foreach ($rel in [IO.File]::ReadAllLines($index)) {
        if (!$rel -or $rel.StartsWith('#')) {continue}
        $src=Get-AuroraStageFile $Project $rel
        $key='resources/'+[IO.Path]::GetFileName($rel)
        $staged=Get-AuroraStageFile $build $key
        if ($key -in $app.assets -or (Get-FileHash -LiteralPath $src).Hash -cne (Get-FileHash -LiteralPath $staged).Hash) {
            throw "Duplicate output or stale resource $rel"
        }
        $app.assets += @($key)
    }
}
foreach ($path in $attached.Keys) {
    foreach ($type in $attached[$path].types) {
        $rel="schema/$type.aurora.schema"
        if (!(Test-Path -LiteralPath "$build/$rel") -or
            (Get-FileHash -LiteralPath "$path/$rel").Hash -cne (Get-FileHash -LiteralPath "$build/$rel").Hash) {
            throw "Runtime and installed control metadata differ for $type"
        }
    }
    foreach ($resource in $attached[$path].resources) {
        $rel="resources/$([IO.Path]::GetFileName($resource))"
        if (!(Test-Path -LiteralPath "$build/$rel") -or
            (Get-FileHash -LiteralPath "$path/$resource").Hash -cne (Get-FileHash -LiteralPath "$build/$rel").Hash) {
            throw "Missing or stale control resource $resource"
        }
        if ($rel -notin $app.assets) {$app.assets+=@($rel)}
    }
}
# An explicit SDK override becomes the default only after a successful build.
if ($RememberSdk) {
    $state=if (Test-Path -LiteralPath $local) {Get-Content -LiteralPath $local -Raw | ConvertFrom-Json -AsHashtable} else {@{}}
    if ($state.sdk -cne $Sdk) {
        $state.sdk=$Sdk
        $temp="$local.$([guid]::NewGuid().ToString('N')).tmp"
        [IO.File]::WriteAllText($temp,($state | ConvertTo-Json -Depth 64))
        [IO.File]::Move($temp,$local,$true)
    }
}
# Do not replace user-managed workspace settings. Follow the last successful build.
$settings="$Project/.vscode/settings.json"
if (Test-Path -LiteralPath $settings) {
    try {
        $pref=Get-Content -LiteralPath $settings -Raw | ConvertFrom-Json -AsHashtable
        if ($pref.ContainsKey('aurora.toolsDirectory') -and
            (!$pref['aurora.schemaDirectory'] -or $pref['aurora.schemaDirectory'] -match '^out/(Debug|Release)/schema$')) {
            $pref['aurora.toolsDirectory']="$kit/bin"
            if (Get-ChildItem -LiteralPath "$build/schema" -Filter '*.aurora.schema' -File -ErrorAction SilentlyContinue) {
                $pref['aurora.schemaDirectory']="out/$Config/schema"
            } else {$pref.Remove('aurora.schemaDirectory')}
            $pref | ConvertTo-Json -Depth 64 | Set-Content -LiteralPath $settings
        }
    } catch {Write-Warning "Check $settings manually: $_"}
}
if ($Action -eq 'pack') {New-ControlArchive $Project $build; return}
$exe = "$build/$target.exe"
if (!(Test-Path -LiteralPath $exe -PathType Leaf)) {throw "Expected target output at $exe"}
if ($Action -eq 'run') {
    if ($SelfTest) { $smoke = @($app.smokeArgs); & $exe @smoke } else { & $exe }
    if ($LASTEXITCODE) {throw "Application exited with $LASTEXITCODE"}
}
if ($Action -eq 'publish') {Publish-AuroraApplication $app $build "$Project/dist"}
