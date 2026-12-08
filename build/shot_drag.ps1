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
function Click([IntPtr]$h, [int]$x, [int]$y) {
  $d = [W3]::GetDpiForWindow($h) / 96.0
  $lp = [IntPtr]((([int]($y*$d)) -shl 16) -bor ([int]($x*$d) -band 0xFFFF))
  [void][W3]::PostMessage($h, 0x0200, [IntPtr]::Zero, $lp)
  [void][W3]::PostMessage($h, 0x0201, [IntPtr]1, $lp)
  [void][W3]::PostMessage($h, 0x0202, [IntPtr]::Zero, $lp)
}
function Drag([IntPtr]$h, [int]$x1, [int]$y1, [int]$x2, [int]$y2) {
  $d = [W3]::GetDpiForWindow($h) / 96.0
  $p1 = [IntPtr]((([int]($y1*$d)) -shl 16) -bor ([int]($x1*$d) -band 0xFFFF))
  $p2 = [IntPtr]((([int]($y2*$d)) -shl 16) -bor ([int]($x2*$d) -band 0xFFFF))
  [void][W3]::PostMessage($h, 0x0200, [IntPtr]::Zero, $p1)
  [void][W3]::PostMessage($h, 0x0201, [IntPtr]1, $p1)
  Start-Sleep -Milliseconds 120
  [void][W3]::PostMessage($h, 0x0200, [IntPtr]1, $p2)
  Start-Sleep -Milliseconds 120
  [void][W3]::PostMessage($h, 0x0202, [IntPtr]::Zero, $p2)
}
$p = Start-Process -FilePath .\PacketLens.exe -PassThru -RedirectStandardOutput "$env:TEMP\pl_o7.txt" -RedirectStandardError "$env:TEMP\pl_e7.txt"
Start-Sleep -Milliseconds 4200
$main = [W3]::FindByClass([uint32]$p.Id, 'PacketLensMainWindow')
if ($main -eq [IntPtr]::Zero) { Write-Output 'no main'; Stop-Process -Id $p.Id -Force; exit 1 }
Shot $main 'shots/v11_main.png'
Click $main 830 36
Start-Sleep -Milliseconds 1500
$hist = [W3]::FindByClass([uint32]$p.Id, 'PacketLensHistoryWindow')
if ($hist -eq [IntPtr]::Zero) { Write-Output 'no history'; Stop-Process -Id $p.Id -Force; exit 1 }
Drag $hist 174 80 268 80
Start-Sleep -Milliseconds 400
Click $hist 300 170
Start-Sleep -Milliseconds 400
Shot $hist 'shots/v11_colwidth.png'
Write-Output 'colwidth shot ok'
Click $main 744 36
Start-Sleep -Milliseconds 1300
$sess = [W3]::FindByClass([uint32]$p.Id, 'PacketLensSessionWindow')
if ($sess -ne [IntPtr]::Zero) { Shot $sess 'shots/v11_session.png'; Write-Output 'session ok' }
Stop-Process -Id $p.Id -Force