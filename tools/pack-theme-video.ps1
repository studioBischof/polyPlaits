<#
.SYNOPSIS
    Packs a video into the frame blob used by the polyPlaits "Video" theme.

.DESCRIPTION
    The plug-in cannot decode MP4 at runtime, so the clip is converted to a
    JPEG sequence and stored in one compact binary file that CMake embeds via
    juce_add_binary_data. Playback is ping-pong, so the last frame does not
    have to match the first one.

    Blob layout (all integers big-endian, matching juce::InputStream):
        char[4]   magic "PPVF"
        uint16    version (1)
        uint16    frames per second
        uint32    frame count
        uint32    frame width
        uint32    frame height
        uint32[]  byte size of every JPEG frame
        ...       concatenated JPEG payloads

.EXAMPLE
    pwsh tools/pack-theme-video.ps1 `
        -Video "C:\clips\forest.mp4" `
        -Output "resources/theme/forest_960.bin" `
        -CropTop 16 -CropBottom 18

.NOTES
    CropTop/CropBottom remove letterbox rows before scaling. Use
    `ffmpeg -ss 0.5 -i clip.mp4 -frames:v 1 frame.png` and inspect the first
    and last dark rows, or crop a little into the image to be safe.
#>
param(
    [Parameter(Mandatory = $true)][string]$Video,
    [Parameter(Mandatory = $true)][string]$Output,
    [int]$Fps = 15,
    [int]$Width = 960,
    [int]$Height = 540,
    [int]$Quality = 6,
    # Letterbox rows to remove before scaling (in source pixels).
    [int]$CropTop = 0,
    [int]$CropBottom = 0
)

$ErrorActionPreference = 'Stop'

if (-not (Get-Command ffmpeg -ErrorAction SilentlyContinue)) {
    throw "ffmpeg was not found on PATH."
}

function Write-BE16 {
    param([System.IO.BinaryWriter]$Writer, [int]$Value)
    $Writer.Write([byte](($Value -shr 8) -band 0xFF))
    $Writer.Write([byte]($Value -band 0xFF))
}

function Write-BE32 {
    param([System.IO.BinaryWriter]$Writer, [long]$Value)
    $Writer.Write([byte](($Value -shr 24) -band 0xFF))
    $Writer.Write([byte](($Value -shr 16) -band 0xFF))
    $Writer.Write([byte](($Value -shr 8) -band 0xFF))
    $Writer.Write([byte]($Value -band 0xFF))
}

$framesDir = Join-Path ([System.IO.Path]::GetTempPath()) ("polytheme-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $framesDir | Out-Null

try {
    Write-Host "Extracting frames ..."
    $cropFilter = if ($CropTop -gt 0 -or $CropBottom -gt 0) {
        "crop=iw:ih-$CropTop-$CropBottom:0:$CropTop,"
    } else {
        ""
    }

    # Crop the letterbox, then scale to cover the target and centre-crop the
    # small overflow so the stored frames have exactly Width x Height.
    $videoFilter = "fps=$Fps,${cropFilter}scale=${Width}:${Height}:force_original_aspect_ratio=increase:flags=lanczos,crop=${Width}:${Height}"

    & ffmpeg -v error -y -i $Video -vf $videoFilter `
        -q:v $Quality (Join-Path $framesDir 'f_%04d.jpg')

    if ($LASTEXITCODE -ne 0) {
        throw "ffmpeg failed with exit code $LASTEXITCODE."
    }

    $frames = @(Get-ChildItem -Path $framesDir -Filter 'f_*.jpg' | Sort-Object Name)

    if ($frames.Count -eq 0) {
        throw "No frames were extracted."
    }

    $outputDir = Split-Path -Parent $Output

    if ($outputDir -and -not (Test-Path $outputDir)) {
        New-Item -ItemType Directory -Path $outputDir | Out-Null
    }

    $stream = [System.IO.File]::Create($Output)

    try {
        $writer = [System.IO.BinaryWriter]::new($stream)

        try {
            $writer.Write([System.Text.Encoding]::ASCII.GetBytes('PPVF'))
            Write-BE16 $writer 1
            Write-BE16 $writer $Fps
            Write-BE32 $writer $frames.Count
            Write-BE32 $writer $Width
            Write-BE32 $writer $Height

            foreach ($frame in $frames) {
                Write-BE32 $writer $frame.Length
            }

            foreach ($frame in $frames) {
                $writer.Write([System.IO.File]::ReadAllBytes($frame.FullName))
            }
        }
        finally {
            $writer.Dispose()
        }
    }
    finally {
        $stream.Dispose()
    }

    $total = (Get-Item $Output).Length

    Write-Host ("Wrote {0} frames, {1:N2} MB -> {2}" -f `
        $frames.Count, ($total / 1MB), (Resolve-Path $Output))
}
finally {
    Remove-Item -Recurse -Force $framesDir -ErrorAction SilentlyContinue
}
