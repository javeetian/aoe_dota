# Blender 3.6+ / 4.x background worker.
# Usage:
#   blender --background --python export_fbx.py -- --obj in.obj --out out.fbx [--blend out.blend]
import argparse
import sys
from pathlib import Path


def parse_args(argv):
    parser = argparse.ArgumentParser()
    parser.add_argument("--obj", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--blend", type=Path)
    return parser.parse_args(argv)


def main(argv):
    import bpy

    args = parse_args(argv)
    obj_path = args.obj.resolve()
    out_path = args.out.resolve()
    out_path.parent.mkdir(parents=True, exist_ok=True)

    bpy.ops.wm.read_factory_settings(use_empty=True)
    if hasattr(bpy.ops.wm, "obj_import"):
        bpy.ops.wm.obj_import(filepath=str(obj_path))
    else:
        bpy.ops.import_scene.obj(filepath=str(obj_path))

    # Placeholder OBJ is authored in centimeters (graybox convention). Blender treats
    # numeric OBJ units as meters, so scale to meters before FBX export.
    bpy.ops.object.select_all(action="DESELECT")
    for obj in bpy.context.scene.objects:
        if obj.type != "MESH":
            continue
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        obj.scale = (0.01, 0.01, 0.01)
    if bpy.context.selected_objects:
        bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)

    if args.blend:
        args.blend.parent.mkdir(parents=True, exist_ok=True)
        bpy.ops.wm.save_as_mainfile(filepath=str(args.blend.resolve()))

    bpy.ops.export_scene.fbx(
        filepath=str(out_path),
        use_selection=False,
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_ALL",
        axis_forward="X",
        axis_up="Z",
        add_leaf_bones=False,
        bake_anim=False,
        mesh_smooth_type="FACE",
    )
    print(f"EMPIRE_ASSET_FACTORY FBX {out_path}")


if __name__ == "__main__":
    # Blender forwards args after `--`.
    argv = sys.argv
    if "--" in argv:
        argv = argv[argv.index("--") + 1 :]
    else:
        argv = []
    main(argv)
