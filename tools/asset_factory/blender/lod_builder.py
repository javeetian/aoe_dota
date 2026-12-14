# blender --background --python lod_builder.py -- --in in.obj --out-dir lods --max-tris 8000
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path


def parse_args(argv):
    p = argparse.ArgumentParser()
    p.add_argument("--in", dest="inp", required=True, type=Path)
    p.add_argument("--out-dir", required=True, type=Path)
    p.add_argument("--max-tris", type=int, default=8000)
    return p.parse_args(argv)


def tri_count(obj) -> int:
    return sum(max(0, len(poly.loop_indices) - 2) for poly in obj.data.polygons)


def export_lod(bpy, body, path: Path, ratio: float):
    import bmesh

    bpy.ops.object.select_all(action="DESELECT")
    dup = body.copy()
    dup.data = body.data.copy()
    bpy.context.collection.objects.link(dup)
    bpy.context.view_layer.objects.active = dup
    dup.select_set(True)
    if ratio < 0.999:
        mod = dup.modifiers.new(name="Decimate", type="DECIMATE")
        mod.ratio = ratio
        bpy.ops.object.modifier_apply(modifier=mod.name)
    path.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.obj_export(filepath=str(path), export_selected_objects=True, export_materials=True)
    count = tri_count(dup)
    bpy.data.objects.remove(dup, do_unlink=True)
    return count


def main(argv):
    import bpy

    args = parse_args(argv)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.wm.obj_import(filepath=str(args.inp.resolve()))
    body = next(o for o in bpy.context.scene.objects if o.type == "MESH")
    out_dir = args.out_dir.resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    lods = {
        "lod0": export_lod(bpy, body, out_dir / "lod0.obj", 1.0),
        "lod1": export_lod(bpy, body, out_dir / "lod1.obj", 0.5),
        "lod2": export_lod(bpy, body, out_dir / "lod2.obj", 0.25),
    }
    report = {"ok": True, "stage": "lod_builder", "triangles": lods, "out_dir": str(out_dir)}
    (out_dir / "report.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(json.dumps(report))


if __name__ == "__main__":
    argv = sys.argv
    argv = argv[argv.index("--") + 1 :] if "--" in argv else []
    main(argv)
