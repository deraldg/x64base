#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: reports
# layer: tool
# owns: the Windows credential wrapper for the dottalkpp SMTP command
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: CLI
# invoked_by: an operator or agent that wants dottalkpp's SMTP command to send
"""dottalk_with_smtp.py -- run dottalkpp (via datarun.ps1) with SMTP credentials.

The SMTP command (src/cli/cmd_smtp.cpp) never handles credentials: it expects
SMTP_USER / SMTP_PASS in its environment from "a thin platform wrapper"
(docs/maintenance/SMTP_COMMAND_PROPOSAL_V1.md). This is that wrapper on Windows.

It reads the SAME secret the weekly audit uses -- the Windows Credential Manager
generic entry x64base-gmail-smtp (user = the Gmail account, secret = the app
password) -- via tools/reports/report_notify.py, and puts it ONLY into the
environment of the child process it starts. Nothing is written to disk, printed
or logged. One stored secret, two consumers.

It also sets, for that child only:
  DOTTALK_ALLOW_HOST_COMMANDS=1, DOTTALK_ALLOW_NETWORK=1   (SMTP's opt-in gates)
  DOTTALK_SMTP_PYTHON = the interpreter running this script, unless already set

Usage (from anywhere; paths resolve from this file):
  python tools/notify/dottalk_with_smtp.py 'SMTP STATUS'
  python tools/notify/dottalk_with_smtp.py 'SMTP SEND FROM D:\\tmp\\body.txt SUBJECT Hello'
  python tools/notify/dottalk_with_smtp.py            (interactive datarun)

Each argument is one CLI line, passed to datarun.ps1 -CommandLines.
TO in SMTP SEND defaults to SMTP_USER, i.e. the owner's own mailbox.
Exit code is datarun's. Stdlib only. Owner: member.derald . status: candidate
"""
from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(ROOT / 'tools' / 'reports'))
import report_notify  # noqa: E402


def main(argv: list[str]) -> int:
    if os.name != 'nt':
        print('dottalk_with_smtp: Windows only (Credential Manager); on POSIX use a chmod-600 env file',
              file=sys.stderr)
        return 2
    user = report_notify.gmail_user()
    pw = report_notify.gmail_app_password()
    if not user or not pw:
        print('dottalk_with_smtp: no usable Credential Manager entry %s (need user name and app password)'
              % report_notify.CRED_TARGET, file=sys.stderr)
        return 2

    env = dict(os.environ)
    env['SMTP_USER'] = user
    env['SMTP_PASS'] = pw
    env['DOTTALK_ALLOW_HOST_COMMANDS'] = '1'
    env['DOTTALK_ALLOW_NETWORK'] = '1'
    env.setdefault('DOTTALK_SMTP_PYTHON', sys.executable)

    script = '& ' + _ps_quote(str(ROOT / 'datarun.ps1'))
    if argv:
        # -Command, not -File: -File cannot pass a string[] parameter.
        script += ' -CommandLines ' + ','.join(_ps_quote(a) for a in argv)
    cmd = ['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-Command', script]
    return subprocess.run(cmd, env=env, cwd=str(ROOT)).returncode


def _ps_quote(s: str) -> str:
    """A PowerShell single-quoted literal: no expansion; ' is doubled."""
    return "'" + s.replace("'", "''") + "'"


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
