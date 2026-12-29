#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cli
# layer: helper
# owns: M365 sign-in and token cache
# project: project.x64base.runtime
# lane: m365_command
# owner: member.derald
# status: experimental
"""Sign-in and token helper for the DotTalk++ M365 command (AIF-199, slice S1).

The engine never speaks OAuth. This helper does, through Microsoft's own MSAL
for Python (MIT), and keeps the refresh token in an encrypted cache through
msal-extensions (MIT): DPAPI on Windows, Keychain on macOS, libsecret on Linux.
Design and rulings: docs/maintenance/X64BASE_M365_GRAPH_COMMAND_SCOPING_V1.md.

Sub-commands (the C++ side relies on these exit codes):

    status                       stdout: "account=<name>" when signed in
    login   --scopes "<s>" [--device-code]
                                 sign in through the browser on this machine, or
                                 with a typed code; instructions on stderr
    acquire --scopes "<s>" [--force-refresh]
                                 stdout: "<expires_on_epoch> <access_token>"
    logout                       remove every account from the cache

Exit codes:
    0 ok
    1 unexpected error
    2 no account in the cache (status, acquire)
    3 interaction needed (run M365 AUTH)
    4 the organization requires an administrator to approve the app
    5 sign-in declined, not finished in time, or the code expired
    6 no client ID configured
    7 Python package msal or msal-extensions missing
    8 no secure token store on this platform (plaintext refused)
    9 the app registration is incomplete (public client flows are off, or it has
      no http://localhost address for the browser sign-in)

Rules this file keeps:
  - Never prints, logs or writes a refresh token outside the encrypted cache.
  - The access token goes to stdout only (read over a pipe by the engine),
    never to a file and never on a command line.
  - Reserved scopes (openid, profile, offline_access) are added by MSAL; they
    are not passed in, and MSAL refuses them if they are.
"""

from __future__ import annotations

import argparse
import json
import os
import sys
import time
from pathlib import Path

PROG = "m365_token"

EXIT_OK = 0
EXIT_ERROR = 1
EXIT_NO_ACCOUNT = 2
EXIT_INTERACTION = 3
EXIT_ADMIN_CONSENT = 4
EXIT_DECLINED = 5
EXIT_NOT_CONFIGURED = 6
EXIT_NO_MSAL = 7
EXIT_NO_SECURE_STORE = 8
EXIT_APP_SETUP = 9

# AADSTS70002: the client is not marked as a public ("mobile") client, so
# device-code sign-in is refused. Fix: Authentication > Allow public client flows = Yes.
PUBLIC_CLIENT_OFF = 70002
# AADSTS50011 / AADSTS500113: the app has no matching redirect address. Microsoft
# usually shows these on its own page and never sends the browser back, so the
# hint is printed before the browser opens as well.
NO_REDIRECT_CODES = {50011, 500113}
APP_SETUP_CODES = {PUBLIC_CLIENT_OFF} | NO_REDIRECT_CODES

BROWSER_WAIT_S = 300

# AADSTS codes that mean "a tenant policy blocks user consent for this app".
ADMIN_CONSENT_CODES = {90094, 90095, 650056}
# AADSTS65001 "the user or administrator has not consented": during a silent
# acquire it only means the scope was never granted (run M365 AUTH FOR ...);
# after an interactive sign-in it means consent could not be given.
NOT_CONSENTED = 65001

AUTHORITY_HOST = "https://login.microsoftonline.com/"
ALLOWED_TENANT_WORDS = {"common", "organizations", "consumers"}


def say(msg: str) -> None:
    print(f"{PROG}: {msg}", file=sys.stderr, flush=True)


def config_path() -> Path:
    override = os.environ.get("DOTTALK_M365_CONFIG", "").strip()
    if override:
        return Path(override)
    return Path(__file__).resolve().with_name("m365_app.json")


