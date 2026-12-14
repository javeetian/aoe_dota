#!/usr/bin/env python3
"""Minimal Python client for Empire Dota's local Agent API."""

from __future__ import annotations

import argparse
import json
import sys
import urllib.error
import urllib.request
from typing import Any


class EmpireAgent:
    def __init__(self, base: str = "http://127.0.0.1:8787", token: str | None = None) -> None:
        self.base = base.rstrip("/")
        self.token = token

    def _request(self, method: str, path: str, body: dict[str, Any] | None = None) -> dict[str, Any]:
        data = None if body is None else json.dumps(body).encode("utf-8")
        headers = {"Accept": "application/json"}
        if data is not None:
            headers["Content-Type"] = "application/json"
        if self.token:
            headers["Authorization"] = f"Bearer {self.token}"
        req = urllib.request.Request(f"{self.base}{path}", data=data, headers=headers, method=method)
        try:
            with urllib.request.urlopen(req, timeout=10) as resp:
                return json.loads(resp.read().decode("utf-8"))
        except urllib.error.HTTPError as exc:
            detail = exc.read().decode("utf-8", errors="replace")
            raise SystemExit(f"HTTP {exc.code}: {detail}") from exc
        except urllib.error.URLError as exc:
            raise SystemExit(f"Cannot reach Agent API at {self.base}: {exc}") from exc

    def health(self) -> dict[str, Any]:
        return self._request("GET", "/v1/health")

    def state(self) -> dict[str, Any]:
        return self._request("GET", "/v1/state")

    def command(self, **payload: Any) -> dict[str, Any]:
        return self._request("POST", "/v1/command", payload)

    def order(self, **payload: Any) -> dict[str, Any]:
        return self._request("POST", "/v1/order", payload)

    def rally(self, x: int, y: int) -> dict[str, Any]:
        return self._request("POST", "/v1/rally", {"cell": {"x": x, "y": y}})

    def session(self, **payload: Any) -> dict[str, Any]:
        return self._request("POST", "/v1/session", payload)


def main() -> None:
    parser = argparse.ArgumentParser(description="Empire Dota Agent API helper")
    parser.add_argument("--base", default="http://127.0.0.1:8787")
    parser.add_argument("--token", default=None)
    sub = parser.add_subparsers(dest="cmd", required=True)

    sub.add_parser("health")
    sub.add_parser("state")

    choose = sub.add_parser("choose")
    choose.add_argument("seat", choices=["Barracks", "ArcheryRange", "Stable", "Workshop", "Castle"])

    nation = sub.add_parser("nation")
    nation.add_argument(
        "nation",
        choices=["France", "Britain", "China", "HolyRoman", "Saracen"],
    )

    ready = sub.add_parser("ready")
    ready.add_argument("--value", type=lambda v: v.lower() != "false", default=True)

    train = sub.add_parser("train")
    train.add_argument("troop")
    train.add_argument("building_id", type=int)

    research = sub.add_parser("research")
    research.add_argument("upgrade")
    research.add_argument("building_id", type=int)

    move = sub.add_parser("move")
    move.add_argument("unit_id", type=int)
    move.add_argument("x", type=int)
    move.add_argument("y", type=int)

    gather = sub.add_parser("gather")
    gather.add_argument("unit_id", type=int)
    gather.add_argument("x", type=int)
    gather.add_argument("y", type=int)

    attack = sub.add_parser("attack")
    attack.add_argument("unit_id", type=int)
    attack.add_argument("target_id", type=int)

    construct = sub.add_parser("construct")
    construct.add_argument("unit_id", type=int)
    construct.add_argument("x", type=int)
    construct.add_argument("y", type=int)
    construct.add_argument("facility")

    sub.add_parser("host-training")
    join = sub.add_parser("join")
    join.add_argument("--host", default="127.0.0.1")
    join.add_argument("--port", default="7777")
    sub.add_parser("leave")

    args = parser.parse_args()
    agent = EmpireAgent(args.base, args.token)

    if args.cmd == "health":
        result = agent.health()
    elif args.cmd == "state":
        result = agent.state()
    elif args.cmd == "choose":
        result = agent.command(kind="ChooseLoadout", seat=args.seat)
    elif args.cmd == "nation":
        result = agent.command(kind="ChooseNation", nation=args.nation)
    elif args.cmd == "ready":
        result = agent.command(kind="SetReady", ready=bool(args.value))
    elif args.cmd == "train":
        result = agent.command(kind="Train", troop=args.troop, buildingId=args.building_id)
    elif args.cmd == "research":
        result = agent.command(kind="Research", upgrade=args.upgrade, buildingId=args.building_id)
    elif args.cmd == "move":
        result = agent.order(action="Move", unitIds=[args.unit_id], cell={"x": args.x, "y": args.y})
    elif args.cmd == "gather":
        result = agent.order(action="Gather", unitIds=[args.unit_id], cell={"x": args.x, "y": args.y})
    elif args.cmd == "attack":
        result = agent.order(action="Attack", unitIds=[args.unit_id], targetId=args.target_id)
    elif args.cmd == "construct":
        result = agent.order(
            action="Construct",
            unitIds=[args.unit_id],
            cell={"x": args.x, "y": args.y},
            facility=args.facility,
        )
    elif args.cmd == "host-training":
        result = agent.session(action="hostTraining")
    elif args.cmd == "join":
        result = agent.session(action="join", host=args.host, port=args.port)
    elif args.cmd == "leave":
        result = agent.session(action="leave")
    else:
        raise SystemExit(f"unknown command {args.cmd}")

    json.dump(result, sys.stdout, indent=2, ensure_ascii=False)
    sys.stdout.write("\n")


if __name__ == "__main__":
    main()
