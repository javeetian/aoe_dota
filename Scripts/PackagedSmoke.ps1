#requires -Version 5.1
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string] $Archive,

    [ValidateSet('Both', 'Victory', 'Defeat')]
    [string] $Scenario = 'Both',

    [ValidatePattern('^(?:/[A-Za-z0-9_]+)+$')]
    [string] $Map = '/Engine/Maps/Entry',

    [ValidateRange(0, 65535)]
    [int] $Port = 0,

    [ValidateRange(10, 1800)]
    [int] $TimeoutSeconds = 180
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$Root = Split-Path -Parent $PSScriptRoot
$ArchivePath = (Resolve-Path -LiteralPath $Archive).ProviderPath
$Game = Join-Path $ArchivePath 'EmpireDota\Binaries\Win64\EmpireDota.exe'
if (-not (Test-Path -LiteralPath $Game -PathType Leaf) -or
    -not (Test-Path -LiteralPath (Join-Path $ArchivePath 'EmpireDota.exe') -PathType Leaf) -or
    -not (Test-Path -LiteralPath (Join-Path $ArchivePath 'EmpireDota\Content\Paks') -PathType Container)) {
    throw "Pass the Win64 Development archive from Package.ps1 (not Shipping or the repository's Binaries directory): $ArchivePath"
}

$RunId = [DateTime]::UtcNow.ToString('yyyyMMddTHHmmssZ') + '-' + [guid]::NewGuid().ToString('N').Substring(0, 8)
$RunDir = Join-Path $Root ".build\packaged-smoke\$RunId"
New-Item -ItemType Directory -Path $RunDir | Out-Null
Write-Host "Packaged game: $Game"
Write-Host "Smoke logs: $RunDir"

function Get-SmokePort {
    # Reserve a loopback UDP port while selecting it. The game also checks the actual bound port.
    $Probe = [System.Net.Sockets.UdpClient]::new([System.Net.Sockets.AddressFamily]::InterNetwork)
    try {
        $Probe.ExclusiveAddressUse = $true
        $Probe.Client.Bind([System.Net.IPEndPoint]::new([System.Net.IPAddress]::Loopback, $Port))
        return $Probe.Client.LocalEndPoint.Port
    } finally {
        $Probe.Dispose()
    }
}

