#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: reports
# layer: tool
# owns: the best-effort BBS post and email that tell the owner a scheduled report ran
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: imported, never run
# invoked_by: tools/reports/build_contract_change_audit.py, tools/reports/check_codex_tracker.py
"""report_notify.py -- tell the owner a scheduled report ran. Never fails the report.

Two channels, both optional, both best-effort:

  BBS    one attributed post to a board (default board.worklog) through the
         dottalk_bbsd daemon, reusing tools/bbs/bbs_match.py's BbsClient -- the
         same transport and token store the agent matches use. The member's own
         token is read from %LOCALAPPDATA%\\x64base\\bbs\\tokens\\<member>.token
         (minted by the owner with USER TOKEN <member>). Never another member's.
  EMAIL  one short message through Gmail SMTP (smtp.gmail.com:587, STARTTLS)
         to the Gmail account named as the USER of the Credential Manager
         entry below (falling back to `git config user.email`). The address
         is read at run time and never written to a tracked file.
         The secret is a Gmail APP PASSWORD held OUTSIDE git:
           1. Windows Credential Manager, generic credential target
              x64base-gmail-smtp (stored with `cmdkey /generic:... /pass`), or
           2. the file %LOCALAPPDATA%\\x64base\\notify\\gmail_app_password.txt.

A notification failure is RETURNED as a string, never raised: the caller logs
it and keeps its own exit code. A report whose notifier is down is still a
report. No AI anywhere in this path.

Stdlib only (smtplib, ssl, ctypes). Owner: member.derald . status: candidate
"""
from __future__ import annotations

import os
import smtplib
import ssl
import subprocess
import sys
from email.message import EmailMessage
from pathlib import Path

HERE = Path(__file__).resolve().parent
CRED_TARGET = 'x64base-gmail-smtp'
SMTP_HOST, SMTP_PORT = 'smtp.gmail.com', 587


def notify_dir() -> Path:
    return Path(os.environ.get('LOCALAPPDATA') or os.path.expanduser('~/.local/share')) \
        / 'x64base' / 'notify'


# ------------------------------------------------------------------ secrets
def read_windows_credential(target: str) -> tuple[str, str] | None:
    """(user, secret) from Windows Credential Manager, or None. ctypes, no deps."""
    if os.name != 'nt':
        return None
    import ctypes
    from ctypes import wintypes

    class CREDENTIAL(ctypes.Structure):
        _fields_ = [('Flags', wintypes.DWORD), ('Type', wintypes.DWORD),
                    ('TargetName', wintypes.LPWSTR), ('Comment', wintypes.LPWSTR),
                    ('LastWritten', wintypes.FILETIME),
                    ('CredentialBlobSize', wintypes.DWORD),
                    ('CredentialBlob', ctypes.POINTER(ctypes.c_ubyte)),
                    ('Persist', wintypes.DWORD), ('AttributeCount', wintypes.DWORD),
                    ('Attributes', ctypes.c_void_p), ('TargetAlias', wintypes.LPWSTR),
                    ('UserName', wintypes.LPWSTR)]

    advapi = ctypes.WinDLL('advapi32', use_last_error=True)
    pcred = ctypes.POINTER(CREDENTIAL)()
    if not advapi.CredReadW(target, 1, 0, ctypes.byref(pcred)):   # 1 = CRED_TYPE_GENERIC
        return None
    try:
        c = pcred.contents
        raw = ctypes.string_at(c.CredentialBlob, c.CredentialBlobSize)
        secret = raw.decode('utf-16-le') if len(raw) % 2 == 0 else raw.decode('utf-8')
        return (c.UserName or ''), secret
    finally:
        advapi.CredFree(pcred)


def gmail_app_password() -> str | None:
    cred = read_windows_credential(CRED_TARGET)
    if cred and cred[1].strip():
        return cred[1].strip().replace(' ', '')
    f = notify_dir() / 'gmail_app_password.txt'
    if f.is_file():
        return f.read_text(encoding='utf-8').strip().replace(' ', '') or None
    return None


def gmail_user() -> str | None:
    cred = read_windows_credential(CRED_TARGET)
    u = (cred[0] if cred else '').strip()
    return u if '@' in u else None


def git_email(root: Path) -> str | None:
    r = subprocess.run(['git', '-C', str(root), 'config', 'user.email'],
                       capture_output=True, text=True)
    v = r.stdout.strip()
    return v if r.returncode == 0 and '@' in v else None


# ------------------------------------------------------------------ channels
def send_email(root: Path, subject: str, body: str, dry_run: bool = False,
               smtp_factory=smtplib.SMTP) -> str:
    """-> one status line. Never raises."""
    try:
        # The Gmail account is the Credential Manager entry's USER NAME: it is both
        # the SMTP login and the recipient. git config user.email is only the
        # fallback, because it need not be a Gmail address at all (measured
        # 2026-12-04 on Grimwood: it is not, and Gmail would refuse the login).
        user = gmail_user()
        addr = user or git_email(root)
        where = 'the Credential Manager account' if user else 'the git config address'
        if not addr:
            return ('email: SKIPPED -- no Gmail account (Credential Manager %s user name, '
                    'or git config user.email)' % CRED_TARGET)
        msg = EmailMessage()
        msg['From'] = addr
        msg['To'] = addr
        msg['Subject'] = subject
        msg.set_content(body)
        if dry_run:
            return 'email: DRY RUN -- would send %r (%d bytes) to %s' \
                % (subject, len(body), where)
        pw = gmail_app_password()
        if not pw:
            return ('email: SKIPPED -- no Gmail app password (Credential Manager target %s '
                    'or %s)' % (CRED_TARGET, notify_dir() / 'gmail_app_password.txt'))
        with smtp_factory(SMTP_HOST, SMTP_PORT, timeout=30) as s:
            s.starttls(context=ssl.create_default_context())
            s.login(addr, pw)
            s.send_message(msg)
        return 'email: sent to %s' % where
    except Exception as e:   # never fail the report
        return 'email: FAILED -- %s: %s' % (type(e).__name__, e)


def post_bbs(member: str, board: str, subject: str, body: str, dry_run: bool = False,
             client_factory=None) -> str:
    """-> one status line. Never raises."""
    try:
        sys.path.insert(0, str(HERE.parent / 'bbs'))
        import bbs_match as bm
        body = body[:bm.BODY_MAX]
        if dry_run:
            return 'bbs: DRY RUN -- would post to %s as %s: %s :: %s' % (board, member, subject, body)
        tok = bm.state_root() / 'tokens' / ('%s.token' % member)
        if not tok.is_file():
            return ('bbs: SKIPPED -- no token for %s at %s (owner mints it with USER TOKEN %s)'
                    % (member, tok, member))
        factory = client_factory or bm.BbsClient
        client = factory(member, tok.read_text(encoding='utf-8').strip(), board=board)
        pid = client.post(subject, body)
        return 'bbs: posted #%s to %s as %s' % (pid, board, member)
    except Exception as e:   # daemon down, auth refused, permission denied: all logged, none fatal
        return 'bbs: FAILED -- %s: %s' % (type(e).__name__, e)
