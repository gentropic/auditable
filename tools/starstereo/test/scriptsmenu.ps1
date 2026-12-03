# SCRIPTSMENU.PS1 -- STAR93's Scripts menu, in a portable copy: STAR93.EXE with a STAR93.INI beside it (ScriptsDir=
# SCRIPTS), the guide's examples beside it, two scripts of "mine" in SCRIPTS\. The menu filled as it opens: My scripts
# by their first remark and by a `menu "Group/label"` line (a submenu), the examples sorted, the long folder shortened;
# one of mine run (its layer made, first in the last ones run, in STAR93.INI); an example from a folder no file can
# be made in copied to My scripts\Examples and run from there (its form up: it has parameters). Only the STAR93 this
# starts is touched; the folder's deny is taken off again.
#   pwsh -File test/scriptsmenu.ps1 -Exe build\win\STAR93.EXE -Repo . -Work build\scriptsmenu
param([string]$Exe, [string]$Repo, [string]$Work)
$ErrorActionPreference = 'Stop'
Add-Type @"
using System; using System.Text; using System.Runtime.InteropServices;
public static class SM {
  public delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc f, IntPtr l);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr h);
  [DllImport("user32.dll")] public static extern IntPtr GetSubMenu(IntPtr m, int i);
  [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr m);
  [DllImport("user32.dll")] public static extern uint GetMenuItemID(IntPtr m, int i);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetMenuString(IntPtr m, uint id, StringBuilder s, int n, uint f);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  public static int Visible(uint pid) { int n = 0; EnumWindows((h, l) => { uint p; GetWindowThreadProcessId(h, out p); if (p == pid && IsWindowVisible(h)) n++; return true; }, IntPtr.Zero); return n; }
}
"@
$fails = 0
function Check($cond, $what) { if ($cond) { "ok    $what" } else { "FAIL  $what"; $script:fails++ } }
function Text($m, $i) { $sb = New-Object System.Text.StringBuilder 200; [void][SM]::GetMenuString($m, [uint32]$i, $sb, 200, 0x400); $sb.ToString() }
function Lines($m) { $o = @(); for ($i = 0; $i -lt [SM]::GetMenuItemCount($m); $i++) { $o += Text $m $i; $s = [SM]::GetSubMenu($m, $i); if ($s -ne 0) { $o += (Lines $s | ForEach-Object { "  $_" }) } }; $o }
function Find($m, $like) { for ($i = 0; $i -lt [SM]::GetMenuItemCount($m); $i++) { if ((Text $m $i) -like $like) { return [SM]::GetMenuItemID($m, $i) }; $s = [SM]::GetSubMenu($m, $i); if ($s -ne 0) { $r = Find $s $like; if ($r) { return $r } } }; return 0 }

$Work = [IO.Path]::GetFullPath($Work)
Remove-Item -Recurse -Force $Work -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force (Join-Path $Work "SCRIPTS") | Out-Null
Copy-Item $Exe (Join-Path $Work "STAR93.EXE")
Set-Content (Join-Path $Work "STAR93.INI") "[StarStereo]`r`nScriptsDir=SCRIPTS`r`n" -Encoding ASCII
foreach ($f in "KAPPA.GCS", "FOLDAXIS.GCS", "MIXSETS.GCS", "SAMPLE.GCS", "SETS.GCS") { Copy-Item (Join-Path $Repo "docs\manual\scripts\$f") $Work }
Set-Content (Join-Path $Work "SCRIPTS\POLES.GCS") "gcs 1`r`n# POLES.GCS -- a few poles of my own: a layer to look at`r`nnew_layer(`"mine`", [plane`"010/20`", plane`"200/70`", plane`"120/45`"])`r`n" -Encoding ASCII
Set-Content (Join-Path $Work "SCRIPTS\RIDGE.GCS") "gcs 1`r`nmenu `"Field/The ridge, west`"`r`n# RIDGE.GCS -- not this title: the menu line wins`r`nprint `"ridge`"`r`n" -Encoding ASCII

