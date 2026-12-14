# Asset Factory · Phase 1

Nation-keyed placeholder pipeline: **config → mesh → (optional Blender FBX) → UE import report**.

Game units are per-nation. The same logical troop (`swordsman`, `knight`, …) gets a distinct mesh/material kit per nation. Runtime nation selection is not wired yet; this factory only produces the asset layout the game will consume later.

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
# If Blender is installed (or set BLENDER_PATH)
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\AssetFactory.ps1 -Asset france_swordsman -Blender

# Import into the editor project (requires PythonScriptPlugin)
powershell -NoProfile -ExecutionPolicy Bypass -File .\Scripts\AssetFactory.ps1 -Asset france_swordsman -ImportUe
```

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
