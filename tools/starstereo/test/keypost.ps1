# KEYPOST.PS1 -- a key posted to a program's main window (WM_KEYDOWN then WM_KEYUP), never typed into the desktop:
#   powershell -File keypost.ps1 -ProcId 1234 -Vk 27          (27 = Esc)
param([int]$ProcId, [int]$Vk)
Add-Type @"
using System; using System.Runtime.InteropServices;
public static class KP {
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
}
"@
$h = (Get-Process -Id $ProcId).MainWindowHandle
if ($h -eq [IntPtr]::Zero) { Write-Output "no window"; exit 1 }
[void][KP]::PostMessage($h, 0x100, [IntPtr]$Vk, [IntPtr]0x00010001)
[void][KP]::PostMessage($h, 0x101, [IntPtr]$Vk, [IntPtr]0xC0010001)
