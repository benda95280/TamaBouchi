<#
.SYNOPSIS
    Build-Assets.ps1 - Universal Asset Generator
    Parses Assets.csv, compresses images, picks smallest format, outputs GeneratedAssets.h/.cpp
.DESCRIPTION
    Requires: ImageMagick (convert.exe) in PATH for PNG reading
    Outputs: src/Helper/GeneratedAssets.h and src/Helper/GeneratedAssets.cpp
#>

$ErrorActionPreference = "Stop"

$AssetsDir = Join-Path $PSScriptRoot ""
$CsvPath = Join-Path $AssetsDir "Assets.csv"
$OutputDir = Join-Path $PSScriptRoot "..\..\src\Helper"
$HeaderFile = Join-Path $OutputDir "GeneratedAssets.h"
$SourceFile = Join-Path $OutputDir "GeneratedAssets.cpp"

Write-Host "=== Asset Pipeline Builder ===" -ForegroundColor Cyan

# --- 1. Parse CSV ---
$csvEntries = Import-Csv -Path $CsvPath -Delimiter ';'
if (-not $csvEntries) {
    throw "Assets.csv is empty or malformed!"
}

Write-Host "[1/4] Parsed $($csvEntries.Count) asset entries from CSV." -ForegroundColor Green

# --- 2. Validate files exist and read dimensions ---
$validatedEntries = @()

foreach ($entry in $csvEntries) {
    if (-not $entry.Filename -or $entry.Filename.Trim() -eq '') {
        # Handle placeholder entries (no filename)
        $assetId = $entry.ID.Trim()
        $validatedEntries += @{
            Id = $assetId
            Width = if ($entry.Width -and $entry.Width.Trim() -ne '') { [int]$entry.Width.Trim() } else { 32 }
            Height = if ($entry.Height -and $entry.Height.Trim() -ne '') { [int]$entry.Height.Trim() } else { 32 }
            Frames = if ($entry.Frames -and $entry.Frames.Trim() -ne '') { [int]$entry.Frames.Trim() } else { 1 }
            DurationMs = if ($entry.DurationMs -and $entry.DurationMs.Trim() -ne '') { [int]$entry.DurationMs.Trim() } else { 0 }
            FullPath = $null
            IsPlaceholder = $true
        }
        continue
    }

    $subfolder = if ($entry.Subfolder -and $entry.Subfolder.Trim()) { $entry.Subfolder.Trim() } else { "" }
    $pngPath = Join-Path $AssetsDir $subfolder
    $pngPath = Join-Path $pngPath $entry.Filename.Trim()

    if (-not (Test-Path $pngPath)) {
        throw "MISSING FILE: $pngPath (for asset $($entry.ID))"
    }

    # Read PNG dimensions using .NET (no external tools needed)
    Add-Type -AssemblyName System.Drawing
    $tempImg = [System.Drawing.Image]::FromFile($pngPath)
    $w = $tempImg.Width
    $h = $tempImg.Height
    $tempImg.Dispose()

    # Override with CSV values if provided
    if ($entry.Width -and $entry.Width.Trim() -ne '') { $w = [int]$entry.Width.Trim() }
    if ($entry.Height -and $entry.Height.Trim() -ne '') { $h = [int]$entry.Height.Trim() }

    $validatedEntries += @{
        Id = $entry.ID.Trim()
        Width = $w
        Height = $h
        Frames = if ($entry.Frames -and $entry.Frames.Trim() -ne '') { [int]$entry.Frames.Trim() } else { 1 }
        DurationMs = if ($entry.DurationMs -and $entry.DurationMs.Trim() -ne '') { [int]$entry.DurationMs.Trim() } else { 0 }
        FullPath = $pngPath
        IsPlaceholder = $false
    }
}

Write-Host "[2/4] Validated all asset files and dimensions." -ForegroundColor Green

# --- 3. Encoding Functions ---

