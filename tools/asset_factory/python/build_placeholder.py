#!/usr/bin/env python3
"""Build a nation-colored low-poly infantry placeholder (OBJ + MTL + report)."""

from __future__ import annotations

import argparse
import json
import re
from dataclasses import dataclass
from datetime import datetime, timezone
from pathlib import Path
from typing import Any


ROOT = Path(__file__).resolve().parents[1]


@dataclass
class Box:
    center: tuple[float, float, float]
    size: tuple[float, float, float]
    material: str


def load_yaml_simple(path: Path) -> dict[str, Any]:
    """Minimal YAML subset reader (no PyYAML dependency)."""
    text = path.read_text(encoding="utf-8")
    lines = []
    for raw in text.splitlines():
        if "#" in raw:
            raw = raw.split("#", 1)[0]
        if raw.strip():
            lines.append(raw)

    def parse_value(token: str) -> Any:
        token = token.strip()
        if token in ("true", "True"):
            return True
        if token in ("false", "False"):
            return False
        if re.fullmatch(r"-?\d+", token):
            return int(token)
        if re.fullmatch(r"-?\d+\.\d+", token):
            return float(token)
        if token.startswith("[") and token.endswith("]"):
            inner = token[1:-1].strip()
            if not inner:
                return []
            return [parse_value(part) for part in inner.split(",")]
        if (token.startswith('"') and token.endswith('"')) or (
            token.startswith("'") and token.endswith("'")
        ):
            return token[1:-1]
        return token

    root: dict[str, Any] = {}
    stack: list[tuple[int, Any]] = [(-1, root)]

    for index, line in enumerate(lines):
        indent = len(line) - len(line.lstrip(" "))
        stripped = line.strip()
        while len(stack) > 1 and indent <= stack[-1][0]:
            stack.pop()
        parent = stack[-1][1]

        if stripped.startswith("- "):
            item_body = stripped[2:]
            if not isinstance(parent, list):
                raise ValueError(f"list item without list parent in {path}: {line}")
            if ":" in item_body:
                key, raw = item_body.split(":", 1)
                item = {}
                parent.append(item)
                if raw.strip():
                    item[key.strip()] = parse_value(raw)
                    stack.append((indent, item))
                else:
                    nested: dict[str, Any] = {}
                    item[key.strip()] = nested
                    stack.append((indent, nested))
            else:
                parent.append(parse_value(item_body))
            continue

        key, raw = stripped.split(":", 1)
        key = key.strip()
        if not isinstance(parent, dict):
            raise ValueError(f"mapping entry without dict parent in {path}: {line}")
        if raw.strip() == "":
            # Peek next line to decide list vs dict.
            nxt = lines[index + 1] if index + 1 < len(lines) else ""
            nxt_indent = len(nxt) - len(nxt.lstrip(" ")) if nxt else -1
            if nxt and nxt_indent > indent and nxt.strip().startswith("- "):
                parent[key] = []
            else:
                parent[key] = {}
            stack.append((indent, parent[key]))
        else:
            parent[key] = parse_value(raw)
    return root


def nation_colors(nation_id: str) -> dict[str, tuple[int, int, int]]:
    nations = load_yaml_simple(ROOT / "nations.yaml")["nations"]
    if nation_id not in nations:
        raise SystemExit(f"Unknown nation '{nation_id}'. Add it to nations.yaml.")
    entry = nations[nation_id]
    return {
        "primary": tuple(entry["primary"]),
        "secondary": tuple(entry["secondary"]),
        "accent": tuple(entry["accent"]),
        "ink": (43, 48, 57),
        "steel": (202, 222, 226),
        "skin": (202, 151, 110),
        "oak": (114, 76, 52),
    }


def infantry_boxes(nation: str = "france") -> list[Box]:
    # Centimeters, +X forward, Z up, ground at Z=0. Matches graybox convention.
    boxes = [
        Box((0, -10, 7), (20, 12, 14), "ink"),
        Box((0, 10, 7), (20, 12, 14), "ink"),
        Box((0, -10, 22), (14, 12, 18), "primary"),
        Box((0, 10, 22), (14, 12, 18), "primary"),
        Box((0, 0, 40), (22, 28, 28), "primary"),
        Box((0, 0, 58), (16, 16, 16), "secondary"),
        Box((2, 0, 72), (18, 16, 16), "skin"),
        Box((0, 0, 84), (22, 20, 10), "accent"),
        Box((18, -18, 48), (28, 8, 8), "steel"),  # sword blade
        Box((6, -18, 48), (8, 10, 10), "oak"),  # hilt
        Box((8, 16, 42), (6, 18, 24), "secondary"),  # shield
    ]
    if nation == "france":
        # Royal cape, crest plume, and gold shield boss for a clearer French silhouette.
        boxes.extend(
            [
                Box((-10, 0, 46), (8, 30, 38), "secondary"),
                Box((0, 0, 92), (8, 8, 10), "accent"),
                Box((10, 16, 48), (4, 8, 8), "accent"),
            ]
        )
    return boxes


