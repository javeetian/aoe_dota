# Horse_Rig_V1: cavalry mount with Idle / Walk / Gallop.
# Usage:
#   blender --background --python rig_horse.py -- \
#     --out SK_horse.fbx --blend horse.blend --asset-id france_knight_horse \
#     --primary 90,72,54 --secondary 248,198,88 --accent 43,107,178
from __future__ import annotations

import argparse
import sys
from pathlib import Path


BONES = [
    ("root", (0, 0, 0), (0, 0, 0.05), None),
    ("pelvis", (0, 0, 0.72), (0.12, 0, 0.78), "root"),
    ("spine_01", (0.12, 0, 0.78), (0.32, 0, 0.86), "pelvis"),
    ("spine_02", (0.32, 0, 0.86), (0.52, 0, 0.90), "spine_01"),
    ("neck_01", (0.52, 0, 0.90), (0.62, 0, 1.05), "spine_02"),
    ("head", (0.62, 0, 1.05), (0.78, 0, 1.12), "neck_01"),
    ("socket_saddle", (0.18, 0, 0.92), (0.18, 0, 1.02), "spine_01"),
    ("thigh_fl", (0.42, 0.12, 0.70), (0.44, 0.14, 0.40), "spine_02"),
    ("calf_fl", (0.44, 0.14, 0.40), (0.46, 0.14, 0.12), "thigh_fl"),
    ("hoof_fl", (0.46, 0.14, 0.12), (0.54, 0.14, 0.04), "calf_fl"),
    ("thigh_fr", (0.42, -0.12, 0.70), (0.44, -0.14, 0.40), "spine_02"),
    ("calf_fr", (0.44, -0.14, 0.40), (0.46, -0.14, 0.12), "thigh_fr"),
    ("hoof_fr", (0.46, -0.14, 0.12), (0.54, -0.14, 0.04), "calf_fr"),
    ("thigh_bl", (-0.05, 0.12, 0.70), (-0.02, 0.14, 0.40), "pelvis"),
    ("calf_bl", (-0.02, 0.14, 0.40), (0.0, 0.14, 0.12), "thigh_bl"),
    ("hoof_bl", (0.0, 0.14, 0.12), (0.08, 0.14, 0.04), "calf_bl"),
    ("thigh_br", (-0.05, -0.12, 0.70), (-0.02, -0.14, 0.40), "pelvis"),
    ("calf_br", (-0.02, -0.14, 0.40), (0.0, -0.14, 0.12), "thigh_br"),
    ("hoof_br", (0.0, -0.14, 0.12), (0.08, -0.14, 0.04), "calf_br"),
    ("tail_01", (-0.12, 0, 0.78), (-0.28, 0, 0.70), "pelvis"),
]


def parse_rgb(text: str):
    parts = [int(p.strip()) for p in text.split(",")]
    return tuple(max(0, min(255, v)) / 255.0 for v in parts)


def parse_args(argv):
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--blend", type=Path)
    parser.add_argument("--asset-id", required=True)
    parser.add_argument("--primary", default="90,72,54")
    parser.add_argument("--secondary", default="248,198,88")
    parser.add_argument("--accent", default="43,107,178")
    parser.add_argument("--fps", type=int, default=30)
    return parser.parse_args(argv)


def make_material(bpy, name: str, rgb):
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links
    nodes.clear()
    out = nodes.new("ShaderNodeOutputMaterial")
    bsdf = nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Base Color"].default_value = (*rgb, 1.0)
    if "Roughness" in bsdf.inputs:
        bsdf.inputs["Roughness"].default_value = 0.6
    links.new(bsdf.outputs[0], out.inputs[0])
    return mat


def add_bone(arm, name, head, tip, parent):
    bone = arm.edit_bones.new(name)
    bone.head = head
    bone.tail = tip
    if parent:
        bone.parent = arm.edit_bones[parent]
        bone.use_connect = False
    return bone


def apply_material(obj, material):
    if obj.data.materials:
        obj.data.materials[0] = material
    else:
        obj.data.materials.append(material)


def make_box(bpy, name, center, size, material):
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=center)
    obj = bpy.context.active_object
    obj.name = name
    obj.scale = (size[0] * 0.5, size[1] * 0.5, size[2] * 0.5)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    apply_material(obj, material)
    return obj


def make_cylinder(bpy, name, center, radius, depth, material, rot=(0.0, 0.0, 0.0)):
    bpy.ops.mesh.primitive_cylinder_add(
        radius=radius, depth=depth, location=center, vertices=10, rotation=rot
    )
    obj = bpy.context.active_object
    obj.name = name
    apply_material(obj, material)
    return obj


