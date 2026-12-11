# Compares the PNGs of two baseline.ps1 runs pixel by pixel.
#   compare.ps1 -a tools\test\out\before -b tools\test\out\after
# Prints each image with the number of differing pixels; exit code 1 if any differ.
param([string]$a, [string]$b)
Add-Type -AssemblyName System.Drawing
$bad = 0
foreach ($fa in Get-ChildItem $a -Filter *.png | Sort-Object Name) {
  $fb = Join-Path $b $fa.Name
  if (-not (Test-Path $fb)) { "{0,-20} missing" -f $fa.Name; $bad++; continue }
  $ia = New-Object System.Drawing.Bitmap $fa.FullName
  $ib = New-Object System.Drawing.Bitmap $fb
  if ($ia.Width -ne $ib.Width -or $ia.Height -ne $ib.Height) {
    "{0,-20} size {1}x{2} vs {3}x{4}" -f $fa.Name, $ia.Width, $ia.Height, $ib.Width, $ib.Height; $bad++
  } else {
    $rect = New-Object System.Drawing.Rectangle 0, 0, $ia.Width, $ia.Height
    $fmt = [System.Drawing.Imaging.PixelFormat]::Format32bppArgb
    $da = $ia.LockBits($rect, 'ReadOnly', $fmt); $db = $ib.LockBits($rect, 'ReadOnly', $fmt)
    $n = $da.Stride * $ia.Height
    $ba = New-Object byte[] $n; $bb = New-Object byte[] $n
    [System.Runtime.InteropServices.Marshal]::Copy($da.Scan0, $ba, 0, $n)
    [System.Runtime.InteropServices.Marshal]::Copy($db.Scan0, $bb, 0, $n)
    $ia.UnlockBits($da); $ib.UnlockBits($db)
    $diff = 0
    for ($i = 0; $i -lt $n; $i += 4) {
      if ($ba[$i] -ne $bb[$i] -or $ba[$i+1] -ne $bb[$i+1] -or $ba[$i+2] -ne $bb[$i+2]) { $diff++ }
    }
    "{0,-20} {1}" -f $fa.Name, $(if ($diff) { "$diff pixels differ" } else { "same" })
    if ($diff) { $bad++ }
  }
  $ia.Dispose(); $ib.Dispose()
}
if ($bad) { "$bad differ"; exit 1 } else { "all same" }
