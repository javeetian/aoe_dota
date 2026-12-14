# Asset Factory · Phase 1

Nation-keyed placeholder pipeline: **config → mesh → (optional Blender FBX) → UE import report**.

Game units are per-nation. The same logical troop (`swordsman`, `knight`, …) gets a distinct mesh/material kit per nation. Lobby nation pick (buttons or Z/X/C/V/N) stamps the owner nation onto spawned pieces so swordsmen load `/Game/Units/{Nation}/Swordsman`.

## First slice

- Nation: `france`
- Unit: `swordsman` (infantry, no mount)
- Output root: `.build/asset_factory/<asset_id>/<version>/`

## Run

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\AssetFactory.ps1 -Asset france_swordsman
```

Optional:

```powershell
# Blender 5.3+ (or set BLENDER_PATH) exports FBX in meters from cm placeholders
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\AssetFactory.ps1 -Asset france_swordsman -Blender

# Static FBX into /Game/Units/{Nation}/{Unit}
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\AssetFactory.ps1 -Asset france_swordsman -Blender -ImportUe

# Humanoid_Rig_V1 skeletal mesh + Idle/Walk/Attack
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\AssetFactory.ps1 -Asset france_swordsman -Rig -ImportUe
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\AssetFactory.ps1 -Asset britain_swordsman -Rig -ImportUe
```

In-game, friendly swordsmen prefer `SK_<nation>_swordsman` with `Anim/AS_Idle|Walk|Attack` from the owner's lobby nation. If missing, fall back to the static mesh, then graybox. `Empire.VisualNation` is only a debug fallback when a piece has no nation.

France swordsman silhouette follows `refs/france_swordsman_style.png` (blue/gold lion footman). Style-inspired only — do not import AoE2:DE game assets.

## Layout

```text
tools/asset_factory/
  schemas/asset.schema.json
  configs/*.yaml
  python/build_placeholder.py
  blender/export_fbx.py
  ue5/import_static_mesh.py
  nations.yaml
```

Content path convention inside UE:

`/Game/Units/{Nation}/{Unit}/`
