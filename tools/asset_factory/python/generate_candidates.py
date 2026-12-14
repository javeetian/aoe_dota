#!/usr/bin/env python3
"""Phase 2: generate AI mesh candidates with TripoSR (NVIDIA CUDA required)."""

from __future__ import annotations

import argparse
import json
import shutil
import sys
import time
from pathlib import Path

from factory_common import ROOT, load_yaml_simple, resolve_style_reference, utc_now, write_json


def _fail(out_dir: Path, reason: str, extra: dict | None = None) -> None:
    report = {
        "ok": False,
        "stage": "ai_generate",
        "generated_at": utc_now(),
        "error": reason,
    }
    if extra:
        report.update(extra)
    cand = out_dir / "candidates"
    cand.mkdir(parents=True, exist_ok=True)
    write_json(cand / "generate_report.json", report)
    write_json(out_dir / "generate_report.json", report)
    print(json.dumps(report))
    raise SystemExit(reason)


def require_cuda(out_dir: Path) -> dict:
    try:
        import torch
    except ImportError:
        _fail(
            out_dir,
            "torch is not installed. Install CUDA PyTorch first:\n"
            "  pip install torch torchvision --extra-index-url https://download.pytorch.org/whl/cu121\n"
            "  pip install -r tools/asset_factory/python/requirements-generate.txt\n"
            "  # TripoSR: clone into tools/asset_factory/third_party/TripoSR",
        )
    if not torch.cuda.is_available():
        _fail(
            out_dir,
            "NVIDIA CUDA is required for Phase 2 -Generate, but torch.cuda.is_available() is False. "
            f"Installed torch={torch.__version__} (cuda={torch.version.cuda}). "
            "Use Python 3.11/3.12 with a CUDA wheel, e.g. cu121.",
            {"torch": torch.__version__, "cuda": torch.version.cuda},
        )
    props = torch.cuda.get_device_properties(0)
    return {
        "torch": torch.__version__,
        "device": torch.cuda.get_device_name(0),
        "vram_gb": round(props.total_memory / (1024**3), 2),
        "cuda": torch.version.cuda,
    }


def load_triposr(device: str, out_dir: Path):
    # Prefer local CPU marching-cubes shim when native torchmcubes is unavailable.
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    vendor = ROOT / "third_party" / "TripoSR"
    if vendor.is_dir():
        sys.path.insert(0, str(vendor))
    try:
        from tsr.system import TSR
    except ImportError as exc:
        _fail(
            out_dir,
            "TripoSR is not installed or import failed. After torch+CUDA, clone TripoSR:\n"
            "  git clone https://github.com/VAST-AI-Research/TripoSR.git "
            "tools/asset_factory/third_party/TripoSR\n"
            "  pip install omegaconf einops transformers trimesh rembg huggingface-hub imageio\n"
            f"Import error: {exc}",
        )
    model = TSR.from_pretrained(
        "stabilityai/TripoSR",
        config_name="config.yaml",
        weight_name="model.ckpt",
    )
    model.renderer.set_chunk_size(8192)
    model.to(device)
    return model


