#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cli
# layer: test
# owns: end-to-end test of GOOGLE against the stand-in server (AIF-223)
# project: project.x64base.runtime
# lane: google_command
# owner: member.derald
# status: candidate
# entry: python dottalkpp/tools/google/google_e2e.py --exe <dottalkpp>
"""Drive the real dottalkpp through GOOGLE against fake_google.py, playing the
browser's part with urllib.

Everything runs in a scratch folder. No Google account, no Google address, and
nothing of the user's own GOOGLE files is read or written.

Exit 0 when every case passes, 1 otherwise; prints one line per case.
"""
from __future__ import annotations

import argparse
import datetime as dt
import json
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import urllib.error
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import fake_google as fg  # noqa: E402


class _NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):  # noqa: ANN002, ANN003
        return None


OPENER = urllib.request.build_opener(_NoRedirect, urllib.request.ProxyHandler({}))
DIRECT = urllib.request.build_opener(urllib.request.ProxyHandler({}))


def browser(url: str, mode: str) -> None:
    if mode == "deny":
        url += "&x_fake=deny"
    try:
        OPENER.open(url, timeout=10)
        return
    except urllib.error.HTTPError as e:
        loc = e.headers.get("Location", "")
    if mode == "badstate":
        loc = loc.replace("state=", "state=forged")
    try:
        DIRECT.open(loc, timeout=10).read()
    except urllib.error.URLError:
        pass


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--exe", required=True)
    ap.add_argument("--transcript", metavar="FILE")
    args = ap.parse_args()
    exe = Path(args.exe).resolve()
    if not exe.exists():
        print(f"google_e2e: SKIPPED -- {exe} does not exist")
        return 0

    httpd, st, base = fg.serve()
    scratch = Path(tempfile.mkdtemp(prefix="google_e2e_"))
    data, state = scratch / "data", scratch / "state"
    (data / "dbf").mkdir(parents=True)
    good = scratch / "client_secret_fake.json"
    good.write_text(json.dumps({"installed": {
        "client_id": fg.CLIENT_ID, "client_secret": fg.CLIENT_SECRET,
        # An address in the file must never be used.
        "auth_uri": "http://127.0.0.1:1/evil", "token_uri": "http://127.0.0.1:1/evil"}}))
    web = scratch / "web.json"
    web.write_text(json.dumps({"web": {"client_id": fg.CLIENT_ID}}))
    env0 = dict(os.environ)
    env0.update({"X64BASE_GOOGLE_STATE": str(state), "X64BASE_GOOGLE_TEST_BASE": base,
                 "DOTTALK_ALLOW_HOST_COMMANDS": "1", "DOTTALK_ALLOW_NETWORK": "1", "TZ": "America/Los_Angeles",
                 "NO_PROXY": "127.0.0.1,localhost", "no_proxy": "127.0.0.1,localhost"})
    every: list[str] = []
    results: list[tuple[str, bool]] = []

    def run(lines: list[str], browse: str | None = None, env: dict | None = None) -> str:
        path = scratch / "case.dts"
        path.write_text("\n".join(["USER LOGIN member.derald", "SET TALK OFF"] + lines) + "\n", encoding="ascii")
        proc = subprocess.Popen([str(exe), "--script", str(path)], cwd=data, env={**env0, **(env or {})},
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8",
                                errors="replace")
        stop = threading.Timer(120, proc.kill)
        stop.start()
        out = []
        assert proc.stdout is not None
        for line in proc.stdout:
            out.append(line)
            if browse and "/o/oauth2/v2/auth?" in line:
                threading.Thread(target=browser, args=(line.strip(), browse), daemon=True).start()
        proc.wait()
        stop.cancel()
        every.append("".join(out))
        return every[-1]

    def check(name: str, ok: bool, detail: str = "") -> None:
        results.append((name, ok))
        print(("PASS  " if ok else "FAIL  ") + name + ("" if ok else f"\n{detail}"))

    day = dt.date.today() + dt.timedelta(days=5)
    d = day.isoformat()
    d1 = (day + dt.timedelta(days=1)).isoformat()
    d2 = (day + dt.timedelta(days=2)).isoformat()
    make = ["CREATE X64 GEVENTS (EVKEY C(20), TITLE C(60), STARTS C(16), ENDS C(16), PLACE C(40), NOTE C(80))",
            f"SQLSEL INSERT INTO GEVENTS (EVKEY, TITLE, STARTS, ENDS, PLACE, NOTE) VALUES ('V1', 'Plant the beans', '{d}', '', 'North bed', 'Bring string')",
            f"SQLSEL INSERT INTO GEVENTS (EVKEY, TITLE, STARTS, ENDS, PLACE, NOTE) VALUES ('V2', 'Club supper', '{d} 18:30', '{d} 20:00', '', '')",
            f"SQLSEL INSERT INTO GEVENTS (EVKEY, TITLE, STARTS, ENDS, PLACE, NOTE) VALUES ('V3', 'Seed fair', '{d1}', '{d2}', 'Hall', '')"]
    use, close = "USE GEVENTS", "USE"

    try:
        out = run(["GOOGLE STATUS", "GOOGLE AUTH NOBROWSER WAIT 10"])
        if "http client : none" in out:
            print("google_e2e: SKIPPED -- this build has no HTTP client (libcurl)")
            return 0
        check("STATUS and AUTH before a client say what to do", "no client yet" in out and "AUTH: no client yet" in out, out)
        out = run([f"GOOGLE CLIENT SET FROM {web}"])
        check("a web client is refused", "type Desktop app" in out, out)
        out = run([f"GOOGLE CLIENT SET FROM {good}", "GOOGLE STATUS"])
        check("CLIENT SET keeps the client", "CLIENT SET: client stored" in out and "client      : stored" in out, out)
        out = run(["GOOGLE AUTH NOBROWSER WAIT 10"], env={"DOTTALK_ALLOW_NETWORK": "0"})
        check("network off: AUTH refused", "network is off" in out and not st.log, out)
        out = run(["GOOGLE STATUS"], env={"X64BASE_GOOGLE_TEST_BASE": "https://example.com"})
        check("the test address must be this machine", "accepts only a loopback address" in out, out)
        out = run(["GOOGLE AUTH NOBROWSER WAIT 30"], "deny")
        check("Cancel in the browser changes nothing", "access_denied" in out and "nothing changed" in out, out)
        out = run(["GOOGLE AUTH NOBROWSER WAIT 30"], "badstate")
        check("a forged answer is refused", "does not belong to this sign-in" in out and not st.refresh, out)

        out = run(["GOOGLE AUTH NOBROWSER WAIT 30", "GOOGLE ME", *make, use, "GOOGLE PUT CAL"], "ok")
        check("AUTH signs in, ME says who", f"AUTH: signed in as {fg.EMAIL}" in out and f"ME: {fg.EMAIL}" in out, out)
        check("PUT CAL without the permission says what to run", "GOOGLE AUTH FOR CAL" in out and not st.calendars, out)
        st.untick_calendar = True
        out = run(["GOOGLE AUTH FOR CAL NOBROWSER WAIT 30"], "ok")
        check("an unticked calendar box is noticed", "calendar box was not ticked" in out, out)
        st.untick_calendar = False
        out = run(["GOOGLE AUTH FOR CAL NOBROWSER WAIT 30", "GOOGLE STATUS"], "ok")
        check("AUTH FOR CAL gives the permission", "calendar permission given" in out and "allowed, GOOGLE's own" in out, out)

        n = len(st.log)
        out = run([use, "GOOGLE PUT CAL CHECK CALENDAR Garden club"])
        check("CHECK shows the rows and sends nothing",
              f"{d} all day  Plant the beans  (North bed)" in out and "3 event(s)" in out and len(st.log) == n, out)
        out = run([use, "GOOGLE PUT CAL CALENDAR Garden club"])
        cal = next(iter(st.calendars.values()), {"events": {}, "summary": ""})
        ev = {e["summary"]: e for e in cal["events"].values()}
        check("PUT CAL makes the calendar and 3 events",
              "Garden club (new calendar): 3 added, 0 changed, 0 removed, 0 already right" in out
              and cal["summary"] == "Garden club" and len(ev) == 3, out)
        check("a day is all day, with its place and note",
              ev["Plant the beans"]["start"] == {"date": d} and ev["Plant the beans"]["end"] == {"date": d1}
              and ev["Plant the beans"]["location"] == "North bed" and ev["Plant the beans"]["description"] == "Bring string",
              str(ev["Plant the beans"]))
        check("the last day of a longer event is included",
              ev["Seed fair"]["end"] == {"date": (day + dt.timedelta(days=3)).isoformat()}, str(ev["Seed fair"]))
        if os.name != "nt":   # TZ above sets the zone only outside Windows
            from zoneinfo import ZoneInfo
            z = ZoneInfo("America/Los_Angeles")
            t = dt.datetime(day.year, day.month, day.day, 18, 30, tzinfo=z).astimezone(dt.timezone.utc)
            check("a local time becomes the right moment",
                  ev["Club supper"]["start"] == {"dateTime": t.strftime("%Y-%m-%dT%H:%M:%SZ")}, str(ev["Club supper"]))
        out = run([use, "GOOGLE PUT CAL CALENDAR Garden club"])
        check("the same rows again change nothing",
              "0 added, 0 changed, 0 removed, 3 already right" in out and len(st.calendars) == 1, out)

        cal["events"]["byhand1"] = {"id": "byhand1", "status": "confirmed", "summary": "Typed in Google",
                                    "start": {"date": d}, "end": {"date": d1}}
        out = run([use, "SQLSEL UPDATE GEVENTS SET TITLE = 'Plant the peas' WHERE EVKEY = 'V1'", "SQLSEL DELETE FROM GEVENTS WHERE EVKEY = 'V3'",
                   f"SQLSEL INSERT INTO GEVENTS (EVKEY, TITLE, STARTS, ENDS, PLACE, NOTE) VALUES ('V4', 'Water', '{d}', '', '', '')", use, "GOOGLE PUT CAL CALENDAR Garden club"])
        live = sorted(e["summary"] for e in cal["events"].values() if e["status"] != "cancelled")
        check("one added, one changed, one removed", "1 added, 1 changed, 1 removed, 1 already right" in out, out)
        check("an event typed in Google is left alone", live == ["Club supper", "Plant the peas", "Typed in Google", "Water"], str(live))
        out = run([use, f"SQLSEL INSERT INTO GEVENTS (EVKEY, TITLE, STARTS, ENDS, PLACE, NOTE) VALUES ('V3', 'Seed fair', '{d1}', '{d2}', 'Hall', '')", use,
                   "GOOGLE PUT CAL CALENDAR Garden club", "GOOGLE LIST CAL CALENDAR Garden club"])
        check("a removed event can come back", "1 added, 0 changed, 0 removed, 3 already right" in out, out)
        check("LIST CAL reads them back, in local time", "5 event(s) in Garden club" in out and "Plant the peas" in out
              and (os.name == "nt" or f"{d} 18:30    Club supper" in out), out)

        st.busy = 2
        out = run(["GOOGLE LIST CAL CALENDAR Garden club"])
        check("'slow down' is waited out", "5 event(s)" in out and st.busy == 0, out)
        st.access.clear()
        st.expires_in = 30    # inside the margin: every call renews
        out = run([use, "GOOGLE PUT CAL CALENDAR Garden club"])
        check("an old token is renewed", "4 already right" in out, out)
        st.expires_in = 3600

        out = run([use, "SET FILTER TO EVKEY = 'nothing'", "GOOGLE PUT CAL CALENDAR Garden club"])
        check("no rows: refused, nothing removed", "add EMPTYOK" in out
              and sum(e["status"] != "cancelled" for e in cal["events"].values()) == 5, out)
        out = run(["CREATE X64 GBAD (EVKEY C(5), TITLE C(20), STARTS C(16))",
                   "SQLSEL INSERT INTO GBAD (EVKEY, TITLE, STARTS) VALUES ('B1', 'Ok', '2027-02-01')", "SQLSEL INSERT INTO GBAD (EVKEY, TITLE, STARTS) VALUES ('B2', 'Wrong', '2027-02-30')",
                   "USE GBAD", "GOOGLE PUT CAL CALENDAR Garden club"])
        check("one bad row: nothing is sent", "row 2: STARTS is not a date or time; nothing sent" in out, out)

        out = run(["CREATE X64 GOTHER (EVKEY C(5), TITLE C(20), STARTS D)", "SQLSEL INSERT INTO GOTHER (EVKEY, TITLE, STARTS) "
                   f"VALUES ('V1', 'Another table', '{d}')", "GOOGLE PUT CAL CALENDAR Garden club"])
        check("another table shares the calendar and removes nothing",
              "1 added, 0 changed, 0 removed, 0 already right" in out
              and sum(e["status"] != "cancelled" for e in cal["events"].values()) == 6, out)

        st.calendars.clear()
        out = run([use, "GOOGLE PUT CAL CALENDAR Garden club"])
        check("a calendar removed in Google is made again", "(new calendar): 4 added" in out and len(st.calendars) == 1, out)

        kept = dict(st.refresh)
        st.refresh.clear()
        out = run(["GOOGLE ME"])
        check("an ended sign-in says run AUTH", "invalid_grant" in out and "run GOOGLE AUTH" in out, out)
        st.refresh.update(kept)
        out = run(["GOOGLE LOGOUT", "GOOGLE STATUS", "GOOGLE ME"])
        check("LOGOUT revokes at Google and here", "revoked at Google" in out and "not signed in" in out
              and ("POST", "/revoke", 200) in st.log, out)
        out = run(["GOOGLE AUTH FOR CAL NOBROWSER WAIT 30", use, "GOOGLE PUT CAL CALENDAR Garden club"], "ok")
        check("after LOGOUT and AUTH the same calendar is used", "4 already right" in out and len(st.calendars) == 1, out)

        text = "".join(every)
        check("no secret or token on the console",
              not any(w in text for w in (fg.CLIENT_SECRET, "fake-refresh-", "fake-access-")), "a secret was printed")
        if os.name != "nt":
            files = list(state.glob("google-test.*"))
            check("the files are this user's only", len(files) == 3 and all((f.stat().st_mode & 0o77) == 0 for f in files), str(files))
    finally:
        httpd.shutdown()
        shutil.rmtree(scratch, ignore_errors=True)
    if args.transcript:
        Path(args.transcript).write_text("\n".join(every).replace(str(scratch), "<scratch>").replace(base, "<stand-in>")
                                         .replace(str(exe.parent), "<build>").replace("\x1b[32m", ""),
                                         encoding="utf-8")
    bad = [n for n, ok in results if not ok]
    print(f"google_e2e: {len(results) - len(bad)} of {len(results)} passed")
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
