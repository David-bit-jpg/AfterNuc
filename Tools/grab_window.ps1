# Captures the Unreal Editor main window (even if covered) to a PNG using PrintWindow.
param([string]$Out = "D:\GameDev\UE5Game\Saved\Captures\editor_window.png")
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class Win {
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr hwnd, IntPtr hdc, uint flags);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hwnd, out RECT r);
  public struct RECT { public int L, T, R, B; }
}
"@
Add-Type -AssemblyName System.Drawing
$p = Get-Process UnrealEditor -ErrorAction Stop | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
# Pick the largest top-level window (the main editor), not a notification toast.
Add-Type @"
using System; using System.Runtime.InteropServices; using System.Collections.Generic;
public class Enum2 { public delegate bool CB(IntPtr h, IntPtr l); [DllImport("user32.dll")] public static extern bool EnumWindows(CB cb, IntPtr l); [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid); [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h); }
"@
$best = [IntPtr]::Zero; $bestArea = 0
[Enum2]::EnumWindows({ param($hw, $l) $procId = 0; [Enum2]::GetWindowThreadProcessId($hw, [ref]$procId) | Out-Null
  if ($procId -eq $p.Id -and [Enum2]::IsWindowVisible($hw)) { $rr = New-Object Win+RECT; [Win]::GetWindowRect($hw, [ref]$rr) | Out-Null
    $a = ($rr.R - $rr.L) * ($rr.B - $rr.T); if ($a -gt $script:bestArea) { $script:bestArea = $a; $script:best = $hw } }; $true }, [IntPtr]::Zero) | Out-Null
$h = if ($best -ne [IntPtr]::Zero) { $best } else { $p.MainWindowHandle }
$r = New-Object Win+RECT
[Win]::GetWindowRect($h, [ref]$r) | Out-Null
$w = $r.R - $r.L; $hh = $r.B - $r.T
$bmp = New-Object System.Drawing.Bitmap $w, $hh
$g = [System.Drawing.Graphics]::FromImage($bmp)
$dc = $g.GetHdc()
[Win]::PrintWindow($h, $dc, 2) | Out-Null   # PW_RENDERFULLCONTENT
$g.ReleaseHdc($dc); $g.Dispose()
$bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
"$w x $hh -> $Out"
