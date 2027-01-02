<##
.SYNOPSIS
    Build PNORDE (VST3, LV2 and the program) and run every test.
.DESCRIPTION
    Run from anywhere; $PSScriptRoot locates this source tree, not a drive letter.
    Requires Windows, CMake, VS C++ build tools, and JUCE source.
    DOES NOT install anything. How: docs/BUILDING.md
##>
param(
    [string]$BuildFolder = 'build',
    [string]$JucePath = '',
    [string]$Midi2Path = ''      # the unpacked package Windows.Devices.Midi2: PNORDE MIDI CABLE gets a MIDI port of its own (docs/BUILDING.md)
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'Tested.ps1')
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$build = Join-Path $root $BuildFolder
if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) { throw 'CMake is missing from PATH.' }
$flags = @('-DPNORDE_BUILD_PROGRAM_STATE_TESTS=ON', '-DPNORDE_BUILD_NUMERICAL_TESTS=ON',
    '-DPNORDE_BUILD_MUSICAL_TESTS=ON', '-DPNORDE_BUILD_UI_TESTS=ON',
    '-DPNORDE_BUILD_CC_MAPPING_TESTS=ON', '-DPNORDE_BUILD_POLLING_TESTS=ON',
    '-DPNORDE_BUILD_DEVELOPER_TESTS=ON', '-DPNORDE_BUILD_V0628_TESTS=ON',
    '-DPNORDE_BUILD_V0629_TESTS=ON', '-DPNORDE_BUILD_EUCLIDEAN_TESTS=ON', '-DPNORDE_BUILD_V0636_TESTS=ON', '-DPNORDE_BUILD_V0638_TESTS=ON', '-DPNORDE_BUILD_V0640_SHORTCUT_TESTS=ON', '-DPNORDE_BUILD_V0641_HOVER_TESTS=ON', '-DPNORDE_BUILD_V0642_CHORD_TESTS=ON', '-DPNORDE_BUILD_V0643_CHORD_CLOCK_TESTS=ON', '-DPNORDE_BUILD_V0644_CHORD_TRANSFORM_TESTS=ON', '-DPNORDE_BUILD_V0645_CHORD_DUPLICATE_TESTS=ON', '-DPNORDE_BUILD_V0646_VISUAL_TESTS=ON', '-DPNORDE_BUILD_V0647_FULL_ORDER_TESTS=ON', '-DPNORDE_BUILD_V0648_CHORD_NAMING_TESTS=ON', '-DPNORDE_BUILD_V0649_JAZZ_TESTS=ON', '-DPNORDE_BUILD_V0700_CHORD_FOUNDATION_TESTS=ON', '-DPNORDE_BUILD_V0701_CHORD_BUILDER_TESTS=ON', '-DPNORDE_BUILD_V0702_COLUMN_TESTS=ON', '-DPNORDE_BUILD_V0703_PITCH_PRIORITY_TESTS=ON', '-DPNORDE_BUILD_V0704_JAZZ_TESTS=ON', '-DPNORDE_BUILD_V0705_VOICING_TESTS=ON', '-DPNORDE_BUILD_V0706_VOICING_TESTS=ON')
