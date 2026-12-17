# Genera, a partir de los PNG de 2048 px, los iconos y las imagenes del asistente de Inno Setup.
#   powershell -ExecutionPolicy Bypass -File Resources\logo\generar-imagenes.ps1
Add-Type -AssemblyName System.Drawing
$d = $PSScriptRoot
$blanco = [Drawing.Image]::FromFile("$d\TxSound-logo-blanco-2048.png")
$negro = [Drawing.Image]::FromFile("$d\TxSound-logo-negro-2048.png")
$oscuro = [Drawing.Color]::FromArgb(255, 0x14, 0x17, 0x1b)
$circulo = New-Object Drawing.RectangleF 181, 171, 1700, 1700     # el dibujo, sin margenes
$faders = New-Object Drawing.RectangleF 780, 406, 488, 488        # solo el simbolo (tamanos pequenos)

function Nuevo($w, $h, $formato) {
    $b = New-Object Drawing.Bitmap $w, $h, $formato
    $g = [Drawing.Graphics]::FromImage($b)
    $g.InterpolationMode = 'HighQualityBicubic'; $g.PixelOffsetMode = 'HighQuality'; $g.SmoothingMode = 'AntiAlias'
    return $b, $g
}
function Pinta($g, $img, $x, $y, $lado, $origen) {
    $g.DrawImage($img, (New-Object Drawing.RectangleF $x, $y, $lado, $lado), $origen, [Drawing.GraphicsUnit]::Pixel)
}
function Icono($n) {
    $b, $g = Nuevo $n $n 'Format32bppArgb'
    $br = New-Object Drawing.SolidBrush $oscuro
    if ($n -ge 64) { $g.FillEllipse($br, 0, 0, $n - 1, $n - 1); Pinta $g $blanco ($n * 0.02) ($n * 0.02) ($n * 0.96) $circulo }
    else { $g.FillRectangle($br, 0, 0, $n, $n); Pinta $g $blanco 0 0 $n $faders }
    $g.Dispose(); return $b
}
(Icono 512).Save("$d\icono-512.png"); (Icono 48).Save("$d\icono-48.png")

# .ico: BMP de 32 bits hasta 128 px y PNG a 256 px
$partes = @()
foreach ($n in 16, 24, 32, 48, 64, 128, 256) {
    $b = Icono $n; $m = New-Object IO.MemoryStream
    if ($n -eq 256) { $b.Save($m, [Drawing.Imaging.ImageFormat]::Png) }
    else {
        $w = New-Object IO.BinaryWriter $m
        $mascara = [int]([Math]::Ceiling($n / 32) * 4) * $n
        $w.Write([int]40); $w.Write([int]$n); $w.Write([int](2 * $n)); $w.Write([int16]1); $w.Write([int16]32)
        $w.Write([int]0); $w.Write([int]($n * $n * 4 + $mascara)); $w.Write([int]0); $w.Write([int]0); $w.Write([int]0); $w.Write([int]0)
        for ($y = $n - 1; $y -ge 0; $y--) { for ($x = 0; $x -lt $n; $x++) { $w.Write([int]$b.GetPixel($x, $y).ToArgb()) } }
        $w.Write((New-Object byte[] $mascara)); $w.Flush()
    }
    $partes += , @($n, $m.ToArray())
}
$f = New-Object IO.BinaryWriter ([IO.File]::Create("$d\TxSound.ico"))
$f.Write([int16]0); $f.Write([int16]1); $f.Write([int16]$partes.Count)
$pos = 6 + 16 * $partes.Count
foreach ($p in $partes) {
    $t = [byte]($p[0] % 256)
    $f.Write($t); $f.Write($t); $f.Write([byte]0); $f.Write([byte]0); $f.Write([int16]1); $f.Write([int16]32)
    $f.Write([int]$p[1].Length); $f.Write([int]$pos); $pos += $p[1].Length
}
foreach ($p in $partes) { $f.Write([byte[]]$p[1]) }
$f.Close()

# Asistente de Inno Setup: lateral oscuro con el logo blanco y esquina clara con el negro
foreach ($w in 164, 328) {
    $h = [int]($w * 314 / 164); $b, $g = Nuevo $w $h 'Format24bppRgb'
    $g.Clear($oscuro); Pinta $g $blanco ($w * 0.08) ($w * 0.3) ($w * 0.84) $circulo
    $g.Dispose(); $b.Save("$d\asistente-$w.bmp", [Drawing.Imaging.ImageFormat]::Bmp)
}
foreach ($n in 55, 83, 110, 138) {
    $b, $g = Nuevo $n $n 'Format24bppRgb'
    $g.Clear([Drawing.Color]::White); Pinta $g $negro 1 1 ($n - 2) $circulo
    $g.Dispose(); $b.Save("$d\asistente-pequeno-$n.bmp", [Drawing.Imaging.ImageFormat]::Bmp)
}
