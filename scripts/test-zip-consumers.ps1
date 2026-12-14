# Uses the archives, toolchain, consumer sources and templates. No source checkout is required.
param(
    [Parameter(Mandatory)][string]$ZipPath,
    [Parameter(Mandatory)][string]$Version,
    [ValidateSet("ON","OFF","AUTO")][string]$WebView = "AUTO",
    [string]$WorkRoot = (Join-Path $PWD "build")
)
$ErrorActionPreference = "Stop"
$zip = Get-Item -LiteralPath $ZipPath
if ($zip.Name -cne "aurora-ui-$Version-win64.zip") { throw "unexpected ZIP version: $($zip.Name)" }
$source = Split-Path -Parent $PSScriptRoot
$work = Join-Path $WorkRoot ("zip-" + [guid]::NewGuid().ToString('N').Substring(0,8))
New-Item -ItemType Directory -Path $work | Out-Null
$work = (Resolve-Path $work).Path
Write-Host "Fresh consumer root: $work"
Expand-Archive -LiteralPath $zip.FullName -DestinationPath "$work/独立 SDK"
$prefix = "$work/独立 SDK/$($zip.BaseName)"
$config = "$prefix/lib/cmake/Aurora"
if (!(Test-Path "$config/AuroraConfig.cmake")) { throw "missing package config" }
foreach ($file in Get-ChildItem -LiteralPath $config -File -Recurse -Filter "*.cmake") {
    $text = [IO.File]::ReadAllText($file.FullName)
    if ($text -match '(?i)[a-z]:[\\/]|\.nuget[\\/]|[/\\]CMakeFiles[/\\]|WebView2Loader\.dll\.lib') {
        throw "non-relocatable import in $($file.Name): $($Matches[0])"
    }
}
$enabled = (Get-Content -Raw "$config/AuroraConfig.cmake") -match 'set\(Aurora_WEBVIEW2_ENABLED ON\)'
if ($WebView -ne "AUTO" -and $enabled -ne ($WebView -eq "ON")) { throw "wrong SDK variant" }
if ($enabled -ne (Test-Path "$prefix/bin/WebView2Loader.dll")) { throw "loader layout mismatch" }
Write-Host "Export scan passed, WebView2 SDK enabled: $enabled"
$toolchain = "$work/msvc-toolchain.cmake"
Copy-Item -LiteralPath "$source/cmake/msvc-toolchain.cmake" -Destination $toolchain
# Use an empty NuGet location without changing any user settings.
$vars = @("AURORA_TEST_WINDOW_MODE","USERPROFILE","NUGET_PACKAGES","WEBVIEW2_BROWSER_EXECUTABLE_FOLDER","WEBVIEW2_USER_DATA_FOLDER")
$saved = @{}
foreach ($name in $vars) { $saved[$name] = [Environment]::GetEnvironmentVariable($name) }
try {
    if ($env:AURORA_TEST_WINDOW_MODE -cne 'interactive') { $env:AURORA_TEST_WINDOW_MODE = 'background' }
    $env:USERPROFILE = "$work/profile"
    $env:NUGET_PACKAGES = "$work/profile/.nuget/packages"
    New-Item -ItemType Directory -Path $env:NUGET_PACKAGES | Out-Null
    $env:WEBVIEW2_USER_DATA_FOLDER = "$work/profile/browser"
    Copy-Item -LiteralPath "$source/templates/support" -Destination "$work/support" -Recurse
    Copy-Item -LiteralPath "$source/templates/controls" -Destination "$work/controls" -Recurse
    foreach ($name in @("monitor","settings","consumer_webview","consumer_upgrade","consumer_minimal","consumer_components",
                         "consumer_models","consumer_extensions","consumer_abi")) {
        $src = "$work/$name"
        $example = $name -in 'monitor','settings'
        $parent = if ($example) {'templates'} else {'tests'}
        Copy-Item -Recurse -LiteralPath "$source/$parent/$name" -Destination $src
        $build = "$src/out"
        $argsList = @("-S", $src, "-B", $build, "-G", "Ninja", "-DCMAKE_TOOLCHAIN_FILE=$toolchain",
            "-DCMAKE_BUILD_TYPE=Release", "-DAurora_DIR=$config", "-DCMAKE_PREFIX_PATH=$prefix",
            "-DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF", "-DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=OFF")
        if ($name -eq "consumer_upgrade") { $argsList += "-DEXPECTED_VERSION=$Version" }
        cmake @argsList
        if ($LASTEXITCODE) { throw "$name configure failed" }
        $loaded = (Select-String -LiteralPath "$build/CMakeCache.txt" -Pattern '^Aurora_DIR:[^=]+=(.*)$').Matches.Groups[1].Value
        if ([IO.Path]::GetFullPath($loaded) -ne [IO.Path]::GetFullPath($config)) {throw "unexpected prefix $loaded"}
        Write-Host "$name Aurora_DIR=$loaded"
        cmake --build $build --parallel 6
        if ($LASTEXITCODE) { throw "$name build failed" }
        $exe = "$build/$name.exe"
        if ($name -eq "consumer_webview") {
            $env:WEBVIEW2_BROWSER_EXECUTABLE_FOLDER = "$work/absent-runtime"
            & $exe "unavailable"
            if ($LASTEXITCODE) { throw "WebView2 unavailable case failed" }
            $env:WEBVIEW2_BROWSER_EXECUTABLE_FOLDER = $null
            if ($enabled) {
                & $exe "ready"
                if ($LASTEXITCODE) { throw "WebView2 controller smoke failed" }
            }
        } else {
            Push-Location $build
            try {
                if ($example) { & $exe --self-test } else { & $exe }
                if ($LASTEXITCODE) { throw "$name execution failed" }
                if ($name -eq "consumer_upgrade" -and !(Test-Path "shot.png")) { throw "missing screenshot" }
            } finally { Pop-Location }
        }
        if ($name -eq "consumer_upgrade") {
            $abi = & "$build/version_probe.exe"
            if ($LASTEXITCODE -or $abi -cne $Version) { throw "C ABI version mismatch ($abi)" }
            Write-Host "SameMinorVersion, visible docs window, C ABI v2 product $abi ok"
        }
        if ($example) {
            $schema = (Get-FileHash "$build/schema/gauge.aurora.schema").Hash
            if ($name -eq 'monitor') {$firstSchema = $schema}
            if ($firstSchema -cne $schema) {throw "schema divergence"}
        }
        Write-Host "$name ok"
    }
} finally {
    foreach ($name in $vars) {
        if ($null -eq $saved[$name]) { Remove-Item -LiteralPath "Env:$name" -ErrorAction SilentlyContinue }
        else { [Environment]::SetEnvironmentVariable($name, $saved[$name]) }
    }
}
Write-Host "ZIP consumers passed: $($zip.Name) sha256=$((Get-FileHash $zip.FullName).Hash)"
