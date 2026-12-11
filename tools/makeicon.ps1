# cgCalc icon generator
#
# Draws the app icon: a dark rounded frame with two silver panels. The upper panel has a black
# circle with the "cg" letters from cg2.svg, and the lower panel has "CALC" in a heavy font.
# The smallest icons have only the upper panel.
#
# Usage (from any folder):
#   powershell -ExecutionPolicy Bypass -File tools\makeicon.ps1            # writes src\win32\cgCalc.ico
#   powershell -ExecutionPolicy Bypass -File tools\makeicon.ps1 -Preview   # PNG previews only
#   powershell -ExecutionPolicy Bypass -File tools\makeicon.ps1 -Android   # the Android launcher icon
#   powershell -ExecutionPolicy Bypass -File tools\makeicon.ps1 -Linux     # the Linux icons
#
# -Preview writes icon_<size>.png for each size and preview.png (all sizes side by side, at 2x)
# to tools\icon-preview, and does not touch the .ico. Rebuild the project after writing the
# .ico to put the new icon in the exe.
#
# -Android writes the adaptive launcher icon's layers to android\app\src\main\res\mipmap-xxxhdpi:
# ic_launcher_background.png (the panel gradient) and ic_launcher_foreground.png (the circle and
# the letters). The launcher crops the icon to its own shape, so there is no frame and no CALC.
# With -Preview it writes android_*.png to the preview folder instead (android_masked.png: the
# icon as a round launcher shows it).
#
# -Linux writes src\linux\icons\cgcalc-<size>.png (installed to the hicolor icon theme) and
# src\linux\AppIcon.h (the window icon, PNGs compiled into the program). With -Preview the PNGs
# go to the preview folder instead and the header is not written.
#
# Edit the settings below. Sizes and positions are fractions of the icon size, so the same
# values work for every icon size. Colors are "#RRGGBB" or "#AARRGGBB".

param(
    [string]$Out = (Join-Path $PSScriptRoot '..\src\win32\cgCalc.ico'),
    [switch]$Preview,
    [switch]$Android,
    [switch]$Linux,
    [string]$LinuxDir = (Join-Path $PSScriptRoot '..\src\linux'),
    [string]$AndroidDir = (Join-Path $PSScriptRoot '..\android\app\src\main\res\mipmap-xxxhdpi'),
    [string]$PreviewDir = (Join-Path $PSScriptRoot 'icon-preview')
)

# ============================================================================================
# Settings
# ============================================================================================

# Icon sizes stored in the .ico
$Sizes = 16, 24, 32, 48, 64, 256

# --- Frame (the dark rounded square behind everything) ---
$FrameColor     = '#1E1E20'
$FrameRadius    = 0.10      # corner radius
$FrameMargin    = 0.04      # frame width around the panels
$PanelGap       = 0.035     # dark gap between the upper and lower panel

# --- Silver panels ---
$PanelRadius    = 0.06      # corner radius of both panels
$UpperShare     = 0.66      # how much of the inner height the upper panel takes (rest = lower)
# Brushed-metal gradient: colors at positions 0..1 along the gradient, and its angle in degrees
#$SilverColors   = '#C4C6CA', '#96989E', '#D2D4D8', '#A0A2A8'
#$SilverColors   = '#FFFFFF', '#C4C6CA', '#C4C6CA', '#74767A'
$SilverColors   = '#6CE6EA', '#3CC6CA', '#3CC6CA', '#34767A'
$SilverStops    = 0, 0.35, 0.7, 1
$SilverAngle    = 60

# --- Circle in the upper panel ---
$CircleColor    = '#161618'
$CircleSize     = 1.0      # diameter, relative to the upper panel height
$CircleOffsetX  = 0.0       # move the circle, relative to the icon size (+ = right / down)
$CircleOffsetY  = 0.0

# --- "cg" letters ---
$LogoSvg        = Join-Path $PSScriptRoot 'cg3.svg'   # the letters: <path> elements (M L C Z commands); their fill is not used
$LogoSize       = 0.83      # the letters' larger side, relative to the circle diameter
$LogoOffsetX    = -0.01      # move the letters from the circle center, relative to the circle
$LogoOffsetY    = 0.11
$LogoOutline    = 0.00      # dark outline around the letters, relative to the icon size (0 = none)
$LogoMinSize    = 0        # smaller icons show only the circle

