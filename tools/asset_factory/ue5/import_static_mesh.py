# UE Editor Python (PythonScriptPlugin). Imports a placeholder static mesh.
# Invoked with -ExecutePythonScript=... and optional -AssetFactoryObj= -AssetFactoryDest=
import json
import os
from pathlib import Path

import unreal


def _arg(name: str, default: str = "") -> str:
    # Unreal passes custom switches on the command line.
    prefix = f"-{name}="
    for arg in unreal.SystemLibrary.get_command_line().split():
        if arg.startswith(prefix):
            return arg[len(prefix) :].strip('"')
    return default


def main() -> None:
    obj = Path(_arg("AssetFactoryObj"))
    dest = _arg("AssetFactoryDest", "/Game/Units/France/Swordsman")
    report_arg = _arg("AssetFactoryReport")
    if report_arg:
        report_file = Path(report_arg)
    elif obj != Path():
        report_file = obj.parent.parent / "ue_import_report.json"
    else:
        report_file = Path("ue_import_report.json")

    result = {
        "ok": False,
        "stage": "ue_import_static_mesh",
        "obj": str(obj),
        "destination": dest,
    }

    if not obj.is_file():
        result["error"] = f"OBJ not found: {obj}"
        report_file.parent.mkdir(parents=True, exist_ok=True)
        report_file.write_text(json.dumps(result, indent=2), encoding="utf-8")
        unreal.log_error(result["error"])
        return

    task = unreal.AssetImportTask()
    task.filename = str(obj)
    task.destination_path = dest
    task.destination_name = obj.stem
    task.replace_existing = True
    task.automated = True
    task.save = True

    options = unreal.FbxImportUI()
    options.import_mesh = True
    options.import_as_skeletal = False
    options.import_animations = False
    options.import_materials = True
    options.import_textures = False
    options.static_mesh_import_data.combine_meshes = True
    options.static_mesh_import_data.auto_generate_collision = False
    # Source units are centimeters; keep 1:1 with graybox board scale.
    options.static_mesh_import_data.convert_scene_unit = True
    task.options = options
    # OBJ import uses Interchange / obj factory on UE5.8; AssetImportTask still accepts the file.

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    imported = [str(path) for path in list(task.imported_object_paths)]
    result["imported"] = imported
    result["ok"] = len(imported) > 0
    if not result["ok"]:
        result["error"] = "Import produced no assets. Check the OBJ path and editor log."

    report_file.parent.mkdir(parents=True, exist_ok=True)
    report_file.write_text(json.dumps(result, indent=2), encoding="utf-8")
    if result["ok"]:
        unreal.log(f"EMPIRE_ASSET_FACTORY imported {imported}")
    else:
        unreal.log_error(result["error"])


if __name__ == "__main__":
    main()
