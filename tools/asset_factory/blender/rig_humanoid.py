# Humanoid_Rig_V1: AoE2:DE-inspired skinned infantry with Idle/Walk/Attack.
# Style: chunky readable RTS silhouette, continuous body (no floating limb gaps),
# nasal helm, heater shield, short sword. Nation colors via --primary/--secondary/--accent.
# Usage:
#   blender --background --python rig_humanoid.py -- \
#     --out out.fbx --blend out.blend --asset-id france_swordsman \
#     --primary 43,107,178 --secondary 248,198,88 --accent 202,222,226
from __future__ import annotations

import argparse
import math
import sys
from pathlib import Path


BONES = [
    # name, head, tip, parent  (meters, +X forward, Z up)
    ("root", (0, 0, 0), (0, 0, 0.05), None),
    ("pelvis", (0, 0, 0.48), (0, 0, 0.56), "root"),
    ("spine_01", (0, 0, 0.56), (0, 0, 0.70), "pelvis"),
    ("spine_02", (0, 0, 0.70), (0, 0, 0.84), "spine_01"),
    ("neck_01", (0, 0, 0.84), (0, 0, 0.90), "spine_02"),
    ("head", (0, 0, 0.90), (0, 0, 1.04), "neck_01"),
    ("clavicle_l", (0, 0.05, 0.82), (0, 0.12, 0.82), "spine_02"),
    ("upperarm_l", (0, 0.12, 0.82), (0.02, 0.24, 0.66), "clavicle_l"),
    ("lowerarm_l", (0.02, 0.24, 0.66), (0.04, 0.32, 0.52), "upperarm_l"),
    ("hand_l", (0.04, 0.32, 0.52), (0.06, 0.36, 0.48), "lowerarm_l"),
    ("clavicle_r", (0, -0.05, 0.82), (0, -0.12, 0.82), "spine_02"),
    ("upperarm_r", (0, -0.12, 0.82), (0.02, -0.24, 0.66), "clavicle_r"),
    ("lowerarm_r", (0.02, -0.24, 0.66), (0.04, -0.32, 0.52), "upperarm_r"),
    ("hand_r", (0.04, -0.32, 0.52), (0.06, -0.36, 0.48), "lowerarm_r"),
    ("thigh_l", (0, 0.08, 0.48), (0, 0.09, 0.26), "pelvis"),
    ("calf_l", (0, 0.09, 0.26), (0, 0.09, 0.08), "thigh_l"),
    ("foot_l", (0, 0.09, 0.08), (0.10, 0.09, 0.03), "calf_l"),
    ("thigh_r", (0, -0.08, 0.48), (0, -0.09, 0.26), "pelvis"),
    ("calf_r", (0, -0.09, 0.26), (0, -0.09, 0.08), "thigh_r"),
    ("foot_r", (0, -0.09, 0.08), (0.10, -0.09, 0.03), "calf_r"),
]


def parse_rgb(text: str):
    parts = [int(p.strip()) for p in text.split(",")]
    if len(parts) != 3:
        raise ValueError(text)
    return tuple(max(0, min(255, v)) / 255.0 for v in parts)


def parse_args(argv):
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--blend", type=Path)
    parser.add_argument("--asset-id", required=True)
    parser.add_argument("--primary", default="43,107,178")
    parser.add_argument("--secondary", default="248,198,88")
    parser.add_argument("--accent", default="202,222,226")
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
        bsdf.inputs["Roughness"].default_value = 0.55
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
    group = obj.vertex_groups.new(name=bone_name)
    group.add(range(len(obj.data.vertices)), 1.0, "REPLACE")


def key_pose(pose_bone, frame, rot_euler):
    pose_bone.rotation_mode = "XYZ"
    pose_bone.rotation_euler = rot_euler
    pose_bone.keyframe_insert(data_path="rotation_euler", frame=frame)