# --- "CALC" text in the lower panel ---
$LabelText      = 'CALC'
$LabelFont      = 'Arial Black'
$LabelBold      = $true
$LabelColor     = '#161618'
$LabelWidth     = 0.95      # text width, relative to the panel width (the text is stretched to fit)
$LabelHeight    = 0.80      # text height, relative to the panel height
$LabelOffsetY   = 0.0       # move the text, relative to the panel height (+ = down)
$LabelMinSize   = 0        # smaller icons show the panel without text

# --- Android launcher icon ---
# The layers are 108 dp; the launcher shows about the middle 72 dp (66 dp is safe in every shape).
$AndroidSize    = 432       # pixels (108 dp at xxxhdpi)
$AndroidCircle  = 0.58      # circle diameter, relative to the 108 dp layer (0.61 = the safe zone)

# --- Small icons ---
$LogoOnlyMaxSize = 1000       # icons this size or smaller have only the upper panel ("cg"), filling the frame

# ============================================================================================
# Drawing (no need to edit below this line)
# ============================================================================================

Add-Type -AssemblyName System.Drawing

function Color([string]$hex) {
    $h = $hex.TrimStart('#')
    if ($h.Length -eq 6) { $h = 'FF' + $h }
    return [System.Drawing.Color]::FromArgb([Convert]::ToInt32($h, 16))
}

function RoundRect([single]$x, [single]$y, [single]$w, [single]$h, [single]$r) {
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    $d = [single][Math]::Max(0.01, [Math]::Min(2 * $r, [Math]::Min($w, $h)))
    $p.AddArc($x, $y, $d, $d, 180, 90)
    $p.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $p.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90)
    $p.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $p.CloseFigure()
    return $p
}

function SilverBrush([System.Drawing.RectangleF]$r) {
    $b = New-Object System.Drawing.Drawing2D.LinearGradientBrush $r, (Color $SilverColors[0]), (Color $SilverColors[-1]), ([single]$SilverAngle)
    $blend = New-Object System.Drawing.Drawing2D.ColorBlend $SilverColors.Count
    $blend.Colors = [System.Drawing.Color[]]($SilverColors | ForEach-Object { Color $_ })
    $blend.Positions = [single[]]$SilverStops
    $b.InterpolationColors = $blend
    return $b
}

function FontStyle([bool]$bold, [bool]$italic) {
    $st = [System.Drawing.FontStyle]::Regular
    if ($bold) { $st = $st -bor [System.Drawing.FontStyle]::Bold }
    if ($italic) { $st = $st -bor [System.Drawing.FontStyle]::Italic }
    return [int]$st
}

# Text as a path, centered on (0, 0)
function TextPath([string]$text, [string]$font, [int]$style, [single]$em) {
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    $sf = New-Object System.Drawing.StringFormat
    $sf.Alignment = 'Center'; $sf.LineAlignment = 'Center'
    $p.AddString($text, (New-Object System.Drawing.FontFamily $font), $style, $em, (New-Object System.Drawing.PointF 0, 0), $sf)
    return $p
}

