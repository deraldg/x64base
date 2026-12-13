#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: reports
# layer: tool
# owns: a one-shot "needs your attention" email to the owner, for an agent watching the project
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: CLI
# invoked_by: the project coordinator (by hand, through a Remote Control session on Grimwood)
"""alert_owner.py -- email the owner a short alert. Recipient is FIXED.

Usage (from the clone root):
    python tools/notify/alert_owner.py --subject "..." --body "one paragraph"
    python tools/notify/alert_owner.py --subject "..." --body "..." --dry-run

There is deliberately no --to. The message goes to the Gmail account named as
the USER of the Windows Credential Manager entry x64base-gmail-smtp -- the
owner's own mailbox, the same path the weekly contract audit uses
(tools/reports/report_notify.py send_email: From == To == that account). The
secret is the app password in that same entry; nothing here reads, prints or
stores it.

Every subject is prefixed "[x64base alert]" so the owner can filter on it.
Exit 0 when sent (or dry run), 1 otherwise; the status line says which.
Stdlib only. Owner: member.derald . status: candidate
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(ROOT / 'tools' / 'reports'))
import report_notify  # noqa: E402

PREFIX = '[x64base alert] '
SUBJECT_MAX = 150
BODY_MAX = 4000


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description='Email the owner a short alert (recipient fixed).')
    ap.add_argument('--subject', required=True)
    ap.add_argument('--body', required=True, help='one paragraph; "-" reads stdin')
    ap.add_argument('--dry-run', action='store_true')
    a = ap.parse_args(argv)

    subject = ' '.join(a.subject.split())[:SUBJECT_MAX]
    body = sys.stdin.read() if a.body == '-' else a.body
    body = body.strip()[:BODY_MAX]
    if not subject or not body:
        print('alert: REFUSED -- empty subject or body', file=sys.stderr)
        return 2
    body += '\n\n-- sent by tools/notify/alert_owner.py on the owner\'s behalf (x64base project watch)\n'

    status = report_notify.send_email(ROOT, PREFIX + subject, body, dry_run=a.dry_run)
    print(status)
    return 0 if status.startswith(('email: sent', 'email: DRY RUN')) else 1


if __name__ == '__main__':
    sys.exit(main())
