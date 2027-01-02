#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: tool
# owns: backing up Cascade V2's tables and member list, and putting them back, without the app
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# entry: python backup.py make [folder] | check <file> | restore <file>
"""The form "Back up" does the same as `make`. Putting back is only here: the app must be closed for it, and may not even start any more. The rules are in company_kit/backup.py."""
import sys
from pathlib import Path

V2 = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(V2.parents[1]))
from company_kit import backup  # noqa: E402

if __name__ == "__main__":
    raise SystemExit(backup.main("cascade", V2 / "data", V2 / "backups"))
