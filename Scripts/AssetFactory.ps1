[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string] $Asset = 'france_swordsman',

    [switch] $Blender,

    [switch] $Rig,

    [switch] $ImportUe,

    [string] $EngineRoot,

    [string] $BlenderPath
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

if ($Rig) {
    $Blender = $true
}

$Root = Split-Path -Parent $PSScriptRoot
$Factory = Join-Path $Root 'tools\asset_factory'
$Config = Join-Path $Factory "configs\$Asset.yaml"
if (-not (Test-Path -LiteralPath $Config)) {
    throw "Missing asset config: $Config"
}

$Python = Get-Command python -ErrorAction SilentlyContinue
if (-not $Python) {
    throw 'Python was not found on PATH.'
}

$Stamp = Get-Date -Format 'yyyyMMddTHHmmss'
$Out = Join-Path $Root ".build\asset_factory\$Asset\$Stamp"
New-Item -ItemType Directory -Force -Path $Out | Out-Null

Write-Host "Building placeholder mesh for $Asset -> $Out"
& $Python.Source (Join-Path $Factory 'python\build_placeholder.py') --config $Config --out $Out
if ($LASTEXITCODE -ne 0) {
    throw "Placeholder mesh build failed (exit $LASTEXITCODE)."
}

$Obj = Get-ChildItem -LiteralPath (Join-Path $Out 'mesh') -Filter '*.obj' | Select-Object -First 1
if (-not $Obj) {
    throw "OBJ was not produced under $Out\mesh"
}

function Resolve-Blender {
    if ($BlenderPath) {
        return $BlenderPath
    }
    if ($env:BLENDER_PATH -and (Test-Path -LiteralPath $env:BLENDER_PATH)) {
        return $env:BLENDER_PATH
    }
    $Candidates = @(
        'C:\Program Files\Blender Foundation\Blender 5.3\blender.exe'
        'C:\Program Files\Blender Foundation\Blender 5.0\blender.exe'
        'C:\Program Files\Blender Foundation\Blender 4.5\blender.exe'
        'C:\Program Files\Blender Foundation\Blender 4.4\blender.exe'
        'C:\Program Files\Blender Foundation\Blender 4.3\blender.exe'
        'C:\Program Files\Blender Foundation\Blender 4.2\blender.exe'
        'C:\Program Files\Blender Foundation\Blender 4.1\blender.exe'
        'C:\Program Files\Blender Foundation\Blender 3.6\blender.exe'
    )
    foreach ($Candidate in $Candidates) {
        if (Test-Path -LiteralPath $Candidate) {
            return $Candidate
        }
    }
    $OnPath = Get-Command blender -ErrorAction SilentlyContinue
    if ($OnPath) {
        return $OnPath.Source
    }
    return $null
}