def prepare_image(path: Path, seed_index: int):
    from PIL import Image, ImageEnhance, ImageOps
    import numpy as np

    image = Image.open(path).convert("RGBA")
    # Simple background fill so TripoSR gets an opaque subject plate.
    bg = Image.new("RGBA", image.size, (32, 36, 42, 255))
    image = Image.alpha_composite(bg, image).convert("RGB")
    image = ImageOps.contain(image, (512, 512))
    canvas = Image.new("RGB", (512, 512), (32, 36, 42))
    canvas.paste(image, ((512 - image.size[0]) // 2, (512 - image.size[1]) // 2))
    # Mild per-candidate variation for diversity without a second network.
    enhancer = ImageEnhance.Contrast(canvas)
    canvas = enhancer.enhance(1.0 + 0.08 * seed_index)
    enhancer = ImageEnhance.Color(canvas)
    canvas = enhancer.enhance(1.0 + 0.05 * ((seed_index % 3) - 1))
    return canvas


def run_triposr(model, image, out_obj: Path, device: str) -> dict:
    import torch
    import numpy as np

    started = time.perf_counter()
    mem0 = torch.cuda.memory_allocated() if device.startswith("cuda") else 0
    with torch.no_grad():
        scene_codes = model([image], device=device)
        meshes = model.extract_mesh(scene_codes, True, resolution=256)
    mesh = meshes[0]
    out_obj.parent.mkdir(parents=True, exist_ok=True)
    mesh.export(str(out_obj))
    elapsed = time.perf_counter() - started
    mem1 = torch.cuda.memory_allocated() if device.startswith("cuda") else 0
    faces = int(getattr(mesh, "faces", np.empty((0, 3))).shape[0])
    verts = int(getattr(mesh, "vertices", np.empty((0, 3))).shape[0])
    return {
        "seconds": round(elapsed, 3),
        "vram_delta_mb": round((mem1 - mem0) / (1024 * 1024), 2),
        "vertices": verts,
        "triangles": faces,
        "generator": "triposr",
        "license_note": "TripoSR / Stability AI weights — verify commercial use before shipping.",
    }


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--config", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--candidates", type=int, default=0)
    parser.add_argument("--reference", type=Path, default=None)
    args = parser.parse_args()

    config = load_yaml_simple(args.config.resolve())
    asset = config["asset"]
    asset_id = asset["id"]
    wanted = args.candidates or int(config.get("generation", {}).get("candidates", 2))
    wanted = max(2, wanted)

    out_dir = args.out.resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    cuda_info = require_cuda(out_dir)
    import torch

    device = "cuda:0"
    ref = args.reference or resolve_style_reference(config)
    if ref is None:
        _fail(
            out_dir,
            "Phase 2 needs a style reference image (asset.style_reference path). "
            f"Missing for {asset_id}.",
        )

    cand_root = out_dir / "candidates"
    cand_root.mkdir(parents=True, exist_ok=True)
    shutil.copy2(ref, cand_root / "reference.png")

    print(json.dumps({"stage": "generate", "cuda": cuda_info, "reference": str(ref)}))
    model = load_triposr(device, out_dir)

    rows = []
    for index in range(wanted):
        folder = cand_root / f"c{index:02d}"
        folder.mkdir(parents=True, exist_ok=True)
        image = prepare_image(ref, index)
        image.save(folder / "input.png")
        obj_path = folder / f"{asset_id}.obj"
        try:
            metrics = run_triposr(model, image, obj_path, device)
            ok = obj_path.is_file() and metrics["triangles"] > 0
            rows.append(
                {
                    "id": f"c{index:02d}",
                    "ok": ok,
                    "obj": str(obj_path),
                    "metrics": metrics,
                }
            )
            print(json.dumps({"candidate": f"c{index:02d}", "ok": ok, **metrics}))
        except Exception as exc:  # noqa: BLE001 — surface per-candidate failure in report
            rows.append(
                {
                    "id": f"c{index:02d}",
                    "ok": False,
                    "obj": str(obj_path),
                    "error": str(exc),
                }
            )
            print(json.dumps({"candidate": f"c{index:02d}", "ok": False, "error": str(exc)}))

    ok_count = sum(1 for row in rows if row.get("ok"))
    report = {
        "ok": ok_count >= 2,
        "stage": "ai_generate",
        "generated_at": utc_now(),
        "asset": asset,
        "cuda": cuda_info,
        "reference": str(ref),
        "candidates": rows,
        "qa": {
            "min_candidates": 2,
            "ok_count": ok_count,
        },
    }
    write_json(cand_root / "generate_report.json", report)
    write_json(out_dir / "generate_report.json", report)
    print(json.dumps({"ok": report["ok"], "ok_count": ok_count, "dir": str(cand_root)}))
    if not report["ok"]:
        raise SystemExit(2)


if __name__ == "__main__":
    # Allow `python path/to/generate_candidates.py` without installing package.
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    main()
