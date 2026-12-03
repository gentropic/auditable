# SAVEPIC.PS1 -- File > Save the net as a picture, in STAR93: the dialog driven through UI Automation (its controls
# set and pressed, nothing typed into the desktop -- but the dialog takes the focus while it's up). In a folder with a
# dot in its name (save.pic: the name's type is the name's, not the folder's):
#   A, PNG chosen -> A.png, a PNG;  B, Bitmap chosen -> B.bmp, a bitmap;  C.png with Bitmap chosen -> C.png, a PNG
#   (what's typed wins);  A again -> "A.png is there already" -- No leaves it, Yes writes it again.
# Only the STAR93 this starts is touched.
#   pwsh -File test/savepic.ps1 -Exe build\win\STAR93.EXE -Data build\cmdtest\JOINTS.CSV -Work build\savepic
param([string]$Exe, [string]$Data, [string]$Work)
$Exe = [IO.Path]::GetFullPath($Exe); $Data = [IO.Path]::GetFullPath($Data); $Work = [IO.Path]::GetFullPath($Work)
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
Add-Type @"
using System; using System.Runtime.InteropServices;
public static class SP {
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, string l);
  [DllImport("user32.dll")] public static extern IntPtr GetParent(IntPtr h);
  [DllImport("user32.dll")] public static extern int GetDlgCtrlID(IntPtr h);
  [DllImport("user32.dll")] public static extern bool IsWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr h, int id);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, System.Text.StringBuilder s, int n);
  public static string Said(IntPtr box) { var s = new System.Text.StringBuilder(300); GetWindowText(GetDlgItem(box, 0xFFFF), s, 300); return s.ToString(); }
}
"@
$A = [Windows.Automation.AutomationElement]; $T = [Windows.Automation.TreeScope]
$fails = 0
function Check($cond, $what) { if ($cond) { "ok    $what" } else { "FAIL  $what"; $script:fails++ } }
function Find($root, $cond, $scope, $ms = 8000) {
  for ($t = 0; $t -lt $ms; $t += 200) { $e = $root.FindFirst($scope, $cond); if ($e) { return $e }; Start-Sleep -Milliseconds 200 }
  return $null
}
function Prop($p, $v) { New-Object Windows.Automation.PropertyCondition($p, $v) }
# the process's window named so (the Save dialog, or our question: the same title) -- UI Automation shows an owned
# window under its owner, StarStereo's frame, rather than at the top
function TopNamed($pid_, $name, $ms = 8000) {
  $c = New-Object Windows.Automation.AndCondition((Prop $A::ProcessIdProperty $pid_), (Prop $A::NameProperty $name))
  for ($t = 0; $t -lt $ms; $t += 200) {
    $e = $A::RootElement.FindFirst([Windows.Automation.TreeScope]::Children, $c)
    if (-not $e) { $f = $A::RootElement.FindFirst([Windows.Automation.TreeScope]::Children, (Prop $A::ClassNameProperty "StarStereoFrame")); if ($f) { $e = $f.FindFirst([Windows.Automation.TreeScope]::Children, $c) } }
    if ($e) { return $e }
    Start-Sleep -Milliseconds 200
  }
  return $null
}
function Head($path, $n) { if (-not (Test-Path $path)) { return "" }; $b = [IO.File]::ReadAllBytes($path); return [BitConverter]::ToString($b, 0, [Math]::Min($n, $b.Length)) }
$PNG = "89-50-4E-47"; $BM = "42-4D"