if ($JucePath) { $flags += "-DPNORDE_JUCE_DIR=$JucePath" }
$flags += "-DPNORDE_MIDI2=$($Midi2Path.Replace('\', '/'))"
Write-Host '[1/3] Configure' -ForegroundColor Cyan
& cmake -S $root -B $build -A x64 @flags
if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed' }
# The three parts of PNORDE, and every test (a new test needs a line in tests\all-tests.txt).
$plugins = @('PnordeDreamSequencer_VST3', 'PnordeDreamSequencer_LV2', 'PnordeDreamSequencer_Standalone')
if ($Midi2Path) { $plugins += 'PnordeMidiCableFiles' }
$targets = @(Get-Content -LiteralPath (Join-Path $root 'tests\all-tests.txt') | Where-Object { $_ -match '^Pnorde' } | ForEach-Object { ($_ -split ' ')[0] })
Write-Host '[2/3] Build' -ForegroundColor Cyan
& cmake --build $build --config Release --target @plugins @targets --parallel 4
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
# Every test is a small program of its own, so several can run at the same time. What each one
# says is kept in <build folder>\test-logs; a test that fails is shown here.
$atOnce = [Math]::Max(2, [Math]::Min(8, [int]([Environment]::ProcessorCount / 2)))
Write-Host "[3/3] Run tests, $atOnce at the same time" -ForegroundColor Cyan
$logs = Join-Path $build 'test-logs'
New-Item -ItemType Directory -Force -Path $logs | Out-Null
$tests = @()
foreach ($name in $targets) {
    $found = @(Get-ChildItem -LiteralPath $build -Recurse -File -Filter "$name.exe" |
        Where-Object { $_.FullName -like '*\Release\*' })
    if ($found.Count -ne 1) { throw "Could not uniquely locate $name.exe" }
    while (@($tests | Where-Object { -not $_.Process.HasExited }).Count -ge $atOnce) { Start-Sleep -Milliseconds 50 }
    $process = Start-Process -FilePath $found[0].FullName -PassThru -NoNewWindow `
        -RedirectStandardOutput (Join-Path $logs "$name.txt") -RedirectStandardError (Join-Path $logs "$name.err.txt")
    $null = $process.Handle      # without this line Windows PowerShell forgets the exit code
    $tests += [pscustomobject]@{ Name = $name; Process = $process }
}
$failed = @()
foreach ($test in $tests) {
    $test.Process.WaitForExit()
    if ($test.Process.ExitCode -eq 0) { Write-Host "PASS: $($test.Name)" -ForegroundColor Green; continue }
    $failed += $test.Name
    Write-Host "FAIL: $($test.Name), exit code $($test.Process.ExitCode)" -ForegroundColor Red
    Get-Content -LiteralPath (Join-Path $logs "$($test.Name).txt"), (Join-Path $logs "$($test.Name).err.txt") -Tail 40
}
if ($failed.Count -gt 0) { throw "TEST FAILED: $($failed -join ', ')" }
if ($tests.Count -ne $targets.Count) { throw "Only $($tests.Count) of $($targets.Count) tests ran" }
$parts = @(Get-PnordeParts $build)
foreach ($part in $parts) { if (-not (Test-Path -LiteralPath $part.Binary -PathType Leaf)) { throw "$($part.Name) is missing: $($part.Binary)" } }
# The real program: it starts, plays and saves by itself, without showing a window (Source/PnordeStandaloneApp.cpp).
$try = Join-Path $build 'program-test'
if (Test-Path -LiteralPath $try) { Remove-Item -LiteralPath $try -Recurse -Force }
New-Item -ItemType Directory -Path $try | Out-Null
$program = Start-Process -FilePath ($parts | Where-Object Name -eq 'Program').Binary -ArgumentList "`"--self-test=$try`"" -PassThru
$null = $program.Handle
if (-not $program.WaitForExit(60000)) { $program.Kill(); throw 'The program did not end its own test.' }
Get-Content -LiteralPath (Join-Path $try 'result.txt') | Write-Host
if ($program.ExitCode -ne 0) { throw 'The program failed its own test.' }
# PNORDE stays off the internet. Windows can only go online through one of these libraries, and a program
# that uses one has its name inside. (iphlpapi is allowed: JUCE only asks it for the list of network cards.)
foreach ($part in $parts) {
    $inside = [Text.Encoding]::GetEncoding(28591).GetString([IO.File]::ReadAllBytes($part.Binary)).ToLowerInvariant()
    $network = @('wininet', 'ws2_32', 'wsock32', 'winhttp', 'urlmon', 'mswsock', 'dnsapi', 'webview2loader') | Where-Object {
        $inside.Contains("$_") -or $inside.Contains(($_.ToCharArray() -join "`0")) }
    # (Microsoft's Windows.Devices.Midi2.dll has two of them inside. It is a file of its own, and only PNORDE MIDI CABLE loads it.)
    if ($network) { throw "NETWORK LIBRARY FOUND in $($part.Name): $($network -join ', ')" }
}
Write-Host 'PASS: no internet library in PNORDE' -ForegroundColor Green
Save-Tested $build | Write-Host
Write-Host "PNORDE $(Get-PnordeVersion $root): ALL TESTS PASSED!" -ForegroundColor Green
Write-Host 'Nothing was installed. Make-Installer.ps1 makes the double-click installer from it; Install-Local.ps1 installs it directly.' -ForegroundColor Yellow
