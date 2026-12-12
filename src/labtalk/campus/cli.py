"""LabTalk campus spine: list, check, start and stop campus services.

Reads labtalk/registries/campus_services.yaml. The registry is the only
place that knows the services; each service's own lane script stays the
authority for how it starts and stops. This tool only dispatches to them.

    python src/labtalk/campus/cli.py list
    python src/labtalk/campus/cli.py status [--json]
    python src/labtalk/campus/cli.py up <service>
    python src/labtalk/campus/cli.py stop <service>

<service> is a full id (campus.svc.moodle_sandbox) or its last part
(moodle_sandbox). status starts and stops nothing: it opens a TCP
connection to each loopback listen address, and an HTTP GET where the row
names a probe path. Non-loopback addresses are refused, never probed.
"""

from __future__ import annotations

import argparse
import json
import os
import socket
import subprocess
import sys
import urllib.error
import urllib.request
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

REPO_ROOT = Path(__file__).resolve().parents[3]
REGISTRY = REPO_ROOT / "labtalk" / "registries" / "campus_services.yaml"
SCHEMA_VERSION = "labtalk.campus.services.v1"
LOOPBACK_HOSTS = frozenset({"127.0.0.1", "localhost", "::1"})


class CampusError(RuntimeError):
    """A registry or dispatch problem the user must fix; printed, exit 2."""


@dataclass(frozen=True)
class Service:
    service_id: str
    name: str
    host: str
    port: int
    data: dict[str, Any] = field(default_factory=dict)

    @property
    def short_id(self) -> str:
        return self.service_id.rsplit(".", 1)[-1]


def load_yaml(path: Path) -> dict[str, Any]:
    try:
        import yaml  # PyYAML, pinned in labtalk/requirements.txt
    except ImportError as exc:  # pragma: no cover - environment problem
        raise CampusError(
            "PyYAML is missing. Run with the repo venv (.venv312) or "
            "pip install -r labtalk/requirements.txt"
        ) from exc
    with path.open("r", encoding="utf-8") as handle:
        value = yaml.safe_load(handle) or {}
    if not isinstance(value, dict):
        raise CampusError(f"{path}: expected a mapping at the top level")
    return value


def parse_listen(value: str) -> tuple[str, int]:
    host, sep, port = str(value).rpartition(":")
    if not sep or not host or not port.isdigit():
        raise CampusError(f"listen must be host:port, got {value!r}")
    host = host.strip("[]")
    if host not in LOOPBACK_HOSTS:
        raise CampusError(
            f"listen {value!r} is not loopback; campus services are loopback-only "
            "until the owner rules otherwise"
        )
    return host, int(port)


def load_services(path: Path = REGISTRY) -> list[Service]:
    data = load_yaml(path)
    if data.get("schema_version") != SCHEMA_VERSION:
        raise CampusError(f"{path}: schema_version must be {SCHEMA_VERSION}")
    services: list[Service] = []
    for row in data.get("campus_services") or []:
        if not isinstance(row, dict) or row.get("kind") != "campus_service":
            continue  # portal-only rows (python_tool) live beside the services
        host, port = parse_listen(str(row.get("listen", "")))
        services.append(
            Service(
                service_id=str(row["id"]),
                name=str(row.get("name", row["id"])),
                host=host,
                port=port,
                data=dict(row),
            )
        )
    return services


def find_service(services: list[Service], wanted: str) -> Service:
    for service in services:
        if wanted in (service.service_id, service.short_id):
            return service
    names = ", ".join(s.short_id for s in services)
    raise CampusError(f"unknown service {wanted!r}; known: {names}")


def tcp_open(host: str, port: int, timeout: float = 1.0) -> bool:
    try:
        with socket.create_connection((host, port), timeout=timeout):
            return True
    except OSError:
        return False


def http_status(host: str, port: int, path: str, timeout: float = 3.0) -> int | None:
    url = f"http://{host}:{port}{path}"
    request = urllib.request.Request(url, method="GET", headers={"User-Agent": "labtalk-campus"})
    opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))  # loopback: never via a proxy
    try:
        with opener.open(request, timeout=timeout) as response:
            return int(response.status)
    except urllib.error.HTTPError as exc:
        return int(exc.code)
    except (urllib.error.URLError, OSError):
        return None


