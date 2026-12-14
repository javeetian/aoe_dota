#!/usr/bin/env python3
"""Shared helpers for asset factory Python stages."""

from __future__ import annotations

import json
import re
from datetime import datetime, timezone
from pathlib import Path
from typing import Any


ROOT = Path(__file__).resolve().parents[1]


def load_yaml_simple(path: Path) -> dict[str, Any]:
    text = path.read_text(encoding="utf-8")
    lines = []
    for raw in text.splitlines():
        if "#" in raw:
            raw = raw.split("#", 1)[0]
        if raw.strip():
            lines.append(raw)

    def parse_value(token: str) -> Any:
        token = token.strip()
        if token in ("true", "True"):
            return True
        if token in ("false", "False"):
            return False
        if re.fullmatch(r"-?\d+", token):
            return int(token)
        if re.fullmatch(r"-?\d+\.\d+", token):
            return float(token)
        if token.startswith("[") and token.endswith("]"):
            inner = token[1:-1].strip()
            if not inner:
                return []
            return [parse_value(part) for part in inner.split(",")]
        if (token.startswith('"') and token.endswith('"')) or (
            token.startswith("'") and token.endswith("'")
        ):
            return token[1:-1]
        return token

    root: dict[str, Any] = {}
    stack: list[tuple[int, Any]] = [(-1, root)]

    for index, line in enumerate(lines):
        indent = len(line) - len(line.lstrip(" "))
        stripped = line.strip()
        while len(stack) > 1 and indent <= stack[-1][0]:
            stack.pop()
        parent = stack[-1][1]

        if stripped.startswith("- "):
            item_body = stripped[2:]
            if not isinstance(parent, list):
                raise ValueError(f"list item without list parent in {path}: {line}")
            if ":" in item_body:
                key, raw = item_body.split(":", 1)
                item: dict[str, Any] = {}
                parent.append(item)
                if raw.strip():
                    item[key.strip()] = parse_value(raw)
                    stack.append((indent, item))
                else:
                    nested: dict[str, Any] = {}
                    item[key.strip()] = nested
                    stack.append((indent, nested))
            else:
                parent.append(parse_value(item_body))
            continue

        key, raw = stripped.split(":", 1)
        key = key.strip()
        if not isinstance(parent, dict):
            raise ValueError(f"mapping entry without dict parent in {path}: {line}")
        if raw.strip() == "":
            nxt = lines[index + 1] if index + 1 < len(lines) else ""
            nxt_indent = len(nxt) - len(nxt.lstrip(" ")) if nxt else -1
            if nxt and nxt_indent > indent and nxt.strip().startswith("- "):
                parent[key] = []
            else:
                parent[key] = {}
            stack.append((indent, parent[key]))
        else:
            parent[key] = parse_value(raw)
    return root


def utc_now() -> str:
    return datetime.now(timezone.utc).isoformat()


def write_json(path: Path, data: Any) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, indent=2), encoding="utf-8")


def resolve_style_reference(config: dict[str, Any], factory_root: Path = ROOT) -> Path | None:
    asset = config.get("asset", {})
    ref = asset.get("style_reference") or ""
    if not ref or ref.endswith("_inspired"):
        return None
    path = Path(ref)
    if not path.is_absolute():
        path = factory_root / path
    return path if path.is_file() else None
