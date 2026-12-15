# Compose a printable volume without regenerating any mesh or requiring Blender.
param([Parameter(Mandatory=$true)][string]$Source,
      [Parameter(Mandatory=$true)][string]$Model,
      [Parameter(Mandatory=$true)][string]$Destination,
      [string]$IllustrationFolder='')
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

function Test-PrintCache([string]$Folder) {
    $manifest = Join-Path $Folder 'faces.txt'
    if (!(Test-Path -LiteralPath $manifest -PathType Leaf)) { return $false }
    $entries = [IO.File]::ReadAllLines($manifest)
    if ($entries.Length -lt 8 -or $entries[0] -ne 'OASIS-PRINT-3' -or !(Test-Path -LiteralPath (Join-Path $Folder 'paper.jpg') -PathType Leaf)) { return $false }
    if (!(Test-Path -LiteralPath (Join-Path $Folder 'spine-stamp.png') -PathType Leaf)) { return $false }
    foreach ($entry in $entries) {
        if ($entry.StartsWith('file:') -and !(Test-Path -LiteralPath (Join-Path $Folder $entry.Substring(5)) -PathType Leaf)) {
            return $false
        }
    }
    return $true
}
if (Test-PrintCache $Destination) { return $Destination }
if (Test-Path -LiteralPath $Destination) {
    $Destination += '-' + [guid]::NewGuid().ToString('N')
}
$book = Get-Content -LiteralPath $Source -Raw -Encoding UTF8 | ConvertFrom-Json
if ($book.format -ne 'oasis-book-print-1' -or !$book.sections) { throw 'Invalid print recipe' }

