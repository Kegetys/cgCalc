# Takes a fixed set of screenshots with shot.ps1, each from a fresh default state (cgCalc.ini next
# to the exe is removed first, and restored at the end). Compare two runs with compare.ps1.
#   baseline.ps1 -exe bin\Debug\cgCalc.exe -out tools\test\out\before
#   -ini <file>: start each shot from this cgCalc.ini instead of the defaults (tools\test\themes\*.ini)
# Not covered: Shift/Ctrl/Alt combinations, hover, live resizing, the drag handle, holding C with the
# mouse, menus, the clipboard.
param([string]$exe = (Join-Path $PSScriptRoot "..\..\bin\Debug\cgCalc.exe"), [string]$out = (Join-Path $PSScriptRoot "out\shots"), [string]$ini = "")
$ErrorActionPreference = "Stop"
$exe = (Resolve-Path $exe).Path
$shot = Join-Path $PSScriptRoot "shot.ps1"
New-Item -ItemType Directory -Force $out | Out-Null
$out = (Resolve-Path $out).Path
$startIni = $ini
if ($startIni) { $startIni = (Resolve-Path $startIni).Path }
$ini = Join-Path (Split-Path $exe) "cgCalc.ini"
$backup = "$ini.baseline-backup"
if (Test-Path $ini) { Copy-Item $ini $backup -Force }

# name = shot.ps1 -seq, optionally ";height" or ";height;width" (window size, default width 360)
# 2nd (157,232), f8 (66,269), f16 (166,269), f32 (279,269), vec3 / vec4 on the vec page (122,315) / (192,315)
# in client coordinates at the default width
$shots = [ordered]@{
  "01-default"   = ""
  "02-stack"     = "k:1``2``3``4.5``"
  "03-2nd"       = "k:1``2``|c:157,232"
  "04-vec"       = "k:1``2``|k:v"
  "05-vec-2nd"   = "k:v|c:157,232"
  "06-int-trunc" = "k:7.5``|k:i"
  "07-hex"       = "k:x|k:ff``a"
  "08-bin"       = "k:b|k:101``11"
  "09-f16"       = "c:157,232|c:166,269|k:1.1``"
  "10-f8-entry"  = "c:157,232|c:66,269|k:0.3``"
  "11-error"     = "k:1``0/"
  "12-cursor"    = "k:123.45|v:37,37"
  "13-sqrt"      = "k:2q"
  "14-h420"      = "k:1``2``3``;420"
  "15-h300"      = "k:1``2``3``;300"
  "16-h200"      = "k:1``2``3``;200"
  "17-h120"      = "k:1``2``3``;120"
  "18-long-x"    = "k:1.23456789e-123``3/"
  "19-wide"      = "k:1``2``3``;360;700"
  "20-wide-hex"  = "k:x|k:1``2``3``;300;800"
  "21-narrow"    = "k:1``2``;700;300"
  "22-key-up"    = "k:1``2``3``|v:38"
  "23-key-down"  = "k:1``2``3``|v:40"
  "24-key-del"   = "k:1``2``|v:46"
  "25-key-esc"   = "k:1``2|v:27"
  "26-f4-f7"     = "k:1``|v:115,118"
  "27-f9"        = "v:120|k:1.1``"
  "28-left-edit" = "k:1.5``|v:37,37"
  "29-home"      = "k:12345|v:36|k:9"
  "30-del-mid"   = "k:12345|v:37,37,46"
  "31-sin-name"  = "k:30s"
  "32-tab-swap"  = "k:1``2``|k:`t"
  "33-f2-esc"    = "v:113|v:27"
  "34-f2-s"      = "v:113|k:0.5s"
  "35-exp-minus" = "k:1e-3``"
  "36-hex-keys"  = "k:x|k:dead``|k:b"
  "37-hold-key"  = "k:2``3|s:*,55|w:700|u:106,55"
  "38-tap-key"   = "k:2``3|s:*,55|u:106,55|w:700"
  "39-vec4-dec"  = "k:1.23456789``2.3456789``3.456789``4.56789``|k:v|c:192,315;700;300"
  "40-vec4-bits" = "v:122|k:1``2``3``4``|k:v|c:192,315|k:b"
  "43-vec3-bits" = "v:122|k:1``2``3``|k:v|c:122,315|k:b"
  "41-inexact"   = "k:1.5``2.5``3``|k:i"
  "42-vec3-hex"  = "k:1``2``3``|k:v|c:122,315|k:x"
}
try {
  foreach ($name in $shots.Keys) {
    $parts = $shots[$name] -split ';'
    $h = 0; if ($parts.Count -gt 1) { $h = [int]$parts[1] }
    $w = 360; if ($parts.Count -gt 2) { $w = [int]$parts[2] }
    if (Test-Path $ini) { Remove-Item $ini -Force }
    if ($startIni) { Copy-Item $startIni $ini }
    & $shot -exe $exe -out (Join-Path $out "$name.png") -seq $parts[0] -height $h -width $w -client
  }
} finally {
  if (Test-Path $ini) { Remove-Item $ini -Force }
  if (Test-Path $backup) { Move-Item $backup $ini -Force }
}
"$($shots.Count) shots in $out"
