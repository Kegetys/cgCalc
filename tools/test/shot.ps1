param([string]$exe, [string]$out, [string]$seq = "", [int]$height = 0, [int]$width = 360, [switch]$client)
# -client: save only the client area (the title bar changes with focus)
# seq: items separated by '|': "k:text" sends chars (` = Enter), "c:x,y" clicks client coords,
# "v:vk,..." key down+up, "s:char,scan" a char with a scan code, "u:vk,scan" key up, "w:ms" waits
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class W {
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern IntPtr FindWindow(string c, string n);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
  public struct POINT { public int X, Y; }
  [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr a, int x, int y, int cx, int cy, uint f);
  public struct RECT { public int L, T, R, B; }
}
"@
$p = Start-Process $exe -PassThru
$h = [IntPtr]::Zero
for ($i = 0; $i -lt 50 -and $h -eq [IntPtr]::Zero; $i++) { Start-Sleep -Milliseconds 50; $p.Refresh(); $h = $p.MainWindowHandle }
if ($h -eq [IntPtr]::Zero) { $p.Kill(); throw "cgCalc window of the started process not found" }
Start-Sleep -Milliseconds 300
foreach ($item in ($seq -split '\|')) {
  if ($item.StartsWith("k:")) {
    foreach ($ch in $item.Substring(2).ToCharArray()) {
      $c = [int]$ch
      if ($ch -eq '`') { $c = 13 }
      [W]::SendMessage($h, 0x0102, [IntPtr]$c, [IntPtr]0) | Out-Null
    }
  } elseif ($item.StartsWith("v:")) {
    foreach ($vk in ($item.Substring(2) -split ',')) {
      [W]::SendMessage($h, 0x0100, [IntPtr][int]$vk, [IntPtr]0) | Out-Null
      [W]::SendMessage($h, 0x0101, [IntPtr][int]$vk, [IntPtr]0) | Out-Null
    }
  } elseif ($item.StartsWith("s:")) {
    # s:char,scan  one WM_CHAR with a scan code (a key the app can see held), e.g. s:*,55
    $a = $item.Substring(2) -split ','
    [W]::SendMessage($h, 0x0102, [IntPtr][int][char]$a[0], [IntPtr]([int]$a[1] -shl 16)) | Out-Null
  } elseif ($item.StartsWith("u:")) {
    # u:vk,scan  WM_KEYUP of that key
    $a = $item.Substring(2) -split ','
    [W]::SendMessage($h, 0x0101, [IntPtr][int]$a[0], [IntPtr](([int]$a[1] -shl 16) -bor 0xC0000001)) | Out-Null
  } elseif ($item.StartsWith("w:")) {
    Start-Sleep -Milliseconds ([int]$item.Substring(2))
  } elseif ($item.StartsWith("r:")) {
    $xy = $item.Substring(2) -split ','
    $lp = [IntPtr](([int]$xy[1] -shl 16) -bor [int]$xy[0])
    [W]::SendMessage($h, 0x0204, [IntPtr]2, $lp) | Out-Null
    [W]::SendMessage($h, 0x0205, [IntPtr]0, $lp) | Out-Null
  } elseif ($item.StartsWith("m:")) {
    # m:x,y,n  mouse wheel n notches (+ = away from the user) at client x,y
    $a = $item.Substring(2) -split ','
    $pt = New-Object W+POINT
    $pt.X = [int]$a[0]; $pt.Y = [int]$a[1]
    [W]::ClientToScreen($h, [ref]$pt) | Out-Null
    $lp = [IntPtr]((($pt.Y -band 0xFFFF) -shl 16) -bor ($pt.X -band 0xFFFF))
    [W]::SendMessage($h, 0x020A, [IntPtr]((([int]$a[2] * 120) -band 0xFFFF) -shl 16), $lp) | Out-Null
  } elseif ($item.StartsWith("d:")) {
    # d:x,y0,y1  left-button drag from client x,y0 to x,y1 (in steps)
    $a = $item.Substring(2) -split ','
    $x = [int]$a[0]; $y0 = [int]$a[1]; $y1 = [int]$a[2]
    [W]::SendMessage($h, 0x0201, [IntPtr]1, [IntPtr](($y0 -shl 16) -bor $x)) | Out-Null
    for ($k = 1; $k -le 10; $k++) {
      $y = [int]($y0 + ($y1 - $y0) * $k / 10)
      [W]::SendMessage($h, 0x0200, [IntPtr]1, [IntPtr](($y -shl 16) -bor $x)) | Out-Null
    }
    [W]::SendMessage($h, 0x0202, [IntPtr]0, [IntPtr](($y1 -shl 16) -bor $x)) | Out-Null
  } elseif ($item.StartsWith("h:")) {
    # h:x,y  mouse move (no button) to client x,y: hover
    $xy = $item.Substring(2) -split ','
    [W]::SendMessage($h, 0x0200, [IntPtr]0, [IntPtr](([int]$xy[1] -shl 16) -bor [int]$xy[0])) | Out-Null
  } elseif ($item.StartsWith("b:")) {
    # b:x,y  double-click at client x,y
    $xy = $item.Substring(2) -split ','
    $lp = [IntPtr](([int]$xy[1] -shl 16) -bor [int]$xy[0])
    [W]::SendMessage($h, 0x0201, [IntPtr]1, $lp) | Out-Null
    [W]::SendMessage($h, 0x0202, [IntPtr]0, $lp) | Out-Null
    [W]::SendMessage($h, 0x0203, [IntPtr]1, $lp) | Out-Null
    [W]::SendMessage($h, 0x0202, [IntPtr]0, $lp) | Out-Null
  } elseif ($item.StartsWith("c:")) {
    $xy = $item.Substring(2) -split ','
    $lp = [IntPtr](([int]$xy[1] -shl 16) -bor [int]$xy[0])
    [W]::SendMessage($h, 0x0201, [IntPtr]1, $lp) | Out-Null
    [W]::SendMessage($h, 0x0202, [IntPtr]0, $lp) | Out-Null
  }
}
if ($height -gt 0) { [W]::SetWindowPos($h, [IntPtr]::Zero, 0, 0, $width, $height, 0x16) | Out-Null }
Start-Sleep -Milliseconds 300
$r = New-Object W+RECT
[W]::GetWindowRect($h, [ref]$r) | Out-Null
$bmp = New-Object System.Drawing.Bitmap ($r.R - $r.L), ($r.B - $r.T)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$dc = $g.GetHdc()
[W]::PrintWindow($h, $dc, 2) | Out-Null
$g.ReleaseHdc($dc)
if ($client) {
  $cr = New-Object W+RECT
  [W]::GetClientRect($h, [ref]$cr) | Out-Null
  $pt = New-Object W+POINT
  [W]::ClientToScreen($h, [ref]$pt) | Out-Null
  $crop = New-Object System.Drawing.Rectangle ($pt.X - $r.L), ($pt.Y - $r.T), $cr.R, $cr.B
  $c = $bmp.Clone($crop, $bmp.PixelFormat)
  $bmp.Dispose(); $bmp = $c
}
$bmp.Save($out)
$p.CloseMainWindow() | Out-Null
$p.WaitForExit(3000) | Out-Null


