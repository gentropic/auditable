# SETUP.PS1 -- Setup's round trip, run by hand (NOT in all.mjs: it installs onto this machine -- the desktop, the
# Start menu, Windows' list of programs, the .SSD association -- and takes it all away again; check first that no
# StarStereo is installed, or its association would go with the test's). A lone STAR93.EXE: File > Install offered;
# /INSTALL into <Work>\inst\StarStereo with every option; checked; /UNINSTALL; checked gone. -RemoveOnly: just the
# removal, to clean up after a run that stopped half-way.
#   powershell -File test/setup.ps1 -Exe build\win\STAR93.EXE -Work <a scratch folder> -Shot <dialog.png>
param([string]$Exe, [string]$Work, [string]$Shot, [switch]$RemoveOnly)
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System; using System.Text; using System.Runtime.InteropServices;
public static class U {
  public delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc f, IntPtr l);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr h, int id);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, string l);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr h);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetMenuString(IntPtr m, uint id, StringBuilder s, int n, uint f);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("dwmapi.dll")] public static extern int DwmGetWindowAttribute(IntPtr h, int a, out RECT r, int size);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  public static IntPtr Find(uint pid, string title) {
    IntPtr found = IntPtr.Zero;
    EnumWindows((h, l) => { uint p; GetWindowThreadProcessId(h, out p); if (p == pid && IsWindowVisible(h)) {
      var s = new StringBuilder(256); GetWindowText(h, s, 256); if (title == null || s.ToString().Contains(title)) { found = h; return false; } } return true; }, IntPtr.Zero);
    return found;
  }
}
"@
[void][U]::SetProcessDPIAware()
function Wait-Win($procId, $title, $secs = 10) { for ($i = 0; $i -lt $secs * 5; $i++) { $h = [U]::Find($procId, $title); if ($h -ne 0) { return $h }; Start-Sleep -Milliseconds 200 }; return [IntPtr]::Zero }
function Shot($h, $out) {
  $r = New-Object U+RECT; [void][U]::DwmGetWindowAttribute($h, 9, [ref]$r, 16)
  $bmp = New-Object System.Drawing.Bitmap ($r.R - $r.L), ($r.B - $r.T); $g = [System.Drawing.Graphics]::FromImage($bmp)
  $g.CopyFromScreen($r.L, $r.T, 0, 0, (New-Object System.Drawing.Size ($r.R - $r.L), ($r.B - $r.T))); $bmp.Save($out); $g.Dispose(); $bmp.Dispose()
}
function Ok($cond, $what) { if ($cond) { "ok    $what" } else { "FAIL  $what" } }

$lone = Join-Path $Work "lone"; $dest = Join-Path $Work "inst\StarStereo"
if (-not $RemoveOnly) { Remove-Item -Recurse -Force (Join-Path $Work "lone"), (Join-Path $Work "inst") -ErrorAction SilentlyContinue }
New-Item -ItemType Directory -Force $lone | Out-Null
Copy-Item $Exe (Join-Path $lone "STAR93.EXE")
$desk = [Environment]::GetFolderPath("DesktopDirectory"); $lnk = Join-Path $desk "StarStereo 93.lnk"

if (-not $RemoveOnly) {
# 0. the lone copy offers File > Install
$p0 = Start-Process (Join-Path $lone "STAR93.EXE") -PassThru
$h0 = Wait-Win $p0.Id "StarStereo 93"
$sb = New-Object System.Text.StringBuilder 128
$n = [U]::GetMenuString([U]::GetMenu($h0), 1206, $sb, 128, 0)
Ok ($n -gt 0) "a copy not installed offers File > Install ('$($sb.ToString())')"
Stop-Process -Id $p0.Id -Force

# 1. Setup from the lone copy
$p = Start-Process (Join-Path $lone "STAR93.EXE") -ArgumentList "/INSTALL" -PassThru
$d = Wait-Win $p.Id "StarStereo Setup"
Ok ($d -ne 0) "Setup's dialog came up"
[void][U]::SetForegroundWindow($d); Start-Sleep -Milliseconds 600
Shot $d $Shot
[void][U]::SendMessage([U]::GetDlgItem($d, 3801), 0x000C, [IntPtr]::Zero, $dest)
[void][U]::PostMessage($d, 0x0111, [IntPtr]1, [IntPtr]::Zero)
$m = [IntPtr]::Zero
for ($i = 0; $i -lt 50; $i++) { Start-Sleep -Milliseconds 200; $m = [U]::Find($p.Id, "StarStereo Setup"); if ($m -ne 0 -and $m -ne $d) { break } }
Shot $m ($Shot -replace '\.png$', '-done.png')
[void][U]::PostMessage($m, 0x0111, [IntPtr]1, [IntPtr]::Zero)          # (OK on the message / task dialog)
[void][U]::PostMessage($m, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
Start-Sleep -Milliseconds 2500
$started = Get-Process STAR93 -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq (Join-Path $dest "STAR93.EXE") }
Ok ($started) "the installed copy was started when done"
Ok (Test-Path (Join-Path $dest "STAR93.EXE")) "STAR93.EXE copied"
$first = Get-Content (Join-Path $dest "PACKING.LST") -TotalCount 1
Ok ($first -like "; INSTALLED*") "the folder's PACKING.LST is marked as Setup's"
Ok (Test-Path $lnk) "the desktop shortcut"
$open = (Get-ItemProperty "HKCU:\Software\Classes\StarStereo.Document\shell\open\command" -ErrorAction SilentlyContinue).'(default)'
Ok ($open -like "*inst\StarStereo\STAR93.EXE*") ".SSD files open with the installed copy ($open)"
Ok (Test-Path "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\StarStereo") "the entry in Windows' list of programs"
if ($started) {
  $hi = Wait-Win $started[0].Id "StarStereo 93"
  $n = [U]::GetMenuString([U]::GetMenu($hi), 1206, $sb, 128, 0)
  Ok ($n -eq 0) "the installed copy doesn't offer File > Install"
  $started | Stop-Process -Force
}

}
# 2. remove it
$q = Start-Process (Join-Path $dest "STAR93.EXE") -ArgumentList "/UNINSTALL" -PassThru
$a = Wait-Win $q.Id "Remove StarStereo"
[void][U]::PostMessage($a, 0x0466, [IntPtr]6, [IntPtr]::Zero)          # (TDM_CLICK_BUTTON, IDYES: a task dialog)
[void][U]::PostMessage($a, 0x0111, [IntPtr]6, [IntPtr]::Zero)          # (IDYES: a message box)
for ($i = 0; $i -lt 50; $i++) { Start-Sleep -Milliseconds 200; $b = [U]::Find($q.Id, "StarStereo Setup"); if ($b -ne 0) { break } }
if ($b -ne 0) { [void][U]::PostMessage($b, 0x0466, [IntPtr]1, [IntPtr]::Zero); [void][U]::PostMessage($b, 0x0111, [IntPtr]1, [IntPtr]::Zero); [void][U]::PostMessage($b, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) }
Start-Sleep -Milliseconds 4500
Stop-Process -Id $q.Id -Force -ErrorAction SilentlyContinue
Ok (-not (Test-Path $lnk)) "removed: the desktop shortcut"
Ok (-not (Test-Path "HKCU:\Software\Classes\StarStereo.Document")) "removed: the .SSD association"
Ok (-not (Test-Path "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\StarStereo")) "removed: the programs-list entry"
Ok (-not (Test-Path $dest)) "removed: the folder"
$sm = Join-Path ([Environment]::GetFolderPath("Programs")) "StarStereo"
Ok (-not (Test-Path $sm)) "removed: the Start menu folder"