def box_triangles(box: Box) -> tuple[list[tuple[float, float, float]], list[tuple[int, int, int]]]:
    cx, cy, cz = box.center
    sx, sy, sz = [v * 0.5 for v in box.size]
    corners = [
        (cx - sx, cy - sy, cz - sz),
        (cx + sx, cy - sy, cz - sz),
        (cx + sx, cy + sy, cz - sz),
        (cx - sx, cy + sy, cz - sz),
        (cx - sx, cy - sy, cz + sz),
        (cx + sx, cy - sy, cz + sz),
        (cx + sx, cy + sy, cz + sz),
        (cx - sx, cy + sy, cz + sz),
    ]
    faces = [
        (0, 1, 2), (0, 2, 3),  # bottom
        (4, 6, 5), (4, 7, 6),  # top
        (0, 4, 5), (0, 5, 1),  # -Y
        (1, 5, 6), (1, 6, 2),  # +X
        (2, 6, 7), (2, 7, 3),  # +Y
        (3, 7, 4), (3, 4, 0),  # -X
    ]
    return corners, faces


def write_obj_mtl(
    out_dir: Path,
    asset_id: str,
    boxes: list[Box],
    colors: dict[str, tuple[int, int, int]],
) -> tuple[Path, Path, int, int]:
    obj_path = out_dir / f"{asset_id}.obj"
    mtl_path = out_dir / f"{asset_id}.mtl"
    used = sorted({box.material for box in boxes})

    with mtl_path.open("w", encoding="utf-8", newline="\n") as mtl:
        for name in used:
            r, g, b = colors[name]
            mtl.write(f"newmtl {name}\n")
            mtl.write(f"Kd {r/255:.4f} {g/255:.4f} {b/255:.4f}\n")
            mtl.write("Ka 0.05 0.05 0.05\n")
            mtl.write("Ks 0.08 0.08 0.08\n")
            mtl.write("Ns 12\n\n")

    vertices: list[tuple[float, float, float]] = []
    faces_by_mat: dict[str, list[tuple[int, int, int]]] = {name: [] for name in used}
    for box in boxes:
        corners, tris = box_triangles(box)
        base = len(vertices)
        vertices.extend(corners)
        for a, b, c in tris:
            faces_by_mat[box.material].append((base + a + 1, base + b + 1, base + c + 1))

    with obj_path.open("w", encoding="utf-8", newline="\n") as obj:
        obj.write(f"# Empire Dota placeholder {asset_id}\n")
        obj.write(f"mtllib {mtl_path.name}\n")
        obj.write("o Body\n")
        for x, y, z in vertices:
            # OBJ keeps cm; UE import scale is configured separately.
            obj.write(f"v {x:.4f} {y:.4f} {z:.4f}\n")
        for name in used:
            obj.write(f"usemtl {name}\n")
            obj.write(f"g {name}\n")
            for a, b, c in faces_by_mat[name]:
                obj.write(f"f {a} {b} {c}\n")

    tri_count = sum(len(v) for v in faces_by_mat.values())
    return obj_path, mtl_path, len(vertices), tri_count


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--config", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()

    config = load_yaml_simple(args.config.resolve())
    asset = config["asset"]
    asset_id = asset["id"]
    nation = asset["nation"]
    unit = asset["unit"]

    colors = nation_colors(nation)
    out_dir = args.out.resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    mesh_dir = out_dir / "mesh"
    mesh_dir.mkdir(parents=True, exist_ok=True)

    if unit == "swordsman":
        boxes = infantry_boxes(nation)
    else:
        # Stub mesh so later stages have nation_colors + an OBJ; mounted units rebuild in Blender.
        boxes = [
            Box((0.0, 0.0, 40.0), (40.0, 20.0, 40.0), "primary"),
            Box((20.0, 0.0, 70.0), (30.0, 16.0, 20.0), "secondary"),
        ]
    obj_path, mtl_path, vertex_count, tri_count = write_obj_mtl(mesh_dir, asset_id, boxes, colors)

    max_tris = int(config.get("qa", {}).get("max_triangles_lod0", 2000))
    mesh_ok = 0 < tri_count <= max_tris
    report = {
        "ok": mesh_ok,
        "stage": "placeholder_mesh",
        "generated_at": datetime.now(timezone.utc).isoformat(),
        "asset": asset,
        "nation_colors": {k: list(v) for k, v in colors.items() if k in ("primary", "secondary", "accent")},
        "files": {
            "obj": str(obj_path),
            "mtl": str(mtl_path),
        },
        "metrics": {
            "vertices": vertex_count,
            "triangles": tri_count,
            "parts": len(boxes),
        },
        "qa": {
            "require_mesh_check": True,
            "mesh_non_empty": vertex_count > 0 and tri_count > 0,
            "triangle_budget_ok": tri_count <= max_tris,
            "max_triangles_lod0": max_tris,
        },
        "ue_content_path": config.get("ue5", {}).get(
            "content_path", f"/Game/Units/{nation.title()}/{unit.title()}"
        ),
    }
    report_path = out_dir / "report.json"
    report_path.write_text(json.dumps(report, indent=2), encoding="utf-8")
    md = out_dir / "report.md"
    md.write_text(
        "\n".join(
            [
                f"# Asset report - {asset_id}",
                "",
                f"- Nation: `{nation}`",
                f"- Unit: `{unit}`",
                f"- Triangles: {tri_count}",
                f"- OBJ: `{obj_path}`",
                f"- Mesh QA: {'PASS' if mesh_ok else 'FAIL'}",
                "",
            ]
        ),
        encoding="utf-8",
    )
    print(json.dumps({"ok": mesh_ok, "report": str(report_path), "obj": str(obj_path)}))
    if not mesh_ok:
        raise SystemExit(2)


if __name__ == "__main__":
    main()
