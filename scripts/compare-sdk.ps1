# Recompile the identical workload in two independent prefixes.
param([Parameter(Mandatory)][string]$Baseline,[Parameter(Mandatory)][string]$Candidate,
    [string]$WorkRoot='build',[ValidateRange(2,60)][int]$Rounds=6)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$work = (New-Item -ItemType Directory (Join-Path $WorkRoot ("perf-"+[guid]::NewGuid().ToString('N').Substring(0,8)))).FullName
Write-Host "Performance root $work"
$archives = [ordered]@{baseline=$Baseline;candidate=$Candidate}
$history = Get-Content "$root/tests/fixtures/sdk-history.json" -Raw | ConvertFrom-Json
if ((Get-FileHash $Baseline).Hash -cne $history.p24.sha256) {throw 'expected the frozen P24 SDK'}
foreach ($key in $archives.Keys) {
    $file = Get-Item -LiteralPath $archives[$key]
    Write-Host "$key $($file.Name) $((Get-FileHash $file.FullName).Hash)"
    Expand-Archive -LiteralPath $file.FullName -DestinationPath "$work/$key"
    $prefix = "$work/$key/$($file.BaseName)"
    cmake -S "$root/benchmarks/compare/sdk" -B "$work/$key/out" -G Ninja "-DAurora_DIR=$prefix/lib/cmake/Aurora" `
        "-DCMAKE_TOOLCHAIN_FILE=$root/cmake/msvc-toolchain.cmake" -DCMAKE_BUILD_TYPE=Release *> "$work/$key/config.log"
    if ($LASTEXITCODE) {throw "configure $key"}
    cmake --build "$work/$key/out" --parallel 6 *> "$work/$key/build.log"
    if ($LASTEXITCODE) {throw "build $key"}
}
$data = @()
foreach ($round in 1..$Rounds) {
    foreach ($scene in 'jump','sequential','repeated','updates') {
        $order = if ($round % 2) {'baseline','candidate'} else {'candidate','baseline'}
        foreach ($key in $order) {
            $result = & "$work/$key/out/scroll.exe" $scene | ConvertFrom-Json
            $expected = if ($scene -eq 'jump') {6384099} else {10167}
            if ($LASTEXITCODE -or $result.checksum -ne $expected) {throw "selection $scene $key"}
            $data += [pscustomobject]@{round=$round;scene=$scene;sdk=$key;scroll_p50_ms=$result.scroll_p50_ms
                scroll_p95_ms=$result.scroll_p95_ms;press_p50_ms=$result.press_p50_ms;press_p95_ms=$result.press_p95_ms
                private_bytes=$result.private_bytes;checksum=$result.checksum}
            Write-Host "$round $scene $key $($result.scroll_p50_ms) $($result.scroll_p95_ms) $($result.private_bytes)"
        }
    }
    $data | Export-Csv "$work/results.csv" -NoTypeInformation
}
foreach ($scene in 'jump','sequential','repeated','updates') {
    foreach ($field in 'scroll_p50_ms','scroll_p95_ms','private_bytes') {
        $medians = foreach ($key in $archives.Keys) {
            $x = @($data | Where-Object {$_.scene -eq $scene -and $_.sdk -eq $key} | ForEach-Object {$_.$field} | Sort-Object)
            ($x[[Math]::Floor(($Rounds-1)/2)] + $x[[Math]::Floor($Rounds/2)])/2
        }
        $ratio = [math]::Round(($medians[1]/$medians[0]-1)*100,2)
        Write-Host "Median $scene $field $medians change=$ratio%"
        if ($ratio -gt 10) {Write-Warning "Repeat and investigate $scene $field"}
    }
}
