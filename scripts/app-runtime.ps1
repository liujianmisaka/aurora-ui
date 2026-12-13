function Find-Dumpbin {
    $known = Get-ChildItem "C:\Program Files\Microsoft Visual Studio\*\*\VC\Tools\MSVC\*\bin\Hostx64\x64\dumpbin.exe" -File -ErrorAction SilentlyContinue |
        Sort-Object { [version]$_.VersionInfo.FileVersionRaw } -Descending |
        Select-Object -First 1 -ExpandProperty FullName
    if ($known) { return $known }
    $cmd = Get-Command dumpbin.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    throw "dumpbin.exe not found; install Visual Studio C++ tools"
}

function Find-VCRuntimeDir {
    $crt = Get-ChildItem 'C:\Program Files\Microsoft Visual Studio\*\*\VC\Redist\MSVC\*\x64\Microsoft.VC*.CRT' -Directory -ErrorAction SilentlyContinue |
        Where-Object { $_.Parent.Parent.Name -match '^\d+(\.\d+){1,3}$' -and (Test-Path "$($_.FullName)/msvcp140.dll") } |
        Sort-Object { [version]$_.Parent.Parent.Name } -Descending |
        Select-Object -First 1
    if (-not $crt) { throw "x64 MSVC CRT directory not found under $($latest.FullName)" }
    return $crt.FullName
}

$systemPattern = "^(kernel32|user32|gdi32|gdiplus|dwmapi|imm32|icu|dwrite|d2d1|d3d11|dxgi|uiautomationcore|msimg32|ole32|oleaut32|shell32|comdlg32|comctl32|uxtheme|windowscodecs|winhttp|ws2_32|winspool|winmm|vfw32|dbghelp|advapi32|rpcrt4|shlwapi|version|ntdll|api-ms-win-.*|ucrtbase|msvcrt)\.dll$"
$vcRuntimePattern = "^(msvcp140.*|vcruntime140.*|concrt140)\.dll$"

function Get-AuroraImports([string]$DumpbinPath,[string]$Binary) {
    $lines = & $DumpbinPath /dependents $Binary 2>&1
    if ($LASTEXITCODE) { throw "dumpbin failed for $Binary" }
    $lines | ForEach-Object { "$_".Trim() } | Where-Object { $_ -match '^([^\\/:]+)\.dll$' } | Sort-Object -Unique
}
