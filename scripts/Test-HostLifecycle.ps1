# Loads the built PNORDE VST3 the way Ableton does, opens/plays/closes it many
# times, then quits, and fails if anything freezes or keeps growing.
#   powershell -ExecutionPolicy Bypass -File .\scripts\Test-HostLifecycle.ps1 -BuildFolder build -JucePath 'PATH\TO\JUCE'
param(
    [string]$BuildFolder = 'build',
    [string]$JucePath = '',
    [int]$Rounds = 9,
    [int]$TimeoutSeconds = 180
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$cmake = 'cmake'
if (-not $JucePath) { $JucePath = Join-Path $root 'third_party\JUCE' }
$vst3 = Join-Path $root "$BuildFolder\PnordeDreamSequencer_artefacts\Release\VST3\PNORDE - Dream Sequencer.vst3"
if (-not (Test-Path $vst3)) { throw "Build the plug-in first: $vst3 not found" }

$toolBuild = Join-Path $root 'build-hostlifecycle'
& $cmake -S $root -B $toolBuild -A x64 "-DPNORDE_JUCE_DIR=$JucePath" -DPNORDE_BUILD_HOST_LIFECYCLE=ON | Out-Null
& $cmake --build $toolBuild --config Release --target PnordeHostLifecycle -- /m /v:minimal
if ($LASTEXITCODE -ne 0) { throw 'Host lifecycle tool failed to build' }
$exe = (Get-ChildItem (Join-Path $toolBuild 'PnordeHostLifecycle_artefacts') -Recurse -Filter '*.exe' | Select-Object -First 1).FullName

# The outer timeout also catches a freeze while Windows unloads the plug-in,
# which happens after the tool's own watchdog has stopped.
function Invoke-HostTest([string]$Name, [string[]]$Arguments) {
    $log = Join-Path $env:TEMP "pnorde_$Name.log"
    $p = Start-Process -FilePath $exe -ArgumentList (@("`"$vst3`"") + $Arguments) -PassThru -NoNewWindow -RedirectStandardOutput $log
    $null = $p.Handle   # lets PowerShell read the exit code later
    $started = Get-Date
    if (-not $p.WaitForExit($TimeoutSeconds * 1000)) {
        Stop-Process -Id $p.Id -Force
        Get-Content $log
        throw "FAIL: PNORDE $Name test froze (killed after $TimeoutSeconds s)"
    }
    $p.WaitForExit()
    Get-Content $log
    'Total run {0:N1} s, exit code {1}' -f ((Get-Date) - $started).TotalSeconds, $p.ExitCode
    if ($p.ExitCode -ne 0) { throw "FAIL: $Name exit code $($p.ExitCode)" }
}
Invoke-HostTest 'host_lifecycle' @("$Rounds")
# v0.13.1: a song PNORDE cannot read must go back to the DAW exactly as it came.
Invoke-HostTest 'damaged_songs' @('--damaged-songs')
