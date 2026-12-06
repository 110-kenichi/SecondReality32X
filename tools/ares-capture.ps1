# Run the ROM in ares and save a capture of the ares window (for pixel
# analysis with tools/analyze_capture.py; do not pass the image to an LLM).
#   tools/ares-capture.ps1 [-Rom build/sr32x.32x] [-Seconds 10] [-Out build/capture.png]
param(
    [string]$Rom = "$PSScriptRoot\..\build\sr32x.32x",
    [int]$Seconds = 10,
    [string]$Out = "$PSScriptRoot\..\build\capture.png",
    [int]$Shots = 1,          # more captures, IntervalMs apart: build/capture-2.png ...
    [int]$IntervalMs = 3000,
    [switch]$PrintWindow,     # old way: works when covered, but makes ares redraw
    [string]$Ares = $(if ($env:ARES_EXE) { $env:ARES_EXE } else { "D:\OpenCode\tools\ares\ares-v148\ares.exe" })
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class W {
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
  [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
}
"@
[W]::SetProcessDPIAware() | Out-Null
$romPath = (Resolve-Path $Rom).Path
$p = Start-Process $Ares -ArgumentList @('--system', '"Mega 32X"', '--no-file-prompt', "`"$romPath`"") -PassThru
try {
    Start-Sleep -Seconds $Seconds
    $p.Refresh()
    $h = $p.MainWindowHandle
    if ($h -eq [IntPtr]::Zero) { throw "ares window not found" }
    for ($shot = 1; $shot -le $Shots; $shot++) {
        if ($shot -gt 1) { Start-Sleep -Milliseconds $IntervalMs }
        # Default: copy the window's place on the screen (ares must not be
        # covered). PrintWindow with PW_RENDERFULLCONTENT (2) also captures a
        # covered window, but it makes ares redraw: the screen dims for a
        # moment and some captures come out black (2026-12-06, seen by the
        # user and in MNTSCRL captures). Then crop to the client area.
        $wr = New-Object W+RECT
        [W]::GetWindowRect($h, [ref]$wr) | Out-Null
        $full = New-Object System.Drawing.Bitmap ($wr.R - $wr.L), ($wr.B - $wr.T)
        $g = [System.Drawing.Graphics]::FromImage($full)
        if ($PrintWindow) {
            $hdc = $g.GetHdc()
            [W]::PrintWindow($h, $hdc, 2) | Out-Null
            $g.ReleaseHdc($hdc)
        } else {
            $g.CopyFromScreen($wr.L, $wr.T, 0, 0, $full.Size)
        }
        $g.Dispose()
        $r = New-Object W+RECT
        [W]::GetClientRect($h, [ref]$r) | Out-Null
        $pt = New-Object W+POINT
        [W]::ClientToScreen($h, [ref]$pt) | Out-Null
        $w = $r.R - $r.L; $hh = $r.B - $r.T
        # the window can change size while ares starts: keep inside the bitmap
        $cx = [Math]::Max(0, $pt.X - $wr.L); $cy = [Math]::Max(0, $pt.Y - $wr.T)
        $w = [Math]::Min($w, $full.Width - $cx); $hh = [Math]::Min($hh, $full.Height - $cy)
        if ($w -le 0 -or $hh -le 0) { "shot $shot skipped (window ${w}x${hh})"; continue }
        $bmp = $full.Clone((New-Object System.Drawing.Rectangle $cx, $cy, $w, $hh), $full.PixelFormat)
        $name = if ($shot -eq 1) { $Out } else { $Out -replace '\.png$', "-$shot.png" }
        $bmp.Save((Join-Path (Resolve-Path (Split-Path $name)) (Split-Path $name -Leaf)), [System.Drawing.Imaging.ImageFormat]::Png)
        "captured ${w}x${hh} -> $name"
    }
} finally {
    if (!$p.HasExited) { $p.Kill() }
}
