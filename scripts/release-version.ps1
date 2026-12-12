# Keep the CMake project declaration as the single source of release versions.
$ErrorActionPreference = "Stop"
# The SDK tools archive contains a build-time snapshot instead of the source tree.
if (!(Test-Path -LiteralPath "$PSScriptRoot/../CMakeLists.txt")) {
    $version = (Get-Content -LiteralPath "$PSScriptRoot/../version.txt" -Raw).Trim()
    if ($version -cnotmatch '^\d+\.\d+\.\d+$') {throw 'invalid tools version'}
    return $version
}
$cmake = Get-Content "$PSScriptRoot/../CMakeLists.txt" -Raw
if ($cmake -notmatch 'project\(\s*AuroraUI\s+VERSION\s+(\d+\.\d+\.\d+)') {
    throw "missing AuroraUI project version"
}
$version = $Matches[1]
if ($cmake -notmatch 'set\(AURORA_VERSION_SUFFIX\s+"([^"]*)"\)') { throw "missing release suffix" }
return $version + $Matches[1]