def load_config() -> dict:
    p = config_path()
    try:
        cfg = json.loads(p.read_text(encoding="utf-8"))
    except FileNotFoundError:
        cfg = {}
    except (OSError, ValueError) as exc:
        say(f"cannot read {p}: {exc}")
        cfg = {}
    client_id = os.environ.get("DOTTALK_M365_CLIENT_ID", "").strip() or str(cfg.get("client_id", "")).strip()
    tenant = os.environ.get("DOTTALK_M365_TENANT", "").strip() or str(cfg.get("tenant", "common")).strip() or "common"
    return {"client_id": client_id, "tenant": tenant}


def valid_tenant(t: str) -> bool:
    if t.lower() in ALLOWED_TENANT_WORDS:
        return True
    # A tenant GUID or a domain name such as contoso.onmicrosoft.com.
    return 0 < len(t) <= 100 and all(c.isalnum() or c in "-." for c in t)


def state_dir() -> Path:
    override = os.environ.get("X64BASE_M365_STATE", "").strip()
    if override:
        return Path(override)
    local = os.environ.get("LOCALAPPDATA", "").strip()
    if local:
        return Path(local) / "x64base" / "m365"
    return Path.home() / ".local" / "share" / "x64base" / "m365"


def cache_file() -> Path:
    return state_dir() / "msal_cache.bin"


def build_cache():
    """An encrypted, file-locked MSAL cache, or None after reporting why."""
    try:
        from msal_extensions import PersistedTokenCache, build_encrypted_persistence, FilePersistence
    except ImportError:
        say("Python package msal-extensions is missing; run: pip install msal msal-extensions")
        sys.exit(EXIT_NO_MSAL)

    location = cache_file()
    location.parent.mkdir(parents=True, exist_ok=True)
    try:
        persistence = build_encrypted_persistence(str(location))
    except Exception as exc:  # no DPAPI / Keychain / libsecret available
        if os.environ.get("DOTTALK_M365_ALLOW_PLAINTEXT_CACHE", "").strip() == "1":
            say(f"WARNING: no secure token store ({type(exc).__name__}); "
                "using a PLAINTEXT cache because DOTTALK_M365_ALLOW_PLAINTEXT_CACHE=1")
            persistence = FilePersistence(str(location))
        else:
            say(f"no secure token store on this platform ({type(exc).__name__}); refusing a plaintext cache. "
                "Set DOTTALK_M365_ALLOW_PLAINTEXT_CACHE=1 only on a machine you alone use.")
            sys.exit(EXIT_NO_SECURE_STORE)
    return PersistedTokenCache(persistence)


def build_app(cfg: dict, tenant_override: str | None = None):
    try:
        import msal
    except ImportError:
        say("Python package msal is missing; run: pip install msal msal-extensions")
        sys.exit(EXIT_NO_MSAL)
    if not cfg["client_id"]:
        say(f"no client ID configured; put it in {config_path()} or set DOTTALK_M365_CLIENT_ID")
        sys.exit(EXIT_NOT_CONFIGURED)
    tenant = tenant_override or cfg["tenant"]
    if not valid_tenant(tenant):
        say(f"tenant '{tenant}' is not a tenant ID, a domain, or common/organizations/consumers")
        sys.exit(EXIT_ERROR)
    return msal.PublicClientApplication(
        cfg["client_id"],
        authority=AUTHORITY_HOST + tenant,
        token_cache=build_cache(),
    )


def split_scopes(text: str) -> list[str]:
    reserved = {"openid", "profile", "offline_access"}
    return [s for s in text.replace(",", " ").split() if s and s.lower() not in reserved]


def classify_failure(result: dict, interactive: bool = False) -> int:
    codes = set(result.get("error_codes") or [])
    if NOT_CONSENTED in codes:
        return EXIT_ADMIN_CONSENT if interactive else EXIT_INTERACTION
    err = str(result.get("error", ""))
    desc = str(result.get("error_description", ""))
    if codes & APP_SETUP_CODES:
        return EXIT_APP_SETUP
    if (codes & ADMIN_CONSENT_CODES) or ("admin" in desc.lower() and "consent" in desc.lower()):
        return EXIT_ADMIN_CONSENT
    if err in ("authorization_declined", "expired_token", "access_denied"):
        return EXIT_DECLINED
    if err in ("invalid_grant", "interaction_required", "consent_required", "login_required"):
        return EXIT_INTERACTION
    return EXIT_ERROR


