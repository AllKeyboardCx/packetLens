$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public struct RECT { public int Left, Top, Right, Bottom; }
public class W3 {
  public delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr v);
  [DllImport("user32.dll")] static extern bool EnumWindows(EnumProc cb, IntPtr l);
  [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
  [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr h);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string cls, string title);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, StringBuilder l);
  public static IntPtr FindByClass(uint pid, string cls) {
    IntPtr found = IntPtr.Zero;
    EnumWindows(delegate(IntPtr h, IntPtr l) {
      uint wp; GetWindowThreadProcessId(h, out wp);
      if (wp == pid) {
        StringBuilder sb = new StringBuilder(256);
        GetClassName(h, sb, 256);
        if (sb.ToString() == cls) { found = h; return false; }
      }
      return true;
    }, IntPtr.Zero);
    return found;
  }
}
'@
[void][W3]::SetProcessDpiAwarenessContext([IntPtr]-4)
function Shot([IntPtr]$h, [string]$path) {
  $r = New-Object RECT
  [void][W3]::GetWindowRect($h, [ref]$r)
  $bmp = New-Object System.Drawing.Bitmap(($r.Right-$r.Left), ($r.Bottom-$r.Top))
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $hdc = $g.GetHdc()
  [void][W3]::PrintWindow($h, $hdc, 2)
  $g.ReleaseHdc($hdc)
  $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
  $g.Dispose(); $bmp.Dispose()
}
function MakeLp([IntPtr]$h, [int]$x, [int]$y) {
  $d = [W3]::GetDpiForWindow($h) / 96.0
  return [IntPtr]((([int]($y*$d)) -shl 16) -bor ([int]($x*$d) -band 0xFFFF))
}
function Move([IntPtr]$h, [int]$x, [int]$y) { [void][W3]::PostMessage($h, 0x0200, [IntPtr]::Zero, (MakeLp $h $x $y)) }
function Click([IntPtr]$h, [int]$x, [int]$y) {
  $lp = MakeLp $h $x $y
  [void][W3]::PostMessage($h, 0x0200, [IntPtr]::Zero, $lp)
  [void][W3]::PostMessage($h, 0x0201, [IntPtr]1, $lp)
  Start-Sleep -Milliseconds 80
  [void][W3]::PostMessage($h, 0x0202, [IntPtr]::Zero, $lp)
}
function RClick([IntPtr]$h, [int]$x, [int]$y) {
  $lp = MakeLp $h $x $y
  [void][W3]::PostMessage($h, 0x0200, [IntPtr]::Zero, $lp)
  [void][W3]::PostMessage($h, 0x0204, [IntPtr]2, $lp)
  Start-Sleep -Milliseconds 80
  [void][W3]::PostMessage($h, 0x0205, [IntPtr]::Zero, $lp)
}
function EditText([IntPtr]$h) {
  $e = [W3]::FindWindowEx($h, [IntPtr]::Zero, 'Edit', $null)
  if ($e -eq [IntPtr]::Zero) { return '<no edit>' }
  $sb = New-Object System.Text.StringBuilder 512
  [void][W3]::SendMessage($e, 0x000D, [IntPtr]512, $sb)
  return $sb.ToString()
}

$p = Start-Process -FilePath .\PacketLens.exe -PassThru -RedirectStandardOutput "$env:TEMP\pl_o9.txt" -RedirectStandardError "$env:TEMP\pl_e9.txt"
Start-Sleep -Milliseconds 4500
$main = [W3]::FindByClass([uint32]$p.Id, 'PacketLensMainWindow')
if ($main -eq [IntPtr]::Zero) { Write-Output 'no main'; Stop-Process -Id $p.Id -Force; exit 1 }
Click $main 744 36
Start-Sleep -Milliseconds 1500
$sess = [W3]::FindByClass([uint32]$p.Id, 'PacketLensSessionWindow')
if ($sess -eq [IntPtr]::Zero) { Write-Output 'no session'; Stop-Process -Id $p.Id -Force; exit 1 }
RClick $sess 300 125
Start-Sleep -Milliseconds 400
Shot $sess 'shots\v12_session_menu.png'
Write-Output 'session menu shot'
Click $sess 422 149
Start-Sleep -Milliseconds 1200
$hist = [W3]::FindByClass([uint32]$p.Id, 'PacketLensHistoryWindow')
if ($hist -eq [IntPtr]::Zero) { Write-Output 'history did not open'; Stop-Process -Id $p.Id -Force; exit 1 }
Write-Output ('history edit after session filter: ' + (EditText $hist))
Shot $hist 'shots\v12_history_filtered.png'
RClick $hist 300 95
Start-Sleep -Milliseconds 400
Shot $hist 'shots\v12_history_menu.png'
Write-Output 'history menu shot'
Click $hist 600 300
Start-Sleep -Milliseconds 300
Click $hist 60 33
Start-Sleep -Milliseconds 400
Shot $hist 'shots\v12_preset_open.png'
Click $hist 60 106
Start-Sleep -Milliseconds 600
Write-Output ('history edit after preset TCP: ' + (EditText $hist))
Shot $hist 'shots\v12_preset_applied.png'
Stop-Process -Id $p.Id -Force
Write-Output 'v12 shots done'