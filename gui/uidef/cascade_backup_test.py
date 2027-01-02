#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: the check that a backup of Cascade V2 holds its tables and its member list together, and that putting it back gives both again
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: dottalkpp/data/systems/cascade_erp/v2/README.md, "Backing up"
"""Is a backup of Cascade V2 good when it is needed?

    python cascade_backup_test.py build/src/dottalkpp     on an empty data folder of its own
"""
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DATA, ERP = ROOT / "dottalkpp/data", ROOT / "dottalkpp/data/systems/cascade_erp"
sys.path.insert(0, str(ERP / "scripts"))
from cascade_rights import PROTECTED, Keyholder  # noqa: E402
from cascade_signed_in import MINE, press, set_up, sign  # noqa: E402
from company_kit import backup  # noqa: E402
from company_kit.app_desk import AppEngine  # noqa: E402
from company_kit.steps import Refused  # noqa: E402

TOOL, failures = ERP / "v2/work/backup.py", 0


def check(ok, what, wrong=""):
    global failures
    print(("PASS " if ok else "FAIL ") + what + ("" if ok or not wrong else f"\n     {wrong}"))
    failures += 0 if ok else 1


def refused(does, *words):
    try:
        return f"it was done: {does()}"
    except Refused as no:
        return "" if all(w in str(no) for w in words) else str(no)


def no(does, what, *words):
    wrong = refused(does, *words)
    check(not wrong, what, wrong)


program = Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as tmp:
    home = Path(tmp).resolve()
    data, dbf, kept = home / "data", home / "data/dbf", home / "backups"
    dbf.mkdir(parents=True)
    os.environ["UIDEF_ENGINE"] = str(program)

    def dottalkpp(*lines):
        script = home / "lines.dts"
        script.write_text("\n".join([f"SET PATH {s} {dbf.as_posix()}" for s in ("DBF", "INDEXES", "TMP")] + [f"SET PATH LMDB {data.as_posix()}", *lines]) + "\n", encoding="utf-8")
        return subprocess.run([str(program), "--script", str(script)], cwd=DATA, stdin=subprocess.DEVNULL, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=180).stdout

    def ask(question):
        engine = AppEngine(Keyholder.T, DATA, program, dbf.as_posix(), data.as_posix(), False)
        try:
            return engine.ask(question)
        finally:
            engine.close()

    def tool(*args):
        ran = subprocess.run([sys.executable, str(TOOL), "--data", str(data), *map(str, args)], capture_output=True, text=True, encoding="utf-8", timeout=120)
        return ran.returncode, ran.stdout + ran.stderr

    def everything():
        return {n: hashlib.sha256(p.read_bytes()).hexdigest() for n, p in backup.found(data)[0].items()}

    dottalkpp("DOTSCRIPT systems/cascade_erp/v2/tables/cascade_v2_tables.dts")
    limit = "SELECT Limit_Amount FROM CASCADE_Role_Rights WHERE Role_ID = 6 ORDER BY Role_Right_ID"

    # ---- who may
    first, said = press(home, "BACKUP")
    check(first == "NO" and "Nobody can sign in yet" in said, "without a member list nobody makes a backup in the app", said)
    first, said = set_up(home)
    check(first == "OK", "sign-in is set up", said)
    sign(home, 14)
    first, said = press(home, "BACKUP")
    check(first == "NO" and not kept.exists(), "somebody without the right to set up companies does not make one", said)
    sign(home, 1)
    first, said = press(home, "BACKUP", only_try=1)
    check(first == "OK" and not kept.exists(), "trying it writes nothing", said)
    for folder, words in (("backups", "whole path"), (home / "not/there", "cannot be used"), (data / "dbf", "outside")):
        first, said = press(home, "BACKUP", fields=dict(FOLDER=folder))
        check(first == "NO" and words in said, f"a folder that is no good is refused: {words}", said)

    # ---- the form
    (data / "papers").mkdir(exist_ok=True)
    (data / "papers/a paper.html").write_text("<p>paper", encoding="utf-8")
    for d in ("CASCADE_Items.cdx.d", "CASCADE_Items.kix", "logs"):
        (data / d).mkdir()
        (data / d / "data.mdb").write_bytes(b"x")
    before, limits = everything(), ask(limit)
    first, said = press(home, "BACKUP")
    files = sorted(kept.glob("*"))
    check(first == "OK" and len(files) == 1 and files[0].name in said and "with the member list" in said, "the form makes one file", said)
    good = files[0]
    with zipfile.ZipFile(good) as z:
        names, contents = set(z.namelist()), json.loads(z.read("BACKUP.json"))
    check(contents["files"] == before, "it holds every file as it was", set(contents["files"].items()) ^ set(before.items()))
    check({"members/metadata/identity/SYSUSER.dbf", "dbf/CASCADE_Role_Rights.dbf", "papers/a paper.html"} <= names and not [n for n in names if ".cdx.d/" in n or ".kix/" in n or n.startswith(("logs/", "work/"))], "the list, the tables and the papers, without indexes and logs")
    check(contents["protected"] == len(PROTECTED), "it says how many tables are protected", contents["protected"])
    check(os.name == "nt" or good.stat().st_mode & 0o077 == 0, "nobody else on this computer may read the file")
    logged = ask("SELECT Employee_ID, Paper FROM CASCADE_Step_Log WHERE Form_ID = 'BACKUP'")
    check([(int(n), paper) for n, paper in logged] == [(1, good.name[:24])], "the step log says who made it, and which", logged)
    code, said = tool("check", good)
    check(code == 0 and "This backup is good" in said, "checking it says that it is good", said)

    # ---- putting it back: the tables and the list of that day
    first, said = press(home, "LIMIT", fields=dict(ROLE=6, RIGHT=1, AMOUNT=123))
    check(first == "OK" and ask(limit) != limits, "a limit is changed after the backup", said)
    os.environ.update(UIDEF_WHO="", UIDEF_SECRET="")
    first, said = press(home, "WHOAMI", fields=dict(WHO=1), PASSWORD=MINE, NEW="another-password", NEW2="another-password")
    check(first == "OK", "and a password", said)
    changed = everything()
    code, said = tool("restore", good)
    olds = sorted(home.glob("data.old-*"))
    check(code == 0 and "Put back" in said and everything() == before, "putting it back gives every file as it was", said)
    check(len(olds) == 1 and (olds[0] / "papers/a paper.html").is_file() and hashlib.sha256((olds[0] / "dbf/CASCADE_Role_Rights.dbf").read_bytes()).hexdigest() == changed["dbf/CASCADE_Role_Rights.dbf"], "what was there is moved aside whole")
    check(not (home / "data.new").exists() and not (data / "work/busy").exists() and not (olds[0] / "work/busy").exists(), "nothing half done is left")
    check(ask(limit) == limits, "the limit is the old one again")
    check(press(home, "WHOAMI", fields=dict(WHO=1), PASSWORD="another-password")[0] == "NO" and press(home, "WHOAMI", fields=dict(WHO=1), PASSWORD=MINE)[0] == "OK", "so is the password")

    # ---- the protected tables still know their list
    path = (dbf / "CASCADE_Role_Rights.dbf").as_posix()
    said = dottalkpp(f"SET PATH DATA {(data / 'members').as_posix()}", f'USER TABLE SHOW "{path}"', "USE CASCADE_Role_Rights", "GO 1", "REPLACE Limit_Amount WITH 9999999", "CLOSE ALL")
    check("change cascade.roles" in said and ask(limit) == limits, "somebody who is not signed in still cannot change a protected table", said[-400:])
    sign(home, 1)
    first, said = press(home, "LIMIT", fields=dict(ROLE=6, RIGHT=1, AMOUNT=77))
    check(first == "OK" and 77.0 in [float(r[0]) for r in ask(limit)], "and who gives roles still can", said)

    # ---- the member list is lost
    shutil.move(data / "members", home / "lost")
    first, said = press(home, "LIMIT", fields=dict(ROLE=6, RIGHT=1, AMOUNT=78))
    check(first == "NO", "without the list nobody does a step", said)
    no(lambda: backup.take(data, kept, "cascade"), "and a backup without it is refused when it is made", f"{len(PROTECTED)} protected tables do not belong")
    first, said = set_up(home)
    check(first != "OK", "a new list does not take over the old one's tables", said)
    no(lambda: backup.take(data, kept, "cascade"), "nor is a backup with another list made", "do not belong to its member list")
    code, said = tool("restore", good)
    sign(home, 1)
    first, more = press(home, "LIMIT", fields=dict(ROLE=6, RIGHT=1, AMOUNT=79))
    check(code == 0 and first == "OK", "putting a backup back brings the list, and the steps work again", said + more)
    shutil.rmtree(data)
    code, said = tool("restore", good)
    check(code == 0 and everything() == before, "it also works when all the data is gone", said)

    # ---- files that are no good
    bad, now = home / "bad.zip", everything()
    whole = good.read_bytes()
    bad.write_bytes(whole[:len(whole) // 2])
    no(lambda: backup.put_back(bad, data, "cascade"), "half a file is refused", "damaged")
    middle = bytearray(whole)
    middle[len(whole) // 3] ^= 0xFF
    bad.write_bytes(middle)
    no(lambda: backup.put_back(bad, data, "cascade"), "a file with one wrong byte is refused", "damaged")

    def made_of(change):
        with zipfile.ZipFile(good) as z:
            parts = {n: z.read(n) for n in z.namelist()}
        inside = json.loads(parts["BACKUP.json"])
        change(parts, inside)
        parts["BACKUP.json"] = json.dumps(inside).encode()
        with zipfile.ZipFile(bad, "w") as z:
            for n, b in parts.items():
                z.writestr(n, b)

    def out_of_it(parts, inside):
        parts["../escaped.txt"] = b"x"
        inside["files"]["../escaped.txt"] = hashlib.sha256(b"x").hexdigest()

    def without_list(parts, inside):
        for n in [n for n in parts if n.startswith("members/")]:
            del parts[n], inside["files"][n]

    for change, what, words in ((out_of_it, "a file that would land elsewhere is refused", "leads out"), (without_list, "a backup without the list of its tables is refused", "do not belong"),
                                (lambda _p, i: i.update(app="other"), "another app's backup is refused", "of the app other"), (lambda p, _i: p.pop("dbf/CASCADE_Items.dbf"), "one that lacks a table is refused", "does not hold"),
                                (lambda _p, i: i.update(stamp="other"), "one from another version is refused", "another version")):
        made_of(change)
        no(lambda: backup.put_back(bad, data, "cascade"), what, words)
    check(backup.put_back(bad, data, "cascade", anyway=True)[1] is not None, "another version's goes back with --anyway")
    check(everything() == now and not (home / "escaped.txt").exists() and not (home / "data.new").exists(), "none of them changed anything")
    no(lambda: backup.put_back(home / "nothing.zip", data, "cascade"), "a file that is not there is refused", "There is no file")

    # ---- one moment
    lock = dbf / "CASCADE_Items.dbf.lock"
    for name in (lock, lock.with_name(lock.name + ".pending"), dbf / "CASCADE_Items.dbf.tbj"):
        name.write_text("x")
        no(lambda: backup.take(data, kept, "cascade", wait=0.3), f"while {name.name} is there nothing is saved", "CASCADE_Items")
        no(lambda: backup.put_back(good, data, "cascade", wait=0.3), "and nothing is put back", "CASCADE_Items")
        name.unlink()
    (data / "notes").mkdir()
    (data / "notes/n.txt").write_text("0")
    stop = threading.Event()

    def keep_writing():
        n = 0
        while not stop.is_set():
            n += 1
            (data / "notes/n.txt").write_text(str(n))
            time.sleep(0.005)

    writer = threading.Thread(target=keep_writing)
    writer.start()
    try:
        no(lambda: backup.take(data, kept, "cascade"), "a folder that somebody keeps changing is not saved", "keeps changing")
    finally:
        stop.set()
        writer.join()
    check([p.name for p in kept.glob("*")] == [good.name], "no half backup is left", list(kept.glob("*")))
    if os.name != "nt":
        (data / "notes/link").symlink_to(home / "lost")
        no(lambda: backup.take(data, kept, "cascade"), "a link is refused", "link")
        (data / "notes/link").unlink()
    (data / "work/busy").mkdir(parents=True)
    threading.Timer(1.0, (data / "work/busy").rmdir).start()
    start = time.monotonic()
    code, said = tool("make", home / "second")
    check(code == 0 and time.monotonic() - start > 0.9 and len(list((home / "second").glob("*.zip"))) == 1, "a step that is running is waited for", said)

print(f"{failures} failed" if failures else "ALL PASS")
raise SystemExit(1 if failures else 0)
