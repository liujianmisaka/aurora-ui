# Rebuild immutable consumer snapshots in fresh directories against the actual SDKs.
param([string]$History = 'build/p25/history', [Parameter(Mandatory)][string]$Candidate,
      [string]$WorkRoot = 'build/p25')
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$historyDir = (Resolve-Path $History).Path
$matrix = Get-Content "$root/tests/fixtures/sdk-history.json" -Raw | ConvertFrom-Json -AsHashtable
$version = & "$PSScriptRoot/release-version.ps1"
$run = New-Item -ItemType Directory -Path (Join-Path $WorkRoot ("matrix-" + [guid]::NewGuid().ToString("N").Substring(0,8)))
$prefixes = @{}
foreach ($key in $matrix.Keys) {
    $ref = $matrix[$key]
    $zip = "$historyDir/$key/aurora-ui-$($ref.version)-win64.zip"
    if ((Get-FileHash $zip).Hash -cne $ref.sha256) {throw "changed history $key"}
    Expand-Archive -LiteralPath $zip -DestinationPath "$run/$key"
    $prefixes[$key] = "$run/$key/aurora-ui-$($ref.version)-win64"
}
Expand-Archive -LiteralPath $Candidate -DestinationPath "$run/current"
$prefixes.current = "$run/current/aurora-ui-$version-win64"
$toolchain = (Resolve-Path "$root/cmake/msvc-toolchain.cmake").Path
function Test-HistoricalProject([string]$SrcId, [string]$SdkId, [string]$Name, [string]$Mode = 'original') {
    $tag = "$SrcId-$SdkId-$Name-$Mode"
    $source = if ($SrcId -eq 'current') { "$root/tests/$Name" } else { "$historyDir/$SrcId/originals/tests/$Name" }
    $expected = if ($SdkId -eq 'current') { $version } else { $matrix[$SdkId].version }
    $prefix = $prefixes[$SdkId]
    $dir = New-Item -ItemType Directory -Path "$run/$tag"
    Copy-Item -LiteralPath $source -Destination "$dir/src" -Recurse
    $cmake = "$dir/src/CMakeLists.txt"
    if ($Mode -eq 'migrate') {
        $old = [IO.File]::ReadAllText($cmake)
        if (!$old.Contains('find_package(Aurora 0.7.0 CONFIG REQUIRED')) {throw "missing version request"}
        (Get-Item $cmake).IsReadOnly = $false
        [IO.File]::WriteAllText($cmake, $old.Replace('Aurora 0.7.0 CONFIG REQUIRED','Aurora 0.8.0 CONFIG REQUIRED'))
    }
    $config = @('-S', "$dir/src", '-B', "$dir/out", '-G', 'Ninja', "-DCMAKE_TOOLCHAIN_FILE=$toolchain",
        '-DCMAKE_BUILD_TYPE=Release', "-DAurora_DIR=$prefix/lib/cmake/Aurora", "-DCMAKE_PREFIX_PATH=$prefix",
        '-DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF','-DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=OFF',
        "-DEXPECTED_VERSION=$expected", "-DCMAKE_FIND_ROOT_PATH=$prefix", '-DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=ONLY')
    cmake @config *> "$dir/config.log"
    if ($Mode -eq 'reject') {
        if (!$LASTEXITCODE -or !(Select-String -LiteralPath "$dir/config.log" -SimpleMatch -Pattern '0.7.0') -or
            !(Select-String -LiteralPath "$dir/config.log" -SimpleMatch -Pattern "version: $version")) {throw "wrong rejection in $dir/config.log"}
        Write-Host "PASS $tag refused old request"
        return
    }
    if ($LASTEXITCODE) {throw "configure $dir/config.log"}
    $resolved = (Select-String -LiteralPath "$dir/out/CMakeCache.txt" -Pattern '^Aurora_DIR:[^=]+=(.*)$').Matches.Groups[1].Value
    if ([IO.Path]::GetFullPath($resolved) -ne [IO.Path]::GetFullPath("$prefix/lib/cmake/Aurora")) {throw "wrong SDK $resolved"}
    cmake --build "$dir/out" --parallel 6 *> "$dir/build.log"
    if ($LASTEXITCODE) {throw "build $dir/build.log"}
    Push-Location "$dir/out"
    try {
        $windowMode = if ($env:AURORA_TEST_WINDOW_MODE -ceq 'interactive') { 'interactive' } else { 'background' }
        cmake -E env "AURORA_TEST_WINDOW_MODE=$windowMode" "./$Name.exe"
        if ($LASTEXITCODE) {throw "$tag execution"}
        if ($Name -eq 'consumer_upgrade') {
            $product = & ./version_probe.exe
            if ($LASTEXITCODE -or $product -cne $expected -or !(Test-Path shot.png)) {throw "$tag version/screenshot"}
        }
    } finally {Pop-Location}
    Write-Host "PASS $tag $expected prefix=$resolved"
}
Test-HistoricalProject p18 p18 consumer_upgrade
Test-HistoricalProject p18 p19 consumer_upgrade
Test-HistoricalProject p19 p19 consumer_upgrade
Test-HistoricalProject p19 current consumer_upgrade reject
Test-HistoricalProject p19 current consumer_upgrade migrate
Test-HistoricalProject p19 current consumer_abi
Test-HistoricalProject p19 current consumer_extensions
Test-HistoricalProject p24 p24 consumer_extensions
Test-HistoricalProject p24 current consumer_extensions
Test-HistoricalProject p24 current consumer_abi
Test-HistoricalProject current current consumer_upgrade
Write-Host "Version matrix passed $run"
