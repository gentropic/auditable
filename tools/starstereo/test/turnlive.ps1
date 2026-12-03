# TURNLIVE.PS1 -- turning the view with the lattice: the contours on the net while the drag goes on, and nothing counted
# for it -- neither during it nor after the button comes up (the counts are the world's). STAR93 on a document with
# Kamb contours: the rotate tool, a drag across the net in steps (photographed half-way), let go (photographed);
# STARLOG says what was counted when. Then the same on the square grid: no contours during the drag, one count after.
#   pwsh -File test/turnlive.ps1 -Exe build\win\STAR93.EXE -Data build\cmdtest\JOINTS.CSV -Work build\turnlive
param([string]$Exe, [string]$Data, [string]$Work)
$Exe = [IO.Path]::GetFullPath($Exe); $Data = [IO.Path]::GetFullPath($Data); $Work = [IO.Path]::GetFullPath($Work)
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public static class TL {
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindowEx(IntPtr p, IntPtr a, string cls, string t);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  public delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr p, EnumProc f, IntPtr l);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, System.Text.StringBuilder s, int n);
  public static IntPtr ByClass(IntPtr top, string cls) {      // (every descendant, however deep)
    IntPtr found = IntPtr.Zero;
    EnumChildWindows(top, (h, l) => { var s = new System.Text.StringBuilder(64); GetClassName(h, s, 64); if (s.ToString() == cls) { found = h; return false; } return true; }, IntPtr.Zero);
    return found;
  }
}
"@
[void][TL]::SetProcessDPIAware()
$fails = 0
function Check($cond, $what) { if ($cond) { "ok    $what" } else { "FAIL  $what"; $script:fails++ } }
function NetOf($h) { return [TL]::ByClass($h, "StarStereoNet") }   # the net's window
function Shot($w, $out) {
  $r = New-Object TL+RECT; [void][TL]::GetClientRect($w, [ref]$r)
  $b = New-Object System.Drawing.Bitmap ($r.R), ($r.B); $g = [System.Drawing.Graphics]::FromImage($b); $dc = $g.GetHdc()
  [void][TL]::PrintWindow($w, $dc, 1); $g.ReleaseHdc($dc); $b.Save($out); $g.Dispose()
  $n = 0; for ($y = 0; $y -lt $b.Height; $y += 2) { for ($x = 0; $x -lt [Math]::Min($b.Width, $b.Height); $x += 2) { $c = $b.GetPixel($x, $y); if ($c.R -lt 80 -and $c.G -gt 120 -and $c.B -gt 120 -and [Math]::Abs($c.G - $c.B) -lt 60) { $n++ } } }
  $b.Dispose(); return $n                                   # (teal: the 2-sigma line -- no pole is teal)
}
function Session($grid, $tag) {
  $d = Join-Path $Work $tag; New-Item -ItemType Directory -Force $d | Out-Null
  Copy-Item $Data (Join-Path $d "JOINTS.CSV")
  Set-Content (Join-Path $d "T.GCS") "gcs 1`r`ncontour grid $grid`r`ncontour kamb`r`n" -Encoding ASCII
  $log = Join-Path $d "STAR.LOG"; Remove-Item $log -ErrorAction SilentlyContinue
  $env:STARLOG = $log; $env:STAR93_NOFORM = "1"; $env:APPDATA = $d
  $p = Start-Process $Exe -ArgumentList "JOINTS.CSV /RUN T.GCS" -WorkingDirectory $d -PassThru
  for ($i = 0; $i -lt 50 -and $p.MainWindowHandle -eq 0; $i++) { Start-Sleep -Milliseconds 200; $p.Refresh() }
  Start-Sleep -Milliseconds 2500
  $h = $p.MainWindowHandle; $net = NetOf $h
  $r = New-Object TL+RECT; [void][TL]::GetClientRect($net, [ref]$r)
  $cx = [int]($r.B / 2); $cy = [int]($r.B / 2); $step = [int]($r.B / 20)   # (the net: at the left, as wide as the panel is high)
  $before = (Get-Content $log | Where-Object { $_ -match "^count [0-9]+<" }).Count
  [void][TL]::SendMessage($h, 0x0111, [IntPtr]1212, [IntPtr]0)        # the rotate tool
  [void][TL]::SendMessage($net, 0x0201, [IntPtr]1, [IntPtr](($cy -shl 16) -bor $cx))
  for ($k = 1; $k -le 8; $k++) { $x = $cx + $step * $k; [void][TL]::SendMessage($net, 0x0200, [IntPtr]1, [IntPtr](($cy -shl 16) -bor $x)); [void][TL]::SendMessage($net, 0x000F, [IntPtr]0, [IntPtr]0); Start-Sleep -Milliseconds 60 }
  $mid = Shot $net (Join-Path $d "during.png")
  $during = (Get-Content $log | Where-Object { $_ -match "^count [0-9]+<" }).Count
  [void][TL]::SendMessage($net, 0x0202, [IntPtr]0, [IntPtr](($cy -shl 16) -bor ($cx + 8 * $step)))
  Start-Sleep -Milliseconds 2500
  $after = Shot $net (Join-Path $d "after.png")
  $counted = (Get-Content $log | Where-Object { $_ -match "^count [0-9]+<" }).Count
  Stop-Process -Id $p.Id -Force
  return @{ mid = $mid; after = $after; during = $during - $before; afterc = $counted - $during }
}
Remove-Item -Recurse -Force $Work -ErrorAction SilentlyContinue
$L = Session "lattice" "lattice"
Check ($L.mid -gt 50) "the lattice: contours on the net during the drag ($($L.mid) points of the 2-sigma line)"
Check ($L.during -eq 0 -and $L.afterc -eq 0) "the lattice: nothing counted, during the drag ($($L.during)) or after it ($($L.afterc))"
Check ($L.after -gt 50) "the lattice: contours there after it ($($L.after))"
$S = Session "square" "square"
Check ($S.during -eq 0 -and $S.mid -lt 10) "the square grid: nothing counted during the drag ($($S.during)), and no contours on it ($($S.mid))"
Check ($S.afterc -ge 1 -and $S.after -gt 50) "the square grid: counted again after it, in the view as it is ($($S.afterc) counts, $($S.after) points of the 2-sigma line)"
if ($fails) { "turnlive: $fails FAILED"; exit 1 } else { "turnlive: all passed" }
