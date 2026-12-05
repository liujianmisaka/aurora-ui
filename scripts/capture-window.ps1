Add-Type -AssemblyName System.Drawing

$signature = @'
using System;
using System.Runtime.InteropServices;
public static class Win32Shot {
    [StructLayout(LayoutKind.Sequential)]
    public struct RECT { public int Left; public int Top; public int Right; public int Bottom; }
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hWnd, out RECT rect);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr hWnd, IntPtr hdcBlt, uint nFlags);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
}
'@
Add-Type -TypeDefinition $signature

$exe = Join-Path $PSScriptRoot '..\build\msvc\bin\hello.exe'
$out = Join-Path $PSScriptRoot 'hello-window.png'
$p = Start-Process -FilePath $exe -PassThru
try {
    $null = $p.WaitForInputIdle(5000)
    Start-Sleep -Milliseconds 1500
    $p.Refresh()
    $hwnd = $p.MainWindowHandle
    if ($hwnd -eq [IntPtr]::Zero) { Write-Host "no window handle"; exit 1 }
    Write-Host "hwnd=$hwnd visible=$([Win32Shot]::IsWindowVisible($hwnd))"
    $rect = New-Object Win32Shot+RECT
    $null = [Win32Shot]::GetWindowRect($hwnd, [ref]$rect)
    $w = $rect.Right - $rect.Left
    $h = $rect.Bottom - $rect.Top
    Write-Host "size=$w x $h at $($rect.Left),$($rect.Top)"
    $bmp = New-Object System.Drawing.Bitmap($w, $h)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $hdc = $g.GetHdc()
    $ok = [Win32Shot]::PrintWindow($hwnd, $hdc, 2)
    $g.ReleaseHdc($hdc)
    $bmp.Save($out, [System.Drawing.Imaging.ImageFormat]::Png)
    Write-Host "captured=$ok -> $out"
} finally {
    if (-not $p.HasExited) { $p.Kill() }
}


