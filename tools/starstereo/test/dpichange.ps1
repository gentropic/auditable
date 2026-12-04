# DPICHANGE.PS1 -- STAR93 moved to a monitor of another scale: WM_DPICHANGED (as Windows sends it, the scale and the
# size it suggests), from 96 to 144 dots an inch. The toolbar's height, the status line's and the layers panel's width
# grow by about a half; the table's rows too (its font made again). Only the STAR93 this starts is touched.
#   pwsh -File test/dpichange.ps1 -Exe build\win\STAR93.EXE -Dir build\cmdtest
param([string]$Exe, [string]$Dir)
$Exe = [IO.Path]::GetFullPath($Exe); $Dir = [IO.Path]::GetFullPath($Dir)
Add-Type @"
using System; using System.Text; using System.Runtime.InteropServices;
public static class DC {
  public delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr p, EnumProc f, IntPtr l);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, ref RECT r);
  [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr c);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  public static IntPtr ByClass(IntPtr top, string cls) {
    IntPtr found = IntPtr.Zero;
    EnumChildWindows(top, (h, l) => { var s = new StringBuilder(64); GetClassName(h, s, 64); if (s.ToString() == cls) { found = h; return false; } return true; }, IntPtr.Zero);
    return found;
  }
}
"@
# Per-monitor aware, as STAR93 is: at 1.5x the window can reach onto a monitor of another scale, and a merely
# system-aware reader is then handed that part's rectangles scaled (the status line read 19 pixels high, not 33).
# The thread's context, not the process's: pwsh has set its own already, and a second process-wide one is refused.
try { $pm = [DC]::SetThreadDpiAwarenessContext([IntPtr](-4)) -ne [IntPtr]::Zero } catch { $pm = $false }
if (-not $pm) { [void][DC]::SetProcessDPIAware() }
$fails = 0
function Check($cond, $what) { if ($cond) { "ok    $what" } else { "FAIL  $what"; $script:fails++ } }
function Size($h) { $r = New-Object DC+RECT; [void][DC]::GetWindowRect($h, [ref]$r); return @(($r.R - $r.L), ($r.B - $r.T)) }
$env:STAR93_DPI = "96"; $env:STAR93_CLASSIC = ""
$p = Start-Process $Exe -ArgumentList "JOINTS.CSV FOLD.CSV" -WorkingDirectory $Dir -PassThru
try {
  for ($i = 0; $i -lt 50 -and $p.MainWindowHandle -eq 0; $i++) { Start-Sleep -Milliseconds 200; $p.Refresh() }
  Start-Sleep -Milliseconds 1500
  $h = $p.MainWindowHandle
  $bar = [DC]::ByClass($h, "StarStereoBar"); $st = [DC]::ByClass($h, "StarStereoStatus"); $tree = [DC]::ByClass($h, "StarStereoTree")
  $b0 = Size $bar; $s0 = Size $st; $t0 = Size $tree
  $r = New-Object DC+RECT; [void][DC]::GetWindowRect($h, [ref]$r)
  $n = New-Object DC+RECT; $n.L = $r.L; $n.T = $r.T; $n.R = $r.L + [int](($r.R - $r.L) * 1.5); $n.B = $r.T + [int](($r.B - $r.T) * 1.5)
  [void][DC]::SendMessage($h, 0x02E0, [IntPtr]((144 -shl 16) -bor 144), [ref]$n)
  Start-Sleep -Milliseconds 1200
  $b1 = Size $bar; $s1 = Size $st; $t1 = Size $tree; $w1 = Size $h
  $near = { param($a, $b) [Math]::Abs($b / [double]$a - 1.5) -lt 0.2 }
  Check ([Math]::Abs($w1[0] - ($n.R - $n.L)) -le 2) "the window takes the size Windows suggests ($($w1[0]) x $($w1[1]))"
  Check (& $near $b0[1] $b1[1]) "the toolbar: $($b0[1]) -> $($b1[1]) pixels high"
  Check (& $near $s0[1] $s1[1]) "the status line: $($s0[1]) -> $($s1[1]) pixels high"
  Check (& $near $t0[0] $t1[0]) "the layers panel: $($t0[0]) -> $($t1[0]) pixels wide (the same to the eye)"
} finally { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }
if ($fails) { "dpichange: $fails FAILED"; exit 1 } else { "dpichange: all passed" }
