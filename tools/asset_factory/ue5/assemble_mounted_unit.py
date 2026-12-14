# UE Editor Python: write mounted unit assembly manifest after dual FBX import.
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
        "destination": _arg("AssetFactoryDest", "/Game/Units/France/Knight"),
        "report": _arg("AssetFactoryReport"),
        "rider_asset": _arg("AssetFactoryRider", "SK_france_knight_rider"),
        "horse_asset": _arg("AssetFactoryHorse", "SK_france_knight_horse"),
        "socket": _arg("AssetFactorySocket", "socket_saddle"),
    }


def main() -> None:
    job = _load_job()
    dest = job.get("destination") or "/Game/Units/France/Knight"
    rider = job.get("rider_asset") or "SK_france_knight_rider"
    horse = job.get("horse_asset") or "SK_france_knight_horse"
    socket = job.get("socket") or "socket_saddle"
    report_file = Path(job["report"]) if job.get("report") else Path("mounted_assemble_report.json")

    result = {
        "ok": True,
        "stage": "assemble_mounted_unit",
        "destination": dest,
        "hierarchy": {
            "root": horse,
            "rider_attached_to": socket,
            "rider": rider,
        },
        "socket": socket,
        "animations": {
            "horse": ["AS_Idle", "AS_Walk", "AS_Gallop"],
            "rider": ["AS_Idle", "AS_Walk", "AS_Attack"],
        },
        "paths": {
            "horse": f"{dest}/{horse}",
            "rider": f"{dest}/{rider}",
            "anim": f"{dest}/Anim",
        },
    }

    horse_path = f"{dest}/{horse}.{horse}"
    rider_path = f"{dest}/{rider}.{rider}"
    result["horse_exists"] = unreal.EditorAssetLibrary.does_asset_exist(horse_path)
    result["rider_exists"] = unreal.EditorAssetLibrary.does_asset_exist(rider_path)
    result["ok"] = bool(result["horse_exists"] and result["rider_exists"])
    if not result["ok"]:
        result["error"] = "Horse and/or rider skeletal mesh missing after import."

    report_file.parent.mkdir(parents=True, exist_ok=True)
    report_file.write_text(json.dumps(result, indent=2), encoding="utf-8")
    if result["ok"]:
        unreal.log(f"EMPIRE_ASSET_FACTORY MOUNTED_ASSEMBLE {report_file}")
    else:
        unreal.log_error(result.get("error", "assemble failed"))


if __name__ == "__main__":
    main()
