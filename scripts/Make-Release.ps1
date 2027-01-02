<##
.SYNOPSIS
    Pack the tested parts for a GitHub release: one ZIP for each format, and one with everything.
.DESCRIPTION
    Makes in <build folder>\dist:
      PNORDE-VST3-Windows.zip        the plug-in for most DAWs
      PNORDE-Standalone-Windows.zip  PNORDE without a DAW
      PNORDE-LV2-Windows.zip         the plug-in for Ardour, Carla and others
      PNORDE-Windows.zip             all three
    Every ZIP has all licences and a READ ME.txt. The names must stay: the main page (README.md) links to them.
    Run AFTER Build-And-Test.ps1; refuses parts that were changed since their tests.
    For people who like to copy files themselves. The installer (Make-Installer.ps1) is easier for everybody else.
    Upload the ZIPs to a release, never into the source code. How: docs/PUBLISHING.md
##>
param([string]$BuildFolder = 'build', [string]$JucePath = '')
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$build = Join-Path $root $BuildFolder
. (Join-Path $PSScriptRoot 'Tested.ps1')
Assert-Tested $build
$version = Get-PnordeVersion $root
$dist = Join-Path $build 'dist'
if (Test-Path -LiteralPath $dist) { Remove-Item -LiteralPath $dist -Recurse -Force }

# What READ ME.txt says about each part.
$where = @{
    VST3    = "  PNORDE - Dream Sequencer.vst3   the plug-in      to  C:\Program Files\Common Files\VST3`r`n                                  (it is a folder: copy the whole folder)`r`n                                  Take this one if your DAW can use it: notes and knobs go straight to your synth."
    Program = "  PNORDE - Dream Sequencer.exe    without a DAW    anywhere, then double-click it`r`n                                  To play a synth in a DAW it needs a virtual MIDI cable, for example loopMIDI."
    LV2     = "  PNORDE - Dream Sequencer.lv2    for Ardour, Carla and others without VST3`r`n                                                   to  C:\Program Files\Common Files\LV2`r`n                                  (it is a folder: copy the whole folder)"
}
$packs = [ordered]@{
    'PNORDE-VST3-Windows'       = @('VST3')
    'PNORDE-Standalone-Windows' = @('Program')
    'PNORDE-LV2-Windows'        = @('LV2')
    'PNORDE-Windows'            = @('VST3', 'Program', 'LV2')
}
$parts = Get-PnordeParts $build
$licences = Get-Licences $root $JucePath
foreach ($zipName in $packs.Keys) {
    $pack = Join-Path $dist "$zipName\PNORDE $version"
    New-Item -ItemType Directory -Path "$pack\Licences" | Out-Null
    foreach ($name in $packs[$zipName]) {
        Copy-Item -LiteralPath ($parts | Where-Object Name -eq $name).Bundle -Destination $pack -Recurse
        if ($name -eq 'Program') { Get-PnordePort $build | ForEach-Object { Copy-Item -LiteralPath $_.File -Destination $pack } }      # PNORDE MIDI CABLE
    }
    # Every licence with the name of the thing it belongs to in front.
    foreach ($file in $licences) {
        $name = (Split-Path -Leaf (Split-Path -Parent $file)) + ' - ' + (Split-Path -Leaf $file)
        if ((Split-Path -Parent $file) -eq $root) { $name = 'PNORDE - ' + (Split-Path -Leaf $file) }
        if ($name -notmatch '\.(txt|md)$') { $name += '.txt' }
        Copy-Item -LiteralPath $file -Destination (Join-Path "$pack\Licences" $name)
    }
    @"
PNORDE - Dream Sequencer $version (Windows, 64 bit)

Close your DAW first. Copy what you need:

$(($packs[$zipName] | ForEach-Object { $where[$_] }) -join "`r`n")

How to connect PNORDE with your synth: https://github.com/alteredwavestudios/PNORDE/blob/main/docs/MIDI_SETUP.md
Free software under the GNU AGPL, version 3. The source code: https://github.com/alteredwavestudios/PNORDE
"@ | Set-Content -LiteralPath (Join-Path $pack 'READ ME.txt') -Encoding utf8
    Compress-Archive -LiteralPath $pack -DestinationPath (Join-Path $dist "$zipName.zip") -CompressionLevel Optimal
    Write-Host "Ready for a release: $zipName.zip" -ForegroundColor Green
}
Write-Host "They are in $dist"
