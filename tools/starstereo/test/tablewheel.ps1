# TABLEWHEEL.PS1 -- the mouse wheel on STAR93's table: rows by Windows' own lines a notch, a half notch kept until it
# adds up, up the wheel up the table and never past the top, the tilt (and Shift+wheel) the columns. Read off the
# table's own scroll bars. Only the STAR93 this starts is touched.
#   pwsh -File test/tablewheel.ps1 -Exe build\win\STAR93.EXE -Data build\cmdtest\JOINTS.CSV
param([string]$Exe, [string]$Data)
$Exe = [IO.Path]::GetFullPath($Exe); $Data = [IO.Path]::GetFullPath($Data)
Add-Type @"
using System; using System.Text; using System.Runtime.InteropServices;
public static class TW {
  public delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr p, EnumProc f, IntPtr l);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern int GetScrollPos(IntPtr h, int bar);
  [DllImport("user32.dll")] public static extern bool SystemParametersInfo(uint a, uint b, out uint v, uint c);
  public static IntPtr ByClass(IntPtr top, string cls) {
    IntPtr found = IntPtr.Zero;
    EnumChildWindows(top, (h, l) => { var s = new StringBuilder(64); GetClassName(h, s, 64); if (s.ToString() == cls) { found = h; return false; } return true; }, IntPtr.Zero);
    return found;
  }
}
"@
$fails = 0
function Check($cond, $what) { if ($cond) { "ok    $what" } else { "FAIL  $what"; $script:fails++ } }
function Wheel($w, $delta, $keys, $msg = 0x020A) { [void][TW]::SendMessage($w, $msg, [IntPtr](((($delta -band 0xFFFF)) -shl 16) -bor $keys), [IntPtr]0) }
$lines = [uint32]0; [void][TW]::SystemParametersInfo(104, 0, [ref]$lines, 0)
# (a table wider than the panel: sixteen columns, so there is something to scroll sideways)
$wide = Join-Path ([IO.Path]::GetTempPath()) "TWIDE.CSV"
$rows = @("dipdir,dip," + ((1..14 | ForEach-Object { "measure$_" }) -join ","))
$src = Get-Content $Data | Select-Object -Skip 1
foreach ($l in $src) { $rows += $l + "," + ((1..14 | ForEach-Object { "12345.$_" }) -join ",") }
Set-Content $wide $rows -Encoding ASCII
$p = Start-Process $Exe -ArgumentList "`"$wide`"" -PassThru
try {
  for ($i = 0; $i -lt 50 -and $p.MainWindowHandle -eq 0; $i++) { Start-Sleep -Milliseconds 200; $p.Refresh() }
  Start-Sleep -Milliseconds 1200
  $h = $p.MainWindowHandle
  [void][TW]::SendMessage($h, 0x0111, [IntPtr]1090, [IntPtr]0)       # (the table: Window > The table, F9 -- IDM_TABLE)
  Start-Sleep -Milliseconds 800
  $t = [TW]::ByClass($h, "StarStereoTable")
  Check ($t -ne 0) "the table's window"
  $v0 = [TW]::GetScrollPos($t, 1)
  Wheel $t -240 0; $v1 = [TW]::GetScrollPos($t, 1)
  $want = if ($lines -eq [uint32]::MaxValue) { -1 } else { 2 * $lines }
  Check ($v0 -eq 0 -and ($v1 -eq $want -or ($want -lt 0 -and $v1 -gt 2))) "two notches down: row $v1 at the top (Windows' $lines lines a notch)"
  Wheel $t -60 0; $v2 = [TW]::GetScrollPos($t, 1)
  Wheel $t -60 0; $v3 = [TW]::GetScrollPos($t, 1)
  Check ($v2 -eq $v1 -and $v3 -gt $v1) "a half notch kept until the next half makes it one ($v1, $v2, $v3)"
  Wheel $t 2400 0; $v4 = [TW]::GetScrollPos($t, 1)
  Check ($v4 -eq 0) "up the wheel: up the table, and no further than its top ($v4)"
  $h0 = [TW]::GetScrollPos($t, 0)
  Wheel $t 120 0 0x020E; $h1 = [TW]::GetScrollPos($t, 0)
  Wheel $t -120 4; $h2 = [TW]::GetScrollPos($t, 0)
  Check ($h1 -eq $h0 + 1 -and $h2 -eq $h1 + 1) "the tilt, and Shift+wheel: a column each ($h0, $h1, $h2)"
} finally { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue; Start-Sleep -Milliseconds 300; Remove-Item $wide -ErrorAction SilentlyContinue }
if ($fails) { "tablewheel: $fails FAILED"; exit 1 } else { "tablewheel: all passed" }
