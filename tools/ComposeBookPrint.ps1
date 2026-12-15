# Compose a printable volume without regenerating any mesh or requiring Blender.
param([Parameter(Mandatory=$true)][string]$Source,
      [Parameter(Mandatory=$true)][string]$Model,
      [Parameter(Mandatory=$true)][string]$Destination)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

function Test-PrintCache([string]$Folder) {
    $manifest = Join-Path $Folder 'faces.txt'
    if (!(Test-Path -LiteralPath $manifest -PathType Leaf)) { return $false }
    $entries = [IO.File]::ReadAllLines($manifest)
    if ($entries.Length -lt 6 -or $entries[0] -ne 'OASIS-PRINT-2') { return $false }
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
$paper = Read-AuthoredFace 0
$W = $paper.Width
$H = $paper.Height
$scale = $W / 960.0
$margin = [single](92*$scale)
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
$faces.Add('asset:0'); $faces.Add('asset:1')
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
function Save-Face([Drawing.Bitmap]$Bitmap) {
    $name = 'page-{0:000000}.jpg' -f $faces.Count
    $Bitmap.Save((Join-Path $temp $name),$jpeg,$jpegParams)
    $faces.Add("file:$name")
}
function New-PageGraphics([Drawing.Bitmap]$Bitmap) {
    $g = [Drawing.Graphics]::FromImage($Bitmap)
    $g.TextRenderingHint = [Drawing.Text.TextRenderingHint]::AntiAliasGridFit
    return $g
}
function Finish-Page([Drawing.Bitmap]$Bitmap,$Graphics) {
    Draw-Centred $Graphics ([string]($faces.Count+1)) $label ([single]($H-104*$scale))
    $Graphics.Dispose()
    Save-Face $Bitmap
    $Bitmap.Dispose()
}
try {
    foreach ($section in $book.sections) {
        # The three historical engravings are preserved; only their old
        # folio is covered with the matching blank paper and renumbered.
        if ($null -ne $section.engraving) {
            $art = Read-AuthoredFace ([int]$section.engraving)
            $g = New-PageGraphics $art
            $rect = [System.Drawing.Rectangle]::new(0,[int]($H-160*$scale),$W,[int](160*$scale))
            $g.DrawImage($paper,$rect,$rect,[Drawing.GraphicsUnit]::Pixel)
            Finish-Page $art $g
        }
        $rows = New-Object 'System.Collections.Generic.List[object]'
        foreach ($sourceLine in $section.lines) {
            $text = [string]$sourceLine
            if (!$text.Trim()) { $rows.Add(@{Text='';Indent=0;Gap=$true}); continue }
            $leading = $text.Length - $text.TrimStart().Length
            $indent = if ($section.kind -eq 'verse') { [single]([Math]::Min(120,7*$leading)*$scale) } else { [single](24*$scale) }
            $wrapped = @(Wrap-Line $text $body ([single]($W-2*$margin-$indent)))
            for ($i=0;$i -lt $wrapped.Count;$i++) {
                $rows.Add(@{Text=$wrapped[$i];Indent=$(if ($i -eq 0 -or $section.kind -eq 'verse') {$indent} else {0});Gap=$false})
            }
            if ($section.kind -eq 'prose') { $rows.Add(@{Text='';Indent=0;Gap=$true}) }
        }
        $cursor = 0
        $continuation = $false
        while ($cursor -lt $rows.Count) {
            $bitmap = [System.Drawing.Bitmap]::new($paper)
            $g = New-PageGraphics $bitmap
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
                $advance = if ($row.Gap) { [single]($step*.45) } else { $step }
                if ($y+$advance -gt $bottom) { break }
                if (!$row.Gap) {
                    $g.DrawString([string]$row.Text,$body,$ink,([System.Drawing.PointF]::new([single]($margin+$row.Indent),$y)),$fmt)
                }
                $y += $advance
                $cursor++
            }
            if ($cursor -eq $start) { $g.Dispose();$bitmap.Dispose();throw "Title leaves no room for body: $($section.title)" }
            Finish-Page $bitmap $g
            $continuation = $true
        }
    }
    # Two pastedown faces plus complete recto/verso pairs. A blank face is
    # added only when parity requires it, not to pad to a fixed page count.
    $faces.Add('asset:0')
    if ($faces.Count % 2) { $faces.Add('asset:0') }
    $inv = [Globalization.CultureInfo]::InvariantCulture
    $values = @('caliper','grammage','flexibility','tearWork','roughness') | ForEach-Object {
        if ($null -eq $book.paper.$_) { '-' } else { ([double]$book.paper.$_).ToString('R',$inv) }
    }
    $paperKind = if ($book.paper.kind) { [string]$book.paper.kind } else { 'laid-rag' }
    $bindingKind = if ($book.binding.kind) { [string]$book.binding.kind } else { 'leather-havana' }
    if ($paperKind -notmatch '^[a-z-]+
    [IO.File]::WriteAllLines((Join-Path $temp 'faces.txt'),[string[]]$manifest,([System.Text.UTF8Encoding]::new($false)))
    [IO.Directory]::Move($temp,$Destination)
    Write-Host "[OASIS CULTURE] $($faces.Count) faces composees; police $family"
} finally {
    $measure.Dispose();$fmt.Dispose();$body.Dispose();$title.Dispose();$label.Dispose();$ink.Dispose();$paper.Dispose();$jpegParams.Dispose()
    if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp -Recurse -Force }
}
return $Destination
 -or $bindingKind -notmatch '^[a-z-]+
    [IO.File]::WriteAllLines((Join-Path $temp 'faces.txt'),[string[]]$manifest,([System.Text.UTF8Encoding]::new($false)))
    [IO.Directory]::Move($temp,$Destination)
    Write-Host "[OASIS CULTURE] $($faces.Count) faces composees; police $family"
} finally {
    $measure.Dispose();$fmt.Dispose();$body.Dispose();$title.Dispose();$label.Dispose();$ink.Dispose();$paper.Dispose();$jpegParams.Dispose()
    if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp -Recurse -Force }
}
return $Destination
) { throw 'Invalid book material name' }
    $header = 'stock:' + ($values -join ' ')
    $manifest = @('OASIS-PRINT-2',('paper:'+$paperKind),('binding:'+$bindingKind),$header) + $faces.ToArray()
    [IO.File]::WriteAllLines((Join-Path $temp 'faces.txt'),[string[]]$manifest,([System.Text.UTF8Encoding]::new($false)))
    [IO.Directory]::Move($temp,$Destination)
    Write-Host "[OASIS CULTURE] $($faces.Count) faces composees; police $family"
} finally {
    $measure.Dispose();$fmt.Dispose();$body.Dispose();$title.Dispose();$label.Dispose();$ink.Dispose();$paper.Dispose();$jpegParams.Dispose()
    if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp -Recurse -Force }
}
return $Destination
