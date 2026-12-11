param([string]$exe, [string]$out, [string]$outMain)
# Opens the settings dialog (via posted click on the gear) and captures it and the main window
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class W {
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern IntPtr FindWindow(string c, string n);
  public struct RECT { public int L, T, R, B; }
}
"@
function Shot($h, $file) {
  $r = New-Object W+RECT
  [W]::GetWindowRect($h, [ref]$r) | Out-Null
  $bmp = New-Object System.Drawing.Bitmap ($r.R - $r.L), ($r.B - $r.T)
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $dc = $g.GetHdc()
  [W]::PrintWindow($h, $dc, 2) | Out-Null
  $g.ReleaseHdc($dc)
  $bmp.Save($file)
}
$p = Start-Process $exe -PassThru
$h = [IntPtr]::Zero
for ($i = 0; $i -lt 50 -and $h -eq [IntPtr]::Zero; $i++) { Start-Sleep -Milliseconds 50; $p.Refresh(); $h = $p.MainWindowHandle }
if ($h -eq [IntPtr]::Zero) { $p.Kill(); throw "cgCalc window of the started process not found" }
Start-Sleep -Milliseconds 300
$lp = [IntPtr]((232 -shl 16) -bor 372)
[W]::PostMessage($h, 0x0201, [IntPtr]1, $lp) | Out-Null
[W]::PostMessage($h, 0x0202, [IntPtr]0, $lp) | Out-Null
Start-Sleep -Milliseconds 800
$d = [W]::FindWindow([NullString]::Value, "cgCalc v1.0 Settings")
Shot $d $out
Shot $h $outMain
$p.Kill()



