<#
.SYNOPSIS
    One-command Windows (Win64) build, cook, package, and zip script for Duck (UE 5.9).

.EXAMPLE
    .\Tools\build_windows_zip.ps1
    .\Tools\build_windows_zip.ps1 -Config Shipping
    .\Tools\build_windows_zip.ps1 -Config Development -OutZip "C:\Temp\Duck-Win64.zip"
#>
[CmdletBinding()]
param(
    [ValidateSet("Development", "Shipping")]
    [string]$Config = "Development",

    [string]$UeRoot = $env:UE_ROOT,

    [string]$OutZip = ""
)

$ErrorActionPreference = "Stop"

$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$UProject = Join-Path $ProjectRoot "Duck.uproject"
if (-not (Test-Path $UProject)) {
    throw "Duck.uproject not found at $UProject"
}

if ([string]::IsNullOrWhiteSpace($UeRoot)) {
    $Candidates = @(
        (Join-Path $env:USERPROFILE "Epic Games\UE_5.9"),
        "C:\Program Files\Epic Games\UE_5.9"
    )
    foreach ($Candidate in $Candidates) {
        if (Test-Path (Join-Path $Candidate "Engine\Build\BatchFiles\RunUAT.bat")) {
            $UeRoot = $Candidate
            break
        }
    }
}

if ([string]::IsNullOrWhiteSpace($UeRoot) -or -not (Test-Path (Join-Path $UeRoot "Engine\Build\BatchFiles\RunUAT.bat"))) {
    throw "UE 5.9 not found. Install UE 5.9 or set UE_ROOT (e.g. `$env:UE_ROOT = 'C:\Program Files\Epic Games\UE_5.9')."
}

$VersionFile = Join-Path $UeRoot "Engine\Build\Build.version"
if (Test-Path $VersionFile) {
    $Ver = Get-Content $VersionFile -Raw | ConvertFrom-Json
    if ($Ver.MajorVersion -ne 5 -or $Ver.MinorVersion -ne 9) {
        throw "Expected UE 5.9, found $($Ver.MajorVersion).$($Ver.MinorVersion) at $UeRoot"
    }
}

$RunUAT = Join-Path $UeRoot "Engine\Build\BatchFiles\RunUAT.bat"
$ReleaseDir = Join-Path $ProjectRoot "Saved\Releases"
$ArchiveDir = Join-Path $ReleaseDir "Win64-$Config"
$LogFile = Join-Path $ReleaseDir "win64-$($Config.ToLower())-uat.log"
if ([string]::IsNullOrWhiteSpace($OutZip)) {
    $OutZip = Join-Path $ReleaseDir "Duck-Win64-$Config.zip"
}

New-Item -ItemType Directory -Force -Path $ReleaseDir | Out-Null
if (Test-Path $ArchiveDir) {
    Remove-Item -Recurse -Force $ArchiveDir
}

Write-Host "Building, cooking, and packaging Duck ($Config Win64)..." -ForegroundColor Cyan
Write-Host "  UE Root : $UeRoot"
Write-Host "  Archive : $ArchiveDir"
Write-Host "  Log     : $LogFile"

$UatArgs = @(
    "BuildCookRun",
    "-project=$UProject",
    "-nop4",
    "-unattended",
    "-utf8output",
    "-platform=Win64",
    "-clientconfig=$Config",
    "-build",
    "-cook",
    "-stage",
    "-pak",
    "-package",
    "-archive",
    "-archivedirectory=$ArchiveDir",
    "-nodebuginfo"
)

& $RunUAT @UatArgs *>&1 | Tee-Object -FilePath $LogFile
if ($LASTEXITCODE -ne 0) {
    throw "RunUAT failed with exit code $LASTEXITCODE. Inspect $LogFile"
}

$WindowsOut = Join-Path $ArchiveDir "Windows"
if (-not (Test-Path $WindowsOut)) {
    $WindowsOut = $ArchiveDir
}

$ExePath = Join-Path $WindowsOut "Duck.exe"
$BinExePath = Join-Path $WindowsOut "Duck\Binaries\Win64\Duck.exe"
if (-not (Test-Path $ExePath) -and -not (Test-Path $BinExePath)) {
    throw "Package finished but Duck.exe was not found under $WindowsOut"
}

$PakFiles = Get-ChildItem -Path $WindowsOut -Recurse -Filter "*.pak" -ErrorAction SilentlyContinue
if (-not $PakFiles) {
    throw "Package finished but no .pak files were found under $WindowsOut"
}

if (Test-Path $OutZip) {
    Remove-Item -Force $OutZip
}

Write-Host "Zipping packaged Windows build to $OutZip ..." -ForegroundColor Cyan
Compress-Archive -Path (Join-Path $WindowsOut "*") -DestinationPath $OutZip -CompressionLevel Optimal -Force

$ZipSizeMB = [Math]::Round((Get-Item $OutZip).Length / 1MB, 1)
Write-Host "DONE! Created $OutZip ($ZipSizeMB MB)" -ForegroundColor Green
