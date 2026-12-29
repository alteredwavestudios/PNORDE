<##
.SYNOPSIS
    Pack the tested parts into one ZIP for a GitHub release: VST3, the program, LV2 and all licences.
.DESCRIPTION
    Run AFTER Build-And-Test.ps1; refuses parts that were changed since their tests.
    For people who like to copy files themselves. The installer (Make-Installer.ps1) is easier for everybody else.
    Upload the ZIP to a release, never into the source code. How: docs/PUBLISHING.md
##>
param([string]$BuildFolder = 'build', [string]$JucePath = '')
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$build = Join-Path $root $BuildFolder
. (Join-Path $PSScriptRoot 'Tested.ps1')
Assert-Tested $build
$version = Get-PnordeVersion $root
$dist = Join-Path $build 'dist'
$pack = Join-Path $dist "PNORDE $version"
$zip = Join-Path $dist 'PNORDE-Windows.zip'
if (Test-Path -LiteralPath $dist) { Remove-Item -LiteralPath $dist -Recurse -Force }
New-Item -ItemType Directory -Path "$pack\Licences" | Out-Null
foreach ($part in Get-PnordeParts $build) { Copy-Item -LiteralPath $part.Bundle -Destination $pack -Recurse }
# Every licence with the name of the thing it belongs to in front.
foreach ($file in Get-Licences $root $JucePath) {
    $name = (Split-Path -Leaf (Split-Path -Parent $file)) + ' - ' + (Split-Path -Leaf $file)
    if ((Split-Path -Parent $file) -eq $root) { $name = 'PNORDE - ' + (Split-Path -Leaf $file) }
    if ($name -notmatch '\.(txt|md)$') { $name += '.txt' }
    Copy-Item -LiteralPath $file -Destination (Join-Path "$pack\Licences" $name)
}
@"
PNORDE - Dream Sequencer $version (Windows, 64 bit)

Close your DAW first. Copy what you need:

  PNORDE - Dream Sequencer.vst3   the plug-in      to  C:\Program Files\Common Files\VST3
  PNORDE - Dream Sequencer.exe    without a DAW    anywhere, then double-click it
  PNORDE - Dream Sequencer.lv2    for Ardour, Carla and others without VST3
                                                   to  C:\Program Files\Common Files\LV2

The .vst3 and the .lv2 are folders. Copy the whole folder.

How to connect PNORDE with your synth: https://github.com/alteredwavestudios/PNORDE/blob/main/docs/MIDI_SETUP.md
Free software under the GNU AGPL, version 3. The source code: https://github.com/alteredwavestudios/PNORDE
"@ | Set-Content -LiteralPath (Join-Path $pack 'READ ME.txt') -Encoding utf8
Compress-Archive -LiteralPath $pack -DestinationPath $zip -CompressionLevel Optimal
Write-Host "Ready for a release: $zip" -ForegroundColor Green