function ConvertTo-2Bpp {
    param([System.Drawing.Bitmap]$png, $frameCount, $frameW, $frameH)

    $bytes = [System.Collections.Generic.List[byte]]::new()

    # Determine frame layout: assume horizontal strip (frames side by side)
    $framesPerRow = [Math]::Max(1, [Math]::Floor($png.Width / $frameW))

    for ($f = 0; $f -lt $frameCount; $f++) {
        $frameCol = $f % $framesPerRow
        $frameRow = [Math]::Floor($f / $framesPerRow)

        for ($py = 0; $py -lt $frameH; $py++) {
            for ($px = 0; $px -lt $frameW; $px += 4) {
                $packed = 0
                for ($bit = 0; $bit -lt 4; $bit++) {
                    $cx = $px + $bit
                    if ($cx -ge $frameW) { break }

                    $rawX = $frameCol * $frameW + $cx
                    $rawY = $frameRow * $frameH + $py
                    
                    # Clamp to image bounds
                    $srcX = [Math]::Max(0, [Math]::Min($rawX, $png.Width - 1))
                    $srcY = [Math]::Max(0, [Math]::Min($rawY, $png.Height - 1))

                    $pixel = $png.GetPixel($srcX, $srcY)
                    $val = 2 # Transparent default
                    if ($pixel.A -gt 128) {
                        $brightness = (0.299 * $pixel.R + 0.587 * $pixel.G + 0.114 * $pixel.B)
                        $val = if ($brightness -lt 128) { 0 } else { 1 }
                    }

                    $shift = 6 - ($bit * 2)
                    $packed = $packed -bor ($val -shl $shift)
                }
                $bytes.Add($packed)
            }
        }
    }

    return ,@($bytes.ToArray())
}

function ConvertTo-Rle2Bpp {
    param([System.Drawing.Bitmap]$png, $frameCount, $frameW, $frameH)

    $allRuns = [System.Collections.Generic.List[byte]]::new()
    $framesPerRow = [Math]::Max(1, [Math]::Floor($png.Width / $frameW))

    for ($f = 0; $f -lt $frameCount; $f++) {
        $frameCol = $f % $framesPerRow
        $frameRow = [Math]::Floor($f / $framesPerRow)

        # Build pixel array for this frame
        $pixels = @()
        for ($py = 0; $py -lt $frameH; $py++) {
            for ($px = 0; $px -lt $frameW; $px++) {
                $rawX = $frameCol * $frameW + $px
                $rawY = $frameRow * $frameH + $py
                $srcX = [Math]::Max(0, [Math]::Min($rawX, $png.Width - 1))
                $srcY = [Math]::Max(0, [Math]::Min($rawY, $png.Height - 1))

                $pixel = $png.GetPixel($srcX, $srcY)
                $val = 2 # Transparent
                if ($pixel.A -gt 128) {
                    $brightness = (0.299 * $pixel.R + 0.587 * $pixel.G + 0.114 * $pixel.B)
                    $val = if ($brightness -lt 128) { 0 } else { 1 }
                }
                $pixels += $val
            }
        }

        # RLE encode WITH row boundary enforcement
        $i = 0
        while ($i -lt $pixels.Count) {
            $row = [Math]::Floor($i / $frameW)
            $currentColor = $pixels[$i]
            $runLength = 1

            while (($i + $runLength) -lt $pixels.Count) {
                $nextRow = [Math]::Floor(($i + $runLength) / $frameW)

                # STOP run at row boundary OR color change OR max length (64)
                if ($nextRow -ne $row -or $pixels[$i + $runLength] -ne $currentColor -or $runLength -ge 64) {
                    break
                }
                $runLength++
            }

            # Encode: len in top 6 bits, color in bottom 2 bits
            $encodedByte = (($runLength - 1) -shl 2) -bor $currentColor
            $allRuns.Add($encodedByte)

            $i += $runLength
        }
    }

    return ,@($allRuns.ToArray())
}

# --- 4. Process each asset and pick best format ---
$results = @()

