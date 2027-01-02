<##
.SYNOPSIS
    Make the double-click installer "PNORDE Setup <version>.exe" from the tested parts: VST3, the program, LV2.
.DESCRIPTION
    Run AFTER Build-And-Test.ps1. Refuses parts that were changed since their tests.
    Installs nothing. The result is in <build folder>\installer.
##>
param([string]$BuildFolder = 'build', [string]$JucePath = '',
    [string]$TestFolder = '')      # only for trying out its window: everything goes into this empty folder
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$build = Join-Path $root $BuildFolder
. (Join-Path $PSScriptRoot 'Tested.ps1')
Assert-Tested $build
$vst3, $lv2, $program = Get-PnordeParts $build
$info = Join-Path $vst3.Bundle 'Contents\Resources\moduleinfo.json'
$version = Get-PnordeVersion $root
$work = Join-Path $build 'installer-build'
$out = Join-Path $build 'installer'
New-Item -ItemType Directory -Force -Path $work, $out | Out-Null
# One text with every licence that has to come along.
$notices = Join-Path $work 'notices.txt'
$licences = Get-Licences $root $JucePath
$text = ($licences | ForEach-Object { [IO.File]::ReadAllText($_) }) -join "`r`n`r`n==========================================================`r`n`r`n"
[IO.File]::WriteAllText($notices, ($text -replace "`r?`n", "`r`n"), (New-Object Text.UTF8Encoding $true))
$slash = { param($path) $path.Replace('\', '/') }
$port = @(Get-PnordePort $build)
$portFolder = if ($port) { & $slash (Split-Path $port[0].File) } else { '' }
& cmake -S (Join-Path $root 'tools\installer') -B $work -A x64 "-DPNORDE_SETUP_VERSION=$version" "-DPNORDE_SETUP_NOTICES=$(& $slash $notices)" `
    "-DPNORDE_SETUP_BINARY=$(& $slash $vst3.Binary)" "-DPNORDE_SETUP_INFO=$(& $slash $info)" "-DPNORDE_SETUP_SHA256=$(Get-Fingerprint $vst3.Binary)" `
    "-DPNORDE_SETUP_APP=$(& $slash $program.Binary)" "-DPNORDE_SETUP_APP_SHA256=$(Get-Fingerprint $program.Binary)" `
    "-DPNORDE_SETUP_LV2=$(& $slash $lv2.Bundle)" "-DPNORDE_SETUP_LV2_SHA256=$(Get-Fingerprint $lv2.Binary)" "-DPNORDE_SETUP_PORT=$portFolder" "-DPNORDE_SETUP_TEST_FOLDER=$(& $slash $TestFolder)"
if ($LASTEXITCODE -ne 0) { throw 'CMake configure of the installer failed' }
& cmake --build $work --config Release
if ($LASTEXITCODE -ne 0) { throw 'Build of the installer failed' }
$setup = Join-Path $out $(if ($TestFolder) { 'TRY OUT.exe' } else { "PNORDE Setup $version.exe" })
Copy-Item -LiteralPath (Join-Path $work 'Release\PnordeSetup.exe') -Destination $setup -Force
# Are the tested parts really inside?
$inside = [Text.Encoding]::GetEncoding(28591).GetString([IO.File]::ReadAllBytes($setup))
foreach ($part in $vst3, $lv2, $program) {
    $bytes = [Text.Encoding]::GetEncoding(28591).GetString([IO.File]::ReadAllBytes($part.Binary))
    if ($inside.IndexOf($bytes, [StringComparison]::Ordinal) -lt 0 -or $inside.IndexOf((Get-Fingerprint $part.Binary), [StringComparison]::Ordinal) -lt 0) { throw "The installer does not contain the tested $($part.Name)." }
}
foreach ($file in $port) {
    $bytes = [Text.Encoding]::GetEncoding(28591).GetString([IO.File]::ReadAllBytes($file.File))
    if ($inside.IndexOf($bytes, [StringComparison]::Ordinal) -lt 0 -or $inside.IndexOf((Get-Fingerprint $file.File), [StringComparison]::Ordinal) -lt 0) { throw "The installer does not contain the tested $($file.Name)." }
}
Write-Host "Installer ready: $setup" -ForegroundColor Green
