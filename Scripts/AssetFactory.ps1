[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string] $Asset = 'france_swordsman',

    [switch] $Generate,
    [switch] $Process,
    [switch] $Blender,
    [switch] $Rig,
    [switch] $ImportUe,
    [switch] $Assemble,
    [switch] $Pipeline,

    [string] $EngineRoot,
    [string] $BlenderPath,
    [string] $OutDir
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

if ($Pipeline) {
    $Generate = $true
    $Process = $true
    $Blender = $true
    $Rig = $true
    $ImportUe = $true
    $Assemble = $true
}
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

$ConfigObj = Get-Content -LiteralPath $Config -Raw
$IsMounted = $ConfigObj -match '(?m)^\s*mounted:\s*true\s*$' -or $Asset -match 'knight'

if ($OutDir) {
    $Out = $OutDir
}
else {
    $Stamp = Get-Date -Format 'yyyyMMddTHHmmss'
    $Out = Join-Path $Root ".build\asset_factory\$Asset\$Stamp"
}
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$ReportPath = Join-Path $Out 'report.json'

function Resolve-Blender {
    if ($BlenderPath) { return $BlenderPath }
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
        if (Test-Path -LiteralPath $Candidate) { return $Candidate }
    }
    $OnPath = Get-Command blender -ErrorAction SilentlyContinue
    if ($OnPath) { return $OnPath.Source }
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

