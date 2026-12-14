[CmdletBinding()]
param(
    [Parameter(Position = 0)]
    [ValidateSet('Menu', 'Play', 'Host', 'Join', 'Build', 'Test')]
    [string] $Action = 'Play',

    [string] $EngineRoot,

    [ValidateSet('Editor', 'Game')]
    [string] $Target = 'Editor',

    [ValidateRange(1, 5)]
    [int] $Players = 5,

    [ValidateRange(1, 65535)]
    [int] $Port = 7777,

    [string] $Address = '127.0.0.1',

    [ValidateRange(0, 65535)]
    [int] $ApiPort = 0,

    [string] $ApiToken = '',

    [switch] $Rapid
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$Root = Split-Path -Parent $PSScriptRoot
$Project = Join-Path $Root 'EmpireDota.uproject'
$Map = '/Engine/Maps/Entry'
$Association = (Get-Content -LiteralPath $Project -Raw | ConvertFrom-Json).EngineAssociation

function Resolve-Engine {
    if ($EngineRoot) {
        $Candidates = @($EngineRoot)
    } elseif ($env:UE_ROOT) {
        $Candidates = @($env:UE_ROOT)
    } else {
        $Candidates = @(
            (Get-ItemPropertyValue -Path "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$Association" `
                -Name InstalledDirectory -ErrorAction SilentlyContinue)
            (Join-Path $env:ProgramFiles "Epic Games\UE_$Association")
            (Join-Path $env:USERPROFILE "Epic Games\UE_$Association")
        )
    }

    foreach ($Candidate in $Candidates) {
        if ($Candidate -and (Test-Path -LiteralPath (Join-Path $Candidate 'Engine\Binaries\Win64\UnrealEditor.exe'))) {
            return (Resolve-Path -LiteralPath $Candidate).Path
        }
    }
    throw "Unreal Engine $Association was not found. Set UE_ROOT or pass -EngineRoot with the installation directory."
}

$UE = Resolve-Engine
$Editor = Join-Path $UE 'Engine\Binaries\Win64\UnrealEditor.exe'
$Builder = Join-Path $UE 'Engine\Build\BatchFiles\Build.bat'

function Build-Empire([string] $BuildTarget) {
    & $Builder $BuildTarget Win64 Development "-Project=$Project" -WaitMutex -NoHotReloadFromIDE -NoUBA
    if ($LASTEXITCODE -ne 0) {
        throw "UnrealBuildTool failed for $BuildTarget (exit $LASTEXITCODE). Check the build output above."
    }
}

switch ($Action) {
    'Build' {
        if ($Target -eq 'Game') {
            Build-Empire 'EmpireDota'
        } else {
            Build-Empire 'EmpireDotaEditor'
        }
        return
    }
    'Test' {
        Build-Empire 'EmpireDotaEditor'
        $Report = Join-Path $Root ('.build\ue-tests\' + [guid]::NewGuid().ToString('N'))
        $EditorCmd = Join-Path $UE 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
        & $EditorCmd $Project $Map -Unattended -NullRHI -NoSound -NoSplash -stdout `
            '-ExecCmds=Automation RunTests EmpireDota.Editor' '-TestExit=Automation Test Queue Empty' `
            "-ReportExportPath=$Report"
        $TestExit = $LASTEXITCODE
        $Index = Join-Path $Report 'index.json'
        if (-not (Test-Path -LiteralPath $Index)) {
            throw "UE did not export a test report (exit $TestExit). Check Saved\Logs and $Report."
        }
        $Summary = Get-Content -LiteralPath $Index -Raw | ConvertFrom-Json
        $Summary.tests | Select-Object fullTestPath, state, warnings, errors | Format-Table -AutoSize
        Write-Host "Report: $Index"
        $RequiredTests = @('DirectView', 'GrayboxPlaythrough', 'GrayboxCoop', 'RoomLoopback', 'TwoPlayerSmoke')
        foreach ($Name in $RequiredTests) {
            if (-not ($Summary.tests | Where-Object { $_.fullTestPath -eq "EmpireDota.Editor.$Name" -and $_.state -eq 'Success' })) {
                throw "UE test $Name did not pass. See $Index."
            }
        }
        if ($TestExit -ne 0 -or $Summary.failed -or $Summary.notRun -or $Summary.inProcess) {
            throw "UE automation did not finish cleanly (exit $TestExit). See $Index."
        }
        return
    }
}

if ($Action -eq 'Join' -and $Address -notmatch '^[A-Za-z0-9][A-Za-z0-9.-]*$') {
    throw 'Pass an IPv4 address or host name via -Address; use -Port for the port.'
}
if (-not (Test-Path -LiteralPath (Join-Path $Root 'Binaries\Win64\UnrealEditor-EmpireDota.dll'))) {
    Build-Empire 'EmpireDotaEditor'
}

$URL = $Map
if ($Action -eq 'Host') {
    # Match OpenLevel option style: each key after the map is introduced with ?.
    # Using & after UE injects Name=Player collapses "listen" into the Name value.
    $URL = "${Map}?listen"
    if ($Players -ne 5) {
        $URL += "?EmpirePlayers=$Players"
    }
    if ($Rapid) {
        $URL += '?EmpireScenario=Rapid'
    }
} elseif ($Action -eq 'Join') {
    $URL = "${Address}:$Port"
}

$Arguments = @(('"' + $Project + '"'))
if ($Action -ne 'Menu') {
    $Arguments += $URL
}
$Arguments += @('-game', '-windowed', '-ResX=1280', '-ResY=800', '-NoSplash')
if ($Action -eq 'Host') {
    $Arguments += "-port=$Port"
}
if ($ApiPort -gt 0) {
    $Arguments += "-EmpireApiPort=$ApiPort"
    if ($ApiToken) {
        $Arguments += "-EmpireApiToken=$ApiToken"
    }
}
$Game = Start-Process -FilePath $Editor -ArgumentList $Arguments -WorkingDirectory $Root -PassThru
Write-Host "Empire Dota $Action started (PID $($Game.Id)); logs: $Root\Saved\Logs"