# Reuse the original authored paper and original engravings directly from the
# verified GLB. This preserves the fibre, colour, wear and historical artwork.
$glb = [IO.File]::ReadAllBytes($Model)
if ([BitConverter]::ToUInt32($glb,0) -ne 0x46546C67) { throw 'Invalid book GLB' }
$jsonBytes = [BitConverter]::ToUInt32($glb,12)
$doc = [Text.Encoding]::UTF8.GetString($glb,20,[int]$jsonBytes) | ConvertFrom-Json
$binStart = 20 + [int]$jsonBytes + 8
function Read-AuthoredFace([int]$Index) {
    $name = 'Page {0:00}' -f $Index
    $material = $doc.materials | Where-Object { $_.name -eq $name } | Select-Object -First 1
    if (!$material) { throw "Missing authored face $name" }
    $texture = $doc.textures[$material.pbrMetallicRoughness.baseColorTexture.index]
    $image = $doc.images[$texture.source]
    $view = $doc.bufferViews[$image.bufferView]
    $bytes = New-Object byte[] ([int]$view.byteLength)
    [Array]::Copy($glb,$binStart+[int]$view.byteOffset,$bytes,0,$bytes.Length)
    $stream = [System.IO.MemoryStream]::new($bytes)
    try {
        $decoded = [Drawing.Image]::FromStream($stream)
        try { return [System.Drawing.Bitmap]::new($decoded) }
        finally { $decoded.Dispose() }
    } finally { $stream.Dispose() }
}
# Preserve the prototype's pixel density. Aspect ratio is determined by
# physical paper dimensions, not by stretching an already composed page.
$pageWidth = if ($null -ne $book.dimensions.width_mm) { [double]$book.dimensions.width_mm } else { 171.0 }
$pageHeight = if ($null -ne $book.dimensions.height_mm) { [double]$book.dimensions.height_mm } else { 235.6 }
$overhangX = if ($null -ne $book.dimensions.overhang_x_mm) { [double]$book.dimensions.overhang_x_mm } else { 6.0 }
$overhangY = if ($null -ne $book.dimensions.overhang_y_mm) { [double]$book.dimensions.overhang_y_mm } else { 3.7 }
$bodyMm = if ($null -ne $book.dimensions.body_em_mm) { [double]$book.dimensions.body_em_mm } else { 7.125 }
foreach ($value in @($pageWidth,$pageHeight,$overhangX,$overhangY,$bodyMm)) {
    if ([double]::IsNaN($value) -or [double]::IsInfinity($value) -or $value -lt 0) { throw 'Invalid physical book dimension' }
}
if ($pageWidth -le 0 -or $pageHeight -le 0 -or $bodyMm -le 0) { throw 'Empty physical book dimension' }
$sourcePaper = Read-AuthoredFace 0
$pixelDensity = $sourcePaper.Width / 171.0
$W = [int][Math]::Round($pageWidth*$pixelDensity)
$H = [int][Math]::Round($pageHeight*$pixelDensity)
$originalSize = [Math]::Abs($pageWidth-171.0) -lt .001 -and [Math]::Abs($pageHeight-235.6) -lt .001
if ($originalSize) { $W=$sourcePaper.Width; $H=$sourcePaper.Height }
# WIC's current decoder supports textures up to 4096px. This is a raster
# resolution constraint, not a constraint on the physical format.
if ($W -gt 4096 -or $H -gt 4096) {
    $factor=4096.0/[Math]::Max($W,$H)
    $W=[int][Math]::Round($W*$factor);$H=[int][Math]::Round($H*$factor)
    $pixelDensity *= $factor
}
if ($W -lt 1 -or $H -lt 1) { throw 'Physical format below one printable pixel' }
$paper = [System.Drawing.Bitmap]::new($W,$H)
$bg = [Drawing.Graphics]::FromImage($paper)
try {
    # Only the neutral fibre backdrop can be resampled. Text and art are
    # independently laid out at correct proportions.
    $bg.DrawImage($sourcePaper,0,0,$W,$H)
} finally { $bg.Dispose();$sourcePaper.Dispose() }
$scale = $pixelDensity / (960.0/171.0) * ($bodyMm/7.125)
$margin = [single][Math]::Min(92*$scale,$W*.12)
$bottom = [single]($H-150*$scale)
$ink = [System.Drawing.SolidBrush]::new([Drawing.Color]::FromArgb(44,31,21))
$family = 'Times New Roman'
if ([Drawing.FontFamily]::Families.Name -contains 'Garamond') { $family = 'Garamond' }
$body = [System.Drawing.Font]::new($family,[single](40*$scale),[Drawing.FontStyle]::Regular,[Drawing.GraphicsUnit]::Pixel)
$title = [System.Drawing.Font]::new($family,[single](49*$scale),[Drawing.FontStyle]::Regular,[Drawing.GraphicsUnit]::Pixel)
$label = [System.Drawing.Font]::new($family,[single](30*$scale),[Drawing.FontStyle]::Regular,[Drawing.GraphicsUnit]::Pixel)
$fmt = [Drawing.StringFormat]::GenericTypographic
$fmt.FormatFlags = $fmt.FormatFlags -bor [Drawing.StringFormatFlags]::MeasureTrailingSpaces
$measure = [Drawing.Graphics]::FromImage($paper)
$measure.TextRenderingHint = [Drawing.Text.TextRenderingHint]::AntiAliasGridFit
$step = [single]([Math]::Max($body.GetHeight($measure)*1.12,44*$scale))
$faces = New-Object 'System.Collections.Generic.List[string]'
$faces.Add('blank')
$folder = Split-Path -Parent $Destination
[IO.Directory]::CreateDirectory($folder) | Out-Null
$temp = Join-Path $folder ([guid]::NewGuid().ToString('N'))
[IO.Directory]::CreateDirectory($temp) | Out-Null
$jpeg = [Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object MimeType -eq 'image/jpeg' | Select-Object -First 1
$jpegParams = [System.Drawing.Imaging.EncoderParameters]::new(1)
$jpegParams.Param[0] = [System.Drawing.Imaging.EncoderParameter]::new([Drawing.Imaging.Encoder]::Quality,[long]92)

function Width-Of([string]$Text,[Drawing.Font]$Font) {
    return $measure.MeasureString($Text,$Font,[Drawing.PointF]::Empty,$fmt).Width
}
function Wrap-Line([string]$Text,[Drawing.Font]$Font,[single]$MaxWidth) {
    $line = ''
    foreach ($word in ($Text.Trim() -split '\s+')) {
        if (!$word) { continue }
        $candidate = if ($line) { "$line $word" } else { $word }
        if ((Width-Of $candidate $Font) -le $MaxWidth) { $line = $candidate; continue }
        if ($line) { $line; $line = '' }
        if ((Width-Of $word $Font) -le $MaxWidth) { $line = $word; continue }
        # No word is ever dropped or shrunk to fit a page.
        foreach ($ch in $word.ToCharArray()) {
            $candidate = $line + $ch
            if ($line -and (Width-Of $candidate $Font) -gt $MaxWidth) { $line; $line = '' }
            $line += $ch
        }
    }
    if ($line) { $line }
}
function Draw-Centred($Graphics,[string]$Text,[Drawing.Font]$Font,[single]$Y) {
    $x = [single](($W - (Width-Of $Text $Font))/2)
    $Graphics.DrawString($Text,$Font,$ink,([System.Drawing.PointF]::new($x,$Y)),$fmt)
}
function Save-Face([Drawing.Bitmap]$Bitmap,[bool]$Lossless=$false) {
    if ($Lossless) {
        $name = 'page-{0:000000}.png' -f $faces.Count
        $Bitmap.Save((Join-Path $temp $name),[Drawing.Imaging.ImageFormat]::Png)
    } else {
        $name = 'page-{0:000000}.jpg' -f $faces.Count
        $Bitmap.Save((Join-Path $temp $name),$jpeg,$jpegParams)
    }
    $faces.Add("file:$name")
}
function New-PageGraphics([Drawing.Bitmap]$Bitmap) {
    $g = [Drawing.Graphics]::FromImage($Bitmap)
    $g.TextRenderingHint = [Drawing.Text.TextRenderingHint]::AntiAliasGridFit
    return $g
}
function Fit-AuthoredFace([int]$Index) {
    $sourceImage = Read-AuthoredFace $Index
    try {
        if ($originalSize) { return [System.Drawing.Bitmap]::new($sourceImage) }
        $result = [System.Drawing.Bitmap]::new($paper)
        $g = New-PageGraphics $result
        try {
            $factor = [Math]::Min($W/[double]$sourceImage.Width,$H/[double]$sourceImage.Height)
            $iw=[int][Math]::Round($sourceImage.Width*$factor);$ih=[int][Math]::Round($sourceImage.Height*$factor)
            $g.InterpolationMode=[Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
            $g.DrawImage($sourceImage,[int](($W-$iw)/2),[int](($H-$ih)/2),$iw,$ih)
        } finally { $g.Dispose() }
        return $result
    } finally { $sourceImage.Dispose() }
}
function Write-SpineStamp {
    # The two title compartments are between the real raised cords in
    # Fabriquer.py, at y=+61 mm and +20.5 mm. Draw on a physical plane
    # first, then unwrap to the original spine UVs (no squashed glyphs).
    $maskW=768; $maskH=3072
    $calipers=@{'laid-rag'=.000111111111;'papyrus'=.00024;'bible'=.000043;'newsprint'=.000069;'coated'=.00010;'card'=.00034}
    $caliper = if ($null -ne $book.paper.caliper) { [double]$book.paper.caliper } elseif ($calipers.ContainsKey([string]$book.paper.kind)) { $calipers[[string]$book.paper.kind] } else { .000111111111 }
    $depth = $caliper * ($faces.Count / 2 + 1)
    $arcMm = 45.0 * $depth / .019
    $density = $maskH / ($pageHeight+2*$overhangY)
    $physicalW = [int][Math]::Max(32,[Math]::Round($arcMm*$density))
    $plane=[Drawing.Bitmap]::new($physicalW,$maskH)
    $g=[Drawing.Graphics]::FromImage($plane)
    $g.Clear([Drawing.Color]::Black)
    $g.TextRenderingHint=[Drawing.Text.TextRenderingHint]::AntiAliasGridFit
    $g.SmoothingMode=[Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $spineFamily='Times New Roman'
    foreach ($candidate in @('EB Garamond','Garamond','Palatino Linotype')) {
        if ([Drawing.FontFamily]::Families.Name -contains $candidate) { $spineFamily=$candidate;break }
    }
    $stampFont=[Drawing.Font]::new($spineFamily,[single](4.2*$density),[Drawing.FontStyle]::Regular,[Drawing.GraphicsUnit]::Pixel)
    $white=[Drawing.Brushes]::White
    $spineFmt=[Drawing.StringFormat]::GenericTypographic
    $spineFmt.Alignment=[Drawing.StringAlignment]::Center
    try {
        $plain = [string]$book.binding.kind -in @('cloth-green','cloth-blue','cardboard')
        if ($plain) {
            # A narrow spine cannot carry the same transverse lettering
            # as a thick codex. Compose the title along its physical length.
            $line = (@($book.spine.author) -join ' ') + '  /  ' + (@($book.spine.title) -join ' ')
            $measured = $g.MeasureString($line,$stampFont,[Drawing.PointF]::Empty,[Drawing.StringFormat]::GenericTypographic)
            $factor = [Math]::Min(1.0,[Math]::Min(.82*$maskH/[Math]::Max(1.0,$measured.Width),.72*$physicalW/[Math]::Max(1.0,$measured.Height)))
            $font=[Drawing.Font]::new($spineFamily,[single]($stampFont.Size*$factor),[Drawing.FontStyle]::Regular,[Drawing.GraphicsUnit]::Pixel)
            try {
                $g.TranslateTransform([single]($physicalW/2),[single]($maskH/2))
                $g.RotateTransform(-90)
                $g.DrawString($line,$font,$white,[Drawing.PointF]::new(0,[single](-$font.GetHeight($g)/2)),$spineFmt)
                $g.ResetTransform()
            } finally {$font.Dispose()}
        } else {
        for($panel=0;$panel -lt 2;$panel++){
            $words = if ($panel -eq 0) { @($book.spine.title) } else { @($book.spine.author) }
            if (!$words -or !$words[0]) { throw 'Missing spine inscription' }
            $cy = if ($panel -eq 0) {.249*$maskH} else {.416*$maskH}
            $available = .56*$physicalW
            $widest=0.0
            foreach($word in $words) {
                $widest=[Math]::Max($widest,$g.MeasureString([string]$word,$stampFont,[Drawing.PointF]::Empty,[Drawing.StringFormat]::GenericTypographic).Width)
            }
            $size=[single]($stampFont.Size*[Math]::Min(1.0,$available/[Math]::Max(1.0,$widest)))
            $font=[Drawing.Font]::new($spineFamily,$size,[Drawing.FontStyle]::Regular,[Drawing.GraphicsUnit]::Pixel)
            try {
                $step=$font.GetHeight($g)*1.16
                $y=[single]($cy-$step*$words.Count/2)
                foreach($word in $words){
                    $g.DrawString([string]$word,$font,$white,[Drawing.PointF]::new([single]($physicalW/2),$y),$spineFmt)
                    $y += [single]$step
                }
            } finally {$font.Dispose()}
        }
        }
        $g.Dispose();$g=$null
        $mask=[Drawing.Bitmap]::new($maskW,$maskH)
        $out=[Drawing.Graphics]::FromImage($mask)
        try {
            $out.InterpolationMode=[Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
            $out.DrawImage($plane,0,0,$maskW,$maskH)
        } finally {$out.Dispose()}
        try {$mask.Save((Join-Path $temp 'spine-stamp.png'),[Drawing.Imaging.ImageFormat]::Png)}
        finally {$mask.Dispose()}
        Write-Host "[OASIS CULTURE] spine stamp $maskW x $maskH; $spineFamily"
    } finally {
        if($null -ne $g){$g.Dispose()}
        $spineFmt.Dispose();$stampFont.Dispose();$plane.Dispose()
    }
}
# Convert a monochrome engraving to translucent ink rather than pasting
# the scan's white paper over the simulated book stock. Keep grayscale
# detail; the 95th-percentile paper level corrects the scan's exposure.
if ($book.illustrations) {
    if (!$IllustrationFolder -or !(Test-Path -LiteralPath $IllustrationFolder -PathType Container)) { throw 'Illustration sources missing' }
    if (!('OasisEngravingInk' -as [type])) {
        Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System;
using System.Drawing;
using System.Drawing.Imaging;
public static class OasisEngravingInk {
    public static Bitmap Read(string path) {
        using (var src = new Bitmap(path)) {
            var histogram = new int[256];
            for (int y=0;y<src.Height;y+=2) for(int x=0;x<src.Width;x+=2) {
                Color c=src.GetPixel(x,y);
                int lum=(int)(.2126*c.R+.7152*c.G+.0722*c.B+.5);
                histogram[lum]++;
            }
            int total=((src.Width+1)/2)*((src.Height+1)/2), sum=0, white=255;
            for(int i=0;i<256;i++){sum+=histogram[i];if(sum>=total*.95){white=Math.Max(128,i);break;}}
            var ink=new Bitmap(src.Width,src.Height,PixelFormat.Format32bppArgb);
            for(int y=0;y<src.Height;y++) for(int x=0;x<src.Width;x++){
                Color c=src.GetPixel(x,y);
                double lum=.2126*c.R+.7152*c.G+.0722*c.B;
                int opacity=(int)(255*Math.Max(0,Math.Min(1,1-lum/white))+.5);
                ink.SetPixel(x,y,Color.FromArgb(opacity,44,31,21));
            }
            return ink;
        }
    }
}
'@
    }
}
function Add-IllustrationRows($Rows,$Section,[int]$After) {
    foreach ($art in @($Section.art | Where-Object { $_.after -eq $After })) {
        $key=[string]$art.image
        if ($key -notmatch '^[A-Za-z0-9_.-]+\.(jpg|jpeg|png)$' -or !$book.illustrations.files.PSObject.Properties[$key]) { throw "Unknown illustration $key" }
        $path=Join-Path $IllustrationFolder $key
        $source=[Drawing.Image]::FromFile($path)
        try {
            $caption=@()
            if ($art.caption) { $caption=@(Wrap-Line ([string]$art.caption) $label ([single]($W-2*$margin))) }
            $maxWidth=([single]($W-2*$margin))
            if ($art.mode -eq 'vignette') { $maxWidth *= .64 }
            $maxHeight=if ($art.mode -eq 'plate') { $H*.83 } else { $H*.38 }
            $factor=[Math]::Min($maxWidth/$source.Width,$maxHeight/$source.Height)
            $Rows.Add(@{Art=$true;Path=$path;W=[single]($source.Width*$factor);H=[single]($source.Height*$factor);Caption=$caption;Plate=($art.mode -eq 'plate')})
        } finally { $source.Dispose() }
    }
}
function Draw-Illustration($Graphics,$Row,[single]$Y,[single]$ImageHeight) {
    $factor=$ImageHeight/$Row.H
    $width=[single]($Row.W*$factor)
    $image=[OasisEngravingInk]::Read($Row.Path)
    try {
        $Graphics.InterpolationMode=[Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
        $Graphics.PixelOffsetMode=[Drawing.Drawing2D.PixelOffsetMode]::HighQuality
        $Graphics.DrawImage($image,[Drawing.RectangleF]::new([single](($W-$width)/2),$Y,$width,$ImageHeight))
    } finally { $image.Dispose() }
    $cy=$Y+$ImageHeight+[single](8*$scale)
    foreach($caption in $Row.Caption) {
        Draw-Centred $Graphics $caption $label $cy
        $cy += [single](36*$scale)
    }
}
function Finish-Page([Drawing.Bitmap]$Bitmap,$Graphics,[bool]$Lossless=$false) {
    Draw-Centred $Graphics ([string]($faces.Count+1)) $label ([single]($H-104*$scale))
    $Graphics.Dispose()
    Save-Face $Bitmap $Lossless
    $Bitmap.Dispose()
}
try {
    $paper.Save((Join-Path $temp 'paper.jpg'),$jpeg,$jpegParams)
    if ($book.authoredTitle -eq $false) {
        $titlePage = [System.Drawing.Bitmap]::new($paper)
        $g = New-PageGraphics $titlePage
        $y = [single]($H*.20)
        foreach ($line in @(Wrap-Line ([string]$book.author) $label ([single]($W-2*$margin)))) {
            Draw-Centred $g $line $label $y; $y += [single](40*$scale)
        }
        $y += [single](70*$scale)
        foreach ($line in @(Wrap-Line ([string]$book.title) $title ([single]($W-2*$margin)))) {
            Draw-Centred $g $line $title $y; $y += [single](60*$scale)
        }
        $y = [single]($H*.70)
        foreach ($line in @(Wrap-Line ([string]$book.edition) $label ([single]($W-2*$margin)))) {
            Draw-Centred $g $line $label $y; $y += [single](42*$scale)
        }
        $g.Dispose()
        try { Save-Face $titlePage } finally { $titlePage.Dispose() }
    } elseif ($originalSize) { $faces.Add('asset:1') }
    else {
        $titlePage=Fit-AuthoredFace 1
        try { Save-Face $titlePage } finally { $titlePage.Dispose() }
    }
    foreach ($section in $book.sections) {
        # The three historical engravings are preserved; only their old
        # folio is covered with the matching blank paper and renumbered.
        if ($null -ne $section.engraving) {
            $art = Fit-AuthoredFace ([int]$section.engraving)
            $g = New-PageGraphics $art
            if ($originalSize) {
                $rect = [System.Drawing.Rectangle]::new(0,[int]($H-160*$scale),$W,[int](160*$scale))
                $g.DrawImage($paper,$rect,$rect,[Drawing.GraphicsUnit]::Pixel)
                Finish-Page $art $g
            } else {
                # Preserve the entire engraving and its original aspect.
                $g.Dispose();Save-Face $art;$art.Dispose()
            }
        }
        $rows = New-Object 'System.Collections.Generic.List[object]'
        $paragraphIndex=0
        Add-IllustrationRows $rows $section $paragraphIndex
        foreach ($sourceLine in $section.lines) {
            $paragraphIndex++
            $text = [string]$sourceLine
            if (!$text.Trim()) { $rows.Add(@{Text='';Indent=0;Gap=$true}); Add-IllustrationRows $rows $section $paragraphIndex; continue }
            $leading = $text.Length - $text.TrimStart().Length
            $indent = if ($section.kind -eq 'verse') { [single]([Math]::Min(120,7*$leading)*$scale) } else { [single](24*$scale) }
            $wrapped = @(Wrap-Line $text $body ([single]($W-2*$margin-$indent)))
            for ($i=0;$i -lt $wrapped.Count;$i++) {
                $rows.Add(@{Text=$wrapped[$i];Indent=$(if ($i -eq 0 -or $section.kind -eq 'verse') {$indent} else {0});Gap=$false})
            }
            if ($section.kind -eq 'prose') { $rows.Add(@{Text='';Indent=0;Gap=$true}) }
            Add-IllustrationRows $rows $section $paragraphIndex
        }
        $cursor = 0
        $continuation = $false
        while ($cursor -lt $rows.Count) {
            # A plate is a separate typographic face, not a chapter page
            # with a repeated heading crowding the engraving.
            if ($rows[$cursor].Art -and $rows[$cursor].Plate) {
                $plate=$rows[$cursor]
                $bitmap=[System.Drawing.Bitmap]::new($paper)
                $g=New-PageGraphics $bitmap
                $captionHeight=[single](16*$scale+36*$scale*$plate.Caption.Count)
                $top=[single](70*$scale)
                $available=$bottom-$top-$captionHeight
                if ($available -le 0) { $g.Dispose();$bitmap.Dispose();throw 'No room for plate' }
                $imageHeight=[single][Math]::Min($available,$plate.H)
                $y=[single]($top+($available-$imageHeight)/2)
                Draw-Illustration $g $plate $y $imageHeight
                Finish-Page $bitmap $g $true
                $cursor++
                continue
            }
            $bitmap = [System.Drawing.Bitmap]::new($paper)
            $g = New-PageGraphics $bitmap
            $illustrated=$false
            $heading = if ($continuation) { ([string]$section.rubric + ' - SUITE').Trim(' ','-') } else { [string]$section.rubric }
            if ($heading) { Draw-Centred $g $heading $label ([single](72*$scale)) }
            $y = [single](126*$scale)
            foreach ($headingLine in @(Wrap-Line ([string]$section.title) $title ([single]($W-2*$margin)))) {
                Draw-Centred $g $headingLine $title $y
                $y += [single](56*$scale)
            }
            $y += [single](28*$scale)
            $start = $cursor
            while ($cursor -lt $rows.Count) {
                $row = $rows[$cursor]
                if ($row.Art) {
                    $captionHeight=[single](16*$scale+36*$scale*$row.Caption.Count)
                    $available=$bottom-$y-$captionHeight
                    if ($row.Plate -and $cursor -ne $start) { break }
                    if ($available -lt $row.H -and $cursor -ne $start) { break }
                    $imageHeight=[single][Math]::Min($available,$row.H)
                    if ($imageHeight -le 0) { throw "No room for illustration $($row.Path)" }
                    Draw-Illustration $g $row $y $imageHeight
                    $illustrated=$true
                    $y += $imageHeight+$captionHeight
                    $cursor++
                    if ($row.Plate) { break }
                    continue
                }
                $advance = if ($row.Gap) { [single]($step*.45) } else { $step }
                if ($y+$advance -gt $bottom) { break }
                if (!$row.Gap) {
                    $g.DrawString([string]$row.Text,$body,$ink,([System.Drawing.PointF]::new([single]($margin+$row.Indent),$y)),$fmt)
                }
                $y += $advance
                $cursor++
            }
            if ($cursor -eq $start) { $g.Dispose();$bitmap.Dispose();throw "Title leaves no room for body: $($section.title)" }
            Finish-Page $bitmap $g $illustrated
            $continuation = $true
        }
    }
    # Two pastedown faces plus complete recto/verso pairs. A blank face is
    # added only when parity requires it, not to pad to a fixed page count.
    $faces.Add('blank')
    if ($faces.Count % 2) { $faces.Add('blank') }
    Write-SpineStamp
    $inv = [Globalization.CultureInfo]::InvariantCulture
    $values = @('caliper','grammage','flexibility','tearWork','roughness') | ForEach-Object {
        if ($null -eq $book.paper.$_) { '-' } else { ([double]$book.paper.$_).ToString('R',$inv) }
    }
    $paperKind = if ($book.paper.kind) { [string]$book.paper.kind } else { 'laid-rag' }
    $bindingKind = if ($book.binding.kind) { [string]$book.binding.kind } else { 'leather-havana' }
    if ($paperKind -notmatch '^[a-z-]+$' -or $bindingKind -notmatch '^[a-z-]+$') { throw 'Invalid book material name' }
    $header = 'stock:' + ($values -join ' ')
    $dimensions = @($pageWidth,$pageHeight,$overhangX,$overhangY) | ForEach-Object { ([double]$_ / 1000.0).ToString('R',$inv) }
    $manifest = @('OASIS-PRINT-3',('paper:'+$paperKind),('binding:'+$bindingKind),$header,('format:'+($dimensions -join ' ')),'blank:paper.jpg') + $faces.ToArray()
    [IO.File]::WriteAllLines((Join-Path $temp 'faces.txt'),[string[]]$manifest,([System.Text.UTF8Encoding]::new($false)))
    [IO.Directory]::Move($temp,$Destination)
    Write-Host "[OASIS CULTURE] $($faces.Count) faces composees; police $family; $W x $H pixels"
} finally {
    $measure.Dispose();$fmt.Dispose();$body.Dispose();$title.Dispose();$label.Dispose();$ink.Dispose();$paper.Dispose();$jpegParams.Dispose()
    if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp -Recurse -Force }
}
return $Destination
