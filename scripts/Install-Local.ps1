<##
.SYNOPSIS
    Install the just-tested VST3 plug-in (only that) to the normal Windows VST3 folder.
    The double-click installer (Make-Installer.ps1) is easier and brings the program along.
.DESCRIPTION
    Administrator-only. Saves a verified backup to user's Documents, checks
    the fingerprint written by Build-And-Test.ps1 and attempts rollback.
    Users who prefer another VST3 directory can install manually instead.
##>
param(
    [string]$BuildFolder = 'build',
    [switch]$AllowExperimentalInstall
)
$ErrorActionPreference = 'Stop'
if (-not $AllowExperimentalInstall) {
    throw 'This replaces the PNORDE you have now (a backup is kept). Add -AllowExperimentalInstall when you want that.'
}
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$build = Join-Path $root $BuildFolder
$bundle = Join-Path $build 'PnordeDreamSequencer_artefacts\Release\VST3\PNORDE - Dream Sequencer.vst3'
$relativeBinary = 'Contents\x86_64-win\PNORDE - Dream Sequencer.vst3'
$binary = Join-Path $bundle $relativeBinary
$target = Join-Path $env:CommonProgramFiles 'VST3\PNORDE - Dream Sequencer.vst3'
. (Join-Path $PSScriptRoot 'Tested.ps1')
$principal = [Security.Principal.WindowsPrincipal]::new([Security.Principal.WindowsIdentity]::GetCurrent())
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) { throw 'Please run this INSTALL script in an Administrator PowerShell window.' }
if (@(Get-Process | Where-Object { $_.ProcessName -match '^Ableton Live(\s|$)' }).Count -gt 0) { throw 'Close Ableton Live before installation.' }
Assert-Tested $build
$hash = Get-Fingerprint $binary
$backupRoot = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'PNORDE-Backups'
$backup = $null
if (Test-Path -LiteralPath $target) {
    New-Item -ItemType Directory -Path $backupRoot -Force | Out-Null
    $backup = Join-Path $backupRoot ("PNORDE_before_v$(Get-PnordeVersion $root)_" + (Get-Date -Format yyyyMMdd_HHmmss) + '.vst3')
    Copy-Item -LiteralPath $target -Destination $backup -Recurse -Force
    if (-not (Test-Path -LiteralPath (Join-Path $backup $relativeBinary) -PathType Leaf)) { throw 'Backup missing VST3 binary. Cancelled.' }
    $oldHash = (Get-FileHash -LiteralPath (Join-Path $target $relativeBinary) -Algorithm SHA256).Hash
    if ((Get-FileHash -LiteralPath (Join-Path $backup $relativeBinary) -Algorithm SHA256).Hash -ne $oldHash) { throw 'Backup checksum mismatch. Cancelled.' }
    Write-Host "Backup: $backup" -ForegroundColor Green
}
try {
    if (Test-Path -LiteralPath $target) { Remove-Item -LiteralPath $target -Recurse -Force }
    Copy-Item -LiteralPath $bundle -Destination $target -Recurse -Force
    if ((Get-FileHash -LiteralPath (Join-Path $target $relativeBinary) -Algorithm SHA256).Hash -ne $hash) { throw 'Installed binary checksum mismatch' }
} catch {
    $errorText = $_
    if ($backup) {
        try {
            if (Test-Path -LiteralPath $target) { Remove-Item -LiteralPath $target -Recurse -Force }
            Copy-Item -LiteralPath $backup -Destination $target -Recurse -Force
            if ((Get-FileHash -LiteralPath (Join-Path $target $relativeBinary) -Algorithm SHA256).Hash -ne $oldHash) { throw 'Restored hash did not match backup' }
            throw "Install failed, old PNORDE restored: $errorText"
        } catch {
            Write-Warning "If needed, manually restore the backup located at: $backup"
            throw
        }
    }
    throw "First install failed; no previous installation to restore: $errorText"
}
Write-Host "PNORDE $(Get-PnordeVersion $root) is installed." -ForegroundColor Green