def first_line(text: str, limit: int = 300) -> str:
    line = (text or "").strip().splitlines()[0] if (text or "").strip() else ""
    return line[:limit]


def report_failure(result: dict, what: str, interactive: bool = False) -> int:
    code = classify_failure(result, interactive)
    codes = result.get("error_codes") or []
    tag = f" (AADSTS{codes[0]})" if codes else ""
    if code == EXIT_APP_SETUP and set(codes) & NO_REDIRECT_CODES:
        say(f"{what}: the app registration has no address for the browser sign-in yet{tag}; in the Entra "
            "admin center open the app, Authentication, Mobile and desktop applications, add http://localhost, "
            "and Save. Until then: M365 AUTH DEVICE")
    elif code == EXIT_APP_SETUP:
        say(f"{what}: the app registration does not allow device-code sign-in yet{tag}; in the Entra "
            "admin center open the app, Authentication, set 'Allow public client flows' to Yes, and Save")
    elif code == EXIT_ADMIN_CONSENT:
        say(f"{what}: your organization requires an administrator to approve this app{tag}")
    elif code == EXIT_DECLINED:
        say(f"{what}: sign-in was declined, not finished in time, or the code expired")
    elif code == EXIT_INTERACTION:
        say(f"{what}: sign-in needed{tag}")
    else:
        say(f"{what}: {result.get('error', 'error')}{tag}: {first_line(result.get('error_description', ''))}")
    return code


def cmd_status(_args) -> int:
    cfg = load_config()
    app = build_app(cfg)
    accounts = app.get_accounts()
    if not accounts:
        return EXIT_NO_ACCOUNT
    print(f"account={accounts[0].get('username', '')}")
    return EXIT_OK


POLL_RETRIES = 3
POLL_BACKOFF_S = 2.0


def is_transient(exc: BaseException) -> bool:
    """A dropped or timed-out connection, not a refusal from Microsoft.

    requests (which MSAL uses) raises its own ConnectionError/Timeout; both are
    OSError subclasses through IOError, and so are the stdlib socket errors.
    """
    if isinstance(exc, (ConnectionError, TimeoutError)):
        return True
    names = {cls.__name__ for cls in type(exc).__mro__}
    return bool(names & {"ConnectionError", "Timeout", "ReadTimeout", "ConnectTimeout", "ChunkedEncodingError"})


def poll_device_flow(app, flow: dict, sleep=time.sleep, now=time.time) -> dict:
    """Wait for the device-code sign-in, riding out a dropped connection.

    Polling the token endpoint is safe to resume with the same flow until it
    expires, so a transient disconnect does not throw away a code the user may
    already have typed. Grimwood 2026-12-13 PT: one RemoteDisconnected mid-poll.
    """
    attempt = 0
    while True:
        try:
            return app.acquire_token_by_device_flow(flow)
        except Exception as exc:
            expires_at = float(flow.get("expires_at", 0) or 0)
            if not is_transient(exc) or attempt >= POLL_RETRIES or (expires_at and now() >= expires_at):
                raise
            attempt += 1
            say(f"connection to Microsoft dropped; still waiting for the code (retry {attempt} of {POLL_RETRIES})")
            sleep(POLL_BACKOFF_S * attempt)


def show_address(address: str) -> None:
    """Called by MSAL when it could not open a browser by itself."""
    say("no browser opened. Open this address in a browser ON THIS MACHINE (it answers to localhost); "
        "from another machine use M365 AUTH DEVICE instead:")
    print(address, file=sys.stderr, flush=True)


