# SPDX-License-Identifier: MIT
# Copyright (c) 2026 mgsgo
#
# Draws the UsbKmHost program icon and writes res\UsbKmHost.ico (next to this
# script's parent folder). This script is the source of the artwork: edit it
# and run it again instead of editing the .ico file.
#
#   powershell -NoProfile -ExecutionPolicy Bypass -File scripts\make_icon.ps1
#
# Needs only Windows PowerShell 5.1 and System.Drawing (part of Windows).
# The 256 px frame is stored PNG-compressed (Windows Vista and later); the
# smaller frames are stored as 32-bit DIBs with alpha, because the .NET
# Framework icon loader (System.Drawing.Icon, used by WinForms and by tools)
# cannot decode PNG payloads in small frames. Artwork: a rounded badge with a blue-to-green gradient (the
# colours of the tray icons), the letters "KM" and, from 32 px up, a small
# double arrow for "switch between PCs".

param([string]$OutFile = "")

$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing

if ($OutFile -eq "") {
    $OutFile = Join-Path (Split-Path -Parent $PSScriptRoot) "res\UsbKmHost.ico"
}
$outDir = Split-Path -Parent $OutFile
if (-not (Test-Path $outDir)) {
    New-Item -ItemType Directory -Path $outDir | Out-Null
}

function New-RoundedRect([float]$x, [float]$y, [float]$w, [float]$h, [float]$r) {
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    $d = 2 * $r
    $p.AddArc($x, $y, $d, $d, 180, 90)
    $p.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $p.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90)
    $p.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $p.CloseFigure()
    return $p
}

