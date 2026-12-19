#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: labtalk.lms
# layer: test
# owns: end-to-end test of CANVAS CLIENT / LOGIN / LOGOUT against the fixture server (AIF-198 C4)
# project: project.x64base.runtime
# lane: canvas_command
# owner: member.derald
# status: candidate
# entry: python labtalk/canvas/fixtures/canvas_oauth_e2e.py --exe <dottalkpp> [--keep]
"""Drive the real dottalkpp through the OAuth2 sign-in against the FAKE
Canvas server, playing the browser's part with urllib.

Everything runs in a scratch folder (data root, CANVAS state, identity
store); nothing touches the user's own CANVAS state or any real Canvas.
The fixture's client ids, secret and tokens are published fakes.

Cases: public key (PKCE only), confidential key (secret sent), a 5-second
access token (refresh runs and the refresh token rotates), the browser
saying Cancel, a forged state, no answer in time, a stray request to the
listener first, a token revoked behind CANVAS's back, LOGOUT (revoke at
Canvas), the network gate, and that no token or secret ever reaches the
console.

Exit 0 when every case passes, 1 otherwise; prints one line per case.
"""
from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.request
from pathlib import Path
from urllib.parse import urlsplit

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE))
import canvas_fixture_server as fx  # noqa: E402


class _NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):  # noqa: ANN002, ANN003
        return None


OPENER = urllib.request.build_opener(_NoRedirect, urllib.request.ProxyHandler({}))
DIRECT = urllib.request.build_opener(urllib.request.ProxyHandler({}))


def browser(url: str, mode: str) -> None:
    """Play the browser: follow the auth URL to the fixture, then deliver its
    redirect to CANVAS's listener. mode: ok | deny | badstate | stray."""
    if mode == "deny":
        url += "&x_fixture=deny"
    try:
        OPENER.open(url, timeout=10)
        return
    except urllib.error.HTTPError as e:
        loc = e.headers.get("Location", "")
    if mode == "badstate":
        loc = loc.replace("state=", "state=forged")
    if mode == "stray":
        u = urlsplit(loc)
        try:
            DIRECT.open(f"{u.scheme}://{u.netloc}/favicon.ico", timeout=5)
        except urllib.error.HTTPError:
            pass
    try:
        DIRECT.open(loc, timeout=10).read()
    except urllib.error.URLError:
        pass