# The <path> elements of an SVG file as one path, in the SVG's own units. Only absolute M L C Z
# commands (what cg2.svg uses); the paths' and groups' transforms are left out (only offsets,
# and the path is centered afterwards anyway).
function SvgPath([string]$file) {
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    $p.FillMode = 'Winding'
    $xml = [xml](Get-Content -Raw -Encoding UTF8 $file)
    foreach ($el in $xml.SelectNodes("//*[local-name()='path']")) {
        $tok = [regex]::Matches($el.d, '[MLCZmlcz]|-?[\d.]+(?:e-?\d+)?') | ForEach-Object { $_.Value }
        $i = 0; $cmd = ''; $cur = $null; $start = $null
        while ($i -lt $tok.Count) {
            if ($tok[$i] -match '^[A-Za-z]$') { $cmd = $tok[$i]; $i++ }
            switch -CaseSensitive ($cmd) {
                'M' { $p.StartFigure(); $cur = New-Object System.Drawing.PointF ([single]$tok[$i]), ([single]$tok[$i + 1]); $start = $cur; $i += 2; $cmd = 'L' }
                'L' { $n = New-Object System.Drawing.PointF ([single]$tok[$i]), ([single]$tok[$i + 1]); $p.AddLine($cur, $n); $cur = $n; $i += 2 }
                'C' {
                    $c1 = New-Object System.Drawing.PointF ([single]$tok[$i]), ([single]$tok[$i + 1])
                    $c2 = New-Object System.Drawing.PointF ([single]$tok[$i + 2]), ([single]$tok[$i + 3])
                    $n = New-Object System.Drawing.PointF ([single]$tok[$i + 4]), ([single]$tok[$i + 5])
                    $p.AddBezier($cur, $c1, $c2, $n); $cur = $n; $i += 6
                }
                'Z' { $p.CloseFigure(); $cur = $start }
                default { throw "SvgPath: unsupported command '$cmd' in $file" }
            }
        }
    }
    return $p
}

function MoveCenterTo($path, [single]$x, [single]$y) {
    $b = $path.GetBounds()
    $mx = New-Object System.Drawing.Drawing2D.Matrix
    $mx.Translate([single]($x - ($b.Left + $b.Width / 2)), [single]($y - ($b.Top + $b.Height / 2)))
    $path.Transform($mx)
}

# The letters from the SVG, centered in the circle and scaled to fit it. They use the same
# silver as the panel (brushRect: the panel's rectangle, so the gradient lines up).
function DrawLogo($g, [single]$cx, [single]$cy, [single]$cd, [single]$f, [System.Drawing.RectangleF]$brushRect) {
    $tp = SvgPath $LogoSvg
    $lb = $tp.GetBounds()
    $sc = [single]($cd * $LogoSize / [Math]::Max($lb.Width, $lb.Height))
    $mx = New-Object System.Drawing.Drawing2D.Matrix
    $mx.Scale($sc, $sc)
    $tp.Transform($mx)
    MoveCenterTo $tp ([single]($cx + $cd * $LogoOffsetX)) ([single]($cy + $cd * $LogoOffsetY))
    if ($LogoOutline -gt 0) {
        $pen = New-Object System.Drawing.Pen (Color $CircleColor), ([single][Math]::Max(1.2, $f * $LogoOutline * 2))
        $pen.LineJoin = 'Round'
        $g.DrawPath($pen, $tp)
    }
    $g.FillPath((SilverBrush $brushRect), $tp)
}

# Android adaptive icon layers: background (gradient) and foreground (circle and letters)
function DrawAndroid([bool]$foreground) {
    $n = $AndroidSize
    $f = [single]$n
    $bmp = New-Object System.Drawing.Bitmap $n, $n, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'
    $g.Clear([System.Drawing.Color]::Transparent)
    $all = New-Object System.Drawing.RectangleF 0, 0, $f, $f
    if (-not $foreground) { $g.FillRectangle((SilverBrush $all), $all) }
    else {
        $cd = [single]($f * $AndroidCircle)
        $cx = [single]($f / 2 + $cd * $CircleOffsetX)
        $cy = [single]($f / 2 + $cd * $CircleOffsetY)
        $g.FillEllipse((New-Object System.Drawing.SolidBrush (Color $CircleColor)), [single]($cx - $cd / 2), [single]($cy - $cd / 2), $cd, $cd)
        DrawLogo $g $cx $cy $cd $f $all
    }
    $g.Dispose()
    return $bmp
}

