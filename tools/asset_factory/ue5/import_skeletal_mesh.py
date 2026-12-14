# UE Editor Python: import skinned FBX as Skeletal Mesh + animations.
import json
from pathlib import Path

import unreal


def _command_line() -> str:
    if hasattr(unreal, "get_interpreter_command_line"):
        return unreal.get_interpreter_command_line()
    return unreal.SystemLibrary.get_command_line()


def _arg(name: str, default: str = "") -> str:
    prefix = f"-{name}="
    for token in _command_line().replace('"', " ").split():
        if token.startswith(prefix):
            return token[len(prefix) :]
    return default


def _load_job() -> dict:
    job_path = _arg("AssetFactoryJob")
    if job_path:
        return json.loads(Path(job_path).read_text(encoding="utf-8-sig"))
    return {
        "mesh": _arg("AssetFactoryMesh"),
        "destination": _arg("AssetFactoryDest", "/Game/Units/France/Swordsman"),
        "report": _arg("AssetFactoryReport"),
        "asset_name": _arg("AssetFactoryName", "SK_unit"),
    }


def main() -> None:
    job = _load_job()
    mesh = Path(job.get("mesh", ""))
    dest = job.get("destination") or "/Game/Units/France/Swordsman"
    asset_name = job.get("asset_name") or f"SK_{mesh.stem}"
    report_file = Path(job["report"]) if job.get("report") else mesh.parent.parent / "ue_skel_import_report.json"
    anim_dest = f"{dest}/Anim"

    result = {
        "ok": False,
        "stage": "ue_import_skeletal_mesh",
        "mesh": str(mesh),
        "destination": dest,
        "asset_name": asset_name,
    }

    if not mesh.is_file():
        result["error"] = f"Mesh not found: {mesh}"
        report_file.parent.mkdir(parents=True, exist_ok=True)
        report_file.write_text(json.dumps(result, indent=2), encoding="utf-8")
        unreal.log_error(result["error"])
        return

    # Mounted pair: keep horse/rider clips in separate folders so names do not collide.
    lower_name = asset_name.lower()
    if "horse" in lower_name:
        anim_dest = f"{dest}/Anim/Horse"
    elif "rider" in lower_name:
        anim_dest = f"{dest}/Anim/Rider"

    unreal.EditorAssetLibrary.make_directory(dest)
    unreal.EditorAssetLibrary.make_directory(anim_dest)

    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(mesh))
    task.set_editor_property("destination_path", dest)
    task.set_editor_property("destination_name", asset_name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)

    options = unreal.FbxImportUI()
    options.set_editor_property("import_mesh", True)
    options.set_editor_property("import_as_skeletal", True)
    options.set_editor_property("import_animations", True)
    options.set_editor_property("import_materials", True)
    options.set_editor_property("import_textures", False)
    options.set_editor_property("create_physics_asset", True)
    options.set_editor_property("skeleton", None)
    options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH)
    options.set_editor_property("original_import_type", unreal.FBXImportType.FBXIT_SKELETAL_MESH)

    skel_data = options.get_editor_property("skeletal_mesh_import_data")
    skel_data.set_editor_property("import_meshes_in_bone_hierarchy", True)
    skel_data.set_editor_property("use_t0_as_ref_pose", True)
    skel_data.set_editor_property("convert_scene_unit", True)
    skel_data.set_editor_property("force_front_x_axis", True)

    anim_data = options.get_editor_property("anim_sequence_import_data")
    anim_data.set_editor_property("animation_length", unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
    anim_data.set_editor_property("import_meshes_in_bone_hierarchy", False)

    task.set_editor_property("options", options)

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    imported = [str(path) for path in list(task.get_editor_property("imported_object_paths"))]
    result["imported"] = imported

    def canonical_anim_name(path: str) -> str:
        lower = path.lower()
        if "gallop" in lower:
            return "AS_Gallop"
        if "attack" in lower:
            return "AS_Attack"
        if "death" in lower:
            return "AS_Death"
        if "hit" in lower:
            return "AS_Hit"
        if "walk" in lower:
            return "AS_Walk"
        if "idle" in lower:
            return "AS_Idle"
        return path.rsplit("/", 1)[-1].split(".", 1)[0]

    moved = []
    for path in list(imported):
        asset = unreal.EditorAssetLibrary.load_asset(path)
        if not isinstance(asset, unreal.AnimSequence):
            continue
        name = canonical_anim_name(path)
        target = f"{anim_dest}/{name}.{name}"
        source_object = path
        if path != target:
            if unreal.EditorAssetLibrary.does_asset_exist(target):
                unreal.EditorAssetLibrary.delete_asset(target)
            # rename_asset wants package path without duplicate object name sometimes;
            # use rename with destination folder + new name.
            new_path = f"{anim_dest}/{name}"
            if unreal.EditorAssetLibrary.rename_asset(source_object, new_path):
                moved.append(f"{new_path}.{name}")
            else:
                moved.append(path)
        else:
            moved.append(path)
    result["animations"] = moved

    expected = f"{dest}/{asset_name}.{asset_name}"
    skel_found = unreal.EditorAssetLibrary.does_asset_exist(expected)
    if not skel_found:
        for path in imported:
            asset = unreal.EditorAssetLibrary.load_asset(path)
            if isinstance(asset, unreal.SkeletalMesh):
                skel_found = True
                expected = path
                break
    result["ok"] = skel_found
    if result["ok"]:
        result["skeletal_mesh"] = expected
        result["imported"] = list(dict.fromkeys(imported + [expected] + moved))
    else:
        result["error"] = "Import produced no skeletal mesh. Check FBX and editor log."

    report_file.parent.mkdir(parents=True, exist_ok=True)
    report_file.write_text(json.dumps(result, indent=2), encoding="utf-8")
    if result["ok"]:
        unreal.log(f"EMPIRE_ASSET_FACTORY SKEL imported {result['imported']}")
    else:
        unreal.log_error(result.get("error", "skeletal import failed"))


if __name__ == "__main__":
    main()