function Resolve-Engine([string] $Association) {
    if ($EngineRoot) { $Candidates = @($EngineRoot) }
    elseif ($env:UE_ROOT) { $Candidates = @($env:UE_ROOT) }
    else {
        $Candidates = @(
            (Get-ItemPropertyValue -Path "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$Association" `
                -Name InstalledDirectory -ErrorAction SilentlyContinue)
            (Join-Path $env:ProgramFiles "Epic Games\UE_$Association")
            (Join-Path $env:USERPROFILE "Epic Games\UE_$Association")
        )
    }
    foreach ($Candidate in $Candidates) {
        $EditorCmd = Join-Path $Candidate 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
        if ($Candidate -and (Test-Path -LiteralPath $EditorCmd)) {
            return (Resolve-Path -LiteralPath $Candidate).Path
        }
    }
    throw "Unreal Engine $Association not found. Set UE_ROOT or pass -EngineRoot."
}

function Invoke-UeImport([string] $Script, [string] $MeshPath, [string] $Dest, [string] $ReportPath, [string] $AssetName) {
    $Project = Join-Path $Root 'EmpireDota.uproject'
    $Association = (Get-Content -LiteralPath $Project -Raw | ConvertFrom-Json).EngineAssociation
    $UE = Resolve-Engine $Association
    $EditorCmd = Join-Path $UE 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
    $JobPath = Join-Path $Out 'ue_import_job.json'
    $Job = @{
        mesh = $MeshPath
        destination = $Dest
        report = $ReportPath
    }
    if ($AssetName) {
        $Job.asset_name = $AssetName
    }
    $JobJson = $Job | ConvertTo-Json
    [System.IO.File]::WriteAllText($JobPath, $JobJson, [System.Text.UTF8Encoding]::new($false))
    Write-Host "Importing $MeshPath into UE content path $Dest"
    & $EditorCmd "`"$Project`"" -Unattended -NullRHI -NoSound -NoSplash -stdout `
        "-ExecutePythonScript=`"$Script`"" `
        "-AssetFactoryJob=`"$JobPath`""
    if ($LASTEXITCODE -ne 0) {
        throw "UE import failed (exit $LASTEXITCODE). Ensure PythonScriptPlugin is enabled."
    }
    if (-not (Test-Path -LiteralPath $ReportPath)) {
        throw "UE import did not write $ReportPath"
    }
    $Ue = Get-Content -LiteralPath $ReportPath -Raw | ConvertFrom-Json
    if (-not $Ue.ok) {
        throw "UE import reported failure. See $ReportPath"
    }
}

$MeshForUe = $Obj.FullName
$ImportMode = 'static'
if ($Blender) {
    $BlenderExe = Resolve-Blender
    if (-not $BlenderExe) {
        throw 'Blender not found. Install Blender or pass -BlenderPath / set BLENDER_PATH.'
    }
    $ReportPath = Join-Path $Out 'report.json'
    $ReportObj = Get-Content -LiteralPath $ReportPath -Raw | ConvertFrom-Json
    $Blend = Join-Path $Out "mesh\$Asset.blend"

    if ($Rig) {
        $Fbx = Join-Path $Out "mesh\SK_$Asset.fbx"
        $RigScript = Join-Path $Factory 'blender\rig_humanoid.py'
        $Primary = ($ReportObj.nation_colors.primary -join ',')
        $Secondary = ($ReportObj.nation_colors.secondary -join ',')
        $Accent = ($ReportObj.nation_colors.accent -join ',')
        Write-Host "Building Humanoid_Rig_V1 skeletal FBX with $BlenderExe"
        & $BlenderExe --background --python $RigScript -- `
            --out $Fbx --blend $Blend --asset-id $Asset `
            --primary $Primary --secondary $Secondary --accent $Accent
        if ($LASTEXITCODE -ne 0) {
            throw "Blender skeletal export failed (exit $LASTEXITCODE)."
        }
        $ImportMode = 'skeletal'
    }
    else {
        $Fbx = Join-Path $Out "mesh\$Asset.fbx"
        $ExportScript = Join-Path $Factory 'blender\export_fbx.py'
        Write-Host "Exporting static FBX with $BlenderExe"
        & $BlenderExe --background --python $ExportScript -- --obj $Obj.FullName --out $Fbx --blend $Blend
        if ($LASTEXITCODE -ne 0) {
            throw "Blender FBX export failed (exit $LASTEXITCODE)."
        }
    }

    if (-not (Test-Path -LiteralPath $Fbx)) {
        throw "FBX was not written: $Fbx"
    }
    $MeshForUe = $Fbx
    if (-not $ReportObj.files) { $ReportObj | Add-Member -NotePropertyName files -NotePropertyValue (@{}) }
    $ReportObj.files | Add-Member -NotePropertyName fbx -NotePropertyValue $Fbx -Force
    $ReportObj.files | Add-Member -NotePropertyName blend -NotePropertyValue $Blend -Force
    $ReportObj | Add-Member -NotePropertyName import_mode -NotePropertyValue $ImportMode -Force
    $ReportObj | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $ReportPath -Encoding utf8
}

if ($ImportUe) {
    $Report = Get-Content -LiteralPath (Join-Path $Out 'report.json') -Raw | ConvertFrom-Json
    $Dest = $Report.ue_content_path
    if ($ImportMode -eq 'skeletal') {
        $Script = Join-Path $Factory 'ue5\import_skeletal_mesh.py'
        $UeReport = Join-Path $Out 'ue_skel_import_report.json'
        Invoke-UeImport -Script $Script -MeshPath $MeshForUe -Dest $Dest -ReportPath $UeReport -AssetName "SK_$Asset"
    }
    else {
        $Script = Join-Path $Factory 'ue5\import_static_mesh.py'
        $UeReport = Join-Path $Out 'ue_import_report.json'
        Invoke-UeImport -Script $Script -MeshPath $MeshForUe -Dest $Dest -ReportPath $UeReport -AssetName ''
    }
}

Write-Host "Asset factory done: $Out"
Get-Content -LiteralPath (Join-Path $Out 'report.md')