function DrawIcon([int]$size) {
    $f = [single]$size
    $bmp = New-Object System.Drawing.Bitmap $size, $size, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'
    $g.Clear([System.Drawing.Color]::Transparent)

    # Frame
    $g.FillPath((New-Object System.Drawing.SolidBrush (Color $FrameColor)), (RoundRect 0 0 $f $f ($f * $FrameRadius)))

    # Panel layout
    $m = [single][Math]::Max(1, $f * $FrameMargin)
    $gap = [single][Math]::Max(1, $f * $PanelGap)
    $pw = [single]($f - 2 * $m)
    $logoOnly = $size -le $LogoOnlyMaxSize
    $upH = if ($logoOnly) { [single]($f - 2 * $m) } else { [single](($f - 2 * $m - $gap) * $UpperShare) }
    $loY = [single]($m + $upH + $gap)
    $loH = [single]($f - $m - $loY)
    $pr = [single]($f * $PanelRadius)

    # Upper panel
    $upR = New-Object System.Drawing.RectangleF $m, $m, $pw, $upH
    $g.FillPath((SilverBrush $upR), (RoundRect $m $m $pw $upH $pr))

    # Circle
    $cd = [single]($upH * $CircleSize)
    $cx = [single]($f / 2 + $f * $CircleOffsetX)
    $cy = [single]($m + $upH / 2 + $f * $CircleOffsetY)
    $g.FillEllipse((New-Object System.Drawing.SolidBrush (Color $CircleColor)), [single]($cx - $cd / 2), [single]($cy - $cd / 2), $cd, $cd)

	
    # Letters
    if ($size -ge $LogoMinSize) { DrawLogo $g $cx $cy $cd $f $upR }

    # Lower panel and its text, stretched to the set width and height
    if ($logoOnly) { $g.Dispose(); return $bmp }
    $loR = New-Object System.Drawing.RectangleF $m, $loY, $pw, $loH
    $g.FillPath((SilverBrush $loR), (RoundRect $m $loY $pw $loH $pr))
    if ($size -ge $LabelMinSize) {
        $cp = TextPath $LabelText $LabelFont (FontStyle $LabelBold $false) $loH
        $b = $cp.GetBounds()
        $mx = New-Object System.Drawing.Drawing2D.Matrix
        $mx.Scale([single]($pw * $LabelWidth / $b.Width), [single]($loH * $LabelHeight / $b.Height))
        $cp.Transform($mx)
        MoveCenterTo $cp ([single]($f / 2)) ([single]($loY + $loH / 2 + $loH * $LabelOffsetY))
        $g.FillPath((New-Object System.Drawing.SolidBrush (Color $LabelColor)), $cp)
    }

    $g.Dispose()
    return $bmp
}

if ($Android) {
    $bg = DrawAndroid $false
    $fg = DrawAndroid $true
    if ($Preview) {
        New-Item -ItemType Directory -Force $PreviewDir | Out-Null
        $bg.Save((Join-Path $PreviewDir 'android_background.png'))
        $fg.Save((Join-Path $PreviewDir 'android_foreground.png'))
        # As a round launcher shows it: the middle 72 dp, cropped to a circle
        $v = [int]($AndroidSize * 72 / 108); $o = [single](($AndroidSize - $v) / 2)
        $m = New-Object System.Drawing.Bitmap $v, $v
        $g = [System.Drawing.Graphics]::FromImage($m)
        $g.SmoothingMode = 'AntiAlias'
        $g.Clear([System.Drawing.Color]::FromArgb(255, 60, 60, 60))
        $clip = New-Object System.Drawing.Drawing2D.GraphicsPath
        $clip.AddEllipse(0, 0, $v, $v)
        $g.SetClip($clip)
        $g.DrawImage($bg, -$o, -$o, $AndroidSize, $AndroidSize)
        $g.DrawImage($fg, -$o, -$o, $AndroidSize, $AndroidSize)
        $g.Dispose()
        $m.Save((Join-Path $PreviewDir 'android_masked.png'))
        Write-Host "Android previews written to $PreviewDir"
    }
    else {
        $dir = [System.IO.Path]::GetFullPath($AndroidDir)
        $bg.Save((Join-Path $dir 'ic_launcher_background.png'))
        $fg.Save((Join-Path $dir 'ic_launcher_foreground.png'))
        Write-Host "Android icon written to $dir"
    }
    exit
}