def build_aoe2_body(bpy, mats):
    """Stylized French footman toward the blue/gold lion reference:
    continuous armored body, sallet helm, pauldrons, cape, heater shield, short sword.
    """
    parts = []

    def box(name, bone, center, size, mat):
        obj = make_box(bpy, name, center, size, mats[mat])
        assign_weights(obj, bone)
        parts.append(obj)

    def cyl(name, bone, center, radius, depth, mat, rot=(0.0, 0.0, 0.0)):
        obj = make_cylinder(bpy, name, center, radius, depth, mats[mat], rot=rot)
        assign_weights(obj, bone)
        parts.append(obj)

    def sph(name, bone, center, radius, mat):
        obj = make_sphere(bpy, name, center, radius, mats[mat])
        assign_weights(obj, bone)
        parts.append(obj)

    # Legs: steel greaves + blue hose overlapping hips.
    box("boot_l", "foot_l", (0.06, 0.09, 0.045), (0.24, 0.14, 0.10), "ink")
    box("boot_r", "foot_r", (0.06, -0.09, 0.045), (0.24, 0.14, 0.10), "ink")
    cyl("greave_l", "calf_l", (0.0, 0.09, 0.18), 0.075, 0.28, "steel")
    cyl("greave_r", "calf_r", (0.0, -0.09, 0.18), 0.075, 0.28, "steel")
    cyl("thigh_l", "thigh_l", (0.0, 0.08, 0.38), 0.09, 0.32, "primary")
    cyl("thigh_r", "thigh_r", (0.0, -0.08, 0.38), 0.09, 0.32, "primary")

    # Hips / belt / tabard flap with crude gold lion mark.
    box("pelvis", "pelvis", (0.0, 0.0, 0.50), (0.32, 0.36, 0.18), "oak")
    box("belt", "pelvis", (0.0, 0.0, 0.54), (0.34, 0.38, 0.07), "oak")
    box("buckle", "pelvis", (0.12, 0.0, 0.54), (0.06, 0.08, 0.08), "secondary")
    box("tabard_front", "pelvis", (0.10, 0.0, 0.36), (0.06, 0.18, 0.28), "primary")
    box("lion_mane", "pelvis", (0.13, 0.0, 0.40), (0.04, 0.10, 0.10), "secondary")
    box("lion_face", "pelvis", (0.14, 0.0, 0.38), (0.03, 0.06, 0.06), "secondary")

    # Torso: blue cloth under steel breastplate with gold trim.
    box("torso", "spine_01", (0.0, 0.0, 0.66), (0.34, 0.38, 0.36), "primary")
    box("breastplate", "spine_02", (0.06, 0.0, 0.78), (0.10, 0.32, 0.26), "steel")
    box("gold_trim_l", "spine_02", (0.08, 0.14, 0.78), (0.05, 0.05, 0.28), "secondary")
    box("gold_trim_r", "spine_02", (0.08, -0.14, 0.78), (0.05, 0.05, 0.28), "secondary")
    box("cape", "spine_01", (-0.14, 0.0, 0.58), (0.10, 0.36, 0.52), "primary")
    box("cape_gold", "spine_01", (-0.15, 0.0, 0.78), (0.04, 0.30, 0.08), "secondary")

    # Pauldrons (large rounded steel + gold rim) fill shoulder gaps.
    sph("pauldron_l", "clavicle_l", (0.0, 0.16, 0.84), 0.11, "steel")
    sph("pauldron_r", "clavicle_r", (0.0, -0.16, 0.84), 0.11, "steel")
    box("pauldron_gold_l", "clavicle_l", (0.02, 0.22, 0.84), (0.08, 0.06, 0.12), "secondary")
    box("pauldron_gold_r", "clavicle_r", (0.02, -0.22, 0.84), (0.08, 0.06, 0.12), "secondary")

    cyl(
        "upperarm_l",
        "upperarm_l",
        (0.01, 0.20, 0.72),
        0.07,
        0.26,
        "primary",
        rot=(0.55, 0.0, 0.15),
    )
    cyl(
        "upperarm_r",
        "upperarm_r",
        (0.01, -0.20, 0.72),
        0.07,
        0.26,
        "primary",
        rot=(-0.55, 0.0, -0.15),
    )
    cyl(
        "lowerarm_l",
        "lowerarm_l",
        (0.03, 0.29, 0.56),
        0.06,
        0.24,
        "steel",
        rot=(0.55, 0.0, 0.1),
    )
    cyl(
        "lowerarm_r",
        "lowerarm_r",
        (0.03, -0.29, 0.56),
        0.06,
        0.24,
        "steel",
        rot=(-0.55, 0.0, -0.1),
    )
    sph("glove_l", "hand_l", (0.05, 0.35, 0.48), 0.055, "oak")
    sph("glove_r", "hand_r", (0.05, -0.35, 0.48), 0.055, "oak")

    # Sallet-style helm: steel dome + cheek plates, face open.
    sph("head", "head", (0.02, 0.0, 0.96), 0.095, "skin")
    sph("helm_dome", "head", (0.0, 0.0, 1.02), 0.12, "steel")
    box("helm_cheek_l", "head", (0.04, 0.08, 0.96), (0.10, 0.06, 0.14), "steel")
    box("helm_cheek_r", "head", (0.04, -0.08, 0.96), (0.10, 0.06, 0.14), "steel")
    box("helm_brim", "head", (0.08, 0.0, 1.00), (0.06, 0.20, 0.05), "steel")
    box("helm_gold", "head", (0.0, 0.0, 1.10), (0.08, 0.08, 0.06), "secondary")

    # Heater shield (blue field, gold rim, gold lion boss) on left hand.
    box("shield", "hand_l", (0.08, 0.40, 0.58), (0.07, 0.26, 0.36), "primary")
    box("shield_rim", "hand_l", (0.09, 0.40, 0.58), (0.04, 0.30, 0.40), "secondary")
    box("shield_lion", "hand_l", (0.12, 0.40, 0.60), (0.05, 0.12, 0.12), "secondary")
    box("shield_lion_muzzle", "hand_l", (0.13, 0.40, 0.56), (0.04, 0.07, 0.06), "secondary")

    # Short sword on right — blade / gold guard / leather grip.
    box("blade", "hand_r", (0.24, -0.35, 0.50), (0.36, 0.05, 0.04), "steel")
    box("guard", "hand_r", (0.08, -0.35, 0.50), (0.04, 0.14, 0.05), "secondary")
    box("grip", "hand_r", (0.02, -0.35, 0.50), (0.10, 0.05, 0.05), "oak")
    box("pommel", "hand_r", (-0.04, -0.35, 0.50), (0.05, 0.06, 0.06), "secondary")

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
        key_pose(bones["spine_01"], mid, (0.03, 0.0, 0.0))
        key_pose(bones["spine_01"], frames, (0.0, 0.0, 0.0))
        key_pose(bones["head"], 1, (0.0, 0.0, 0.0))
        key_pose(bones["head"], mid, (-0.02, 0.0, 0.0))
        key_pose(bones["head"], frames, (0.0, 0.0, 0.0))

    def walk(bones, frames):
        q1, q2, q3 = frames // 4, frames // 2, (3 * frames) // 4
        swing = 0.32
        for bone_l, bone_r, amp in (
            ("thigh_l", "thigh_r", swing),
            ("calf_l", "calf_r", swing * 0.35),
            ("upperarm_l", "upperarm_r", swing * 0.25),
        ):
            key_pose(bones[bone_l], 1, (amp, 0, 0))
            key_pose(bones[bone_r], 1, (-amp, 0, 0))
            key_pose(bones[bone_l], q1, (0, 0, 0))
            key_pose(bones[bone_r], q1, (0, 0, 0))
            key_pose(bones[bone_l], q2, (-amp, 0, 0))
            key_pose(bones[bone_r], q2, (amp, 0, 0))
            key_pose(bones[bone_l], q3, (0, 0, 0))
            key_pose(bones[bone_r], q3, (0, 0, 0))
            key_pose(bones[bone_l], frames, (amp, 0, 0))
            key_pose(bones[bone_r], frames, (-amp, 0, 0))
        key_pose(bones["spine_01"], 1, (0.04, 0, 0.03))
        key_pose(bones["spine_01"], q2, (0.04, 0, -0.03))
        key_pose(bones["spine_01"], frames, (0.04, 0, 0.03))

    def attack(bones, frames):
        wind, hit, rec = max(2, frames // 4), max(3, frames // 2), frames
        key_pose(bones["upperarm_r"], 1, (0.15, 0, 0.3))
        key_pose(bones["lowerarm_r"], 1, (-0.25, 0, 0))
        key_pose(bones["upperarm_r"], wind, (-0.75, 0.15, 0.65))
        key_pose(bones["lowerarm_r"], wind, (-0.15, 0, 0))
        key_pose(bones["spine_02"], wind, (0.0, 0, 0.2))
        key_pose(bones["upperarm_r"], hit, (0.7, -0.08, -0.4))
        key_pose(bones["lowerarm_r"], hit, (-0.5, 0, 0))
        key_pose(bones["spine_02"], hit, (0.08, 0, -0.15))
        key_pose(bones["upperarm_r"], rec, (0.0, 0, 0.0))
        key_pose(bones["lowerarm_r"], rec, (0.0, 0, 0.0))
        key_pose(bones["spine_02"], rec, (0.0, 0, 0.0))

    def hit(bones, frames):
        mid, end = max(2, frames // 2), frames
        key_pose(bones["spine_01"], 1, (0.0, 0.0, 0.0))
        key_pose(bones["spine_02"], 1, (0.0, 0.0, 0.0))
        key_pose(bones["spine_01"], mid, (-0.25, 0.0, 0.18))
        key_pose(bones["spine_02"], mid, (-0.15, 0.0, 0.1))
        key_pose(bones["head"], mid, (-0.2, 0.0, 0.12))
        key_pose(bones["spine_01"], end, (0.0, 0.0, 0.0))
        key_pose(bones["spine_02"], end, (0.0, 0.0, 0.0))
        key_pose(bones["head"], end, (0.0, 0.0, 0.0))

    def death(bones, frames):
        q1, q2, end = frames // 3, (2 * frames) // 3, frames
        key_pose(bones["spine_01"], 1, (0.0, 0.0, 0.0))
        key_pose(bones["spine_01"], q1, (-0.4, 0.0, 0.2))
        key_pose(bones["thigh_l"], q1, (0.35, 0.0, 0.1))
        key_pose(bones["thigh_r"], q1, (0.35, 0.0, -0.1))
        key_pose(bones["spine_01"], q2, (-1.1, 0.0, 0.35))
        key_pose(bones["spine_02"], q2, (-0.5, 0.0, 0.15))
        key_pose(bones["head"], q2, (-0.4, 0.0, 0.2))
        key_pose(bones["spine_01"], end, (-1.45, 0.0, 0.4))
        key_pose(bones["spine_02"], end, (-0.6, 0.0, 0.2))
        key_pose(bones["head"], end, (-0.55, 0.0, 0.25))
        key_pose(bones["upperarm_l"], end, (-0.4, 0.0, 0.5))
        key_pose(bones["upperarm_r"], end, (-0.35, 0.0, -0.45))

    new_action("AS_Idle", fps, idle)
    new_action("AS_Walk", fps, walk)
    new_action("AS_Attack", max(12, fps // 2), attack)
    new_action("AS_Hit", max(10, fps // 3), hit)
    new_action("AS_Death", max(18, fps // 2), death)
    bpy.ops.object.mode_set(mode="OBJECT")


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
        "primary": parse_rgb(args.primary),
        "secondary": parse_rgb(args.secondary),
        "accent": parse_rgb(args.accent),
        "ink": (43 / 255, 48 / 255, 57 / 255),
        "steel": (202 / 255, 222 / 255, 226 / 255),
        "skin": (202 / 255, 151 / 255, 110 / 255),
        "oak": (114 / 255, 76 / 255, 52 / 255),
    }
    mats = {name: make_material(bpy, name, rgb) for name, rgb in colors.items()}

    bpy.ops.object.armature_add(enter_editmode=True, location=(0, 0, 0))
    arm_obj = bpy.context.active_object
    arm_obj.name = "Humanoid_Rig_V1"
    arm = arm_obj.data
    arm.name = "Humanoid_Rig_V1"
    for bone in list(arm.edit_bones):
        arm.edit_bones.remove(bone)
    for name, head, tip, parent in BONES:
        add_bone(arm, name, head, tip, parent)
    bpy.ops.object.mode_set(mode="OBJECT")

    mesh_objs = build_aoe2_body(bpy, mats)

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
    print(f"EMPIRE_ASSET_FACTORY SKEL_FBX {out}")


if __name__ == "__main__":
    argv = sys.argv
    if "--" in argv:
        argv = argv[argv.index("--") + 1 :]
    else:
        argv = []
    main(argv)