def check(service: Service) -> dict[str, Any]:
    listening = tcp_open(service.host, service.port)
    result: dict[str, Any] = {
        "id": service.service_id,
        "name": service.name,
        "listen": f"{service.host}:{service.port}",
        "lane": service.data.get("lane", ""),
        "registry_status": service.data.get("status", ""),
        "listening": listening,
    }
    probe = service.data.get("probe") or {}
    state = "up" if listening else "down"
    if listening and probe.get("http_path"):
        code = http_status(service.host, service.port, str(probe["http_path"]))
        result["http_status"] = code
        expected = int(probe.get("expect_status", 200))
        if code != expected:
            state = "degraded"
    result["state"] = state
    return result


def platform_key() -> str:
    return "windows" if os.name == "nt" else "wsl"


def to_wsl_path(path: Path) -> str:
    text = str(path)
    if len(text) > 1 and text[1] == ":":
        return "/mnt/" + text[0].lower() + text[2:].replace("\\", "/")
    return text.replace("\\", "/")


def command_for(service: Service, action: str, key: str | None = None) -> list[str]:
    key = key or platform_key()
    commands = service.data.get(action) or {}
    argv = commands.get(key) if isinstance(commands, dict) else None
    if not argv:
        raise CampusError(
            f"{service.short_id}: no '{action}' command registered for {key}; "
            "see the service's own docs"
        )
    fill = {"{repo}": str(REPO_ROOT), "{repo_wsl}": to_wsl_path(REPO_ROOT)}
    out: list[str] = []
    for part in argv:
        text = str(part)
        for token, value in fill.items():
            text = text.replace(token, value)
        out.append(text)
    return out


def dispatch(service: Service, action: str) -> int:
    argv = command_for(service, action)
    print(f"campus: {action} {service.short_id}: {' '.join(argv)}")
    if action == "start" and service.data.get("keepalive"):
        # Stay attached in a window of its own; WSL stops its VM (and Docker)
        # once nothing is attached.
        flags = getattr(subprocess, "CREATE_NEW_CONSOLE", 0)
        subprocess.Popen(argv, cwd=str(REPO_ROOT), creationflags=flags)
        print("campus: started in its own window; leave that window open, use 'stop' to end it")
        return 0
    return subprocess.run(argv, cwd=str(REPO_ROOT)).returncode


def format_table(rows: list[dict[str, Any]]) -> str:
    lines = [f"{'STATE':9} {'SERVICE':16} {'LISTEN':16} {'HTTP':5} LANE"]
    for row in rows:
        short = row["id"].rsplit(".", 1)[-1]
        code = row.get("http_status")
        lines.append(
            f"{row['state']:9} {short:16} {row['listen']:16} {('' if code is None else code)!s:5} {row['lane']}"
        )
    return "\n".join(lines)


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="LabTalk campus services (the campus spine).")
    parser.add_argument("--registry", type=Path, default=REGISTRY)
    sub = parser.add_subparsers(dest="command", required=True)
    sub.add_parser("list", help="List registered services")
    status = sub.add_parser("status", help="Probe every service on loopback (changes nothing)")
    status.add_argument("--json", action="store_true")
    for name in ("up", "stop"):
        p = sub.add_parser(name, help=f"{name} one service via its registered command")
        p.add_argument("service")
    return parser


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    try:
        services = load_services(args.registry)
        if args.command == "list":
            for s in services:
                print(f"{s.short_id:16} {s.host}:{s.port:<6} {s.data.get('lane', ''):9} {s.name}")
            return 0
        if args.command == "status":
            rows = [check(s) for s in services]
            print(json.dumps(rows, indent=2) if args.json else format_table(rows))
            return 0
        service = find_service(services, args.service)
        return dispatch(service, "start" if args.command == "up" else "stop")
    except CampusError as exc:
        print(f"campus: STOP: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
