# Configure independently for every stage. Both probes must run from the new build tree.
function Test-AuroraPrefix($Prefix,$Version,$Work) {
    $root = Split-Path $PSScriptRoot -Parent
    Copy-Item -LiteralPath "$root/tests/consumer_upgrade" -Destination "$Work/src" -Recurse
    $project = "$Work/src/CMakeLists.txt"
    $source = [IO.File]::ReadAllText($project)
    $request = "find_package(Aurora $Version EXACT CONFIG REQUIRED COMPONENTS aurora aurora_abi)`n"
    $source = $source.Substring(0,$source.IndexOf('find_package(')) + $request + $source.Substring($source.IndexOf('add_executable('))
    [IO.File]::WriteAllText($project,$source)
    cmake -S "$Work/src" -B "$Work/out" -G Ninja "-DCMAKE_TOOLCHAIN_FILE=$root/cmake/msvc-toolchain.cmake" `
        -DCMAKE_BUILD_TYPE=Release "-DAurora_DIR=$Prefix/lib/cmake/Aurora" "-DCMAKE_FIND_ROOT_PATH=$Prefix" `
        -DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=ONLY -DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF *> "$Work/config.log"
    if ($LASTEXITCODE) {throw "CMake probe failed $Work/config.log"}
    cmake --build "$Work/out" --parallel 6 *> "$Work/build.log"
    if ($LASTEXITCODE) {throw "Build probe failed $Work/build.log"}
    Invoke-AuroraProbe "$Work/out" $Version
}
function Invoke-AuroraProbe($Dir,$Version) {
    Push-Location -LiteralPath $Dir
    try {
        $actual = & ./version_probe.exe
        if ($LASTEXITCODE -or $actual -cne $Version) {throw "version probe $Version got $actual"}
        if (Test-Path shot.png) {Remove-Item -LiteralPath "$Dir/shot.png"}
        $mode = if ($env:AURORA_TEST_WINDOW_MODE -ceq 'interactive') { 'interactive' } else { 'background' }
        cmake -E env "AURORA_TEST_WINDOW_MODE=$mode" ./consumer_upgrade.exe
        if ($LASTEXITCODE -or !(Test-Path shot.png) -or (Get-Item shot.png).Length -lt 100) {throw 'window probe failed'}
        Write-Host "Verified $Version screenshot $((Get-FileHash shot.png).Hash)"
    } finally {Pop-Location}
}
