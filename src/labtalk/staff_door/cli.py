"""Command line for the boat company's staff door (AIF-216).

  python src/labtalk/staff_door/cli.py practice            made-up people, no account needed
  python src/labtalk/staff_door/cli.py set-up             asks for the IDs, one by one
  python src/labtalk/staff_door/cli.py set-up --tenant <directory id> --client <application id>
  python src/labtalk/staff_door/cli.py badge P09 <object id>
  python src/labtalk/staff_door/cli.py status
  python src/labtalk/staff_door/cli.py open                the real door, with Microsoft Entra

Both doors use the same address, http://localhost:5002, so only one can be open at a time.
"""

from __future__ import annotations

import argparse
import socket
import sys
import threading
from pathlib import Path

if __package__:
    from . import settings
else:  # direct execution: python src/labtalk/staff_door/cli.py
    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
    from labtalk.staff_door import settings

HOST = "127.0.0.1"          # not an option on purpose
DOOR_PORT, PRACTICE_PORT = 5002, 5003
SHOWCASE = (("P09", "Noor Tamsett"), ("P07", "Greta Stonwick"), ("P02", "Tobias Dunlark"), ("P14", "Emeric Sallowfield"))


def port_is_free(port: int) -> bool:
    """Ask, do not just bind: Windows lets two servers share a port and picks one."""
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.settimeout(1)
        return s.connect_ex((HOST, port)) != 0


def need_free(*ports: int) -> None:
    for port in ports:
        if not port_is_free(port):
            raise SystemExit(f"STOP: something already answers on port {port}. Only one door, practice or real, can be open at a time.")


def ask_id(question: str, again: str = "") -> str:
    """One ID from the keyboard. Enter alone keeps `again`; a typing mistake is asked again."""
    while True:
        text = input(f"{question}{' (Enter keeps the saved one)' if again else ''}: ").strip()
        if not text and again:
            return again
        try:
            return settings.an_id(text, "that")
        except SystemExit as stop:
            print(str(stop).removeprefix("STOP: "))


def ask_all(cfg: dict) -> dict:
    """Ask for the directory, the app and the four made-up workers. Nothing is saved before the last answer."""
    print("Your answers are kept on this machine, outside the repository. The IDs are in entra.microsoft.com.\n"
          "Your app's Overview page shows the first two; each user's page shows an Object ID.")
    tenant = ask_id("Directory (tenant) ID", cfg.get("tenant", ""))
    client = ask_id("Application (client) ID", cfg.get("client", "") if cfg.get("tenant") == tenant else "")
    saved = {p: o for o, p in cfg.get("badges", {}).items()} if cfg.get("tenant") == tenant else {}
    badges: dict[str, str] = {}
    for person, name in SHOWCASE:
        oid = ask_id(f"Object ID of {name}", saved.get(person, ""))
        while oid in badges or oid in (tenant, client):
            print("that ID was already used for something else")
            oid = ask_id(f"Object ID of {name}")
        badges[oid] = person
    others = {o: p for p, o in saved.items() if p not in badges.values() and o not in badges}
    return {"tenant": tenant, "client": client, "badges": {**others, **badges}}


def serve(app, port: int) -> None:
    from werkzeug.serving import make_server
    make_server(HOST, port, app, threaded=True).serve_forever()


def practice_door(slips, door_port: int = DOOR_PORT, practice_port: int = PRACTICE_PORT, name: str = "localhost"):
    from labtalk.staff_door import app, practice
    base = f"http://{name}:{door_port}"
    # By number: Windows tries IPv6 first for "localhost", about 2 seconds for each call the door makes.
    pretend = practice.Service(f"http://{HOST}:{practice_port}")
    door = app.create_app(app.SignInService(pretend.door(), practice=True), practice.BADGES, slips, base)
    return door, practice.create_practice(pretend, base + "/answer"), pretend


def real_door(cfg: dict, slips, door_port: int = DOOR_PORT):
    from labtalk.staff_door import app, note
    if not cfg.get("tenant") or not cfg.get("client"):
        raise SystemExit("STOP: the real door is not set up. Run set-up first, or try: practice")
    tenant, client = settings.an_id(cfg["tenant"], "tenant"), settings.an_id(cfg["client"], "client")
    door = note.Door(issuer=f"{settings.ENTRA}{tenant}/v2.0", tenant=tenant, client=client)
    badges = {f"{tenant}/{oid}": person for oid, person in cfg.get("badges", {}).items()}
    return app.create_app(app.SignInService(door, practice=False), badges, slips, f"http://localhost:{door_port}")


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(prog="staff_door", description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--db", type=Path, help="another year's s4style_erp.sqlite")
    sub = ap.add_subparsers(dest="what", required=True)
    sub.add_parser("practice")
    sub.add_parser("open")
    sub.add_parser("status")
    s = sub.add_parser("set-up")
    s.add_argument("--tenant")
    s.add_argument("--client")
    b = sub.add_parser("badge")
    b.add_argument("person")
    b.add_argument("object_id")
    a = ap.parse_args(argv)
    cfg = settings.load()

    if a.what == "set-up" and not (a.tenant or a.client):
        print(f"saved in {settings.save(ask_all(cfg))}")
        return 0
    if a.what == "set-up":
        if not (a.tenant and a.client):
            ap.error("set-up needs both --tenant and --client, or neither")
        tenant = settings.an_id(a.tenant, "--tenant")
        kept = cfg.get("badges", {}) if cfg.get("tenant") == tenant else {}      # a badge is good in one directory
        print(f"saved in {settings.save({'tenant': tenant, 'client': settings.an_id(a.client, '--client'), 'badges': kept})}")
        return 0
    if a.what == "status":
        print(f"settings: {settings.home()}")
        print(f"real door: {'set up' if cfg.get('client') else 'not set up'}, badges for {', '.join(sorted(cfg.get('badges', {}).values())) or 'nobody'}")
        print(f"now: {'closed' if port_is_free(DOOR_PORT) else f'something answers on port {DOOR_PORT}'}")
        return 0

    from labtalk.staff_door.slips import Slips
    slips = Slips(a.db)
    if a.what == "badge":
        if slips.job(a.person) is None:
            raise SystemExit(f"STOP: nobody called {a.person} works here")
        oid = settings.an_id(a.object_id, "the object id")
        badges = {o: p for o, p in cfg.get("badges", {}).items() if p != a.person}
        settings.save({**cfg, "badges": {**badges, oid: a.person}})
        print(f"{a.person} has a badge")
        return 0
    if a.what == "practice":
        need_free(DOOR_PORT, PRACTICE_PORT)
        door, pretend, _ = practice_door(slips)
        threading.Thread(target=serve, args=(pretend, PRACTICE_PORT), daemon=True).start()
        print(f"PRACTICE staff door: http://localhost:{DOOR_PORT}   (Ctrl+C closes it)", flush=True)
    else:
        need_free(DOOR_PORT)
        door = real_door(cfg, slips)
        print(f"Staff door, signing in with Microsoft Entra: http://localhost:{DOOR_PORT}   (Ctrl+C closes it)", flush=True)
    try:
        serve(door, DOOR_PORT)
    except KeyboardInterrupt:
        print("closed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