foreach ($entry in $validatedEntries) {
    $id = $entry.Id
    $hasFile = -not $entry.IsPlaceholder
    $w = [int]$entry.Width
    $h = [int]$entry.Height
    $frames = [int]$entry.Frames
    $duration = [int]$entry.DurationMs

    if (-not $hasFile) {
        # Placeholder asset - will be declared as extern with null/empty data
        Write-Host "  [PLACEHOLDER] $id ($w x $h)" -ForegroundColor Yellow
        $results += @{
            Id = $id
            Width = $w
            Height = $h
            Frames = $frames
            DurationMs = $duration
            Bpp = 1
            DataVarName = "nullptr"
            DataSize = 0
            IsPlaceholder = $true
        }
        continue
    }

    $pngPath = $entry.FullPath
    # Clone to avoid locking the file
    $tempPng = [System.Drawing.Bitmap]::FromFile($pngPath)
    $png = $tempPng.Clone()
    $tempPng.Dispose()

    $data2Bpp = ConvertTo-2Bpp -png $png -frameCount $frames -frameW $w -frameH $h
    $dataRle = ConvertTo-Rle2Bpp -png $png -frameCount $frames -frameW $w -frameH $h

    $size2Bpp = $data2Bpp.Count
    $sizeRle = $dataRle.Count

    $useRle = $sizeRle -lt $size2Bpp
    $chosenData = if ($useRle) { $dataRle } else { $data2Bpp }
    $chosenSize = if ($useRle) { $sizeRle } else { $size2Bpp }
    $chosenBpp = if ($useRle) { 3 } else { 2 }

    $formatName = if ($useRle) { "RLE_2BPP" } else { "2BPP" }
    $savings = if ($useRle) {
        [Math]::Round((1 - $sizeRle / $size2Bpp) * 100, 1)
    } else {
        [Math]::Round((1 - $size2Bpp / $sizeRle) * 100, 1)
    }

    Write-Host "  [$formatName] $id ($w x $h, $frames frame(s)) - $chosenSize bytes (saved $savings% vs other)" -ForegroundColor Gray

    $png.Dispose()

    $results += @{
        Id = $id
        Width = $w
        Height = $h
        Frames = $frames
        DurationMs = $duration
        Bpp = $chosenBpp
        Data = $chosenData
        DataSize = $chosenSize
        IsPlaceholder = $false
    }
}

Write-Host "[3/4] Encoded $($results.Count) assets." -ForegroundColor Green

# --- 5. Generate C++ Header ---
$headerContent = @"
#ifndef GENERATED_ASSETS_H
#define GENERATED_ASSETS_H

#include <pgmspace.h>
#include "GraphicAssetTypes.h"

"@

$sourceContent = @"
#include "GeneratedAssets.h"

"@

# Generate declarations and definitions
foreach ($r in $results) {
    $assetId = $r.Id
    if ($r.IsPlaceholder) {
        $headerContent += "extern const GraphicAssetData $assetId;`n"
        $sourceContent += @"
// Placeholder asset: $assetId
const GraphicAssetData $assetId(nullptr, $($r.Width), $($r.Height));

"@
        continue
    }

    $headerContent += "extern const GraphicAssetData $($r.Id);`n"

    # Generate byte array
    $varName = "data_$($r.Id)"
    $byteLines = @()
    $bytesPerLine = 16

    $hexChunks = @()
    for ($i = 0; $i -lt $r.Data.Count; $i += $bytesPerLine) {
        $chunk = $r.Data[$i..([Math]::Min($i + $bytesPerLine - 1, $r.Data.Count - 1))]
        $hexValues = $chunk | ForEach-Object { "0x$($_.ToString('X2'))" }
        $hexChunks += "    " + ($hexValues -join ", ")
    }

    $allHex = $hexChunks -join ",`n"
    $byteArray = "const unsigned char $varName[] PROGMEM = {`n$allHex`n};"

    $sourceContent += "$byteArray`n`n"

    # Generate GraphicAssetData constructor
    $bppConst = if ($r.Bpp -eq 3) { "RLE_2BPP" } else { "TWO_BPP" }

    if ($r.Frames -le 1) {
        $sourceContent += "const GraphicAssetData $($r.Id)($varName, $($r.Width), $($r.Height), $bppConst);`n`n"
    } else {
        $sourceContent += "const GraphicAssetData $($r.Id)($varName, $($r.Width), $($r.Height), $bppConst, $($r.Frames), $($r.DurationMs));`n`n"
    }
}

$headerContent += "`n#endif // GENERATED_ASSETS_H`n"

# Write output files
$headerContent | Out-File -FilePath $HeaderFile -Encoding utf8 -NoNewline
$sourceContent | Out-File -FilePath $SourceFile -Encoding utf8 -NoNewline

Write-Host "[4/4] Generated GeneratedAssets.h and GeneratedAssets.cpp in $OutputDir" -ForegroundColor Green
Write-Host "=== Asset Pipeline Complete ===" -ForegroundColor Cyan
