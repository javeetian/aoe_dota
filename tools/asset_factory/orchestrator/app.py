"""Local asset-factory orchestrator (filesystem task store + FastAPI).

Run:
  pip install fastapi uvicorn
  uvicorn tools.asset_factory.orchestrator.app:app --reload --app-dir .
Or from repo root:
  python -m uvicorn app:app --app-dir tools/asset_factory/orchestrator --port 8765
"""

from __future__ import annotations

import json
import shutil
import subprocess
import threading
import uuid
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

from fastapi import FastAPI, HTTPException
from pydantic import BaseModel, Field

ROOT = Path(__file__).resolve().parents[3]
FACTORY = ROOT / "tools" / "asset_factory"
BUILD = ROOT / ".build" / "asset_factory"
TASKS = BUILD / "_tasks"
TASKS.mkdir(parents=True, exist_ok=True)

STAGES = ("generate", "process", "rig", "import_ue", "assemble")
TERMINAL = {"SUCCEEDED", "FAILED", "REJECTED"}

app = FastAPI(title="Empire Asset Factory Orchestrator", version="1.0.0")
_lock = threading.Lock()


class CreateAssetRequest(BaseModel):
    asset_id: str = Field(..., examples=["france_swordsman", "france_knight"])
    stages: list[str] | None = None
    publish: bool = False


def utc_now() -> str:
    return datetime.now(timezone.utc).isoformat()


def task_path(task_id: str) -> Path:
    return TASKS / f"{task_id}.json"


def load_task(task_id: str) -> dict[str, Any]:
    path = task_path(task_id)
    if not path.is_file():
        raise HTTPException(404, f"task {task_id} not found")
    return json.loads(path.read_text(encoding="utf-8"))


def save_task(task: dict[str, Any]) -> None:
    path = task_path(task["id"])
    path.write_text(json.dumps(task, indent=2), encoding="utf-8")


def run_powershell(asset_id: str, switches: list[str], out_dir: Path) -> subprocess.CompletedProcess[str]:
    script = ROOT / "Scripts" / "AssetFactory.ps1"
    cmd = [
        "powershell",
        "-NoProfile",
        "-ExecutionPolicy",
        "Bypass",
        "-File",
        str(script),
        "-Asset",
        asset_id,
        "-OutDir",
        str(out_dir),
        *switches,
    ]
    return subprocess.run(cmd, cwd=str(ROOT), capture_output=True, text=True)


def stage_switches(stage: str, asset_id: str) -> list[str]:
    mapping = {
        "generate": ["-Generate"],
        "process": ["-Process"],
        "rig": ["-Rig"],
        "import_ue": ["-ImportUe"],
        "assemble": ["-Assemble"] if "knight" in asset_id else [],
    }
    return mapping.get(stage, [])


def execute_task(task_id: str) -> None:
    with _lock:
        task = load_task(task_id)
        if task["status"] not in ("PENDING", "RUNNING"):
            return
        task["status"] = "RUNNING"
        task["updated_at"] = utc_now()
        save_task(task)

    out_dir = Path(task["out_dir"])
    out_dir.mkdir(parents=True, exist_ok=True)
    start_index = 0
    if task.get("retry_from"):
        try:
            start_index = STAGES.index(task["retry_from"])
        except ValueError:
            start_index = 0

    stages = task.get("stages") or list(STAGES)
    # Only run assemble for mounted assets.
    if "knight" not in task["asset_id"]:
        stages = [s for s in stages if s != "assemble"]

    try:
        for stage in stages[start_index:]:
            switches = stage_switches(stage, task["asset_id"])
            if not switches:
                continue
            # Accumulate prior stages so PowerShell has mesh/rig context in same OutDir.
            accumulated: list[str] = []
            for prior in stages[: stages.index(stage) + 1]:
                accumulated.extend(stage_switches(prior, task["asset_id"]))
            # Prefer single-stage invocation with OutDir reuse; Generate/Process/Rig are additive.
            proc = run_powershell(task["asset_id"], switches, out_dir)
            entry = {
                "stage": stage,
                "ok": proc.returncode == 0,
                "returncode": proc.returncode,
                "stdout_tail": proc.stdout[-2000:],
                "stderr_tail": proc.stderr[-2000:],
                "at": utc_now(),
            }
            task = load_task(task_id)
            task.setdefault("log", []).append(entry)
            task["updated_at"] = utc_now()
            # Soft-fail generate (CUDA) — continue when later stages can use placeholder.
            if proc.returncode != 0 and stage != "generate":
                task["status"] = "FAILED"
                task["failed_stage"] = stage
                save_task(task)
                return
            if proc.returncode != 0 and stage == "generate":
                task["warnings"] = task.get("warnings", []) + ["generate failed; continuing with placeholder"]
            save_task(task)

        if task.get("publish"):
            publish_asset(task["asset_id"], out_dir)

        task = load_task(task_id)
        task["status"] = "SUCCEEDED"
        task["updated_at"] = utc_now()
        save_task(task)
    except Exception as exc:  # noqa: BLE001
        task = load_task(task_id)
        task["status"] = "FAILED"
        task["error"] = str(exc)
        task["updated_at"] = utc_now()
        save_task(task)


