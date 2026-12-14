#!/usr/bin/env python3
"""Phase 2: score AI candidates and pick a winner for downstream stages."""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

from factory_common import load_yaml_simple, utc_now, write_json


def mesh_stats(obj_path: Path) -> dict:
    vertices = 0
    faces = 0
    mins = [float("inf")] * 3
    maxs = [float("-inf")] * 3
    if not obj_path.is_file():
        return {"vertices": 0, "triangles": 0, "extents": [0, 0, 0], "exists": False}
    for line in obj_path.read_text(encoding="utf-8", errors="ignore").splitlines():
        if line.startswith("v "):
            parts = line.split()
            if len(parts) >= 4:
                xyz = [float(parts[1]), float(parts[2]), float(parts[3])]
                vertices += 1
                for i in range(3):
                    mins[i] = min(mins[i], xyz[i])
                    maxs[i] = max(maxs[i], xyz[i])
        elif line.startswith("f "):
            faces += 1
    extents = [maxs[i] - mins[i] if vertices else 0.0 for i in range(3)]
    return {
        "vertices": vertices,
        "triangles": faces,
        "extents": [round(v, 4) for v in extents],
        "exists": vertices > 0 and faces > 0,
    }


def score_row(stats: dict, max_tris: int) -> float:
    if not stats.get("exists"):
        return 0.0
    tris = stats["triangles"]
    verts = stats["vertices"]
    ex = stats["extents"]
    height = max(ex[2], 1e-6)
    # Prefer humanoid-ish tall bounds and stay under triangle budget.
    aspect = (ex[0] + ex[1]) / (2.0 * height)
    aspect_score = max(0.0, 1.0 - abs(aspect - 0.55))
    budget = 1.0 if tris <= max_tris else max(0.0, 1.0 - (tris - max_tris) / max_tris)
    density = min(1.0, tris / max(200.0, max_tris * 0.35))
    return round(100.0 * (0.45 * budget + 0.30 * aspect_score + 0.25 * density), 2)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--config", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()

    config = load_yaml_simple(args.config.resolve())
    max_tris = int(config.get("qa", {}).get("max_triangles_lod0", 20000))
    out_dir = args.out.resolve()
    cand_root = out_dir / "candidates"
    if not cand_root.is_dir():
        raise SystemExit(f"Missing candidates dir: {cand_root}")

    scored = []
    for folder in sorted(cand_root.glob("c*")):
        if not folder.is_dir():
            continue
        objs = list(folder.glob("*.obj"))
        obj = objs[0] if objs else folder / "missing.obj"
        stats = mesh_stats(obj)
        value = score_row(stats, max_tris)
        scored.append(
            {
                "id": folder.name,
                "obj": str(obj),
                "score": value,
                "stats": stats,
                "ok": stats.get("exists", False),
            }
        )

    scored.sort(key=lambda row: row["score"], reverse=True)
    winner = scored[0] if scored and scored[0]["ok"] else None
    report = {
        "ok": winner is not None and sum(1 for row in scored if row["ok"]) >= 1,
        "stage": "score_candidates",
        "generated_at": utc_now(),
        "max_triangles_lod0": max_tris,
        "candidates": scored,
        "winner": winner["id"] if winner else None,
        "winner_obj": winner["obj"] if winner else None,
    }
    write_json(cand_root / "report.json", report)
    write_json(out_dir / "score_report.json", report)
    if winner:
        best = out_dir / "mesh"
        best.mkdir(parents=True, exist_ok=True)
        target = best / Path(winner["obj"]).name
        target.write_bytes(Path(winner["obj"]).read_bytes())
        report["promoted_obj"] = str(target)
        write_json(out_dir / "score_report.json", report)
    print(json.dumps({"ok": report["ok"], "winner": report["winner"], "scores": [
        {"id": r["id"], "score": r["score"]} for r in scored
    ]}))
    if not report["ok"]:
        raise SystemExit(2)


if __name__ == "__main__":
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    main()