class Run:
    def __init__(self, exe: Path, scratch: Path, site: str) -> None:
        self.exe, self.scratch, self.site = exe, scratch, site
        self.data = scratch / "data"
        self.env = dict(os.environ)
        self.env.update({"X64BASE_CANVAS_STATE": str(scratch / "state"),
                         "DOTTALK_ALLOW_HOST_COMMANDS": "1", "DOTTALK_ALLOW_NETWORK": "1",
                         "NO_PROXY": "127.0.0.1,localhost", "no_proxy": "127.0.0.1,localhost"})
        self.env.pop("X64BASE_CANVAS_SITE", None)
        self.all_output: list[str] = []

    def script(self, lines: list[str], browse: str | None = None, env: dict | None = None,
               timeout: int = 120) -> str:
        path = self.scratch / "case.dts"
        path.write_text("\n".join(["USER LOGIN member.derald", "SET TALK OFF"] + lines) + "\n", encoding="ascii")
        e = dict(self.env)
        e.update(env or {})
        proc = subprocess.Popen([str(self.exe), "--script", str(path)], cwd=self.data, env=e,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        out: list[str] = []
        workers: list[threading.Thread] = []
        assert proc.stdout is not None
        start = time.time()
        for line in proc.stdout:
            out.append(line)
            if browse and "/login/oauth2/auth?" in line:
                t = threading.Thread(target=browser, args=(line.strip(), browse), daemon=True)
                t.start()
                workers.append(t)
            if time.time() - start > timeout:
                proc.kill()
                out.append("<<killed: timeout>>\n")
                break
        proc.wait(timeout=30)
        for t in workers:
            t.join(timeout=10)
        text = "".join(out)
        self.all_output.append(text)
        return text


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--exe", required=True, help="the dottalkpp binary to test")
    ap.add_argument("--keep", action="store_true", help="keep the scratch folder and print its path")
    ap.add_argument("--transcript", metavar="FILE", help="write every case's console output to FILE (proof record)")
    args = ap.parse_args()
    exe = Path(args.exe).resolve()
    if not exe.exists():
        print(f"canvas_oauth_e2e: SKIPPED -- {exe} does not exist")
        return 0

    httpd = fx.serve(0)
    site = f"http://127.0.0.1:{httpd.server_address[1]}"
    scratch = Path(tempfile.mkdtemp(prefix="canvas_oauth_e2e_"))
    (scratch / "data" / "schemas").mkdir(parents=True)
    shutil.copytree(ROOT / "dottalkpp" / "data" / "schemas" / "canvas", scratch / "data" / "schemas" / "canvas")
    os.environ["X64BASE_CANVAS_STATE"] = str(scratch / "state")
    r = Run(exe, scratch, site)
    state = scratch / "state"
    slug = fx.site_slug(site)
    results: list[tuple[str, bool, str]] = []

    def check(name: str, ok: bool, detail: str = "") -> None:
        results.append((name, ok, detail))
        print(f"{'PASS' if ok else 'FAIL'}  {name}" + (f"  -- {detail}" if detail and not ok else ""))

    def log() -> list[dict]:
        import json
        return json.loads(DIRECT.open(site + "/__fixture/requests", timeout=5).read())

    try:
        r.script([f"CANVAS SITE {site}"])

        # 1. public key: PKCE, no secret; read verbs use the sign-in
        fx.write_client(site, "public")
        before = len(log())
        out = r.script(["CANVAS LOGIN NOBROWSER WAIT 30", "CANVAS STATUS", "CANVAS PROBE", "CANVAS COURSES"],
                       browse="stray")
        new = log()[before:]
        posts = [q for q in new if q.get("method") == "POST"]
        reads = [q for q in new if q.get("path") == "/api/v1/users/self"]
        check("public: LOGIN signs in", "LOGIN: signed in as Casey Student (fake) (user id 4001)" in out, out)
        check("public: PKCE verifier sent, no secret",
              len(posts) == 1 and "code_verifier" in posts[0]["form_keys"] and "client_secret" not in posts[0]["form_keys"],
              str(posts))
        check("public: auth URL carries S256 challenge and state",
              any(q.get("path") == "/login/oauth2/auth" and {"code_challenge", "code_challenge_method", "state"}
                  <= set(q["query_keys"]) for q in new), str(new[:2]))
        check("public: STATUS shows the sign-in", "sign-in     : OAuth2 as Casey Student (fake)" in out
              and "no secret (public key, PKCE only)" in out, out)
        check("public: PROBE reads with the OAuth2 token", "PROBE: signed in as Casey Student (fake)" in out
              and reads and all(q["bearer"] == "oauth" for q in reads), str(reads))
        check("public: the 2-hour note is shown", "about 2 hours without use" in out, out)
        f = state / f"{slug}.oauth"
        check("public: sign-in file written, mode 0600",
              f.exists() and (os.name == "nt" or (f.stat().st_mode & 0o777) == 0o600), str(f))

        # 2. a revoked token: the read verb names LOGIN. Tokens are read from
        # the fixture's own memory (on Windows the sign-in file is DPAPI).
        fstate = httpd.fixture_state  # type: ignore[attr-defined]
        with fstate.lock:
            tok = list(fstate.access)[-1]
        req = urllib.request.Request(site + "/login/oauth2/token", method="DELETE")
        req.add_header("Authorization", f"Bearer {tok}")
        DIRECT.open(req, timeout=5).read()
        out = r.script(["CANVAS PROBE"])
        check("revoked: 401 hint says run CANVAS LOGIN", "run CANVAS LOGIN" in out, out)

        # 3. short-lived token: refresh runs, refresh token rotates
        fx.write_client(site, "short")
        short_id = fx.CLIENT_BY_KIND["short"]

        def short_refresh() -> set:
            with fstate.lock:
                return {k for k, v in fstate.refresh.items() if v == short_id}

        r.script(["CANVAS LOGIN NOBROWSER WAIT 30"], browse="ok")
        rt1 = short_refresh()
        time.sleep(6)
        before = len(log())
        out = r.script(["CANVAS PROBE", "CANVAS COURSES"])
        new = log()[before:]
        rt2 = short_refresh()
        check("short: PROBE refreshes first",
              any(q.get("grant_type") == "refresh_token" for q in new) and "PROBE: signed in as" in out, out)
        # COURSES in the same run must use the NEW refresh token's access token,
        # and a second refresh with the rotated token must work.
        time.sleep(6)
        out2 = r.script(["CANVAS PROBE"])
        check("short: refresh token rotated and saved",
              len(rt1) == 1 and len(rt2) == 1 and rt1 != rt2 and "PROBE: signed in as" in out2, out2)

        # 4. confidential key: secret sent
        fx.write_client(site, "confidential")
        before = len(log())
        out = r.script(["CANVAS LOGIN NOBROWSER WAIT 30", "CANVAS STATUS"], browse="ok")
        posts = [q for q in log()[before:] if q.get("method") == "POST"]
        check("confidential: secret and verifier sent",
              "LOGIN: signed in" in out and posts and {"client_secret", "code_verifier"} <= set(posts[0]["form_keys"]),
              out + str(posts))
        check("confidential: no 2-hour note", "about 2 hours without use" not in out.split("STATUS")[0], out)

        # 5. Cancel in the browser
        out = r.script(["CANVAS LOGIN NOBROWSER WAIT 30"], browse="deny")
        check("deny: access_denied reported, nothing changed",
              "Canvas said access_denied" in out and "nothing changed" in out, out)

        # 6. forged state
        out = r.script(["CANVAS LOGIN NOBROWSER WAIT 30"], browse="badstate")
        check("forged state: refused", "state does not match" in out, out)

        # 7. no browser answer
        out = r.script(["CANVAS LOGIN NOBROWSER WAIT 10"])
        check("timeout: no answer within 10 seconds", "no answer from the browser within 10 seconds" in out, out)

        # 8. network gate
        out = r.script(["CANVAS LOGIN NOBROWSER WAIT 10"], env={"DOTTALK_ALLOW_NETWORK": "0"})
        check("network off: LOGIN refused", "LOGIN: network is off" in out, out)

        # 9. LOGOUT revokes at Canvas
        before = len(log())
        out = r.script(["CANVAS LOGOUT", "CANVAS STATUS", "CANVAS PROBE"])
        dels = [q for q in log()[before:] if q.get("method") == "DELETE"]
        check("logout: revoked at Canvas", "revoked at Canvas" in out and dels and dels[0]["bearer"] == "oauth",
              out + str(dels))
        check("logout: sign-in gone, PROBE falls back to the personal token path",
              not f.exists() and "sign-in     : none" in out and "TOKEN SET" in out, out)

        # 10. secrets never printed
        everything = "".join(r.all_output)
        leaked = [w for w in ("fixture-oauth-", "fixture-refresh-", fx.FIXTURE_SECRET, "code=") if w in everything]
        check("no token, refresh token, secret or code on the console", not leaked, str(leaked))
    finally:
        httpd.shutdown()
        if args.transcript:
            Path(args.transcript).write_text("\n".join(r.all_output).replace(str(scratch), "<scratch>")
                                             .replace(site, "<fixture>"), encoding="utf-8")
        if args.keep:
            print(f"scratch kept: {scratch}")
        else:
            shutil.rmtree(scratch, ignore_errors=True)

    failed = [n for n, ok, _ in results if not ok]
    print(f"canvas_oauth_e2e: {len(results) - len(failed)} of {len(results)} passed")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
