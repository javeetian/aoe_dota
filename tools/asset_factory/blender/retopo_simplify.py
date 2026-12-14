# blender --background --python retopo_simplify.py -- --in in.obj --out out.obj --max-tris 8000
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path


def parse_args(argv):
    p = argparse.ArgumentParser()
    p.add_argument("--in", dest="inp", required=True, type=Path)
    p.add_argument("--out", required=True, type=Path)
    p.add_argument("--max-tris", type=int, default=8000)
    return p.parse_args(argv)


def tri_count(obj) -> int:
    return sum(max(0, len(poly.loop_indices) - 2) for poly in obj.data.polygons)


def main(argv):
    import bpy

    args = parse_args(argv)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.wm.obj_import(filepath=str(args.inp.resolve()))
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    body = meshes[0]
    bpy.context.view_layer.objects.active = body
    body.select_set(True)
    before = tri_count(body)
    if before > args.max_tris:
        ratio = max(0.05, min(1.0, args.max_tris / float(before)))
        mod = body.modifiers.new(name="Decimate", type="DECIMATE")
        mod.ratio = ratio
        bpy.ops.object.modifier_apply(modifier=mod.name)
    after = tri_count(body)
    out = args.out.resolve()
    out.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    body.select_set(True)
    bpy.ops.wm.obj_export(filepath=str(out), export_selected_objects=True, export_materials=True)
    report = {
        "ok": after <= args.max_tris * 1.05,
        "stage": "retopo_simplify",
        "triangles_before": before,
        "triangles_after": after,
        "max_tris": args.max_tris,
        "out": str(out),
    }
    Path(str(out) + ".report.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(json.dumps(report))


if __name__ == "__main__":
    argv = sys.argv
    argv = argv[argv.index("--") + 1 :] if "--" in argv else []
    main(argv)
