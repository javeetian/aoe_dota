#!/usr/bin/env python3
"""Phase 3 orchestrator: cleanup → simplify → UV → materials → LOD."""

from __future__ import annotations

import argparse
import json
import shutil
import subprocess
import sys
from pathlib import Path

from factory_common import ROOT, load_yaml_simple, utc_now, write_json


def run_blender(blender: Path, script: Path, args: list[str]) -> dict:
    cmd = [str(blender), "--background", "--python", str(script), "--", *args]
    print("RUN", " ".join(cmd))
    proc = subprocess.run(cmd, capture_output=True, text=True)
    if proc.returncode != 0:
        raise SystemExit(f"Blender stage failed ({script.name}):\n{proc.stdout}\n{proc.stderr}")
    # Last JSON line from script stdout.
    for line in reversed(proc.stdout.splitlines()):
        line = line.strip()
        if line.startswith("{") and line.endswith("}"):
            return json.loads(line)
    return {"ok": True, "raw": proc.stdout[-500:]}


def nation_colors(nation: str) -> dict[str, str]:
    nations = load_yaml_simple(ROOT / "nations.yaml")["nations"]
    # Map france / britain / holy_roman keys.
    key = nation if nation in nations else nation.replace("-", "_")
    if key not in nations:
        # france_swordsman style ids use nation field directly.
        for candidate in nations:
            if candidate.startswith(nation) or nation.startswith(candidate):
                key = candidate
                break
    entry = nations.get(key) or nations["france"]
    def csv(rgb):
        return ",".join(str(int(v)) for v in rgb)
    return {
        "primary": csv(entry["primary"]),
        "secondary": csv(entry["secondary"]),
        "accent": csv(entry["accent"]),
    }


def find_blender() -> Path:
    import os

    env = os.environ.get("BLENDER_PATH")
    if env and Path(env).is_file():
        return Path(env)
    candidates = [
        Path(r"C:\Program Files\Blender Foundation\Blender 5.3\blender.exe"),
        Path(r"C:\Program Files\Blender Foundation\Blender 5.0\blender.exe"),
        Path(r"C:\Program Files\Blender Foundation\Blender 4.5\blender.exe"),
    ]
    for path in candidates:
        if path.is_file():
            return path
    raise SystemExit("Blender not found for Phase 3 processing.")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--config", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--in-obj", type=Path, default=None)
    args = parser.parse_args()

    config = load_yaml_simple(args.config.resolve())
    asset = config["asset"]
    out_dir = args.out.resolve()
    processed = out_dir / "processed"
    processed.mkdir(parents=True, exist_ok=True)

    src = args.in_obj
    if src is None:
        score = out_dir / "score_report.json"
        if score.is_file():
            winner = json.loads(score.read_text(encoding="utf-8")).get("promoted_obj")
            src = Path(winner) if winner else None
        if src is None:
            mesh = out_dir / "mesh"
            objs = list(mesh.glob("*.obj")) if mesh.is_dir() else []
            src = objs[0] if objs else None
    if src is None or not Path(src).is_file():
        raise SystemExit("No input OBJ for process_mesh (need score winner or mesh/*.obj).")

    blender = find_blender()
    scripts = ROOT / "blender"
    max_tris = int(config.get("qa", {}).get("max_triangles_lod0", 8000))
    colors = nation_colors(asset["nation"])

    stages = []
    cur = Path(src)
    step = processed / "01_cleanup.obj"
    stages.append(run_blender(blender, scripts / "cleanup_mesh.py", ["--in", str(cur), "--out", str(step)]))
    cur = step
    step = processed / "02_simplified.obj"
    stages.append(
        run_blender(
            blender,
            scripts / "retopo_simplify.py",
            ["--in", str(cur), "--out", str(step), "--max-tris", str(max_tris)],
        )
    )
    cur = step
    step = processed / "03_uv.obj"
    stages.append(run_blender(blender, scripts / "uv_unwrap.py", ["--in", str(cur), "--out", str(step)]))
    cur = step
    step = processed / "04_materials.obj"
    stages.append(
        run_blender(
            blender,
            scripts / "material_rebuild.py",
            [
                "--in",
                str(cur),
                "--out",
                str(step),
                "--primary",
                colors["primary"],
                "--secondary",
                colors["secondary"],
                "--accent",
                colors["accent"],
            ],
        )
    )
    cur = step
    lod_dir = processed / "lods"
    stages.append(
        run_blender(
            blender,
            scripts / "lod_builder.py",
            ["--in", str(cur), "--out-dir", str(lod_dir), "--max-tris", str(max_tris)],
        )
    )

    final_obj = processed / f"{asset['id']}.obj"
    shutil.copy2(cur, final_obj)
    mesh_dir = out_dir / "mesh"
    mesh_dir.mkdir(parents=True, exist_ok=True)
    shutil.copy2(final_obj, mesh_dir / final_obj.name)

    report = {
        "ok": all(stage.get("ok", True) for stage in stages),
        "stage": "process_mesh",
        "generated_at": utc_now(),
        "input": str(src),
        "output": str(final_obj),
        "stages": stages,
    }
    write_json(processed / "stage_report.json", report)
    write_json(out_dir / "process_report.json", report)
    print(json.dumps({"ok": report["ok"], "output": str(final_obj)}))
    if not report["ok"]:
        raise SystemExit(2)


if __name__ == "__main__":
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    main()
