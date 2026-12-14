# Blender: cleanup imported mesh (merge by distance, normals, drop loose).
# blender --background --python cleanup_mesh.py -- --in in.obj --out out.obj
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path


def parse_args(argv):
    p = argparse.ArgumentParser()
    p.add_argument("--in", dest="inp", required=True, type=Path)
    p.add_argument("--out", required=True, type=Path)
    return p.parse_args(argv)


def main(argv):
    import bpy

    args = parse_args(argv)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    inp = args.inp.resolve()
    out = args.out.resolve()
    out.parent.mkdir(parents=True, exist_ok=True)
    if inp.suffix.lower() == ".obj":
        bpy.ops.wm.obj_import(filepath=str(inp))
    else:
        bpy.ops.import_scene.fbx(filepath=str(inp))
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    if not meshes:
        raise SystemExit("No mesh after import")
    bpy.ops.object.select_all(action="DESELECT")
    for obj in meshes:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    if len(meshes) > 1:
        bpy.ops.object.join()
    body = bpy.context.active_object
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.remove_doubles(threshold=0.0005)
    bpy.ops.mesh.delete_loose()
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode="OBJECT")
    bpy.ops.wm.obj_export(filepath=str(out), export_selected_objects=True, export_materials=True)
    tris = sum(len(p.vertices) - 2 for p in body.data.polygons for _ in [0])
    # Accurate triangle count:
    tri_count = sum(len(poly.loop_indices) - 2 for poly in body.data.polygons)
    report = {"ok": True, "stage": "cleanup", "triangles": tri_count, "out": str(out)}
    Path(str(out) + ".report.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(json.dumps(report))


if __name__ == "__main__":
    argv = sys.argv
    argv = argv[argv.index("--") + 1 :] if "--" in argv else []
    main(argv)
