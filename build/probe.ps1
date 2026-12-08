Add-Type -TypeDefinition @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public class Q {
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string c, string n);
}
'@
$p = Get-Process PacketLens -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $p) { Write-Output 'not running'; exit }
$h = $p.MainWindowHandle
Write-Output ('handle=' + $h + ' title=' + $p.MainWindowTitle)
$sb = New-Object System.Text.StringBuilder 256
[void][Q]::GetClassName($h, $sb, 256)
Write-Output ('class=' + $sb.ToString())
$f = [Q]::FindWindow('PacketLensMainWindow', $null)
Write-Output ('find=' + $f)