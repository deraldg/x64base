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
from company_kit.app_desk import AppEngine, OneAtATime  # noqa: E402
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
    shutil.copytree(ERP / "v2/tables", home / "tables")         # the installed app, and what its launcher writes
    stamp = sorted(backup.stamps(home))[0]
    (data / "tables.stamp").write_text(stamp + "\n", encoding="utf-8")
    spare = home / "spare"
    whole, _made = backup.take(data, spare, "cascade")
    check(_made["protected"] == 0 and not _made["members"], "a fresh copy, before sign-in is set up, is backed up too")
    aside = dbf / "CASCADE_Items.dbf"
    aside.rename(home / "Items.dbf")
    no(lambda: backup.take(data, spare, "cascade"), "a copy without one of the app's tables is refused", "1 table is missing (CASCADE_Items)")
    (home / "Items.dbf").rename(aside)
    empty = home / "empty/data"
    (empty / "dbf").mkdir(parents=True)
    no(lambda: backup.take(empty, spare, "cascade"), "so is one without any table", "no tables")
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
    check(not [*home.glob("data.new*")] and not (data / "work/busy").exists() and not (olds[0] / "work/busy").exists(), "nothing half done is left")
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
    no(lambda: backup.take(data, kept, "cascade"), "and a backup without it is refused when it is made", "6 protected tables do not belong")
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

    def without(name):
        return lambda parts, inside: (parts.pop(name), inside["files"].pop(name))

    def version(stamp, *lost):
        def change(parts, inside):
            inside["stamp"] = stamp
            parts["tables.stamp"] = stamp.encode()
            inside["files"]["tables.stamp"] = hashlib.sha256(stamp.encode()).hexdigest()
            for n in lost:
                del parts[n], inside["files"][n]
        return change

    def no_stamp(*lost):
        def change(parts, inside):
            for n in ("tables.stamp", *lost):
                del parts[n], inside["files"][n]
        return change

    def without_list(parts, inside):
        for n in [n for n in parts if n.startswith("members/")]:
            del parts[n], inside["files"][n]

    for change, what, words in ((out_of_it, "a file that would land elsewhere is refused", "leads out"), (without_list, "a backup without the list of its tables is refused", "do not belong"),
                                (lambda _p, i: i.update(app="other"), "another app's backup is refused", "of the app other"), (lambda p, _i: p.pop("dbf/CASCADE_Items.dbf"), "one that lacks a table is refused", "does not hold"), (without("dbf/CASCADE_Items.dbf"), "one that never had that table is refused", "CASCADE_Items"),
                                (without("members/metadata/identity/SYSROLEPERM.dbf"), "one with half a member list is refused", "SYSROLEPERM"), (no_stamp("dbf/CASCADE_Items.dbf"), "one that lacks a table and the file with its version is refused", "tables.stamp"), (no_stamp(), "so is one that lacks only that file", "tables.stamp"),
                                (lambda _p, i: i.update(stamp="other"), "and one that says two versions", "tables.stamp"), (version(""), "one that does not say its version is refused", "another version"),
                                (version("other"), "one from another version is refused", "another version")):
        made_of(change)
        no(lambda: backup.put_back(bad, data, "cascade"), what, words)
        if words == "tables.stamp":
            no(lambda: backup.put_back(bad, data, "cascade", anyway=True), "and --anyway does not change that", words)
        if "version" not in words:
            code, said = tool("check", bad)
            check(code == 1 and words in said, "and checking it says so", said)
    code, said = tool("check", bad)
    check(code == 0 and "another version" in said, "checking one from another version says that", said)
    check(backup.put_back(bad, data, "cascade", anyway=True)[1] is not None, "another version's goes back with --anyway")
    check({**everything(), "tables.stamp": now["tables.stamp"]} == now and not (home / "escaped.txt").exists() and not [*home.glob("data.new*")], "none of them changed anything else")
    backup.put_back(good, data, "cascade")
    no(lambda: backup.put_back(home / "nothing.zip", data, "cascade"), "a file that is not there is refused", "There is no file")

    # ---- a new version of the app is installed, and its launcher has not run yet
    definition = home / "tables/CASCADE_Items.schema.json"
    was = definition.read_bytes()
    definition.write_bytes(was + b"\n")
    no(lambda: backup.put_back(good, data, "cascade"), "a backup that fits the data but not the installed app is refused", "another version")
    definition.write_bytes(was)

    # ---- two at once
    class Meanwhile:
        """Runs something right before a folder gets another name, or after it."""
        def __init__(self, does, after=False):
            self.does, self.rename, self.once, self.after = does, Path.rename, True, after

        def __enter__(self):
            def rename(path, to):
                first, self.once = self.once, False
                if first and not self.after:
                    self.does()
                done = self.rename(path, to)
                if first and self.after:
                    self.does()
                return done
            Path.rename = rename

        def __exit__(self, *_):
            Path.rename = self.rename

    got, threads = {}, []

    def aside_run(name, does):
        def run():
            try:
                got[name] = does()
            except Exception as wrong:  # noqa: BLE001
                got[name] = wrong
        threads.append(threading.Thread(target=run))
        threads[-1].start()

    def a_step():
        with OneAtATime(data / "work"):
            got["step saw"] = (data / "dbf/CASCADE_Items.dbf").is_file() and everything() == before
            return True

    def everybody():
        aside_run("step", a_step)
        aside_run("second", lambda: backup.put_back(good, data, "cascade"))
        time.sleep(1)
        got["waited"] = "step" not in got and "second" not in got

    for after, when in ((False, "before the data is moved aside"), (True, "after it is moved aside, when there is no data")):
        got.clear()
        threads.clear()
        (data / "notes.txt").write_text("from before")
        olds = set(home.glob("data.old-*"))
        with Meanwhile(everybody, after):
            _c, first_old = backup.put_back(good, data, "cascade")
        for t in threads:
            t.join(60)
        check(got.get("waited") is True, f"{when}, a step and a second restore wait until the swap is over", got)
        check(got.get("step") is True and got.get("step saw") is True, "then the step finds the restored data", got)
        new_olds = set(home.glob("data.old-*")) - olds
        check(isinstance(got.get("second"), tuple) and len(new_olds) == 2 and (first_old / "notes.txt").is_file() and everything() == before, "the second restore is done after it, and both copies from before are kept", got)
        check(not [*home.glob("data.new*")] and not (data / "work/busy").exists() and not [o for o in new_olds if (o / "work/busy").exists()], "nothing half done is left")
    gone = home / "gone"
    for n in range(2):                                      # nothing is there yet, and two restores start
        os.rename(data, gone)
        got.clear()
        threads.clear()
        with Meanwhile(lambda: (aside_run("second", lambda: backup.put_back(good, data, "cascade")), time.sleep(1), got.update(waited="second" not in got)), n == 1):
            said = backup.put_back(good, data, "cascade")
        threads[0].join(60)
        second = got.get("second")
        check(got["waited"] and said[1] is None and isinstance(second, tuple) and second[1] and everything() == before, "without data too, the second restore waits for the first and moves its data aside", got)
        shutil.rmtree(gone)
    with backup.OneRestore(data):
        wait, backup.WAIT = backup.WAIT, 0.2
        try:
            no(lambda: backup.put_back(good, data, "cascade"), "a restore does not wait for ever", "Another backup is being put back")
        finally:
            backup.WAIT = wait
    holder = subprocess.Popen([sys.executable, "-c", f"import sys, time; sys.path.insert(0, {str(ERP.parent)!r}); from company_kit.backup import OneRestore; held = OneRestore({str(data)!r}); held.__enter__(); print('held', flush=True); time.sleep(60)"], stdout=subprocess.PIPE, text=True)
    held = holder.stdout.readline().strip()
    got.clear()
    threads.clear()
    aside_run("second", lambda: backup.put_back(good, data, "cascade"))
    time.sleep(1)
    waited = "second" not in got
    holder.kill()
    holder.wait()
    threads[0].join(60)
    check(held == "held" and waited and isinstance(got.get("second"), tuple) and everything() == before, "a restore in another program is waited for, and one that was cut off holds nobody up", (held, waited, str(got.get("second"))[:200]))
    os.rename(data, home / "gone")
    threads.clear()
    with Meanwhile(lambda: os.rename(home / "gone", data)):
        no(lambda: backup.put_back(good, data, "cascade"), "data that is there all at once is not written over", "Everything is as it was")
    check(everything() == before and not [*home.glob("data.new*")], "and it is whole")

    def failing(path, to):
        if ".new-" in path.name:
            raise OSError(13, "no")
        return really(path, to)
    really, Path.rename = Path.rename, failing
    try:
        no(lambda: backup.put_back(good, data, "cascade"), "a restore that cannot take its place gives the data back", "Everything is as it was")
    finally:
        Path.rename = really
    check(everything() == before and not (data / "work/busy").exists() and not [*home.glob("data.new*")], "and it is as it was")

    # ---- the name of the unfinished file is taken
    mine, token = home / "taken", backup.secrets.token_hex
    mine.mkdir()
    (mine / "cascade-same.part").write_text("somebody else's")
    backup.secrets.token_hex = lambda _n: "same"
    try:
        no(lambda: backup.take(data, mine, "cascade"), "a backup whose unfinished file exists already is refused", "could not be written")
    finally:
        backup.secrets.token_hex = token
    check([p.name for p in mine.iterdir()] == ["cascade-same.part"] and (mine / "cascade-same.part").read_text() == "somebody else's", "and that file is left alone", list(mine.iterdir()))

    # ---- two backups in one second, in one folder
    same, clock = home / "same", backup.dt.datetime
    class Stopped(clock):
        @classmethod
        def now(cls, tz=None):
            return clock(2027, 1, 2, 3, 4, 5)
    backup.dt.datetime = Stopped
    try:
        threads.clear()
        for n in "ab":
            aside_run(n, lambda: backup.take(data, same, "cascade"))
        for t in threads:
            t.join(60)
    finally:
        backup.dt.datetime = clock
    check(sorted(p.name for p in same.iterdir()) == ["cascade-2027-01-02-030405-2.zip", "cascade-2027-01-02-030405.zip"] and all(tool("check", p)[0] == 0 for p in same.iterdir()), "both are made, each under its own name, and nothing else is left", (got.get("a"), got.get("b"), list(same.iterdir())))

    # ---- a step that waited while a backup was put back
    request, answer = data / "work/request.txt", data / "work/answer.txt"
    (data / "work").mkdir(exist_ok=True)
    request.write_text("form=WAITS\ntry=0\nDAY=\n" + f"dbf={dbf.as_posix()}\nlmdb={data.as_posix()}\n", encoding="utf-8")
    step = []
    def press_it():
        step.append(subprocess.Popen([sys.executable, "-I", str(ERP / "v2/work/work.py"), str(request), str(answer)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
        time.sleep(2)
    with Meanwhile(press_it):
        backup.put_back(good, data, "cascade")
    step[0].wait(60)
    said = answer.read_text(encoding="utf-8") if answer.is_file() else "no answer"
    check(said.startswith("NO") and "was put back while this step waited" in said, "a step from before the restore is not done on the restored data", said)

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