def browser_login(app, scopes: list[str], wait: int = BROWSER_WAIT_S) -> dict:
    """Authorization code flow with PKCE, through this machine's own browser.

    MSAL opens the browser, listens on a free port of 127.0.0.1 for the answer,
    and checks the one-time state and the PKCE code itself. Preferred over the
    device code because the sign-in can only come back to this machine; a device
    code works for whoever talked the user into typing it, which is why Microsoft
    advises organizations to block that flow.
    """
    say(f"opening your browser to sign in; waiting up to {wait} seconds")
    say("if Microsoft's page says AADSTS50011, the app registration has no http://localhost address yet: "
        "press Ctrl+C and use M365 AUTH DEVICE")
    try:
        return app.acquire_token_interactive(
            scopes=scopes,
            prompt="select_account",  # never pick up the browser's current account unasked
            timeout=wait,
            auth_uri_callback=show_address,
            success_template="Signed in. You can close this tab and go back to DotTalk++.",
        )
    except Exception as exc:
        # MSAL raises BrowserInteractionTimeoutError, which it does not export at the top level.
        if type(exc).__name__ != "BrowserInteractionTimeoutError":
            raise
        return {"error": "expired_token"}


def device_login(app, scopes: list[str]) -> dict:
    flow = app.initiate_device_flow(scopes=scopes)
    if "user_code" not in flow:
        return flow
    # The message names the web address and the code; it is meant for the user.
    print(flow["message"], file=sys.stderr, flush=True)
    say("type this code only because you just asked for it here; never type one that somebody sent you")
    return poll_device_flow(app, flow)


def cmd_login(args) -> int:
    cfg = load_config()
    if args.tenant and not valid_tenant(args.tenant):
        say(f"tenant '{args.tenant}' is not a tenant ID, a domain, or common/organizations/consumers")
        return EXIT_ERROR
    app = build_app(cfg, args.tenant)
    scopes = split_scopes(args.scopes)
    result = device_login(app, scopes) if args.device_code else browser_login(app, scopes)
    if "access_token" not in result:
        return report_failure(result, "sign-in", interactive=True)
    name = (result.get("id_token_claims") or {}).get("preferred_username", "")
    say(f"signed in{(' as ' + name) if name else ''}")
    return EXIT_OK


def cmd_acquire(args) -> int:
    cfg = load_config()
    app = build_app(cfg)
    accounts = app.get_accounts()
    if not accounts:
        say("not signed in")
        return EXIT_NO_ACCOUNT
    scopes = split_scopes(args.scopes)
    result = app.acquire_token_silent_with_error(scopes, account=accounts[0], force_refresh=args.force_refresh)
    if not result:
        say("sign-in needed")
        return EXIT_INTERACTION
    if "access_token" not in result:
        return report_failure(result, "token")
    expires_on = int(time.time()) + int(result.get("expires_in", 0) or 0)
    sys.stdout.write(f"{expires_on} {result['access_token']}\n")
    sys.stdout.flush()
    return EXIT_OK


def cmd_logout(_args) -> int:
    cfg = load_config()
    app = build_app(cfg)
    removed = 0
    for acc in app.get_accounts():
        app.remove_account(acc)
        removed += 1
    say(f"removed {removed} account(s) from the cache")
    return EXIT_OK


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(prog=PROG, description="DotTalk++ M365 sign-in helper")
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("status")
    p = sub.add_parser("login")
    p.add_argument("--scopes", default="User.Read")
    p.add_argument("--tenant", default=None)
    p.add_argument("--device-code", action="store_true")
    p = sub.add_parser("acquire")
    p.add_argument("--scopes", default="User.Read")
    p.add_argument("--force-refresh", action="store_true")
    sub.add_parser("logout")
    args = ap.parse_args(argv)
    handlers = {"status": cmd_status, "login": cmd_login, "acquire": cmd_acquire, "logout": cmd_logout}
    try:
        return handlers[args.cmd](args)
    except KeyboardInterrupt:
        say("cancelled")
        return EXIT_DECLINED
    except SystemExit:
        raise
    except Exception as exc:  # never echo request internals; type and first line only
        if is_transient(exc):
            say("could not reach Microsoft (the connection dropped or timed out); try again")
            return EXIT_ERROR
        say(f"unexpected error: {type(exc).__name__}: {first_line(str(exc))}")
        return EXIT_ERROR


if __name__ == "__main__":
    sys.exit(main())
