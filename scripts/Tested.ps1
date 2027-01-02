<##
.SYNOPSIS
    What a build makes, and whether it is still exactly what was tested. Used by the other scripts, not by hand.
.DESCRIPTION
    Get-PnordeParts    the three parts: VST3, LV2, the program. Bundle = what gets copied, Binary = the file that counts.
    Save-Tested        writes the fingerprint (SHA256) of every part into <build folder>\TESTED.txt
    Assert-Tested      stops when a part was changed or rebuilt after its tests
    Get-PnordePort     the files of the PNORDE MIDI CABLE port, and every place where they have to lie. Empty when PNORDE was built without it.
    Get-PnordeVersion  the number in CMakeLists.txt
    Get-Licences       every licence text that has to come along with PNORDE
##>
function Get-PnordeParts([string]$Build) {
    $made = Join-Path $Build 'PnordeDreamSequencer_artefacts\Release'
    $name = 'PNORDE - Dream Sequencer'
    [pscustomobject]@{ Name = 'VST3'; Bundle = "$made\VST3\$name.vst3"; Binary = "$made\VST3\$name.vst3\Contents\x86_64-win\$name.vst3" }
    [pscustomobject]@{ Name = 'LV2'; Bundle = "$made\LV2\$name.lv2"; Binary = "$made\LV2\$name.lv2\$name.dll" }
    [pscustomobject]@{ Name = 'Program'; Bundle = "$made\Standalone\$name.exe"; Binary = "$made\Standalone\$name.exe" }
}
function Get-PnordePort([string]$Build) {
    $from = Join-Path $Build 'midi-cable'
    if (-not (Test-Path -LiteralPath (Join-Path $from 'PnordeMidiCable.dll') -PathType Leaf)) { return }
    foreach ($name in 'PnordeMidiCable.dll', 'Windows.Devices.Midi2.dll', 'Windows.Devices.Midi2.pri') {
        [pscustomobject]@{ Name = $name; File = Join-Path $from $name
            Copies = @(Get-PnordeParts $Build | ForEach-Object { Join-Path (Split-Path $_.Binary) $name }) }
    }
}
function Get-Fingerprint([string]$File) { (Get-FileHash -LiteralPath $File -Algorithm SHA256).Hash }
function Save-Tested([string]$Build) {
    $lines = @(Get-PnordeParts $Build | ForEach-Object { "$($_.Name) $(Get-Fingerprint $_.Binary)" })
    $lines += @(Get-PnordePort $Build | ForEach-Object { "$($_.Name) $(Get-Fingerprint $_.File)" })
    Set-Content -LiteralPath (Join-Path $Build 'TESTED.txt') -Encoding ascii -Value $lines
    $lines
}
function Assert-Tested([string]$Build) {
    $marker = Join-Path $Build 'TESTED.txt'
    if (-not (Test-Path -LiteralPath $marker -PathType Leaf)) { throw 'Run Build-And-Test.ps1 first.' }
    $tested = @(Get-Content -LiteralPath $marker)
    foreach ($part in Get-PnordeParts $Build) {
        if (-not (Test-Path -LiteralPath $part.Binary -PathType Leaf)) { throw "Missing: $($part.Binary). Run Build-And-Test.ps1 first." }
        if ($tested -notcontains "$($part.Name) $(Get-Fingerprint $part.Binary)") { throw "$($part.Name) has changed since its tests. Run Build-And-Test.ps1 again." }
    }
    foreach ($file in Get-PnordePort $Build) {
        foreach ($copy in @($file.File) + $file.Copies) {
            if (-not (Test-Path -LiteralPath $copy -PathType Leaf)) { throw "Missing: $copy. Run Build-And-Test.ps1 first." }
            if ($tested -notcontains "$($file.Name) $(Get-Fingerprint $copy)") { throw "$copy has changed since the tests. Run Build-And-Test.ps1 again." }
        }
    }
}
function Get-PnordeVersion([string]$Root) {
    (Select-String -LiteralPath (Join-Path $Root 'CMakeLists.txt') -Pattern 'project\(PnordeDreamSequencer VERSION ([0-9.]+)').Matches[0].Groups[1].Value
}
function Get-Licences([string]$Root, [string]$Juce) {
    if (-not $Juce) { $Juce = Join-Path $Root 'third_party\JUCE' }
    $files = @('NOTICE.md', 'LICENSE', 'THIRD_PARTY_NOTICES.md', 'third_party_licenses\Audiowide-OFL.txt', 'third_party_licenses\Windows-MIDI-Services-MIT.txt', 'third_party\fonts\ChakraPetch\OFL.txt', 'third_party\fonts\JetBrainsMono\OFL.txt') |
        ForEach-Object { Join-Path $Root $_ }
    $files += Join-Path $Juce 'LICENSE.md'
    foreach ($file in $files) { if (-not (Test-Path -LiteralPath $file -PathType Leaf)) { throw "A licence text is missing: $file (JUCE: use -JucePath, or run Get-JUCE.ps1)" } }
    # The libraries inside JUCE. AAX and AU are not in PNORDE.
    $inside = Get-ChildItem -LiteralPath (Join-Path $Juce 'modules') -Recurse -File | Where-Object {
        $_.Name -match '^(COPYING|LICENSE(\.txt|\.md)?)$' -and $_.FullName -notmatch '\\(AAX|AU|asio|oboe|typescript)\\' } | Sort-Object FullName
    $files + @($inside | ForEach-Object { $_.FullName })
}
