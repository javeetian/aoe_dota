# UE Editor Python (PythonScriptPlugin). Imports a placeholder static mesh (FBX preferred).
# Prefer -AssetFactoryJob=<json> with {mesh, destination, report}.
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
        "mesh": _arg("AssetFactoryMesh") or _arg("AssetFactoryObj"),
        "destination": _arg("AssetFactoryDest", "/Game/Units/France/Swordsman"),
        "report": _arg("AssetFactoryReport"),
    }


def main() -> None:
    job = _load_job()
    mesh = Path(job.get("mesh", ""))
    dest = job.get("destination") or "/Game/Units/France/Swordsman"
    report_arg = job.get("report") or ""
    report_file = Path(report_arg) if report_arg else mesh.parent.parent / "ue_import_report.json"

    result = {
        "ok": False,
        "stage": "ue_import_static_mesh",
        "mesh": str(mesh),
        "destination": dest,
    }

    if not mesh.is_file():
        result["error"] = f"Mesh not found: {mesh}"
        report_file.parent.mkdir(parents=True, exist_ok=True)
        report_file.write_text(json.dumps(result, indent=2), encoding="utf-8")
        unreal.log_error(result["error"])
        return

    unreal.EditorAssetLibrary.make_directory(dest)

    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(mesh))
    task.set_editor_property("destination_path", dest)
    task.set_editor_property("destination_name", mesh.stem)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)

    if mesh.suffix.lower() == ".fbx":
        options = unreal.FbxImportUI()
        options.set_editor_property("import_mesh", True)
        options.set_editor_property("import_as_skeletal", False)
        options.set_editor_property("import_animations", False)
        options.set_editor_property("import_materials", True)
        options.set_editor_property("import_textures", False)
        static_data = options.get_editor_property("static_mesh_import_data")
        static_data.set_editor_property("combine_meshes", True)
        static_data.set_editor_property("auto_generate_collision", False)
        static_data.set_editor_property("convert_scene_unit", True)
        task.set_editor_property("options", options)

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    imported = [str(path) for path in list(task.get_editor_property("imported_object_paths"))]
    result["imported"] = imported
    result["ok"] = len(imported) > 0
    if not result["ok"]:
        result["error"] = "Import produced no assets. Check the mesh path and editor log."

    report_file.parent.mkdir(parents=True, exist_ok=True)
    report_file.write_text(json.dumps(result, indent=2), encoding="utf-8")
    if result["ok"]:
        unreal.log(f"EMPIRE_ASSET_FACTORY imported {imported}")
    else:
        unreal.log_error(result["error"])


if __name__ == "__main__":
    main()
