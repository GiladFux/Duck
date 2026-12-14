# Render Duck's 100-unit vector glyphs on Windows. Then run import_duck_icons.py in UE.
param([string]$OutputDir = (Join-Path $PSScriptRoot '../../AssetsStaging/Textures/Icons'))
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName PresentationCore
$colors = @{
    ink='151827'; white='FFF6D9'; gold='FFC451'; amber='E68732'; coral='FF7351'
    red='DE445B'; pink='FF9FB3'; lilac='D7B5FF'; violet='9864EF'; blue='548FFF'
    cyan='72E4FF'; ice='D5FCFF'; leaf='9BED85'; jade='32C69C'; steel='8DABC9'
}
$glyphs = [ordered]@{}
function Register-Glyph($name, $layers) {
    $glyphs.Add($name, $layers)
}

# Keep this order aligned with DuckHUD.cpp's AbilityPresentation.
Register-Glyph StormCleave @(
    'amber M10 79 Q56 80 83 43 Q68 84 10 79Z'
    'gold M7 66 Q62 63 87 22 Q78 70 7 66Z'
    'white M10 53 Q50 31 72 7 Q67 39 10 53Z'
)
Register-Glyph Shockwave @(
    'gold M50 9 L78 19 Q80 57 50 77 Q20 57 22 19Z'
    'amber M50 16 L71 24 Q71 51 50 68Z'
    'white M50 22 L55 36 66 41 55 46 50 59 45 46 34 41 45 36Z'
    'white M18 48 C-10 64 28 82 50 84 C72 82 110 64 82 48 C128 68 72 92 50 92 C28 92 -28 68 18 48Z'
)
Register-Glyph PhaseDash @(
    'cyan M16 17 L38 17 60 50 38 83 16 83 39 50Z'
    'ice M49 17 L70 17 92 50 70 83 49 83 71 50Z'
    'blue M6 44 H29 L23 56 H6Z'
)
Register-Glyph Skybreaker @(
    'gold M38 8 H62 V39 H78 L50 68 22 39 H38Z'
    'white M50 8 H62 V39 H78 L50 68Z'
    'amber M7 51 L37 70 15 66Z M93 51 L63 70 85 66Z'
    'white M7 82 L28 71 43 78 50 73 57 78 72 71 93 82 71 80 57 90 50 84 43 90 29 80Z'
)
Register-Glyph ArcaneBolt @(
    'blue M7 70 L43 21 51 24 32 53Z M30 93 L79 57 76 49 47 68Z'
    'cyan M9 91 L50 23 90 10 77 50Z'
    'ice M9 91 L90 10 77 50Z'
    'blue M60 21 L64 36 79 40 64 44 60 59 56 44 41 40 56 36Z'
)
Register-Glyph ChronoRail @(
    'blue M34 13 H14 V33 H21 V20 H34Z M66 87 H86 V67 H79 V80 H66Z'
    'cyan M7 93 L40 53 25 47 92 7 60 46 76 53Z'
    'ice M7 93 L40 53 25 47 92 7 47 48 59 53Z'
)
Register-Glyph RiftSentinel @(
    'blue M10 35 L32 55 50 72 68 55 90 35 80 67 59 78 68 89 H32 L41 78 20 67Z'
    'cyan M50 6 L73 33 50 62 27 33Z'
    'ice M50 6 V62 L27 33Z'
    'ink M50 23 L58 34 50 45 42 34Z'
)
Register-Glyph Firebolt @(
    'coral M7 75 L33 29 29 48 Q51 1 76 19 Q100 34 78 60 L45 85 51 72 13 92 32 65Z'
    'gold M23 81 L48 37 Q59 20 75 29 Q88 43 67 57Z'
    'white M39 66 L57 38 Q70 28 73 43 Q71 51 39 66Z'
)
Register-Glyph SolarEruption @(
    'coral M9 33 L33 62 21 15 43 42 50 5 57 42 79 15 67 62 91 33 72 81 H28Z'
    'gold M30 77 L34 49 44 64 50 29 56 64 66 49 70 77Z'
    'white M6 89 Q50 69 94 89Z'
)
Register-Glyph Supernova @(
    'coral M50 5 L60 28 82 18 72 40 95 50 72 60 82 82 60 72 50 95 40 72 18 82 28 60 5 50 28 40 18 18 40 28Z'
    'gold M50 25 A25 25 0 1 1 49.99 25Z'
    'white M50 34 A16 16 0 1 1 49.99 34Z'
)
Register-Glyph ShadowFlurry @(
    'violet M8 61 Q21 21 51 10 L23 58Z M43 90 Q53 43 90 27 L59 83Z'
    'lilac M18 84 Q36 25 77 9 L36 75Z'
    'white M18 84 L77 9 36 75Z'
)
Register-Glyph ShadowFan @(
    'violet M6 25 L28 37 41 67 29 65 15 51Z M94 25 L72 37 59 67 71 65 85 51Z'
    'lilac M50 6 L64 38 54 66 H46 L36 38Z'
    'white M50 6 V66 H46 L36 38Z'
    'gold M50 71 L60 81 50 91 40 81Z'
)
Register-Glyph EclipseBlink @(
    'violet M10 39 Q45 -9 90 39 Q50 13 10 39Z'
    'lilac M6 57 Q50 10 94 57 Q50 104 6 57Z'
    'ink M20 57 Q50 27 80 57 Q50 87 20 57Z'
    'white M50 42 L55 52 63 57 55 62 50 72 45 62 37 57 45 52Z'
)
Register-Glyph ThornLance @(
    'jade M10 91 L41 47 38 23 53 34 91 8 66 48 78 62 54 60Z'
    'leaf M10 91 L91 8 66 48 78 62 54 60Z'
    'white M52 48 L91 8 66 48Z'
    'leaf M10 71 Q7 45 27 36 Q31 52 10 71Z M30 89 Q50 69 65 73 Q54 93 30 89Z'
)
Register-Glyph GaleCyclone @(
    'jade M24 56 Q41 68 76 55 Q67 70 53 74 L44 93 42 75Z'
    'leaf M10 33 Q35 51 89 34 Q78 55 43 55 Q17 54 10 33Z'
    'ice M7 23 Q35 -1 91 19 Q78 40 24 31 Q67 29 72 21 Q45 15 7 23Z'
)
Register-Glyph SanctuaryTotem @(
    'jade M11 36 Q46 43 47 66 Q10 65 11 36Z M89 36 Q54 43 53 66 Q90 65 89 36Z M30 89 L43 68 H57 L70 89Z'
    'leaf M50 5 L77 26 50 54 23 26Z'
    'ink M45 15 H55 V23 H63 V32 H55 V40 H45 V32 H37 V23 H45Z'
    'white M46 56 H54 V87 H46Z'
)