function Invoke-UeImport([string] $Script, [string] $MeshPath, [string] $Dest, [string] $ReportPathLocal, [string] $AssetName) {
    $Project = Join-Path $Root 'EmpireDota.uproject'
    $Association = (Get-Content -LiteralPath $Project -Raw | ConvertFrom-Json).EngineAssociation
    $UE = Resolve-Engine $Association
    $EditorCmd = Join-Path $UE 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
    $JobPath = Join-Path $Out ("ue_import_job_" + [Guid]::NewGuid().ToString('N').Substring(0, 8) + '.json')
    $Job = @{
        mesh        = $MeshPath
        destination = $Dest
        report      = $ReportPathLocal
    }
    if ($AssetName) { $Job.asset_name = $AssetName }
    $JobJson = $Job | ConvertTo-Json
    [System.IO.File]::WriteAllText($JobPath, $JobJson, [System.Text.UTF8Encoding]::new($false))
    Write-Host "Importing $MeshPath into UE content path $Dest"
    & $EditorCmd "`"$Project`"" -Unattended -NullRHI -NoSound -NoSplash -stdout `
        "-ExecutePythonScript=`"$Script`"" `
        "-AssetFactoryJob=`"$JobPath`""
    if ($LASTEXITCODE -ne 0) {
        throw "UE import failed (exit $LASTEXITCODE). Ensure PythonScriptPlugin is enabled."
    }
    if (-not (Test-Path -LiteralPath $ReportPathLocal)) {
        throw "UE import did not write $ReportPathLocal"
    }
    $Ue = Get-Content -LiteralPath $ReportPathLocal -Raw | ConvertFrom-Json
    if (-not $Ue.ok) {
        throw "UE import reported failure. See $ReportPathLocal"
    }
}

function Invoke-UeAssemble([string] $Dest, [string] $ReportPathLocal, [string] $Rider, [string] $Horse) {
    $Project = Join-Path $Root 'EmpireDota.uproject'
    $Association = (Get-Content -LiteralPath $Project -Raw | ConvertFrom-Json).EngineAssociation
    $UE = Resolve-Engine $Association
    $EditorCmd = Join-Path $UE 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
    $Script = Join-Path $Factory 'ue5\assemble_mounted_unit.py'
    $JobPath = Join-Path $Out 'ue_assemble_job.json'
    $Job = @{
        destination = $Dest
        report      = $ReportPathLocal
        rider_asset = $Rider
        horse_asset = $Horse
        socket      = 'socket_saddle'
    } | ConvertTo-Json
    [System.IO.File]::WriteAllText($JobPath, $Job, [System.Text.UTF8Encoding]::new($false))
    Write-Host "Assembling mounted unit at $Dest"
    & $EditorCmd "`"$Project`"" -Unattended -NullRHI -NoSound -NoSplash -stdout `
        "-ExecutePythonScript=`"$Script`"" `
        "-AssetFactoryJob=`"$JobPath`""
    if ($LASTEXITCODE -ne 0) {
        throw "UE assemble failed (exit $LASTEXITCODE)."
    }
}

function Ensure-Placeholder {
    if (-not (Test-Path -LiteralPath $ReportPath)) {
        Write-Host "Building placeholder mesh for $Asset -> $Out"
        & $Python.Source (Join-Path $Factory 'python\build_placeholder.py') --config $Config --out $Out
        if ($LASTEXITCODE -ne 0) {
            throw "Placeholder mesh build failed (exit $LASTEXITCODE)."
        }
    }
}

$PipelineReport = [ordered]@{
    asset     = $Asset
    out       = $Out
    stages    = @()
    ok        = $true
    generated = (Get-Date).ToUniversalTime().ToString('o')
}

function Add-Stage([string] $Name, [bool] $Ok, [string] $Detail = '') {
    $script:PipelineReport.stages += @{ name = $Name; ok = $Ok; detail = $Detail }
    if (-not $Ok) { $script:PipelineReport.ok = $false }
}

# --- Phase 2: Generate ---
if ($Generate) {
    Write-Host "Phase 2 Generate (TripoSR/CUDA) for $Asset"
    & $Python.Source (Join-Path $Factory 'python\generate_candidates.py') --config $Config --out $Out
    $GenOk = ($LASTEXITCODE -eq 0)
    if ($GenOk) {
        & $Python.Source (Join-Path $Factory 'python\score_candidates.py') --config $Config --out $Out
        if ($LASTEXITCODE -ne 0) {
            Add-Stage 'score' $false "exit $LASTEXITCODE"
            if (-not $Pipeline) { throw "Candidate scoring failed." }
        }
        else {
            Add-Stage 'generate' $true
            Add-Stage 'score' $true
        }
    }
    else {
        Add-Stage 'generate' $false 'CUDA/TripoSR unavailable or generate failed; see generate_report.json'
        Write-Warning 'Generate failed. Pipeline will fall back to placeholder mesh for later stages.'
        if (-not $Pipeline) {
            $PipelineReport | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $Out 'pipeline_report.json') -Encoding utf8
            throw "Phase 2 Generate failed (exit $LASTEXITCODE). See $Out\generate_report.json"
        }
        Ensure-Placeholder
    }
}
else {
    Ensure-Placeholder
}

$Obj = $null
$MeshDir = Join-Path $Out 'mesh'
if (Test-Path -LiteralPath $MeshDir) {
    $Obj = Get-ChildItem -LiteralPath $MeshDir -Filter '*.obj' | Select-Object -First 1
}

# --- Phase 3: Process ---
if ($Process) {
    Write-Host "Phase 3 Process mesh for $Asset"
    $ProcArgs = @('--config', $Config, '--out', $Out)
    if ($Obj) { $ProcArgs += @('--in-obj', $Obj.FullName) }
    & $Python.Source (Join-Path $Factory 'python\process_mesh.py') @ProcArgs
    if ($LASTEXITCODE -ne 0) {
        Add-Stage 'process' $false "exit $LASTEXITCODE"
        throw "Phase 3 Process failed (exit $LASTEXITCODE)."
    }
    Add-Stage 'process' $true
    if (Test-Path -LiteralPath $MeshDir) {
        $Obj = Get-ChildItem -LiteralPath $MeshDir -Filter '*.obj' | Select-Object -First 1
    }
}

if (-not $Obj -and -not $IsMounted) {
    # Mounted rig builds its own mesh; infantry needs an OBJ for static path.
    if (-not $Rig) {
        throw "OBJ was not produced under $Out\mesh"
    }
}

$MeshForUe = if ($Obj) { $Obj.FullName } else { $null }
$ImportMode = 'static'
$RiderFbx = Join-Path $MeshDir "SK_${Asset}_rider.fbx"
$HorseFbx = Join-Path $MeshDir "SK_${Asset}_horse.fbx"
if ($IsMounted -and (Test-Path -LiteralPath $HorseFbx) -and (Test-Path -LiteralPath $RiderFbx)) {
    $ImportMode = 'mounted'
}
elseif (Test-Path -LiteralPath (Join-Path $MeshDir "SK_$Asset.fbx")) {
    $ImportMode = 'skeletal'
    $MeshForUe = Join-Path $MeshDir "SK_$Asset.fbx"
}

if ($Blender) {
    $BlenderExe = Resolve-Blender
    if (-not $BlenderExe) {
        throw 'Blender not found. Install Blender or pass -BlenderPath / set BLENDER_PATH.'
    }

    if (-not (Test-Path -LiteralPath $ReportPath)) {
        Ensure-Placeholder
    }
    $ReportObj = Get-Content -LiteralPath $ReportPath -Raw | ConvertFrom-Json
    $Primary = ($ReportObj.nation_colors.primary -join ',')
    $Secondary = ($ReportObj.nation_colors.secondary -join ',')
    $Accent = ($ReportObj.nation_colors.accent -join ',')

    if ($Rig -and $IsMounted) {
        Write-Host "Building mounted Horse_Rig_V1 + rider with $BlenderExe"
        $MountedScript = Join-Path $Factory 'blender\rig_mounted.py'
        & $BlenderExe --background --python $MountedScript -- `
            --out-dir $MeshDir --asset-id $Asset `
            --primary $Primary --secondary $Secondary --accent $Accent
        if ($LASTEXITCODE -ne 0) {
            throw "Mounted rig export failed (exit $LASTEXITCODE)."
        }
        $HorseFbx = Join-Path $MeshDir "SK_${Asset}_horse.fbx"
        $RiderFbx = Join-Path $MeshDir "SK_${Asset}_rider.fbx"
        if (-not (Test-Path -LiteralPath $HorseFbx) -or -not (Test-Path -LiteralPath $RiderFbx)) {
            throw "Mounted FBX pair missing under $MeshDir"
        }
        $ImportMode = 'mounted'
        Add-Stage 'rig_mounted' $true
        $ReportObj | Add-Member -NotePropertyName import_mode -NotePropertyValue $ImportMode -Force
        if (-not $ReportObj.files) { $ReportObj | Add-Member -NotePropertyName files -NotePropertyValue (@{}) }
        $ReportObj.files | Add-Member -NotePropertyName horse_fbx -NotePropertyValue $HorseFbx -Force
        $ReportObj.files | Add-Member -NotePropertyName rider_fbx -NotePropertyValue $RiderFbx -Force
        $ReportObj | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $ReportPath -Encoding utf8
    }
    elseif ($Rig) {
        $Fbx = Join-Path $MeshDir "SK_$Asset.fbx"
        $Blend = Join-Path $MeshDir "$Asset.blend"
        $RigScript = Join-Path $Factory 'blender\rig_humanoid.py'
        Write-Host "Building Humanoid_Rig_V1 skeletal FBX with $BlenderExe"
        & $BlenderExe --background --python $RigScript -- `
            --out $Fbx --blend $Blend --asset-id $Asset `
            --primary $Primary --secondary $Secondary --accent $Accent
        if ($LASTEXITCODE -ne 0) {
            throw "Blender skeletal export failed (exit $LASTEXITCODE)."
        }
        $ImportMode = 'skeletal'
        $MeshForUe = $Fbx
        Add-Stage 'rig' $true
        if (-not $ReportObj.files) { $ReportObj | Add-Member -NotePropertyName files -NotePropertyValue (@{}) }
        $ReportObj.files | Add-Member -NotePropertyName fbx -NotePropertyValue $Fbx -Force
        $ReportObj.files | Add-Member -NotePropertyName blend -NotePropertyValue $Blend -Force
        $ReportObj | Add-Member -NotePropertyName import_mode -NotePropertyValue $ImportMode -Force
        $ReportObj | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $ReportPath -Encoding utf8
    }
    else {
        if (-not $Obj) { throw "OBJ missing for static FBX export." }
        $Fbx = Join-Path $MeshDir "$Asset.fbx"
        $Blend = Join-Path $MeshDir "$Asset.blend"
        $ExportScript = Join-Path $Factory 'blender\export_fbx.py'
        Write-Host "Exporting static FBX with $BlenderExe"
        & $BlenderExe --background --python $ExportScript -- --obj $Obj.FullName --out $Fbx --blend $Blend
        if ($LASTEXITCODE -ne 0) {
            throw "Blender FBX export failed (exit $LASTEXITCODE)."
        }
        $MeshForUe = $Fbx
        if (-not $ReportObj.files) { $ReportObj | Add-Member -NotePropertyName files -NotePropertyValue (@{}) }
        $ReportObj.files | Add-Member -NotePropertyName fbx -NotePropertyValue $Fbx -Force
        $ReportObj.files | Add-Member -NotePropertyName blend -NotePropertyValue $Blend -Force
        $ReportObj | Add-Member -NotePropertyName import_mode -NotePropertyValue $ImportMode -Force
        $ReportObj | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $ReportPath -Encoding utf8
    }
}

if ($ImportUe) {
    if (-not (Test-Path -LiteralPath $ReportPath)) { Ensure-Placeholder }
    $Report = Get-Content -LiteralPath $ReportPath -Raw | ConvertFrom-Json
    $Dest = $Report.ue_content_path
    if ($ImportMode -eq 'mounted') {
        if (-not $Dest) { $Dest = '/Game/Units/France/Knight' }
        $Script = Join-Path $Factory 'ue5\import_skeletal_mesh.py'
        Invoke-UeImport -Script $Script -MeshPath $HorseFbx -Dest $Dest `
            -ReportPathLocal (Join-Path $Out 'ue_horse_import_report.json') `
            -AssetName "SK_${Asset}_horse"
        Invoke-UeImport -Script $Script -MeshPath $RiderFbx -Dest $Dest `
            -ReportPathLocal (Join-Path $Out 'ue_rider_import_report.json') `
            -AssetName "SK_${Asset}_rider"
        Add-Stage 'import_ue' $true 'mounted pair'
    }
    elseif ($ImportMode -eq 'skeletal') {
        $Script = Join-Path $Factory 'ue5\import_skeletal_mesh.py'
        Invoke-UeImport -Script $Script -MeshPath $MeshForUe -Dest $Dest `
            -ReportPathLocal (Join-Path $Out 'ue_skel_import_report.json') `
            -AssetName "SK_$Asset"
        Add-Stage 'import_ue' $true
    }
    else {
        $Script = Join-Path $Factory 'ue5\import_static_mesh.py'
        Invoke-UeImport -Script $Script -MeshPath $MeshForUe -Dest $Dest `
            -ReportPathLocal (Join-Path $Out 'ue_import_report.json') `
            -AssetName ''
        Add-Stage 'import_ue' $true 'static'
    }
}

if ($Assemble -and $IsMounted) {
    if (-not (Test-Path -LiteralPath $ReportPath)) { Ensure-Placeholder }
    $Report = Get-Content -LiteralPath $ReportPath -Raw | ConvertFrom-Json
    $Dest = if ($Report.ue_content_path) { $Report.ue_content_path } else { '/Game/Units/France/Knight' }
    $AssembleReport = Join-Path $Out 'mounted_assemble_report.json'
    Invoke-UeAssemble -Dest $Dest -ReportPathLocal $AssembleReport `
        -Rider "SK_${Asset}_rider" -Horse "SK_${Asset}_horse"
    Add-Stage 'assemble' $true
}

$PipelineReport | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $Out 'pipeline_report.json') -Encoding utf8
Write-Host "Asset factory done: $Out"
if (Test-Path -LiteralPath (Join-Path $Out 'report.md')) {
    Get-Content -LiteralPath (Join-Path $Out 'report.md')
}
if ($Pipeline -and -not $PipelineReport.ok) {
    Write-Warning 'Pipeline finished with one or more soft failures (see pipeline_report.json).'
}
