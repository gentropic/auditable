# StarStereo 93 for Windows, run and photographed on this Windows: start STAR93.EXE (with a file), then for
# each step send its menu command to the window and capture the window (PrintWindow) to a PNG.
#   powershell -File wincap.ps1 -Exe STAR93.EXE -File FIELD94.DAT -Out shots -Steps "net:0,kamb:1041,wulff:1031"
# A step is name:commandId (0 = no command, just the picture). The window is closed at the end.
param([string]$Exe, [string]$File = "", [string]$ArgLine = "", [string]$Out = ".", [string[]]$Steps = @("net:0"), [int]$Width = 1100, [int]$Height = 760)
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public static class W {
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool MoveWindow(IntPtr h, int x, int y, int w, int hh, bool repaint);
  [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  public struct RECT { public int L, T, R, B; }
}
"@
[W]::SetProcessDPIAware() | Out-Null
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$args = @(); if ($File) { $args = @("`"$File`"") }; if ($ArgLine) { $args = @($ArgLine) }
$p = if ($args.Count) { Start-Process -FilePath $Exe -ArgumentList $args -PassThru } else { Start-Process -FilePath $Exe -PassThru }
for ($i = 0; $i -lt 50 -and $p.MainWindowHandle -eq 0; $i++) { Start-Sleep -Milliseconds 200; $p.Refresh() }
$h = $p.MainWindowHandle
if ($h -eq 0) { Write-Error "no window"; exit 1 }
[W]::MoveWindow($h, 40, 40, $Width, $Height, $true) | Out-Null
Start-Sleep -Milliseconds 700
foreach ($s in ($Steps -join ",").Split(",")) {
  $name, $cmd = $s.Split(":")
  if ([int]$cmd -ne 0) { [W]::SendMessage($h, 0x0111, [IntPtr]::new([int]$cmd), [IntPtr]::Zero) | Out-Null; Start-Sleep -Milliseconds 900 }
  $r = New-Object W+RECT; [W]::GetWindowRect($h, [ref]$r) | Out-Null
  $bmp = New-Object System.Drawing.Bitmap ($r.R - $r.L), ($r.B - $r.T)
  $g = [System.Drawing.Graphics]::FromImage($bmp); $dc = $g.GetHdc()
  [W]::PrintWindow($h, $dc, 2) | Out-Null          # 2: PW_RENDERFULLCONTENT
  $g.ReleaseHdc($dc); $g.Dispose()
  $png = Join-Path $Out "$name.png"; $bmp.Save($png, [System.Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
  Write-Output "$png"
}
[W]::PostMessage($h, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null   # WM_CLOSE
Start-Sleep -Milliseconds 500
if (-not $p.HasExited) { $p.Kill() }
