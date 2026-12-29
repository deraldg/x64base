"""The pay slips behind the door: the boat company's own viewer and its own rule, unchanged."""

from __future__ import annotations

import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
SCRIPTS = REPO / "dottalkpp" / "data" / "systems" / "oregon_rain_forest" / "scripts"
sys.path.insert(0, str(SCRIPTS))
import orf_payslip as viewer  # noqa: E402  (also puts company_kit on the path)
from company_kit.payslip import may_see_pay  # noqa: E402


class Slips:
    def __init__(self, db: Path | None = None) -> None:
        self.db = Path(db or viewer.DB)
        self._open().close()        # stop now, with the viewer's own message, if there is no year yet

    def _open(self):
        return viewer.connect(self.db, "generate_orf.py (run_orf.ps1 does)")

    def lists(self) -> tuple[list[tuple[str, str]], list[str]]:
        conn = self._open()
        try:
            return (conn.execute("SELECT PERSON, NAME FROM PEOPLE ORDER BY PERSON").fetchall(),
                    [r[0] for r in conn.execute("SELECT PAYRUN FROM PAYRUNS ORDER BY PAYRUN")])
        finally:
            conn.close()

    def job(self, person: str) -> str | None:
        conn = self._open()
        try:
            row = conn.execute("SELECT JOB FROM PEOPLE WHERE PERSON = ?", [person]).fetchone()
            return row[0] if row else None
        finally:
            conn.close()

    def ask(self, asker: str, person: str, payrun: str) -> tuple[int, str]:
        """(web status, text). `asker` comes from the badge, never from the request."""
        conn = self._open()
        try:
            allowed = may_see_pay(conn, asker, person, viewer.SEES_ALL_PAY)
            try:
                return 200, viewer.slip(conn, person, payrun, asker, viewer.SEES_ALL_PAY)
            except SystemExit as stop:      # how the viewer says no
                return (404 if allowed else 403), str(stop).removeprefix("STOP: ")
        finally:
            conn.close()