$dir = Join-Path $Work "save.pic"
Remove-Item -Recurse -Force $Work -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $dir | Out-Null
Copy-Item $Data $dir
$p = Start-Process $Exe -ArgumentList ([IO.Path]::GetFileName($Data)) -WorkingDirectory $dir -PassThru
# one save: the dialog opened (Save the net as a picture), the name and the type set, Save pressed; then, if asked
# whether to replace, $answer ("Yes" / "No"); returns whether the question was asked
function Save($name, $type, $answer) {          # ($type: 0 PNG, 1 Bitmap -- the list's order)
  [void][SP]::PostMessage($p.MainWindowHandle, 0x0111, [IntPtr]1002, [IntPtr]0)    # WM_COMMAND IDM_SAVEBMP
  $dlg = TopNamed $p.Id "Save the net as a picture"
  if (-not $dlg) { throw "no Save dialog" }
  # (Explorer's dialog shows its controls to UI Automation as bare panes: they're found by it, then set through their
  # windows -- the name's Edit, the type's ComboBox told of the change as a click would, Save as the dialog's IDOK)
  $edit = Find $dlg (New-Object Windows.Automation.AndCondition((Prop $A::AutomationIdProperty "1001"), (Prop $A::ClassNameProperty "Edit"))) ([Windows.Automation.TreeScope]::Descendants)
  [void][SP]::SendMessage([IntPtr]$edit.Current.NativeWindowHandle, 0x000C, [IntPtr]0, (Join-Path $dir $name))   # WM_SETTEXT
  $cb = [IntPtr](Find $dlg (Prop $A::AutomationIdProperty "FileTypeControlHost") ([Windows.Automation.TreeScope]::Descendants)).Current.NativeWindowHandle
  [void][SP]::SendMessage($cb, 0x014E, [IntPtr]$type, [IntPtr]0)                    # CB_SETCURSEL
  foreach ($n in 1, 9, 8) {                          # CBN_SELCHANGE, CBN_SELENDOK, CBN_CLOSEUP: as a pick in the list sends them
    [void][SP]::SendMessage([SP]::GetParent($cb), 0x0111, [IntPtr](($n -shl 16) -bor [SP]::GetDlgCtrlID($cb)), $cb) }
  $dh = [IntPtr]$dlg.Current.NativeWindowHandle
  [void][SP]::PostMessage($dh, 0x0111, [IntPtr]1, [IntPtr]0)                       # IDOK: Save
  for ($t = 0; $t -lt 8000 -and [SP]::IsWindow($dh); $t += 100) { Start-Sleep -Milliseconds 100 }   # (the dialog gone first)
  $q = $null
  if ($answer) {
    $q = TopNamed $p.Id "Save the net as a picture" 4000
    if ($q) {
      # (a message box's words: its static control, 0xFFFF -- UI Automation shows none of them here)
      if ([SP]::Said([IntPtr]$q.Current.NativeWindowHandle) -notmatch "is there already") { $q = $null }
      else { [void][SP]::PostMessage([IntPtr]$q.Current.NativeWindowHandle, 0x0111, [IntPtr]($(if ($answer -eq "Yes") { 6 } else { 7 })), [IntPtr]0) }   # IDYES / IDNO
    }
  }
  Start-Sleep -Milliseconds 1200
  return [bool]$q
}
try {
  for ($i = 0; $i -lt 50 -and $p.MainWindowHandle -eq 0; $i++) { Start-Sleep -Milliseconds 200; $p.Refresh() }
  Start-Sleep -Milliseconds 1500
  [void](Save "A" 0 $null)
  Check ((Head (Join-Path $dir "A.png") 4) -eq $PNG) "A, PNG chosen: A.png, a PNG"
  [void](Save "B" 1 $null)
  Check ((Head (Join-Path $dir "B.bmp") 2) -eq $BM -and -not (Test-Path (Join-Path $dir "B.png"))) "B, Bitmap chosen: B.bmp, a bitmap"
  [void](Save "C.png" 1 $null)
  Check ((Head (Join-Path $dir "C.png") 4) -eq $PNG -and -not (Test-Path (Join-Path $dir "C.png.bmp"))) "C.png, Bitmap chosen: C.png, a PNG (what's typed wins)"
  $t0 = (Get-Item (Join-Path $dir "A.png")).LastWriteTimeUtc
  Start-Sleep -Milliseconds 1100
  $asked = Save "A" 0 "No"
  Check ($asked -and (Get-Item (Join-Path $dir "A.png")).LastWriteTimeUtc -eq $t0) "A again: asked whether to replace A.png; No leaves it"
  $asked = Save "A" 0 "Yes"
  Check ($asked -and (Get-Item (Join-Path $dir "A.png")).LastWriteTimeUtc -gt $t0) "... Yes writes it again"
  Check (-not (Get-ChildItem $Work -Filter "*.png" -File)) "nothing written beside the folder (save.pic's dot not taken for a type)"
} catch { "FAIL  $_"; $fails++ }
finally { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }
if ($fails) { "savepic: $fails FAILED"; exit 1 } else { "savepic: all passed" }