# Item and relic icons are rendered from the meshes by Tools/blender/build_loot_models.py.

function Write-GlyphSheet($names, $columns, $cellSize, $path, [switch]$Preview) {
    $visual = [Windows.Media.DrawingVisual]::new()
    $dc = $visual.RenderOpen()
    $width = $columns * $cellSize
    $height = [int][math]::Ceiling($names.Count / $columns) * $cellSize
    if ($Preview) {
        $dc.DrawRectangle([Windows.Media.Brush]'#151827', $null, [Windows.Rect]::new(0,0,$width,$height))
    }
    for ($i=0; $i -lt $names.Count; $i++) {
        $x = ($i % $columns) * $cellSize
        $y = [math]::Floor($i / $columns) * $cellSize
        $dc.PushTransform([Windows.Media.TranslateTransform]::new($x,$y))
        $dc.PushTransform([Windows.Media.ScaleTransform]::new($cellSize/100,$cellSize/100))
        foreach ($layer in $glyphs[$names[$i]]) {
            $color, $data = $layer -split ' ',2
            $brush = [Windows.Media.Brush]('#'+$colors[$color])
            $dc.DrawGeometry($brush,$null,[Windows.Media.Geometry]::Parse($data))
        }
        $dc.Pop()
        $dc.Pop()
    }
    $dc.Close()
    $bitmap = [Windows.Media.Imaging.RenderTargetBitmap]::new($width,$height,96,96,[Windows.Media.PixelFormats]::Pbgra32)
    $bitmap.Render($visual)
    $png = [Windows.Media.Imaging.PngBitmapEncoder]::new()
    $png.Frames.Add([Windows.Media.Imaging.BitmapFrame]::Create($bitmap))
    $stream = [IO.File]::Create($path)
    try { $png.Save($stream) } finally { $stream.Dispose() }
}

$names = @($glyphs.Keys)
$null = [IO.Directory]::CreateDirectory($OutputDir)
Write-GlyphSheet $names[0..15] 4 256 (Join-Path $OutputDir 'T_AbilityEmblems.png')
for ($j=0; $j -lt $names.Count; $j++) {
    if ($j -in 10,13,14) { continue } # Atlas-only skills
    $prefix = if ($j -lt 16) { 'T_Icon_Skill_' } else { 'T_Icon_' }
    Write-GlyphSheet @($names[$j]) 1 256 (Join-Path $OutputDir ($prefix+$names[$j]+'.png'))
}
Write-GlyphSheet $names 8 76 (Join-Path $env:TEMP 'DuckGlyphPreview.png') -Preview
