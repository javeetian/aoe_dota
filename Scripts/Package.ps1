#requires -Version 5.1
[CmdletBinding()]
param(
    [ValidateSet('Development', 'Shipping')]
    [string] $Configuration = 'Development',

    [string] $EngineRoot,

    [ValidatePattern('^(?:/[A-Za-z0-9_]+)+$')]
    [string] $Map = '/Engine/Maps/Entry',

    [switch] $Zip
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$Root = Split-Path -Parent $PSScriptRoot
$Project = Join-Path $Root 'EmpireDota.uproject'
$Association = (Get-Content -LiteralPath $Project -Raw | ConvertFrom-Json).EngineAssociation

function Resolve-InstalledEngine {
    if ($EngineRoot) {
        $Candidates = @($EngineRoot)
    } elseif ($env:UE_ROOT) {
        $Candidates = @($env:UE_ROOT)
    } else {
        $Candidates = @(
            (Get-ItemPropertyValue -LiteralPath "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$Association" `
                -Name InstalledDirectory -ErrorAction SilentlyContinue)
            (Join-Path $env:ProgramFiles "Epic Games\UE_$Association")
            (Join-Path $env:USERPROFILE "Epic Games\UE_$Association")
        )
    }

    foreach ($Candidate in $Candidates) {
        if ($Candidate -and
            (Test-Path -LiteralPath (Join-Path $Candidate 'Engine\Build\InstalledBuild.txt') -PathType Leaf) -and
            (Test-Path -LiteralPath (Join-Path $Candidate 'Engine\Build\BatchFiles\RunUAT.bat') -PathType Leaf) -and
            (Test-Path -LiteralPath (Join-Path $Candidate 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe') -PathType Leaf)) {
            return (Resolve-Path -LiteralPath $Candidate).ProviderPath
        }
    }
    throw "Installed Unreal Engine $Association was not found. Pass -EngineRoot or set UE_ROOT to the installation directory."
}

function Get-ExecutableEvidence([string] $Path) {
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        throw "UAT reported success but the archived executable is missing: $Path"
    }
    $File = Get-Item -LiteralPath $Path
    if ($File.Length -eq 0) {
        throw "The archived executable is empty: $Path"
    }
    [pscustomobject] @{
        Path = $File.FullName
        Bytes = $File.Length
        SHA256 = (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash
    }
}

$UE = Resolve-InstalledEngine
$Version = Get-Content -LiteralPath (Join-Path $UE 'Engine\Build\Build.version') -Raw | ConvertFrom-Json
if ("$($Version.MajorVersion).$($Version.MinorVersion)" -ne $Association) {
    throw "The project requires Unreal Engine $Association; '$UE' reports $($Version.MajorVersion).$($Version.MinorVersion)."
}
$SourceCommit = $null
$SourceDirty = $null
if (Get-Command git -ErrorAction SilentlyContinue) {
    $Revision = & git -C $Root rev-parse --verify HEAD 2>$null
    if ($LASTEXITCODE -eq 0) {
        $SourceCommit = "$Revision"
        $Changes = & git -C $Root status --porcelain --untracked-files=normal
        if ($LASTEXITCODE -eq 0) { $SourceDirty = [bool]$Changes }
    }
}

$RunId = [DateTime]::UtcNow.ToString('yyyyMMddTHHmmssZ') + '-' + [guid]::NewGuid().ToString('N').Substring(0, 8)
$RunDir = Join-Path $Root ".build\packages\Win64\$Configuration\$RunId"
$Archive = Join-Path $RunDir 'Archive'
$Logs = Join-Path $RunDir 'UAT'
New-Item -ItemType Directory -Path $Archive, $Logs -Force | Out-Null

$UAT = Join-Path $UE 'Engine\Build\BatchFiles\RunUAT.bat'
$UatArguments = @(
    'BuildCookRun', "-project=$Project", '-target=EmpireDota', '-platform=Win64', '-clientarchitecture=x64',
    "-clientconfig=$Configuration", '-build', '-cook', "-map=$Map", '-stage', '-pak', '-iostore', '-package',
    '-prereqs', '-nodebuginfo', '-archive', "-archivedirectory=$Archive", '-unattended', '-nop4', '-utf8output',
    '-nocompileuat', '-noturnkeyvariables', '-ubtargs=-NoUBA'
)

Write-Host "Packaging Win64 $Configuration ($Map) with $UE"
Write-Host "Archive: $Archive"
Write-Host "UAT logs: $Logs"
$PreviousLogFolder = $env:uebp_LogFolder
$PreviousFinalLogFolder = $env:uebp_FinalLogFolder
try {
    # Keep UAT/UBT/cook diagnostics beside this run, out of the distributable archive.
    $env:uebp_LogFolder = $Logs
    $env:uebp_FinalLogFolder = $Logs
    & $UAT @UatArguments | Out-Host
    $UatExit = $LASTEXITCODE
    if ($UatExit -ne 0) {
        throw "BuildCookRun failed (exit $UatExit). See $Logs."
    }
} finally {
    $env:uebp_LogFolder = $PreviousLogFolder
    $env:uebp_FinalLogFolder = $PreviousFinalLogFolder
}

# The Win64 component of -archivedirectory prevents UAT from appending a Windows subdirectory.
$Launcher = Get-ExecutableEvidence (Join-Path $Archive 'EmpireDota.exe')
$GameName = if ($Configuration -eq 'Shipping') { 'EmpireDota-Win64-Shipping.exe' } else { 'EmpireDota.exe' }
$Game = Get-ExecutableEvidence (Join-Path $Archive "EmpireDota\Binaries\Win64\$GameName")
$Prerequisite = Get-ExecutableEvidence (Join-Path $Archive 'Engine\Extras\Redist\en-us\vc_redist.x64.exe')
$PakDirectory = Join-Path $Archive 'EmpireDota\Content\Paks'
if (-not (Test-Path -LiteralPath $PakDirectory -PathType Container)) {
    throw "BuildCookRun did not archive the cooked containers: $PakDirectory"
}
$Containers = @(Get-ChildItem -LiteralPath $PakDirectory -File |
    Where-Object { $_.Length -gt 0 -and $_.Extension -in '.pak', '.utoc', '.ucas' } |
    Sort-Object Name)
if (-not ($Containers | Where-Object Extension -eq '.pak') -or
    -not ($Containers | Where-Object Extension -eq '.utoc') -or
    -not ($Containers | Where-Object Extension -eq '.ucas')) {
    throw "BuildCookRun did not archive both PAK and IoStore data: $PakDirectory"
}

$ZipEvidence = $null
if ($Zip) {
    $ZipPath = Join-Path $RunDir "EmpireDota-Win64-$Configuration.zip"
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [IO.Compression.ZipFile]::CreateFromDirectory($Archive, $ZipPath, [IO.Compression.CompressionLevel]::Fastest, $false)
    $ZipEvidence = [pscustomobject] @{
        Path = $ZipPath
        Bytes = (Get-Item -LiteralPath $ZipPath).Length
        SHA256 = (Get-FileHash -LiteralPath $ZipPath -Algorithm SHA256).Hash
    }
}

$EvidencePath = Join-Path $RunDir 'Package.json'
$Evidence = [pscustomobject] @{
    Archive = $Archive
    Platform = 'Win64'
    Configuration = $Configuration
    Map = $Map
    SourceCommit = $SourceCommit
    SourceDirty = $SourceDirty
    EngineRoot = $UE
    EngineVersion = "$($Version.MajorVersion).$($Version.MinorVersion).$($Version.PatchVersion)-$($Version.Changelist)"
    UatArguments = $UatArguments
    Logs = $Logs
    Launcher = $Launcher
    Game = $Game
    Prerequisite = $Prerequisite
    Containers = @($Containers | Select-Object Name, Length)
    Zip = $ZipEvidence
    EvidenceFile = $EvidencePath
}
$Evidence | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $EvidencePath -Encoding UTF8
Write-Host "Packaged game: $($Game.Path) ($($Game.Bytes) bytes; SHA256 $($Game.SHA256))"
Write-Host "Launcher: $($Launcher.Path)"
if ($ZipEvidence) { Write-Host "Zip: $($ZipEvidence.Path) (SHA256 $($ZipEvidence.SHA256))" }
Write-Host "Package evidence: $EvidencePath"
$Evidence