def make_sphere(bpy, name, center, radius, material):
    bpy.ops.mesh.primitive_uv_sphere_add(radius=radius, location=center, segments=10, ring_count=8)
    obj = bpy.context.active_object
    obj.name = name
    apply_material(obj, material)
    return obj


def assign_weights(obj, bone_name):
    vg = obj.vertex_groups.new(name=bone_name)
    vg.add(range(len(obj.data.vertices)), 1.0, "REPLACE")


def key_pose(bone, frame, euler):
    bone.rotation_euler = euler
    bone.keyframe_insert(data_path="rotation_euler", frame=frame)


def build_horse_body(bpy, mats):
    parts = []

    def box(name, bone, center, size, mat_key):
        obj = make_box(bpy, name, center, size, mats[mat_key])
        assign_weights(obj, bone)
        parts.append(obj)

    def cyl(name, bone, center, radius, depth, mat_key, rot=(0, 0, 0)):
        obj = make_cylinder(bpy, name, center, radius, depth, mats[mat_key], rot)
        assign_weights(obj, bone)
        parts.append(obj)

    def sph(name, bone, center, radius, mat_key):
        obj = make_sphere(bpy, name, center, radius, mats[mat_key])
        assign_weights(obj, bone)
        parts.append(obj)

    # Barrel / neck / head — readable RTS cavalry silhouette.
    box("barrel", "spine_01", (0.18, 0.0, 0.78), (0.55, 0.28, 0.32), "coat")
    box("chest", "spine_02", (0.42, 0.0, 0.82), (0.28, 0.26, 0.28), "coat")
    box("croup", "pelvis", (0.0, 0.0, 0.78), (0.24, 0.26, 0.28), "coat")
    box("neck", "neck_01", (0.58, 0.0, 0.98), (0.22, 0.12, 0.22), "coat")
    sph("head", "head", (0.74, 0.0, 1.10), 0.11, "coat")
    box("muzzle", "head", (0.86, 0.0, 1.06), (0.16, 0.10, 0.10), "coat")
    box("mane", "neck_01", (0.54, 0.0, 1.08), (0.18, 0.06, 0.10), "mane")
    box("saddle", "socket_saddle", (0.18, 0.0, 0.96), (0.22, 0.18, 0.08), "leather")
    box("blanket", "socket_saddle", (0.18, 0.0, 0.92), (0.26, 0.22, 0.04), "accent")
    box("tail", "tail_01", (-0.24, 0.0, 0.70), (0.22, 0.06, 0.08), "mane")

    for side, y in (("l", 0.14), ("r", -0.14)):
        box(f"thigh_f_{side}", f"thigh_f{side}", (0.44, y, 0.55), (0.12, 0.10, 0.28), "coat")
        cyl(f"calf_f_{side}", f"calf_f{side}", (0.46, y, 0.28), 0.045, 0.28, "coat")
        box(f"hoof_f_{side}", f"hoof_f{side}", (0.50, y, 0.06), (0.12, 0.08, 0.08), "hoof")
        box(f"thigh_b_{side}", f"thigh_b{side}", (-0.02, y, 0.55), (0.14, 0.11, 0.28), "coat")
        cyl(f"calf_b_{side}", f"calf_b{side}", (0.0, y, 0.28), 0.05, 0.28, "coat")
        box(f"hoof_b_{side}", f"hoof_b{side}", (0.04, y, 0.06), (0.12, 0.08, 0.08), "hoof")

    return parts