function Start-SmokeProcess([string] $Role, [string] $Case, [string] $Directory, [string] $Url,
    [int] $MatchPort, [string] $StopFile, [string] $RematchFile, [System.Collections.Generic.List[object]] $Children) {
    $Log = Join-Path $Directory "$Role.log"
    $Stdout = Join-Path $Directory "$Role.stdout.log"
    $Stderr = Join-Path $Directory "$Role.stderr.log"
    $UserDir = Join-Path $Directory $Role
    New-Item -ItemType Directory -Path $UserDir | Out-Null
    $Arguments = @(
        $Url, '-NullRHI', '-NoSound', '-NoSplash', '-Unattended', '-NoCrashDialog',
        '-stdout', '-FullStdOutLogOutput', '-ForceLogFlush', '-ExecCmds="t.MaxFPS 60"',
        "-abslog=`"$Log`"", "-UserDir=`"$UserDir`"", "-EmpirePackagedSmoke=$Case", "-EmpireSmokeRole=$Role"
    )
    if ($Role -eq 'Host') {
        $Arguments += @("-port=$MatchPort", '-multihome=127.0.0.1',
            "-EmpireSmokeStopFile=`"$StopFile`"", "-EmpireSmokeRematchFile=`"$RematchFile`"")
    }
    # Run the actual game binary, not the root bootstrap which can spawn an unowned child.
    $Process = Start-Process -FilePath $Game -ArgumentList $Arguments -WorkingDirectory (Split-Path -Parent $Game) `
        -RedirectStandardOutput $Stdout -RedirectStandardError $Stderr -WindowStyle Hidden -PassThru
    $Child = [pscustomobject] @{
        Role = $Role
        Case = $Case
        Process = $Process
        Log = $Log
        Stdout = $Stdout
        Stderr = $Stderr
    }
    $Children.Add($Child)
    $null = $Process.Handle # Retain this process's handle for exit status and ownership even if its PID is reused.
    Write-Host "$Case $Role (PID $($Process.Id)): $Url"
    return $Child
}

function Test-LogMarker([string] $Path, [string] $Marker) {
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { return $false }
    $Text = Get-Content -LiteralPath $Path -Raw
    return $null -ne $Text -and $Text.Contains($Marker)
}

function Test-SmokePass($Child) {
    $Marker = "EMPIRE_PACKAGED_SMOKE PASS scenario=$($Child.Case) role=$($Child.Role)"
    return (Test-LogMarker $Child.Log $Marker) -and (Test-LogMarker $Child.Stdout $Marker)
}

function Test-SmokeOutcome($Child) {
    $Marker = "EMPIRE_PACKAGED_SMOKE OUTCOME scenario=$($Child.Case) role=$($Child.Role)"
    return (Test-LogMarker $Child.Log $Marker) -and (Test-LogMarker $Child.Stdout $Marker)
}

function Assert-SmokeProcess($Child, [switch] $AllowCleanExit) {
    $Label = "$($Child.Case) $($Child.Role) PID $($Child.Process.Id)"
    $Failed = "EMPIRE_PACKAGED_SMOKE FAIL scenario=$($Child.Case) role=$($Child.Role)"
    if ((Test-LogMarker $Child.Log $Failed) -or (Test-LogMarker $Child.Stdout $Failed)) {
        throw "$Label reported a smoke failure."
    }
    if ($Child.Process.HasExited) {
        $Child.Process.WaitForExit()
        $Code = $Child.Process.ExitCode
        if ($Code -ne 0) { throw "$Label exited with code $Code." }
        if (-not (Test-SmokePass $Child)) {
            throw "$Label exited without a PASS marker in both the UE log and stdout."
        }
        if (-not $AllowCleanExit) { throw "$Label exited before the runner released it." }
    }
}

function Invoke-SmokeCase([string] $Case) {
    $Directory = Join-Path $RunDir $Case
    New-Item -ItemType Directory -Path $Directory | Out-Null
    $StopFile = Join-Path $Directory 'host-may-exit'
    $RematchFile = Join-Path $Directory 'both-peers-saw-outcome'
    $Children = [System.Collections.Generic.List[object]]::new()
    try {
        $MatchPort = Get-SmokePort
        $Clock = [Diagnostics.Stopwatch]::StartNew()
        $HostGame = Start-SmokeProcess 'Host' $Case $Directory "${Map}?listen?EmpirePlayers=2?EmpireScenario=Rapid" `
            $MatchPort $StopFile $RematchFile $Children
        $Listening = "EMPIRE_PACKAGED_SMOKE LISTENING scenario=$Case role=Host port=$MatchPort"
        while ($true) {
            Assert-SmokeProcess $HostGame
            if (Test-LogMarker $HostGame.Log $Listening) { break }
            if ($Clock.Elapsed.TotalSeconds -ge $TimeoutSeconds) {
                throw "$Case host did not report listening on UDP port $MatchPort."
            }
            Start-Sleep -Milliseconds 200
        }

        $ClientGame = Start-SmokeProcess 'Client' $Case $Directory "127.0.0.1:$MatchPort" `
            $MatchPort $StopFile $RematchFile $Children
        $RematchSignalled = $false
        while ($true) {
            Assert-SmokeProcess $HostGame
            Assert-SmokeProcess $ClientGame -AllowCleanExit
            if (-not $RematchSignalled -and (Test-SmokeOutcome $HostGame) -and (Test-SmokeOutcome $ClientGame)) {
                [IO.File]::WriteAllText($RematchFile, 'both peers verified the objective')
                $RematchSignalled = $true
            }
            if ($ClientGame.Process.HasExited -and (Test-SmokePass $HostGame)) { break }
            if ($Clock.Elapsed.TotalSeconds -ge $TimeoutSeconds) {
                throw "$Case did not complete in $TimeoutSeconds seconds (host PASS=$(Test-SmokePass $HostGame), client PASS=$(Test-SmokePass $ClientGame), client exited=$($ClientGame.Process.HasExited))."
            }
            Start-Sleep -Milliseconds 200
        }

        # Release the host only after the joined process has confirmed replicated results and exited cleanly.
        Assert-SmokeProcess $ClientGame -AllowCleanExit
        [IO.File]::WriteAllText($StopFile, 'client verified')
        if (-not $HostGame.Process.WaitForExit(15000)) { throw "$Case host did not exit after release." }
        Assert-SmokeProcess $HostGame -AllowCleanExit
        Write-Host "EMPIRE_PACKAGED_SMOKE_RUN PASS scenario=$Case logs=$Directory"
    } catch {
        Write-Host "EMPIRE_PACKAGED_SMOKE_RUN FAIL scenario=$Case logs=$Directory"
        foreach ($Child in $Children) {
            foreach ($Log in @($Child.Log, $Child.Stdout, $Child.Stderr)) {
                if (Test-Path -LiteralPath $Log -PathType Leaf) {
                    Write-Host "Last lines of $Log"
                    Get-Content -LiteralPath $Log -Tail 16 -ErrorAction Continue | Out-Host
                }
            }
        }
        throw
    } finally {
        foreach ($Child in $Children) {
            try {
                if (-not $Child.Process.HasExited) {
                    $Child.Process.Kill()
                    if (-not $Child.Process.WaitForExit(5000)) {
                        Write-Warning "Owned smoke PID $($Child.Process.Id) did not exit after termination."
                    }
                }
            } catch {
                Write-Warning "Could not clean up owned smoke PID $($Child.Process.Id): $_"
            } finally {
                $Child.Process.Dispose()
            }
        }
    }
}

if ($Scenario -in 'Both', 'Victory') { Invoke-SmokeCase 'Victory' }
if ($Scenario -in 'Both', 'Defeat') { Invoke-SmokeCase 'Defeat' }