def publish_asset(asset_id: str, out_dir: Path) -> Path:
    publish_root = BUILD / "_published" / asset_id
    publish_root.mkdir(parents=True, exist_ok=True)
    stamp = out_dir.name
    dest = publish_root / stamp
    if dest.exists():
        shutil.rmtree(dest)
    shutil.copytree(out_dir, dest)
    latest = publish_root / "LATEST.txt"
    latest.write_text(str(dest), encoding="utf-8")
    manifest = {
        "asset_id": asset_id,
        "published_at": utc_now(),
        "source": str(out_dir),
        "dest": str(dest),
        "note": "UE Content already imported by -ImportUe; this copies factory reports/artifacts.",
    }
    (dest / "publish_manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    return dest


@app.get("/health")
def health() -> dict[str, str]:
    return {"status": "ok", "root": str(ROOT)}


@app.post("/api/assets")
def create_asset(req: CreateAssetRequest) -> dict[str, Any]:
    config = FACTORY / "configs" / f"{req.asset_id}.yaml"
    if not config.is_file():
        raise HTTPException(400, f"unknown asset config: {req.asset_id}")
    task_id = uuid.uuid4().hex[:12]
    stamp = datetime.now().strftime("%Y%m%dT%H%M%S")
    out_dir = BUILD / req.asset_id / stamp
    stages = req.stages or list(STAGES)
    task = {
        "id": task_id,
        "asset_id": req.asset_id,
        "status": "PENDING",
        "stages": stages,
        "out_dir": str(out_dir),
        "publish": req.publish,
        "created_at": utc_now(),
        "updated_at": utc_now(),
        "log": [],
    }
    save_task(task)
    threading.Thread(target=execute_task, args=(task_id,), daemon=True).start()
    return {"task_id": task_id, "status": "PENDING", "out_dir": str(out_dir)}


@app.get("/api/tasks/{task_id}")
def get_task(task_id: str) -> dict[str, Any]:
    return load_task(task_id)


@app.post("/api/tasks/{task_id}/retry")
def retry_task(task_id: str) -> dict[str, Any]:
    task = load_task(task_id)
    if task["status"] not in ("FAILED", "REJECTED"):
        raise HTTPException(400, "only FAILED/REJECTED tasks can be retried")
    task["status"] = "PENDING"
    task["retry_from"] = task.get("failed_stage") or "generate"
    task["updated_at"] = utc_now()
    save_task(task)
    threading.Thread(target=execute_task, args=(task_id,), daemon=True).start()
    return {"task_id": task_id, "status": "PENDING", "retry_from": task["retry_from"]}


@app.get("/api/assets/{asset_id}/versions")
def list_versions(asset_id: str) -> dict[str, Any]:
    base = BUILD / asset_id
    if not base.is_dir():
        return {"asset_id": asset_id, "versions": []}
    versions = sorted([p.name for p in base.iterdir() if p.is_dir()], reverse=True)
    return {"asset_id": asset_id, "versions": versions}


@app.get("/api/assets/{asset_id}/reports")
def list_reports(asset_id: str, version: str | None = None) -> dict[str, Any]:
    base = BUILD / asset_id
    if version:
        folder = base / version
    else:
        versions = sorted([p for p in base.iterdir() if p.is_dir()], key=lambda p: p.name, reverse=True)
        folder = versions[0] if versions else None
    if folder is None or not folder.is_dir():
        raise HTTPException(404, "no versions")
    reports = {}
    for name in (
        "pipeline_report.json",
        "generate_report.json",
        "score_report.json",
        "process_report.json",
        "mounted_rig_report.json",
        "mounted_assemble_report.json",
        "report.json",
    ):
        path = folder / name
        if path.is_file():
            reports[name] = json.loads(path.read_text(encoding="utf-8"))
    return {"asset_id": asset_id, "version": folder.name, "reports": reports}


@app.post("/api/assets/{asset_id}/publish")
def publish(asset_id: str, version: str | None = None) -> dict[str, Any]:
    base = BUILD / asset_id
    if version:
        folder = base / version
    else:
        versions = sorted([p for p in base.iterdir() if p.is_dir()], key=lambda p: p.name, reverse=True)
        folder = versions[0] if versions else None
    if folder is None or not folder.is_dir():
        raise HTTPException(404, "no version to publish")
    dest = publish_asset(asset_id, folder)
    return {"ok": True, "published": str(dest)}
