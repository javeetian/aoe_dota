# blender --background --python material_rebuild.py -- --in in.obj --out out.obj --primary 43,107,178 --secondary 248,198,88 --accent 202,222,226
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path


def parse_rgb(text: str):
    parts = [int(p.strip()) for p in text.split(",")]
    return tuple(max(0, min(255, v)) / 255.0 for v in parts)


def parse_args(argv):
    p = argparse.ArgumentParser()
    p.add_argument("--in", dest="inp", required=True, type=Path)
    p.add_argument("--out", required=True, type=Path)
    p.add_argument("--primary", default="43,107,178")
    p.add_argument("--secondary", default="248,198,88")
    p.add_argument("--accent", default="202,222,226")
    return p.parse_args(argv)


def make_mat(bpy, name, rgb):
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links
    nodes.clear()
    out = nodes.new("ShaderNodeOutputMaterial")
    bsdf = nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Base Color"].default_value = (*rgb, 1.0)
    links.new(bsdf.outputs[0], out.inputs[0])
    return mat


def main(argv):
    import bpy

    args = parse_args(argv)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.wm.obj_import(filepath=str(args.inp.resolve()))
    body = next(o for o in bpy.context.scene.objects if o.type == "MESH")
    mats = [
        make_mat(bpy, "primary", parse_rgb(args.primary)),
        make_mat(bpy, "secondary", parse_rgb(args.secondary)),
        make_mat(bpy, "accent", parse_rgb(args.accent)),
    ]
    body.data.materials.clear()
    for mat in mats:
        body.data.materials.append(mat)
    # Assign material slots by height bands for a readable nation kit without textures.
    import bmesh

    bm = bmesh.new()
    bm.from_mesh(body.data)
    bm.faces.ensure_lookup_table()
    zs = [v.co.z for v in bm.verts]
    zmin, zmax = min(zs), max(zs)
    span = max(1e-6, zmax - zmin)
    for face in bm.faces:
        z = sum(v.co.z for v in face.verts) / len(face.verts)
        t = (z - zmin) / span
        face.material_index = 0 if t < 0.55 else 1 if t < 0.82 else 2
    bm.to_mesh(body.data)
    bm.free()
    out = args.out.resolve()
    out.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    body.select_set(True)
    bpy.ops.wm.obj_export(filepath=str(out), export_selected_objects=True, export_materials=True)
    report = {"ok": True, "stage": "material_rebuild", "materials": [m.name for m in mats], "out": str(out)}
    Path(str(out) + ".report.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(json.dumps(report))


if __name__ == "__main__":
    argv = sys.argv
    argv = argv[argv.index("--") + 1 :] if "--" in argv else []
    main(argv)