function New-Frame([int]$size) {
    $bmp = New-Object System.Drawing.Bitmap($size, $size, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit
    $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $g.Clear([System.Drawing.Color]::Transparent)

    $s = [float]$size
    # badge: small sizes use the full square so the letters stay large
    if ($size -le 16) { $m = 0.0 } else { $m = [Math]::Max(1.0, $s * 0.04) }
    $radius = $s * 0.22
    $badge = New-RoundedRect $m $m ($s - 2 * $m) ($s - 2 * $m) $radius
    $top = [System.Drawing.Color]::FromArgb(255, 37, 99, 235)     # blue
    $bottom = [System.Drawing.Color]::FromArgb(255, 22, 163, 74)  # green
    $rect = New-Object System.Drawing.RectangleF(0, 0, $s, $s)
    $grad = New-Object System.Drawing.Drawing2D.LinearGradientBrush($rect, $top, $bottom, [float]90)
    $g.FillPath($grad, $badge)
    if ($size -ge 32) {
        # thin darker rim for contrast on light backgrounds
        $penW = [Math]::Max(1.0, $s / 48)
        $rim = New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb(110, 10, 40, 80), $penW)
        $g.DrawPath($rim, $badge)
        $rim.Dispose()
    }

    $white = [System.Drawing.Brushes]::White
    $fmt = New-Object System.Drawing.StringFormat
    $fmt.Alignment = [System.Drawing.StringAlignment]::Center
    $fmt.LineAlignment = [System.Drawing.StringAlignment]::Center
    $fmt.FormatFlags = [System.Drawing.StringFormatFlags]::NoWrap

    if ($size -ge 32) {
        # letters in the upper part, double arrow below
        $font = New-Object System.Drawing.Font("Segoe UI", [float]($s * 0.42), [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Pixel)
        $textBox = New-Object System.Drawing.RectangleF(0, ($s * 0.08), $s, ($s * 0.56))
        $g.DrawString("KM", $font, $white, $textBox, $fmt)
        $font.Dispose()

        $y = $s * 0.76
        $x0 = $s * 0.22
        $x1 = $s * 0.78
        $head = $s * 0.10
        $pen = New-Object System.Drawing.Pen([System.Drawing.Color]::White, [float]([Math]::Max(2.0, $s * 0.065)))
        $pen.StartCap = [System.Drawing.Drawing2D.LineCap]::Round
        $pen.EndCap = [System.Drawing.Drawing2D.LineCap]::Round
        $pen.LineJoin = [System.Drawing.Drawing2D.LineJoin]::Round
        $g.DrawLine($pen, $x0, $y, $x1, $y)
        $g.DrawLines($pen, [System.Drawing.PointF[]]@(
            (New-Object System.Drawing.PointF(($x0 + $head), ($y - $head))),
            (New-Object System.Drawing.PointF($x0, $y)),
            (New-Object System.Drawing.PointF(($x0 + $head), ($y + $head)))))
        $g.DrawLines($pen, [System.Drawing.PointF[]]@(
            (New-Object System.Drawing.PointF(($x1 - $head), ($y - $head))),
            (New-Object System.Drawing.PointF($x1, $y)),
            (New-Object System.Drawing.PointF(($x1 - $head), ($y + $head)))))
        $pen.Dispose()
    } else {
        # 16 and 24 px: letters only. The glyph outlines are scaled to fill
        # the badge width, so "KM" stays as large as the frame allows.
        $path = New-Object System.Drawing.Drawing2D.GraphicsPath
        $family = New-Object System.Drawing.FontFamily("Segoe UI")
        $path.AddString("KM", $family, [int][System.Drawing.FontStyle]::Bold, [float]100,
            (New-Object System.Drawing.PointF(0, 0)), [System.Drawing.StringFormat]::GenericTypographic)
        $bounds = $path.GetBounds()
        $boxW = $s * 0.86
        $boxH = $s * 0.56
        $k = [Math]::Min($boxW / $bounds.Width, $boxH / $bounds.Height)
        $mx = New-Object System.Drawing.Drawing2D.Matrix
        $mx.Translate([float](($s - $bounds.Width * $k) / 2), [float](($s - $bounds.Height * $k) / 2))
        $mx.Scale([float]$k, [float]$k)
        $mx.Translate([float](-$bounds.X), [float](-$bounds.Y))
        $path.Transform($mx)
        $g.FillPath($white, $path)
        $mx.Dispose()
        $family.Dispose()
        $path.Dispose()
    }
    $fmt.Dispose()
    $grad.Dispose()
    $badge.Dispose()
    $g.Dispose()
    return $bmp
}

$sizes = @(16, 24, 32, 48, 64, 256)
# 32-bit DIB icon frame: BITMAPINFOHEADER (height doubled), bottom-up BGRA
# rows, then the 1-bit AND mask (set where the pixel is fully transparent).
function Get-DibFrame([System.Drawing.Bitmap]$bmp) {
    $sz = $bmp.Width
    $rect = New-Object System.Drawing.Rectangle(0, 0, $sz, $sz)
    $data = $bmp.LockBits($rect, [System.Drawing.Imaging.ImageLockMode]::ReadOnly,
        [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $stride = $data.Stride
    $pixels = New-Object byte[] ($stride * $sz)
    [System.Runtime.InteropServices.Marshal]::Copy($data.Scan0, $pixels, 0, $pixels.Length)
    $bmp.UnlockBits($data)

    $maskStride = [int]([Math]::Floor(($sz + 31) / 32) * 4)
    $ms = New-Object System.IO.MemoryStream
    $bw = New-Object System.IO.BinaryWriter($ms)
    $bw.Write([UInt32]40)
    $bw.Write([Int32]$sz)
    $bw.Write([Int32](2 * $sz))
    $bw.Write([UInt16]1)
    $bw.Write([UInt16]32)
    $bw.Write([UInt32]0)
    $bw.Write([UInt32]($sz * $sz * 4 + $maskStride * $sz))
    $bw.Write([Int32]0)
    $bw.Write([Int32]0)
    $bw.Write([UInt32]0)
    $bw.Write([UInt32]0)
    for ($row = $sz - 1; $row -ge 0; $row--) {
        $bw.Write($pixels, $row * $stride, $sz * 4)
    }
    for ($row = $sz - 1; $row -ge 0; $row--) {
        $line = New-Object byte[] $maskStride
        for ($col = 0; $col -lt $sz; $col++) {
            if ($pixels[$row * $stride + $col * 4 + 3] -eq 0) {
                $line[[int][Math]::Floor($col / 8)] = $line[[int][Math]::Floor($col / 8)] -bor (0x80 -shr ($col % 8))
            }
        }
        $bw.Write($line)
    }
    $bw.Flush()
    $bytes = $ms.ToArray()
    $bw.Dispose()
    return ,$bytes
}

$payloads = @()
foreach ($sz in $sizes) {
    $bmp = New-Frame $sz
    if ($sz -ge 256) {
        $ms = New-Object System.IO.MemoryStream
        $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
        $payloads += ,($ms.ToArray())
        $ms.Dispose()
    } else {
        $payloads += ,(Get-DibFrame $bmp)
    }
    $bmp.Dispose()
}

# ICONDIR + ICONDIRENTRY[n] + PNG payloads
$fs = [System.IO.File]::Create($OutFile)
$w = New-Object System.IO.BinaryWriter($fs)
$w.Write([UInt16]0)               # reserved
$w.Write([UInt16]1)               # type: icon
$w.Write([UInt16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
    $sz = $sizes[$i]
    if ($sz -ge 256) { $dim = 0 } else { $dim = $sz }
    $w.Write([Byte]$dim)          # width (0 = 256)
    $w.Write([Byte]$dim)          # height
    $w.Write([Byte]0)             # palette colours
    $w.Write([Byte]0)             # reserved
    $w.Write([UInt16]1)           # colour planes
    $w.Write([UInt16]32)          # bits per pixel
    $w.Write([UInt32]$payloads[$i].Length)
    $w.Write([UInt32]$offset)
    $offset += $payloads[$i].Length
}
foreach ($p in $payloads) {
    $w.Write($p)
}
$w.Flush()
$w.Dispose()
$fs.Dispose()
Write-Output ("wrote {0} ({1} bytes, sizes {2})" -f $OutFile, (Get-Item $OutFile).Length, ($sizes -join "/"))
