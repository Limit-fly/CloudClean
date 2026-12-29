# SPDX-License-Identifier: GPL-3.0-only
# Package the transparent master illustration as a multi-resolution Windows icon.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$assets = Join-Path (Split-Path $PSScriptRoot) 'assets'
$source = [Drawing.Image]::FromFile("$assets/cloudclean.png")
$sizes = 16,20,24,32,40,48,64,96,128,256
$stream = [IO.MemoryStream]::new()
$writer = [IO.BinaryWriter]::new($stream)
$data = [IO.MemoryStream]::new()
try {
    $writer.Write([uint16]0)
    $writer.Write([uint16]1)
    $writer.Write([uint16]$sizes.Length)
    $offset = 6+16*$sizes.Length
    foreach ($n in $sizes) {
        $frame = [Drawing.Bitmap]::new($n,$n)
        $g = [Drawing.Graphics]::FromImage($frame)
        $g.InterpolationMode = 'HighQualityBicubic'
        $g.PixelOffsetMode = 'HighQuality'
        $g.DrawImage($source,0,0,$n,$n)
        $g.Dispose()
        $begin = $data.Length
        $frame.Save($data,[Drawing.Imaging.ImageFormat]::Png)
        $frame.Dispose()
        # In an ICO directory a zero dimension denotes 256 pixels.
        $writer.Write([byte]($n%256))
        $writer.Write([byte]($n%256))
        $writer.Write([uint16]0)
        $writer.Write([uint16]1)
        $writer.Write([uint16]32)
        $writer.Write([uint32]($data.Length-$begin))
        $writer.Write([uint32]($offset+$begin))
    }
    $writer.Write($data.ToArray())
    [IO.File]::WriteAllBytes("$assets/cloudclean.ico",$stream.ToArray())
} finally {
    $writer.Dispose()
    $data.Dispose()
    $source.Dispose()
}
