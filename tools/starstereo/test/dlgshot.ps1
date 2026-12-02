# DLGSHOT.PS1 -- a dialog of StarStereo 93's photographed from the screen, as it is shown (PrintWindow, wincap.ps1's
# way, gets the Vista Open/Save dialogs and the task dialogs black: they are composed by the DWM). STAR93 started on
# a file, a key posted to it to bring the dialog up, then the foreground window -- the dialog -- copied from the
# screen; Esc, and STAR93 closed by its PID.
#   powershell -File dlgshot.ps1 -Exe STAR93.EXE -File JOINTS.CSV -Keys F2 -Out open.png [-Wait 2500] [-Pre 1047]
#   (-Keys F2, ESC, CTRL+N -- posted keys; or CMD:1070, a menu command posted)
#   (-Pre: a menu command sent first -- e.g. one that makes the document changed, for the "Save the changes?" question)
param([string]$Exe, [string]$File = "", [string]$Keys = "F2", [string]$Out, [int]$Wait = 2500, [int]$Pre = 0)
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public static class D {
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("dwmapi.dll")] public static extern int DwmGetWindowAttribute(IntPtr h, int a, out RECT r, int size);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
}
"@
[void][D]::SetProcessDPIAware()
$vk = @{ F2 = 0x71; ESC = 0x1B; N = 0x4E }
$p = Start-Process -FilePath $Exe -ArgumentList $File -PassThru
for ($i = 0; $i -lt 50 -and $p.MainWindowHandle -eq 0; $i++) { Start-Sleep -Milliseconds 200; $p.Refresh() }
$h = $p.MainWindowHandle
if ($h -eq 0) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue; Write-Error "no window"; exit 1 }
Start-Sleep -Milliseconds 800
[void][D]::SetForegroundWindow($h)
if ($Pre) { [void][D]::SendMessage($h, 0x111, [IntPtr]$Pre, [IntPtr]0); Start-Sleep -Milliseconds 400 }
if ($Keys -like 'CMD:*') {                           # (a menu command, posted: a dialog it brings up doesn't hold this script)
  [void][D]::PostMessage($h, 0x111, [IntPtr][int]$Keys.Substring(4), [IntPtr]0)
} elseif ($Keys -like 'CTRL+*') {
  $c = $vk[$Keys.Substring(5)]
  [void][D]::PostMessage($h, 0x100, [IntPtr]0x11, [IntPtr]0x001D0001); [void][D]::PostMessage($h, 0x100, [IntPtr]$c, [IntPtr]0x00010001)
  [void][D]::PostMessage($h, 0x101, [IntPtr]$c, [IntPtr]0xC0010001); [void][D]::PostMessage($h, 0x101, [IntPtr]0x11, [IntPtr]0xC01D0001)
} else {
  $c = $vk[$Keys]
  [void][D]::PostMessage($h, 0x100, [IntPtr]$c, [IntPtr]0x00010001); [void][D]::PostMessage($h, 0x101, [IntPtr]$c, [IntPtr]0xC0010001)
}
Start-Sleep -Milliseconds $Wait
$f = [D]::GetForegroundWindow()
$fp = [uint32]0; [void][D]::GetWindowThreadProcessId($f, [ref]$fp)
if ($fp -ne $p.Id) {                                  # (only STAR93's own window: never another program's, and no key to it)
  Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
  Write-Error "the window in front isn't STAR93's: nothing taken"; exit 1
}
$r = New-Object D+RECT
[void][D]::DwmGetWindowAttribute($f, 9, [ref]$r, 16)
$w = $r.R - $r.L; $ht = $r.B - $r.T
$bmp = New-Object System.Drawing.Bitmap $w, $ht
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.CopyFromScreen($r.L, $r.T, 0, 0, (New-Object System.Drawing.Size $w, $ht))
$bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
$g.Dispose(); $bmp.Dispose()
[void][D]::PostMessage($f, 0x100, [IntPtr]0x1B, [IntPtr]0x00010001); [void][D]::PostMessage($f, 0x101, [IntPtr]0x1B, [IntPtr]0xC0010001)
Start-Sleep -Milliseconds 500
Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
Write-Output $Out
