# Asset Factory · Phase 2–6

Nation-keyed AI → Blender → UE pipeline. Style-inspired only — do not import AoE2:DE game assets.

Output root: `.build/asset_factory/<asset_id>/<stamp>/`

## Requirements

- **Blender** 4.x/5.x (`BLENDER_PATH` or default install path)
- **Phase 2 Generate**: NVIDIA CUDA + Python **3.11/3.12** with CUDA PyTorch + TripoSR
  ```powershell
  pyenv local 3.12.10
  pip install -r tools/asset_factory/python/requirements-generate.txt --extra-index-url https://download.pytorch.org/whl/cu121
  git clone https://github.com/VAST-AI-Research/TripoSR.git tools/asset_factory/third_party/TripoSR
  pip install -r tools/asset_factory/third_party/TripoSR/requirements.txt
  ```
  Without CUDA, `-Generate` fails with a readable `generate_report.json`.
- **UE import**: Unreal Editor + PythonScriptPlugin; set `UE_ROOT` if needed
- **Orchestrator**: `pip install -r tools/asset_factory/orchestrator/requirements.txt`

## Commands

```powershell
# Phase 2 — TripoSR candidates + score report
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\AssetFactory.ps1 -Asset france_swordsman -Generate

# Phase 3 — cleanup / simplify / UV / materials / LOD
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\AssetFactory.ps1 -Asset france_swordsman -Process

# Phase 4 — Humanoid_Rig_V1 (Idle/Walk/Attack/Hit/Death)
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\AssetFactory.ps1 -Asset france_swordsman -Rig

# Phase 4 — mounted France knight (Horse_Rig_V1 + seated rider, dual FBX)
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\AssetFactory.ps1 -Asset france_knight -Rig

# Phase 5 — UE import (+ assemble for knight)
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\AssetFactory.ps1 -Asset france_knight -Rig -ImportUe -Assemble

# Phase 6 — full local pipeline (Generate soft-falls back to placeholder without CUDA)
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\AssetFactory.ps1 -Asset france_knight -Pipeline
```

### Orchestrator API

```powershell
pip install -r tools/asset_factory/orchestrator/requirements.txt
python -m uvicorn app:app --app-dir tools/asset_factory/orchestrator --port 8765
```

- `POST /api/assets` `{ "asset_id": "france_knight" }`
- `GET /api/tasks/{id}`
- `POST /api/tasks/{id}/retry`
- `GET /api/assets/{id}/versions|reports`
- `POST /api/assets/{id}/publish`

## In-game knight

1. Lobby: choose **France**
2. Match: build **Stable**, train **Knight**
3. Expect dual skeletal mesh: horse root + rider on `socket_saddle`, Idle/Walk(Gallop)/Attack
4. Missing content falls back to graybox `Knight()` kit

Swordsmen still use `SK_<nation>_swordsman` + `Anim/AS_*`.

## Layout

```text
tools/asset_factory/
  configs/france_swordsman.yaml
  configs/france_knight.yaml
  python/generate_candidates.py
  python/score_candidates.py
  python/process_mesh.py
  blender/cleanup_mesh.py … lod_builder.py
  blender/rig_humanoid.py | rig_horse.py | rig_mounted.py
  ue5/import_skeletal_mesh.py
  ue5/assemble_mounted_unit.py
  orchestrator/app.py
  refs/france_swordsman_style.png
  third_party/TripoSR/   # local clone, gitignored
```

UE content: `/Game/Units/{Nation}/{Unit}/` — knight uses `SK_france_knight_horse`, `SK_france_knight_rider`, `Anim/Horse|Rider/`.