def build_actions(bpy, armature, fps):
    bpy.context.view_layer.objects.active = armature
    bpy.ops.object.mode_set(mode="POSE")
    for pb in armature.pose.bones:
        pb.rotation_mode = "XYZ"

    def new_action(name, frames, builder):
        action = bpy.data.actions.new(name=name)
        armature.animation_data_create()
        armature.animation_data.action = action
        for pb in armature.pose.bones:
            pb.rotation_euler = (0, 0, 0)
            pb.keyframe_insert(data_path="rotation_euler", frame=1)
        builder(armature.pose.bones, frames)
        track = armature.animation_data.nla_tracks.new()
        track.name = name
        track.strips.new(name, 1, action)
        armature.animation_data.action = None
        return action

    def idle(bones, frames):
        mid = frames // 2
        key_pose(bones["spine_01"], 1, (0.0, 0.0, 0.0))
        key_pose(bones["spine_01"], mid, (0.02, 0.0, 0.0))
        key_pose(bones["spine_01"], frames, (0.0, 0.0, 0.0))
        key_pose(bones["neck_01"], 1, (0.0, 0.0, 0.0))
        key_pose(bones["neck_01"], mid, (-0.03, 0.0, 0.0))
        key_pose(bones["neck_01"], frames, (0.0, 0.0, 0.0))

    def gait(bones, frames, amp):
        q1, q2, q3 = frames // 4, frames // 2, (3 * frames) // 4
        pairs = (
            ("thigh_fl", "thigh_br", amp),
            ("thigh_fr", "thigh_bl", amp),
            ("calf_fl", "calf_br", amp * 0.4),
            ("calf_fr", "calf_bl", amp * 0.4),
        )
        for a, b, amount in pairs:
            key_pose(bones[a], 1, (amount, 0, 0))
            key_pose(bones[b], 1, (-amount, 0, 0))
            key_pose(bones[a], q1, (0, 0, 0))
            key_pose(bones[b], q1, (0, 0, 0))
            key_pose(bones[a], q2, (-amount, 0, 0))
            key_pose(bones[b], q2, (amount, 0, 0))
            key_pose(bones[a], q3, (0, 0, 0))
            key_pose(bones[b], q3, (0, 0, 0))
            key_pose(bones[a], frames, (amount, 0, 0))
            key_pose(bones[b], frames, (-amount, 0, 0))
        key_pose(bones["spine_01"], 1, (0.03, 0, 0.02))
        key_pose(bones["spine_01"], q2, (0.03, 0, -0.02))
        key_pose(bones["spine_01"], frames, (0.03, 0, 0.02))

    def walk(bones, frames):
        gait(bones, frames, 0.28)

    def gallop(bones, frames):
        gait(bones, frames, 0.48)
        mid = frames // 2
        key_pose(bones["neck_01"], 1, (0.1, 0, 0))
        key_pose(bones["neck_01"], mid, (-0.15, 0, 0))
        key_pose(bones["neck_01"], frames, (0.1, 0, 0))

    new_action("AS_Idle", fps, idle)
    new_action("AS_Walk", fps, walk)
    new_action("AS_Gallop", max(16, fps // 2), gallop)
    bpy.ops.object.mode_set(mode="OBJECT")


def export_fbx(bpy, out: Path):
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.export_scene.fbx(
        filepath=str(out),
        use_selection=False,
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_ALL",
        axis_forward="X",
        axis_up="Z",
        add_leaf_bones=False,
        bake_anim=True,
        bake_anim_use_all_actions=True,
        bake_anim_use_nla_strips=True,
        bake_anim_force_startend_keying=True,
        armature_nodetype="NULL",
        primary_bone_axis="Y",
        secondary_bone_axis="X",
        mesh_smooth_type="FACE",
        use_armature_deform_only=True,
    )


def main(argv):
    import bpy

    args = parse_args(argv)
    out = args.out.resolve()
    out.parent.mkdir(parents=True, exist_ok=True)

    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.fps = args.fps
    scene.frame_start = 1
    scene.frame_end = args.fps

    colors = {
        "coat": parse_rgb(args.primary),
        "mane": (40 / 255, 32 / 255, 28 / 255),
        "leather": (90 / 255, 58 / 255, 40 / 255),
        "accent": parse_rgb(args.accent),
        "hoof": (32 / 255, 28 / 255, 24 / 255),
        "secondary": parse_rgb(args.secondary),
    }
    mats = {name: make_material(bpy, name, rgb) for name, rgb in colors.items()}

    bpy.ops.object.armature_add(enter_editmode=True, location=(0, 0, 0))
    arm_obj = bpy.context.active_object
    arm_obj.name = "Horse_Rig_V1"
    arm = arm_obj.data
    arm.name = "Horse_Rig_V1"
    for bone in list(arm.edit_bones):
        arm.edit_bones.remove(bone)
    for name, head, tip, parent in BONES:
        add_bone(arm, name, head, tip, parent)
    bpy.ops.object.mode_set(mode="OBJECT")

    mesh_objs = build_horse_body(bpy, mats)
    bpy.ops.object.select_all(action="DESELECT")
    for obj in mesh_objs:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = mesh_objs[0]
    bpy.ops.object.join()
    body = bpy.context.active_object
    body.name = args.asset_id

    mod = body.modifiers.new(name="Armature", type="ARMATURE")
    mod.object = arm_obj
    body.parent = arm_obj
    body.parent_type = "OBJECT"

    build_actions(bpy, arm_obj, args.fps)

    if args.blend:
        args.blend.parent.mkdir(parents=True, exist_ok=True)
        bpy.ops.wm.save_as_mainfile(filepath=str(args.blend.resolve()))

    export_fbx(bpy, out)
    print(f"EMPIRE_ASSET_FACTORY HORSE_FBX {out}")


if __name__ == "__main__":
    argv = sys.argv
    argv = argv[argv.index("--") + 1 :] if "--" in argv else []
    main(argv)
