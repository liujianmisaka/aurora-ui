# Generates and verifies the gallery visual baseline.
#
# -Update  regenerates PNGs, copies them to docs/screenshots, and writes
#          docs/screenshots/gallery-baseline.json.
# default  regenerates PNGs and compares SHA256 against the committed baseline.
param(
    [switch]$Update,
    [string]$Preset = "msvc-release",
    [string]$OutDir = "build/visual-baseline"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $root
Add-Type -AssemblyName System.Drawing

# PNG byte hashes are sensitive to encoder metadata/compression choices. The
# fallback compares decoded pixels so a pixel-identical image with different
# PNG bytes is not a false failure.
function Get-PixelHash([string]$path, [switch]$Pixels) {
    $bitmap = New-Object System.Drawing.Bitmap -ArgumentList $path
    try {
        $rect = New-Object System.Drawing.Rectangle -ArgumentList 0, 0, $bitmap.Width, $bitmap.Height
        $data = $bitmap.LockBits($rect, [System.Drawing.Imaging.ImageLockMode]::ReadOnly,
                                 [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
        try {
            $bytes = New-Object byte[] ($data.Stride * $data.Height)
            [System.Runtime.InteropServices.Marshal]::Copy($data.Scan0, $bytes, 0, $bytes.Length)
        } finally {
            $bitmap.UnlockBits($data)
        }
        if ($Pixels) { return ,$bytes }
        $sha = [System.Security.Cryptography.SHA256]::Create()
        try {
            $hash = [System.BitConverter]::ToString($sha.ComputeHash($bytes)).Replace('-', '')
        } finally {
            $sha.Dispose()
        }
        return "$($bitmap.Width)x$($bitmap.Height):$hash"
    } finally {
        $bitmap.Dispose()
    }
}
function Save-PixelDifference($reference, $actual, $destination) {
    if (-not ("AuroraPixelDiff" -as [type])) {
        Add-Type -TypeDefinition @"
public static class AuroraPixelDiff {
    public static string Mark(byte[] reference, byte[] actual, int width) {
        int minX = width, minY = int.MaxValue, maxX = -1, maxY = -1, count = 0;
        for (int i = 0; i < actual.Length; i += 4) {
            bool changed = false;
            for (int c = 0; c < 4; ++c) changed |= reference[i+c] != actual[i+c];
            if (changed) {
                int x = i / 4 % width, y = i / 4 / width;
                minX = System.Math.Min(minX, x);
                minY = System.Math.Min(minY, y);
                maxX = System.Math.Max(maxX, x);
                maxY = System.Math.Max(maxY, y);
                ++count;
            }
            actual[i] = actual[i+1] = 0;
            actual[i+2] = changed ? (byte)255 : (byte)0;
            actual[i+3] = 255;
        }
        return count + " changed pixels, bounds " + minX + "," + minY + " - " + maxX + "," + maxY;
    }
}
"@
    }
    $before = [Drawing.Bitmap]::new($reference)
    $after = [Drawing.Bitmap]::new($actual)
    try {
        if ($before.Size -ne $after.Size) { return "image dimensions changed" }
        $bytes = Get-PixelHash $actual -Pixels
        $info = [AuroraPixelDiff]::Mark((Get-PixelHash $reference -Pixels), $bytes, $after.Width)
        $rect = [Drawing.Rectangle]::new(0, 0, $after.Width, $after.Height)
        $data = $after.LockBits($rect, [Drawing.Imaging.ImageLockMode]::WriteOnly,
                                [Drawing.Imaging.PixelFormat]::Format32bppArgb)
        try { [Runtime.InteropServices.Marshal]::Copy($bytes, 0, $data.Scan0, $bytes.Length) }
        finally { $after.UnlockBits($data) }
        $after.Save($destination, [Drawing.Imaging.ImageFormat]::Png)
        return $info
    } finally {
        $after.Dispose()
        $before.Dispose()
    }
}
$buildDir = Join-Path $root "build/$Preset"
$gallery = Join-Path $buildDir "bin/gallery.exe"
if (-not (Test-Path $gallery)) {
    throw "gallery.exe not found; build examples first: cmake --build --preset $Preset"
}
if (Test-Path -LiteralPath $OutDir) {
    $OutDir = Join-Path $OutDir ("run-" + [guid]::NewGuid().ToString("N").Substring(0,8))
}
Write-Host "Gallery output: $OutDir"
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
& $gallery --screenshot $OutDir
$images = @()
for ($attempt = 0; $attempt -lt 50; ++$attempt) {
    $images = @(Get-ChildItem $OutDir -Filter "*.png" -ErrorAction SilentlyContinue)
    if ($images.Count -ge 8) { break }
    Start-Sleep -Milliseconds 100
}
if ($images.Count -lt 8) {
    throw "gallery screenshot failed"
}

$images = Get-ChildItem $OutDir -Filter "*.png" | Sort-Object Name
if ($images.Count -lt 8) { throw "expected at least 8 gallery screenshots, got $($images.Count)" }
$baselinePath = Join-Path $root "docs/screenshots/gallery-baseline.json"

if ($Update) {
    foreach ($image in $images) {
        Copy-Item $image.FullName (Join-Path $root "docs/screenshots" $image.Name) -Force
    }
    $entries = @()
    foreach ($image in $images) {
        $entries += [ordered]@{
            name = $image.Name
            size = $image.Length
            sha256 = (Get-FileHash -Algorithm SHA256 $image.FullName).Hash
        }
    }
    $baseline = [ordered]@{
        generatedAt = (Get-Date -Format o)
        preset = $Preset
        images = $entries
    }
    $baseline | ConvertTo-Json -Depth 5 | Set-Content $baselinePath -Encoding utf8
    Write-Host "visual baseline updated: $baselinePath"
    exit 0
}

if (-not (Test-Path $baselinePath)) {
    throw "baseline missing: $baselinePath (run with -Update)"
}
$baseline = Get-Content $baselinePath -Raw | ConvertFrom-Json
$expected = @{}
foreach ($entry in $baseline.images) { $expected[$entry.name] = $entry.sha256 }
$failures = @()
foreach ($image in $images) {
    if (-not $expected.ContainsKey($image.Name)) {
        $failures += "unexpected screenshot: $($image.Name)"
        continue
    }
    $actual = (Get-FileHash -Algorithm SHA256 $image.FullName).Hash
    if ($actual -ne $expected[$image.Name]) {
        $referencePath = Join-Path (Join-Path $root "docs/screenshots") $image.Name
        if ((Test-Path $referencePath) -and
            ((Get-PixelHash $image.FullName) -eq (Get-PixelHash $referencePath))) {
            Write-Host "visual baseline: $($image.Name) PNG bytes differ but pixels are identical"
        } else {
            if (Test-Path $referencePath) {
                $diff = Join-Path $image.DirectoryName "diff-$($image.Name)"
                $info = Save-PixelDifference $referencePath $image.FullName $diff
                Write-Host "$($image.Name) $info"
            }
            $failures += "changed screenshot: $($image.Name)"
        }
    }
}
foreach ($name in $expected.Keys) {
    if (-not ($images.Name -contains $name)) { $failures += "missing screenshot: $name" }
}
if ($failures.Count -gt 0) {
    throw ($failures -join ", ")
}
Write-Host "visual baseline ok: $($images.Count) screenshots"
