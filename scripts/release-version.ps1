# Keep the CMake project declaration as the single source of release versions.
$ErrorActionPreference = "Stop"
$cmake = Get-Content "$PSScriptRoot/../CMakeLists.txt" -Raw
if ($cmake -notmatch 'project\(\s*AuroraUI\s+VERSION\s+(\d+\.\d+\.\d+)') {
    throw "missing AuroraUI project version"
}
$version = $Matches[1]
if ($cmake -notmatch 'set\(AURORA_VERSION_SUFFIX\s+"([^"]*)"\)') { throw "missing release suffix" }
return $version + $Matches[1]