if ($Linux) {
    # Icon theme sizes; the window icon gets the ones up to 128
    $linuxSizes = 16, 24, 32, 48, 64, 128, 256
    $dir = if ($Preview) { $PreviewDir } else { Join-Path ([System.IO.Path]::GetFullPath($LinuxDir)) 'icons' }
    New-Item -ItemType Directory -Force $dir | Out-Null
    $h = New-Object System.Text.StringBuilder
    [void]$h.Append("// The window icon (_NET_WM_ICON) as PNG files. Generated by tools/makeicon.ps1 -Linux: do not edit.`n")
    [void]$h.Append("#pragma once`n`nstruct AppIconPng { int size; const unsigned char* data; unsigned len; };`n")
    $list = @()
    foreach ($s in $linuxSizes) {
        $bmp = DrawIcon $s
        $ms = New-Object System.IO.MemoryStream
        $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
        $bmp.Dispose()
        $d = $ms.ToArray()
        [System.IO.File]::WriteAllBytes((Join-Path $dir "cgcalc-$s.png"), $d)
        if ($s -gt 128) { continue }
        [void]$h.Append("`nstatic const unsigned char kAppIcon$s[] = {")
        for ($i = 0; $i -lt $d.Length; $i++) {
            if ($i % 20 -eq 0) { [void]$h.Append("`n ") }
            [void]$h.Append((' 0x{0:x2},' -f $d[$i]))
        }
        [void]$h.Append("`n};`n")
        $list += "  { $s, kAppIcon$s, sizeof(kAppIcon$s) },"
    }
    [void]$h.Append("`nstatic const AppIconPng kAppIcons[] = {`n" + ($list -join "`n") + "`n};`n")
    if (-not $Preview) {
        $hp = Join-Path ([System.IO.Path]::GetFullPath($LinuxDir)) 'AppIcon.h'
        [System.IO.File]::WriteAllText($hp, $h.ToString(), (New-Object System.Text.UTF8Encoding $false))
    }
    Write-Host "Linux icons written to $dir"
    exit
}

# --- Render all sizes ---
$bitmaps = @{}
foreach ($s in $Sizes) { $bitmaps[$s] = DrawIcon $s }

if ($Preview) {
    New-Item -ItemType Directory -Force $PreviewDir | Out-Null
    foreach ($s in $Sizes) { $bitmaps[$s].Save((Join-Path $PreviewDir "icon_$s.png")) }
    # All sizes side by side at 2x (nearest neighbor, so pixels stay visible) on a gray background
    $small = $Sizes | Where-Object { $_ -le 64 }
    $w = 8; foreach ($s in $small) { $w += $s * 2 + 8 }
    $sheet = New-Object System.Drawing.Bitmap $w, 144
    $g = [System.Drawing.Graphics]::FromImage($sheet)
    $g.Clear([System.Drawing.Color]::FromArgb(255, 60, 60, 60))
    $g.InterpolationMode = 'NearestNeighbor'
    $g.PixelOffsetMode = 'Half'
    $x = 8
    foreach ($s in $small) { $g.DrawImage($bitmaps[$s], (New-Object System.Drawing.Rectangle $x, 8, ($s * 2), ($s * 2))); $x += $s * 2 + 8 }
    $g.Dispose()
    $sheet.Save((Join-Path $PreviewDir 'preview.png'))
    Write-Host "Previews written to $PreviewDir"
}
else {
    # .ico with PNG-compressed images
    $pngs = foreach ($s in $Sizes) {
        $ms = New-Object System.IO.MemoryStream
        $bitmaps[$s].Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
        , $ms.ToArray()
    }
    $path = [System.IO.Path]::GetFullPath($Out)
    $fs = [System.IO.File]::Create($path)
    $bw = New-Object System.IO.BinaryWriter $fs
    $bw.Write([UInt16]0); $bw.Write([UInt16]1); $bw.Write([UInt16]$Sizes.Count)
    $offset = 6 + 16 * $Sizes.Count
    for ($i = 0; $i -lt $Sizes.Count; $i++) {
        $s = $Sizes[$i]; $d = $pngs[$i]
        $bw.Write([byte]($s % 256)); $bw.Write([byte]($s % 256)); $bw.Write([byte]0); $bw.Write([byte]0)
        $bw.Write([UInt16]1); $bw.Write([UInt16]32); $bw.Write([UInt32]$d.Length); $bw.Write([UInt32]$offset)
        $offset += $d.Length
    }
    foreach ($d in $pngs) { $bw.Write($d) }
    $bw.Close()
    Write-Host "Icon written to $path"
}
foreach ($b in $bitmaps.Values) { $b.Dispose() }
