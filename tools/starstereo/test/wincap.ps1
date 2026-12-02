# StarStereo 93 for Windows, run and photographed on this Windows: start STAR93.EXE (with a file), then for
# each step send its menu command to the window and capture the window (PrintWindow) to a PNG.
#   powershell -File wincap.ps1 -Exe STAR93.EXE -File FIELD94.DAT -Out shots -Steps "net:0,kamb:1041,wulff:1031"
# A step is name:commandId (0 = no command, just the picture), or name:k:KEYS -- keys posted to whichever of
# the program's windows has the keyboard focus (never typed into the desktop): plain characters, and {ENTER}
# {ESC} {TAB} {UP} {DOWN} {LEFT} {RIGHT} {HOME} {END} {DEL} {INS} {F2}. (No commas in KEYS: they split steps.)
# Or name:u:TEXT -- TEXT posted as Unicode characters (WM_CHAR through PostMessageW, one UTF-16 unit each, as an IME
# hands them over) to the window with the focus: Chinese typed into the console or the table on NT.
# Or name:l:X/Y -- a left click in the layer list (its client pixels: a row is 20 px at 96 dpi, the top one at 0).
# Or name:m:X/Y;X/Y;... -- the left button pressed at the first point, dragged through the rest, released at the
# last, posted to the net's window (client pixels); name:r:X/Y -- a right click there (menus can't be captured).
# Or name:w:X/Y;X/Y;... -- the same, posted to the workspace (its client pixels): a tab dragged, a splitter.
# The window is closed at the end.
param([string]$Exe, [string]$File = "", [string]$ArgLine = "", [string]$Out = ".", [string[]]$Steps = @("net:0"), [int]$Width = 1100, [int]$Height = 760)
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public static class W {
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("dwmapi.dll")] public static extern int DwmGetWindowAttribute(IntPtr h, int a, out RECT r, int size);
  [DllImport("user32.dll")] public static extern bool MoveWindow(IntPtr h, int x, int y, int w, int hh, bool repaint);
  [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern IntPtr GetWindow(IntPtr h, uint c);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, IntPtr pid);
  [DllImport("user32.dll")] public static extern bool GetGUIThreadInfo(uint tid, ref GTI gi);
  [DllImport("user32.dll")] public static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string cls, IntPtr title);
  public struct RECT { public int L, T, R, B; }
  public struct GTI { public int cb, flags; public IntPtr active, focus, capture, menu, move, caret; public RECT rc; }
  public static IntPtr Focus(IntPtr top) {
    GTI g = new GTI(); g.cb = Marshal.SizeOf(typeof(GTI));
    return GetGUIThreadInfo(GetWindowThreadProcessId(top, IntPtr.Zero), ref g) && g.focus != IntPtr.Zero ? g.focus : top;
  }
}
"@
[W]::SetProcessDPIAware() | Out-Null
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$args = @(); if ($File) { $args = @("`"$File`"") }; if ($ArgLine) { $args = @($ArgLine) }
$env:STAR93_LIGHT = "1"                              # (the title bar light, whatever this machine's theme: the guide's shots alike)
$p = if ($args.Count) { Start-Process -FilePath $Exe -ArgumentList $args -PassThru } else { Start-Process -FilePath $Exe -PassThru }
for ($i = 0; $i -lt 50 -and $p.MainWindowHandle -eq 0; $i++) { Start-Sleep -Milliseconds 200; $p.Refresh() }
$h = $p.MainWindowHandle
if ($h -eq 0) { Write-Error "no window"; exit 1 }
[W]::MoveWindow($h, 40, 40, $Width, $Height, $true) | Out-Null
Start-Sleep -Milliseconds 700
foreach ($s in ($Steps -join ",").Split(",")) {
  $name, $cmd, $keys = $s.Split(":", 3)
  $work = [W]::FindWindowEx($h, [IntPtr]::Zero, "StarStereoWork", [IntPtr]::Zero)   # (the workspace: the panels are its children)
  if ($cmd -eq "m" -or $cmd -eq "w") {
    $net = if ($cmd -eq "w") { $work } else { [W]::FindWindowEx($work, [IntPtr]::Zero, "StarStereoNet", [IntPtr]::Zero) }
    $pts = $keys.Split(";") | ForEach-Object { $xy = $_.Split("/"); [IntPtr]::new(([int]$xy[1] -shl 16) -bor [int]$xy[0]) }
    [W]::PostMessage($net, 0x0201, [IntPtr]::new(1), $pts[0]) | Out-Null
    foreach ($q in $pts) { [W]::PostMessage($net, 0x0200, [IntPtr]::new(1), $q) | Out-Null; Start-Sleep -Milliseconds 30 }
    [W]::PostMessage($net, 0x0202, [IntPtr]::Zero, $pts[-1]) | Out-Null
    Start-Sleep -Milliseconds 800
  }
  elseif ($cmd -eq "l") {                               # name:l:X/Y -- a left click in the layer list (client pixels)
    $tree = [W]::FindWindowEx($work, [IntPtr]::Zero, "StarStereoTree", [IntPtr]::Zero)
    $lb = [W]::FindWindowEx($tree, [IntPtr]::Zero, "ListBox", [IntPtr]::Zero); $xy = $keys.Split("/")
    $q = [IntPtr]::new(([int]$xy[1] -shl 16) -bor [int]$xy[0])
    [W]::PostMessage($lb, 0x0201, [IntPtr]::new(1), $q) | Out-Null; Start-Sleep -Milliseconds 60
    [W]::PostMessage($lb, 0x0202, [IntPtr]::Zero, $q) | Out-Null; Start-Sleep -Milliseconds 700
  }
  elseif ($cmd -eq "u") {
    foreach ($c in $keys.ToCharArray()) { $f = [W]::Focus($h); [W]::PostMessageW($f, 0x0102, [IntPtr]::new([int]$c), [IntPtr]::Zero) | Out-Null; Start-Sleep -Milliseconds 60 }
    Start-Sleep -Milliseconds 600
  }
  elseif ($cmd -eq "k") {
    $VK = @{ ENTER = 0x0D; ESC = 0x1B; TAB = 0x09; UP = 0x26; DOWN = 0x28; LEFT = 0x25; RIGHT = 0x27; HOME = 0x24; END = 0x23; DEL = 0x2E; INS = 0x2D; F2 = 0x71 }
    foreach ($m in [regex]::Matches($keys, "\{[A-Z0-9]+\}|.")) {
      $f = [W]::Focus($h); $t = $m.Value
      if ($t.Length -gt 1) { [W]::PostMessage($f, 0x0100, [IntPtr]::new($VK[$t.Trim("{}")]), [IntPtr]::Zero) | Out-Null }
      else { [W]::PostMessage($f, 0x0102, [IntPtr]::new([int][char]$t), [IntPtr]::Zero) | Out-Null }
      Start-Sleep -Milliseconds 80
    }
    Start-Sleep -Milliseconds 600
  }
  elseif ($cmd -eq "p") { [W]::PostMessage($h, 0x0111, [IntPtr]::new([int]$keys), [IntPtr]::Zero) | Out-Null; Start-Sleep -Milliseconds 1200 }   # a command that opens a dialog
  elseif ([int]$cmd -ne 0) { [W]::SendMessage($h, 0x0111, [IntPtr]::new([int]$cmd), [IntPtr]::Zero) | Out-Null; Start-Sleep -Milliseconds 900 }
  # a dialog of ours up: it, found as a dialog-class window OWNED by the frame (not the foreground one: the terminal
  # that started us may keep the focus)
  $cap = $h; $w = [IntPtr]::Zero
  while (($w = [W]::FindWindowEx([IntPtr]::Zero, $w, "#32770", [IntPtr]::Zero)) -ne [IntPtr]::Zero) { if ([W]::GetWindow($w, 4) -eq $h) { $cap = $w; break } }
  $r = New-Object W+RECT; [W]::GetWindowRect($cap, [ref]$r) | Out-Null
  $bmp = New-Object System.Drawing.Bitmap ($r.R - $r.L), ($r.B - $r.T)
  $g = [System.Drawing.Graphics]::FromImage($bmp); $dc = $g.GetHdc()
  [W]::PrintWindow($cap, $dc, 2) | Out-Null          # 2: PW_RENDERFULLCONTENT
  $g.ReleaseHdc($dc); $g.Dispose()
  # Windows 10 and 11 count an invisible resize border (~7 px left, right and bottom) in the window's rectangle, and
  # PrintWindow draws it black: the picture is cut to the frame DWM shows (DWMWA_EXTENDED_FRAME_BOUNDS, 9)
  $f = New-Object W+RECT
  if ([W]::DwmGetWindowAttribute($cap, 9, [ref]$f, 16) -eq 0 -and $f.R -gt $f.L) {
    # (and Windows 11's own one-pixel border at the left, right and bottom, which DWM draws and PrintWindow leaves black)
    $crop = New-Object System.Drawing.Rectangle ($f.L - $r.L + 1), ($f.T - $r.T), ($f.R - $f.L - 2), ($f.B - $f.T - 1)
    $cut = $bmp.Clone($crop, $bmp.PixelFormat); $bmp.Dispose(); $bmp = $cut
  }
  $png = Join-Path $Out "$name.png"; $bmp.Save($png, [System.Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
  Write-Output "$png"
}
[W]::PostMessage($h, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null   # WM_CLOSE
Start-Sleep -Milliseconds 500
if (-not $p.HasExited) { $p.Kill() }