$p = Start-Process (Join-Path $Work "STAR93.EXE") -WorkingDirectory $Work -PassThru
try {
  for ($i = 0; $i -lt 50 -and $p.MainWindowHandle -eq 0; $i++) { Start-Sleep -Milliseconds 200; $p.Refresh() }
  $h = $p.MainWindowHandle; Start-Sleep -Milliseconds 800
  $bar = [SM]::GetMenu($h); $sm = [IntPtr]::Zero; $names = @()
  for ($i = 0; $i -lt [SM]::GetMenuItemCount($bar); $i++) { $t = Text $bar $i; $names += $t; if ($t -eq "&Scripts") { $sm = [SM]::GetSubMenu($bar, $i) } }
  Check ($sm -ne 0 -and ($names -join ' ') -like "*&Analysis &Scripts &Window*") "a Scripts menu, between Analysis and Window"
  Check (-not ((Lines ([SM]::GetSubMenu($bar, 0))) -like "*Run a scrip*")) "Run a script no longer on the File menu"
  [void][SM]::SendMessage($h, 0x0117, $sm, [IntPtr]0)                       # (WM_INITMENUPOPUP: as when it opens)
  $L = Lines $sm
  Check (($L -like "*A few poles of my own*POLES.GCS*").Count -eq 1) "My scripts: a script by its first remark's title"
  Check (($L -like "*Field*").Count -ge 1 -and ($L -like "*The ridge, west*RIDGE.GCS*")) "a menu `"Group/label`" line: the label, in the group's submenu"
  $ex = @($L | Where-Object { $_ -like "*GCS" -and $_ -notlike "*POLES*" -and $_ -notlike "*RIDGE*" } | ForEach-Object { $_.Trim() })
  Check ($ex.Count -eq 5 -and ($ex -join '|') -eq (($ex | Sort-Object) -join '|')) "Examples: the five beside the program, in order ($($ex.Count))"
  Check (($L -like "*C:\...\*SCRIPTS*").Count -eq 1 -or ($L -like "*\SCRIPTS").Count -eq 1) "the folder said under My scripts (a long one shortened)"
  $id = Find $sm "*POLES.GCS*"
  [void][SM]::PostMessage($h, 0x0111, [IntPtr]$id, [IntPtr]0)
  Start-Sleep -Milliseconds 2500
  $p.Refresh()
  Check ($p.MainWindowTitle -like "*mine") "POLES.GCS run from the menu: its layer made ('$($p.MainWindowTitle)')"
  Check ((Get-Content (Join-Path $Work "STAR93.INI")) -like "Script1=*SCRIPTS\POLES.GCS") "first in the last ones run (STAR93.INI)"
  [void][SM]::SendMessage($h, 0x0117, $sm, [IntPtr]0)
  Check ((Text $sm 2) -eq "&1 POLES.GCS") "the last ones run, in the menu"
  # an example in a folder no file can be made in: copied to My scripts\Examples, run there
  $me = [Environment]::UserName
  icacls $Work /deny "${me}:(WD)" | Out-Null
  try {
    $kid = Find $sm "*KAPPA.GCS*"
    $before = [SM]::Visible([uint32]$p.Id)
    [void][SM]::PostMessage($h, 0x0111, [IntPtr]$kid, [IntPtr]0)
    Start-Sleep -Milliseconds 3000
    Check (Test-Path (Join-Path $Work "SCRIPTS\Examples\KAPPA.GCS")) "an example in a read-only folder: copied into My scripts\Examples"
    Check ([SM]::Visible([uint32]$p.Id) -gt $before) "and run from there: its form up (it has parameters)"
  } finally { icacls $Work /remove:d $me | Out-Null }
} finally { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }
if ($fails) { "scriptsmenu: $fails FAILED"; exit 1 } else { "scriptsmenu: all passed" }
