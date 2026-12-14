# Mounted cavalry: export Rider + Horse FBX pair with socket_saddle pose.
# Rider uses a seated Humanoid_Rig_V1; horse uses Horse_Rig_V1.
# Usage:
#   blender --background --python rig_mounted.py -- \
#     --out-dir <stamp>/mesh --asset-id france_knight \
#     --primary 43,107,178 --secondary 248,198,88 --accent 202,222,226
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path


def parse_rgb(text: str):
    parts = [int(p.strip()) for p in text.split(",")]
    return tuple(max(0, min(255, v)) / 255.0 for v in parts)


def parse_args(argv):
    parser = argparse.ArgumentParser()
    parser.add_argument("--out-dir", required=True, type=Path)
    parser.add_argument("--asset-id", required=True)
    parser.add_argument("--primary", default="43,107,178")
    parser.add_argument("--secondary", default="248,198,88")
    parser.add_argument("--accent", default="202,222,226")
    parser.add_argument("--fps", type=int, default=30)
    return parser.parse_args(argv)


def main(argv):
    # Import sibling scripts that live next to this file.
    here = Path(__file__).resolve().parent
    sys.path.insert(0, str(here))
    import rig_horse as horse_mod
    import rig_humanoid as human_mod

    args = parse_args(argv)
    out_dir = args.out_dir.resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    horse_fbx = out_dir / f"SK_{args.asset_id}_horse.fbx"
    horse_blend = out_dir / f"{args.asset_id}_horse.blend"
    horse_mod.main(
        [
            "--out",
            str(horse_fbx),
            "--blend",
            str(horse_blend),
            "--asset-id",
            f"{args.asset_id}_horse",
            "--primary",
            "90,72,54",
            "--secondary",
            args.secondary,
            "--accent",
            args.primary,
            "--fps",
            str(args.fps),
        ]
    )

    # Fresh scene for rider (horse_mod.main wiped and rebuilt once).
    import bpy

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
    mats = {name: human_mod.make_material(bpy, name, rgb) for name, rgb in colors.items()}

    bpy.ops.object.armature_add(enter_editmode=True, location=(0, 0, 0))
    arm_obj = bpy.context.active_object
    arm_obj.name = "Humanoid_Rig_V1"
    arm = arm_obj.data
    arm.name = "Humanoid_Rig_V1"
    for bone in list(arm.edit_bones):
        arm.edit_bones.remove(bone)
    for name, head, tip, parent in human_mod.BONES:
        human_mod.add_bone(arm, name, head, tip, parent)
    bpy.ops.object.mode_set(mode="OBJECT")

    mesh_objs = human_mod.build_aoe2_body(bpy, mats)
    bpy.ops.object.select_all(action="DESELECT")
    for obj in mesh_objs:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = mesh_objs[0]
    bpy.ops.object.join()
    body = bpy.context.active_object
    body.name = f"{args.asset_id}_rider"

    mod = body.modifiers.new(name="Armature", type="ARMATURE")
    mod.object = arm_obj
    body.parent = arm_obj
    body.parent_type = "OBJECT"

    # Seated / mounted rest pose baked into Idle/Walk/Attack.
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="POSE")
    for pb in arm_obj.pose.bones:
        pb.rotation_mode = "XYZ"

    def key_pose(bone, frame, euler):
        bone.rotation_euler = euler
        bone.keyframe_insert(data_path="rotation_euler", frame=frame)

    def new_action(name, frames, builder):
        action = bpy.data.actions.new(name=name)
        arm_obj.animation_data_create()
        arm_obj.animation_data.action = action
        for pb in arm_obj.pose.bones:
            pb.rotation_euler = (0, 0, 0)
            pb.keyframe_insert(data_path="rotation_euler", frame=1)
        # Mounted base: thighs folded, spine upright, arms ready.
        seat = arm_obj.pose.bones
        key_pose(seat["thigh_l"], 1, (1.05, 0.0, 0.15))
        key_pose(seat["thigh_r"], 1, (1.05, 0.0, -0.15))
        key_pose(seat["calf_l"], 1, (-0.85, 0.0, 0.0))
        key_pose(seat["calf_r"], 1, (-0.85, 0.0, 0.0))
        key_pose(seat["spine_01"], 1, (0.08, 0.0, 0.0))
        builder(seat, frames)
        track = arm_obj.animation_data.nla_tracks.new()
        track.name = name
        track.strips.new(name, 1, action)
        arm_obj.animation_data.action = None

    def idle(bones, frames):
        mid = frames // 2
        key_pose(bones["spine_01"], 1, (0.08, 0.0, 0.0))
        key_pose(bones["spine_01"], mid, (0.11, 0.0, 0.0))
        key_pose(bones["spine_01"], frames, (0.08, 0.0, 0.0))
        key_pose(bones["upperarm_r"], 1, (0.2, 0.0, 0.25))
        key_pose(bones["upperarm_l"], 1, (0.15, 0.0, -0.2))

    def walk(bones, frames):
        mid = frames // 2
        key_pose(bones["spine_01"], 1, (0.10, 0.0, 0.04))
        key_pose(bones["spine_01"], mid, (0.10, 0.0, -0.04))
        key_pose(bones["spine_01"], frames, (0.10, 0.0, 0.04))
        key_pose(bones["upperarm_r"], 1, (0.25, 0.0, 0.3))
        key_pose(bones["upperarm_r"], mid, (0.18, 0.0, 0.22))
        key_pose(bones["upperarm_r"], frames, (0.25, 0.0, 0.3))

    def attack(bones, frames):
        wind, hit, rec = max(2, frames // 4), max(3, frames // 2), frames
        key_pose(bones["upperarm_r"], 1, (0.2, 0, 0.3))
        key_pose(bones["upperarm_r"], wind, (-0.85, 0.2, 0.7))
        key_pose(bones["lowerarm_r"], wind, (-0.2, 0, 0))
        key_pose(bones["upperarm_r"], hit, (0.75, -0.1, -0.35))
        key_pose(bones["lowerarm_r"], hit, (-0.45, 0, 0))
        key_pose(bones["spine_02"], hit, (0.1, 0, -0.12))
        key_pose(bones["upperarm_r"], rec, (0.2, 0, 0.3))
        key_pose(bones["lowerarm_r"], rec, (0.0, 0, 0.0))
        key_pose(bones["spine_02"], rec, (0.0, 0, 0.0))

    fps = args.fps
    new_action("AS_Idle", fps, idle)
    new_action("AS_Walk", fps, walk)
    new_action("AS_Attack", max(12, fps // 2), attack)
    bpy.ops.object.mode_set(mode="OBJECT")

    # Place rider at saddle height for authoring clarity (UE attaches via socket).
    arm_obj.location = (0.18, 0.0, 0.95)

    rider_fbx = out_dir / f"SK_{args.asset_id}_rider.fbx"
    rider_blend = out_dir / f"{args.asset_id}_rider.blend"
    bpy.ops.wm.save_as_mainfile(filepath=str(rider_blend))
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.export_scene.fbx(
        filepath=str(rider_fbx),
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

    report = {
        "ok": True,
        "stage": "rig_mounted",
        "asset_id": args.asset_id,
        "socket": "socket_saddle",
        "files": {
            "horse_fbx": str(horse_fbx),
            "rider_fbx": str(rider_fbx),
            "horse_blend": str(horse_blend),
            "rider_blend": str(rider_blend),
        },
        "animations": {
            "horse": ["AS_Idle", "AS_Walk", "AS_Gallop"],
            "rider": ["AS_Idle", "AS_Walk", "AS_Attack"],
        },
    }
    report_path = out_dir / "mounted_rig_report.json"
    report_path.write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(json.dumps(report))
    print(f"EMPIRE_ASSET_FACTORY MOUNTED_OK {out_dir}")


if __name__ == "__main__":
    argv = sys.argv
    argv = argv[argv.index("--") + 1 :] if "--" in argv else []
    main(argv)
