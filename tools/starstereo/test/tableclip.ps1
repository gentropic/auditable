# TABLECLIP.PS1 -- STAR93's table and the clipboard, tried as a person would: cells clicked and dragged (posted mouse
# messages, at 96 DPI so the cells are where this script thinks), Copy, Paste, Undo, Paste as a new layer; what lands
# on the clipboard read back, and what a paste did read back by copying it again. Prints ok/FAIL per check.
#   pwsh -File test\tableclip.ps1 -Exe build\win\STAR93.EXE -Dir <a folder holding JOINTS.CSV and CAMPO.CSV>
param([string]$Exe, [string]$Dir)
Add-Type @"
using System; using System.Runtime.InteropServices;
public static class T {
  [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, int m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern IntPtr FindWindowEx(IntPtr p, IntPtr a, string c, IntPtr t);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, IntPtr p);
  [DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
  [DllImport("user32.dll")] public static extern bool AttachThreadInput(uint a, uint b, bool f);
  [DllImport("user32.dll")] public static extern IntPtr SetFocus(IntPtr h);
  public static IntPtr Find(IntPtr top, string cls) {      // a window of this class anywhere below top
    IntPtr c = FindWindowEx(top, IntPtr.Zero, cls, IntPtr.Zero);
    if (c != IntPtr.Zero) return c;
    IntPtr k = IntPtr.Zero;
    while ((k = FindWindowEx(top, k, null, IntPtr.Zero)) != IntPtr.Zero) { IntPtr f = Find(k, cls); if (f != IntPtr.Zero) return f; }
    return IntPtr.Zero;
  }
}
"@
$fails = 0
function Check($ok, $what, $got) { if ($ok) { "ok    $what" } else { "FAIL  $what`n        $got"; $script:fails++ } }
$env:STAR93_DPI = "96"; $env:STAR93_LIGHT = "1"; $env:APPDATA = Join-Path $Dir "appdata-tbl"
New-Item -ItemType Directory -Force $env:APPDATA | Out-Null

function Start-Star($file) {
  $p = Start-Process -FilePath $Exe -ArgumentList $file -WorkingDirectory $Dir -PassThru
  $h = [IntPtr]::Zero
  for ($i = 0; $i -lt 60 -and $h -eq [IntPtr]::Zero; $i++) { Start-Sleep -Milliseconds 300; $p.Refresh(); $h = $p.MainWindowHandle }
  Start-Sleep -Milliseconds 1500
  [T]::SendMessage($h, 0x0111, [IntPtr]1090, [IntPtr]::Zero) | Out-Null       # Window > Table (IDM_TABLE)
  Start-Sleep -Milliseconds 500
  $tbl = [T]::Find($h, "StarStereoTable")
  $script:me = [T]::GetCurrentThreadId(); $script:them = [T]::GetWindowThreadProcessId($h, [IntPtr]::Zero)
  [T]::AttachThreadInput($me, $them, $true) | Out-Null; [T]::SetFocus($tbl) | Out-Null
  return @{ p = $p; h = $h; t = $tbl }
}
# the cells at 96 DPI: the row numbers 48 wide, then Type 52, Dip dir 78, Dip 64, Label 110; the header 24 high, rows 21
$X = @(74, 139, 210, 297, 400); function Y($r) { 24 + 21 * $r + 10 }
function LP($x, $y) { [IntPtr](($y -shl 16) -bor $x) }
function Click($s, $r, $c) { [T]::SendMessage($s.t, 0x0201, [IntPtr]1, (LP $X[$c] (Y $r))) | Out-Null; [T]::SendMessage($s.t, 0x0202, [IntPtr]0, (LP $X[$c] (Y $r))) | Out-Null }
function Drag($s, $r0, $c0, $r1, $c1) {
  [T]::SendMessage($s.t, 0x0201, [IntPtr]1, (LP $X[$c0] (Y $r0))) | Out-Null
  [T]::SendMessage($s.t, 0x0200, [IntPtr]1, (LP $X[$c1] (Y $r1))) | Out-Null
  [T]::SendMessage($s.t, 0x0202, [IntPtr]0, (LP $X[$c1] (Y $r1))) | Out-Null
}
function Cmd($w, $id) { [T]::SendMessage($w, 0x0111, [IntPtr]$id, [IntPtr]::Zero) | Out-Null; Start-Sleep -Milliseconds 300 }
function Clip { (Get-Clipboard -Raw) -replace "`r`n", "`n" }
function Stop-Star($s) { [T]::AttachThreadInput($me, $them, $false) | Out-Null; $s.p.Kill() }

$s = Start-Star "JOINTS.CSV"
Click $s 0 1; Cmd $s.t 1010
Check ((Clip) -eq "123`n") "one cell copied: the cell (123), not the table" (Clip)
Drag $s 1 1 3 2; Cmd $s.t 1010
Check ((Clip) -eq "118`t62`n128`t76`n133`t78`n") "a dragged range copied: 3 rows by 2 columns, tab-separated" (Clip)
$mark = (Get-ItemProperty "HKCU:\Control Panel\International").sDecimal    # (what this Windows writes a decimal with)
Set-Clipboard -Value "200${mark}5`t45`nabc`t30"
Click $s 0 1; Cmd $s.t 1011
Drag $s 0 1 1 2; Cmd $s.t 1010
Check ((Clip) -eq "200.5`t45`n118`t30`n") "a paste: 200${mark}5 read as 200.5 (this Windows' decimal mark); 'abc' refused, the rest in" (Clip)
Cmd $s.h 1091                                               # Edit > Undo
Drag $s 0 1 1 2; Cmd $s.t 1010
Check ((Clip) -eq "123`t64`n118`t62`n") "Undo takes the whole paste back in one step" (Clip)
Set-Clipboard -Value "J1"
Drag $s 0 3 2 3; Cmd $s.t 1011
Cmd $s.t 1010
Check ((Clip) -eq "J1`nJ1`nJ1`n") "one value pasted over a range fills it" (Clip)
$n0 = ([regex]::Matches((Clip), "`n")).Count
Set-Clipboard -Value "dipdir`tdip`n120`t35`n130`t40`n140`t45"
Cmd $s.h 1012                                               # Edit > Paste as a new layer
Start-Sleep -Milliseconds 800
[T]::SetFocus($s.t) | Out-Null
Cmd $s.t 1013                                               # the table's Copy the whole table
Check ((Clip) -match "120\t35" -and (Clip) -match "140\t45" -and ([regex]::Matches((Clip), "`n")).Count -eq 4) "Paste as a new layer: 3 planes, a header found, the layer the table shows" (Clip)
Stop-Star $s

$s = Start-Star "CAMPO.CSV"
Cmd $s.t 1013
Check ((Clip) -match "Observação") "an accented column name and its labels copied as Unicode (Observação)" ((Clip).Substring(0, [Math]::Min(120, (Clip).Length)))
Stop-Star $s

# a Brazilian (or European) Windows, its decimal mark a comma -- told by STAR93_DECIMAL, so this one is left as it is
$env:STAR93_DECIMAL = ","
$s = Start-Star "JOINTS.CSV"
Set-Clipboard -Value "200,5`t45,5"
Click $s 0 1; Cmd $s.t 1011
[T]::SendMessage($s.h, 0x0111, [IntPtr]1090, [IntPtr]::Zero) | Out-Null   # (the table again: the value as it shows)
Drag $s 0 1 0 2; Cmd $s.t 1010
Check ((Clip) -eq "200,5`t45,5`n") "a comma's Windows: 200,5 and 45,5 pasted as numbers, and copied back with commas" (Clip)
Stop-Star $s
$s = Start-Star "JOINTS.CSV"
Set-Clipboard -Value "dipdir`tdip`n120,5`t35,5`n130`t40"
Cmd $s.h 1012
Start-Sleep -Milliseconds 800
[T]::SetFocus($s.t) | Out-Null
Cmd $s.t 1013
Check ((Clip) -match "120,5\t35,5" -and (Clip) -match "130\t40") "a comma's Windows: Paste as a new layer reads 120,5 and 35,5 as numbers" (Clip)
Stop-Star $s
Remove-Item Env:STAR93_DECIMAL

if ($fails) { "tableclip: $fails FAILED" } else { "tableclip: all passed" }
