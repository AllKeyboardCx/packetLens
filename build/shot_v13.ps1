$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public struct RECT { public int Left, Top, Right, Bottom; }
public class W4 {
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
[void][W4]::SetProcessDpiAwarenessContext([IntPtr]-4)
function Shot([IntPtr]$h, [string]$path) {
  $r = New-Object RECT
  [void][W4]::GetWindowRect($h, [ref]$r)
  $bmp = New-Object System.Drawing.Bitmap(($r.Right-$r.Left), ($r.Bottom-$r.Top))
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $hdc = $g.GetHdc()
  [void][W4]::PrintWindow($h, $hdc, 2)
  $g.ReleaseHdc($hdc)
  $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
  $g.Dispose(); $bmp.Dispose()
}
function MakeLp([IntPtr]$h, [int]$x, [int]$y) {
  $d = [W4]::GetDpiForWindow($h) / 96.0
  return [IntPtr]((([int]($y*$d)) -shl 16) -bor ([int]($x*$d) -band 0xFFFF))
}
function Click([IntPtr]$h, [int]$x, [int]$y) {
  $lp = MakeLp $h $x $y
  [void][W4]::PostMessage($h, 0x0200, [IntPtr]::Zero, $lp)
  [void][W4]::PostMessage($h, 0x0201, [IntPtr]1, $lp)
  Start-Sleep -Milliseconds 90
  [void][W4]::PostMessage($h, 0x0202, [IntPtr]::Zero, $lp)
}
function Drag([IntPtr]$h, [int]$x1, [int]$y1, [int]$x2, [int]$y2) {
  $lp1 = MakeLp $h $x1 $y1
  [void][W4]::PostMessage($h, 0x0200, [IntPtr]::Zero, $lp1)
  [void][W4]::PostMessage($h, 0x0201, [IntPtr]1, $lp1)
  Start-Sleep -Milliseconds 120
  $steps = 6
  for ($i = 1; $i -le $steps; $i++) {
    $x = [int]($x1 + ($x2-$x1) * $i / $steps)
    $y = [int]($y1 + ($y2-$y1) * $i / $steps)
    [void][W4]::PostMessage($h, 0x0200, [IntPtr]1, (MakeLp $h $x $y))
    Start-Sleep -Milliseconds 40
  }
  [void][W4]::PostMessage($h, 0x0202, [IntPtr]::Zero, (MakeLp $h $x2 $y2))
}
function EditText([IntPtr]$h) {
  $e = [W4]::FindWindowEx($h, [IntPtr]::Zero, 'Edit', $null)
  if ($e -eq [IntPtr]::Zero) { return '<no edit>' }
  $sb = New-Object System.Text.StringBuilder 512
  [void][W4]::SendMessage($e, 0x000D, [IntPtr]512, $sb)
  return $sb.ToString()
}
$p = Start-Process -FilePath .\PacketLens.exe -PassThru -RedirectStandardOutput "$env:TEMP\pl_o13.txt" -RedirectStandardError "$env:TEMP\pl_e13.txt"
Start-Sleep -Milliseconds 6000
$main = [W4]::FindByClass([uint32]$p.Id, 'PacketLensMainWindow')
if ($main -eq [IntPtr]::Zero) { Write-Output 'no main'; Stop-Process -Id $p.Id -Force; exit 1 }
Drag $main 380 400 640 440
Start-Sleep -Milliseconds 500
Shot $main 'shots\v13_chart_select.png'
Write-Output 'main chart shot'
Click $main 830 36
Start-Sleep -Milliseconds 1800
$hist = [W4]::FindByClass([uint32]$p.Id, 'PacketLensHistoryWindow')
if ($hist -eq [IntPtr]::Zero) { Write-Output 'no history'; Stop-Process -Id $p.Id -Force; exit 1 }
Click $hist 60 33
Start-Sleep -Milliseconds 300
Click $hist 60 106
Start-Sleep -Milliseconds 300
Click $hist 60 33
Start-Sleep -Milliseconds 300
Click $hist 60 134
Start-Sleep -Milliseconds 300
Click $hist 60 33
Start-Sleep -Milliseconds 400
Shot $hist 'shots\v13_filter_history.png'
Write-Output 'filter history shot'
Click $hist 600 300
Start-Sleep -Milliseconds 300
Click $hist 300 120
Start-Sleep -Milliseconds 400
Click $hist 200 590
Start-Sleep -Milliseconds 900
Write-Output ('history edit after field click: ' + (EditText $hist))
Shot $hist 'shots\v13_field_filter.png'
Click $main 744 36
Start-Sleep -Milliseconds 1800
$sess = [W4]::FindByClass([uint32]$p.Id, 'PacketLensSessionWindow')
if ($sess -eq [IntPtr]::Zero) { Write-Output 'no session'; Stop-Process -Id $p.Id -Force; exit 1 }
Click $sess 300 125
Start-Sleep -Milliseconds 800
Shot $sess 'shots\v13_session_timeline.png'
Write-Output 'session timeline shot'
Click $hist 780 33
Start-Sleep -Milliseconds 900
$dlg = [W4]::FindByClass([uint32]$p.Id, '#32770')
if ($dlg -ne [IntPtr]::Zero) {
  [void][W4]::PostMessage($dlg, 0x0111, [IntPtr]1, [IntPtr]::Zero)
  Start-Sleep -Milliseconds 1200
  Write-Output 'save dialog accepted'
} else {
  Write-Output 'no save dialog'
}
$f = Get-ChildItem -Path . -Filter 'packetlens-*.pcap' | Sort-Object LastWriteTime -Descending | Select-Object -First 1
if ($f) {
  $bytes = [System.IO.File]::ReadAllBytes($f.FullName)
  $off = 24; $cnt = 0
  while ($off + 16 -le $bytes.Length) {
    $incl = [BitConverter]::ToUInt32($bytes, $off + 8)
    $off += 16 + $incl
    $cnt++
  }
  Write-Output ("exported pcap: " + $f.Name + " bytes=" + $bytes.Length + " frames=" + $cnt)
  Remove-Item $f.FullName -Force
} else { Write-Output 'no exported pcap found' }
Shot $hist 'shots\v13_pcap_export.png'
Stop-Process -Id $p.Id -Force
Write-Output 'v13 shots done'