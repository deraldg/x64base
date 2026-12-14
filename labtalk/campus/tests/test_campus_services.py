from __future__ import annotations

import re
import socket
import sys
import tempfile
import unittest
from pathlib import Path

CCODE_ROOT = Path(__file__).resolve().parents[3]
SRC_ROOT = CCODE_ROOT / "src"
if str(SRC_ROOT) not in sys.path:
    sys.path.insert(0, str(SRC_ROOT))

from labtalk.campus import cli  # noqa: E402

SECRET_KEYS = re.compile(r"(?i)^\s*-?\s*(password|passwd|token|secret|api_key|wstoken)\s*:")


class RegistryTests(unittest.TestCase):
    def test_registry_loads_and_every_service_is_loopback(self) -> None:
        services = cli.load_services()
        self.assertGreaterEqual(len(services), 1)
        for service in services:
            self.assertIn(service.host, cli.LOOPBACK_HOSTS, service.service_id)

    def test_moodle_sandbox_is_registered_with_keepalive(self) -> None:
        moodle = cli.find_service(cli.load_services(), "moodle_sandbox")
        self.assertEqual(moodle.port, 8000)
        self.assertTrue(moodle.data.get("keepalive"))
        argv = cli.command_for(moodle, "start", "windows")
        self.assertNotIn("{repo_wsl}", " ".join(argv))
        self.assertIn(cli.to_wsl_path(cli.REPO_ROOT), " ".join(argv))

    def test_canvas_sandbox_is_registered_with_keepalive(self) -> None:
        canvas = cli.find_service(cli.load_services(), "canvas_sandbox")
        self.assertEqual(canvas.port, 8791)
        self.assertTrue(canvas.data.get("keepalive"))
        argv = cli.command_for(canvas, "start", "windows")
        self.assertIn("canvas_sandbox.sh up", " ".join(argv))
        self.assertIn(cli.to_wsl_path(cli.REPO_ROOT), " ".join(argv))

    def test_canvas_current_sits_beside_the_2019_sandbox(self) -> None:
        services = cli.load_services()
        current = cli.find_service(services, "canvas_current")
        sandbox = cli.find_service(services, "canvas_sandbox")
        self.assertEqual(current.port, 8792)
        self.assertNotEqual(current.port, sandbox.port)
        self.assertIn("canvas_current.sh up", " ".join(cli.command_for(current, "start", "windows")))

    def test_registry_holds_no_credential_values(self) -> None:
        for line in cli.REGISTRY.read_text(encoding="utf-8").splitlines():
            self.assertIsNone(SECRET_KEYS.match(line), line)

    def test_non_loopback_listen_is_refused(self) -> None:
        with self.assertRaises(cli.CampusError):
            cli.parse_listen("0.0.0.0:8000")
        with self.assertRaises(cli.CampusError):
            cli.parse_listen("192.168.1.5:80")

    def test_unknown_service_names_the_known_ones(self) -> None:
        with self.assertRaises(cli.CampusError) as ctx:
            cli.find_service(cli.load_services(), "nope")
        self.assertIn("moodle_sandbox", str(ctx.exception))

    def test_missing_command_is_a_clear_refusal(self) -> None:
        ollama = cli.find_service(cli.load_services(), "house_ollama")
        with self.assertRaises(cli.CampusError):
            cli.command_for(ollama, "stop", "windows")

    def test_windows_path_converts_to_wsl(self) -> None:
        self.assertEqual(cli.to_wsl_path(Path("D:\\code\\ccode")), "/mnt/d/code/ccode")


class StatusTests(unittest.TestCase):
    def test_status_sees_a_listening_port_and_a_closed_one(self) -> None:
        with socket.socket() as server:
            server.bind(("127.0.0.1", 0))
            server.listen(1)
            port = server.getsockname()[1]
            yaml_text = (
                "schema_version: labtalk.campus.services.v1\n"
                "campus_services:\n"
                f"  - {{id: campus.svc.open, kind: campus_service, listen: '127.0.0.1:{port}'}}\n"
                "  - {id: campus.svc.closed, kind: campus_service, listen: '127.0.0.1:1'}\n"
                "  - {id: campus.check, kind: python_tool}\n"
            )
            with tempfile.TemporaryDirectory() as tmp:
                path = Path(tmp) / "svc.yaml"
                path.write_text(yaml_text, encoding="utf-8")
                rows = {r["id"]: r for r in map(cli.check, cli.load_services(path))}
        self.assertEqual(rows["campus.svc.open"]["state"], "up")
        self.assertEqual(rows["campus.svc.closed"]["state"], "down")
        self.assertEqual(len(rows), 2)

    def test_cli_status_runs_and_changes_nothing(self) -> None:
        self.assertEqual(cli.main(["status"]), 0)
        self.assertEqual(cli.main(["list"]), 0)


if __name__ == "__main__":
    unittest.main()
