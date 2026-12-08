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
function TypeText([IntPtr]$h, [string]$s) {
  foreach ($ch in $s.ToCharArray()) {
    [void][W3]::PostMessage($h, 0x0102, [IntPtr][int][char]$ch, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 45
  }
}
$p = Start-Process -FilePath .\PacketLens.exe -PassThru -RedirectStandardOutput "$env:TEMP\pl_o8.txt" -RedirectStandardError "$env:TEMP\pl_e8.txt"
Start-Sleep -Milliseconds 4200
$main = [W3]::FindByClass([uint32]$p.Id, 'PacketLensMainWindow')
if ($main -eq [IntPtr]::Zero) { Write-Output 'no main'; Stop-Process -Id $p.Id -Force; exit 1 }
Click $main 440 86
Start-Sleep -Milliseconds 500
Shot $main 'shots/v11_bpf.png'
TypeText $main 'tcp port 443'
Start-Sleep -Milliseconds 400
[void][W3]::PostMessage($main, 0x0100, [IntPtr]13, [IntPtr]::Zero)
Start-Sleep -Milliseconds 1500
[void][W3]::PostMessage($main, 0x0101, [IntPtr]13, [IntPtr]::Zero)
Start-Sleep -Milliseconds 300
Click $main 1000 500
Start-Sleep -Milliseconds 1200
Shot $main 'shots/v11_bpf_on.png'
Write-Output 'bpf ok'
Stop-Process -Id $p.Id -Force