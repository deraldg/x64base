"""The tool shed of the lesson Score the Database Against Codd: python shed.py <command>

  new         make the empty folder that make_shed.dts writes in
  back_door   write one loan for a member who does not exist, with pydottalk and without DotTalk++ (rule 12)
  sqlite      ask SQLite, which comes with Python, four of the same questions

Everything is written to dottalkpp/data/tmp/codd, which git ignores. SQLite works in memory and writes nothing.
"""
import pathlib
import sqlite3
import sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
SHED = ROOT / "dottalkpp/data/tmp/codd/shed"
MODULES = [ROOT / "build-pydottalk/python", ROOT / "build-pydottalk/lean-legacy/python"]
GHOST = {"LOAN": "L99", "MEMBER": "M99", "TOOL": "GHOST SAW", "DAYS": "1"}


def new(shed=SHED):
    # The folder "schemas" makes this a database of its own, with its own catalog.
    (shed / "schemas").mkdir(parents=True, exist_ok=True)
    print(f"ready: {shed}")


def back_door(shed=SHED):
    sys.path[:0] = [str(p) for p in MODULES]
    try:
        import pydottalk
    except ImportError:
        sys.exit(f"Python {sys.version_info.major}.{sys.version_info.minor} finds no pydottalk. The module works only with the Python it was built for.\n"
                 "On Windows, use the project's own: ..\\..\\..\\.venv312\\Scripts\\python.exe shed.py back_door\n"
                 "Not built yet? See docs/manuals/user/pydottalk.md, or read the lesson's saved run instead.")
    loans = pydottalk.Dbf()
    loans.open(str(shed / "LOANS.dbf"))
    before = loans.rec_count()
    loans.append_blank()
    for field, value in GHOST.items():
        loans.set_field(field, value)
    loans.write_current()
    loans.close()
    print(f"loans before: {before}, now: {before + 1}. Nobody asked whether member {GHOST['MEMBER']} exists.")


def attempt(db, sql):
    try:
        rows = db.execute(sql).fetchall()
    except sqlite3.Error as error:
        return f"refused: {error}"
    return rows if rows else "done"


def sqlite():
    db = sqlite3.connect(":memory:")
    db.executescript("""
        CREATE TABLE MEMBERS (MEMBER TEXT PRIMARY KEY, NAME TEXT NOT NULL, TOWN TEXT NOT NULL, PHONE TEXT);
        CREATE TABLE LOANS (LOAN TEXT PRIMARY KEY, MEMBER TEXT NOT NULL REFERENCES MEMBERS (MEMBER), TOOL TEXT NOT NULL);
        CREATE VIEW RIVERTON AS SELECT MEMBER, NAME, PHONE FROM MEMBERS WHERE TOWN = 'RIVERTON';
        INSERT INTO MEMBERS VALUES ('M01', 'ASH NORA', 'RIVERTON', '555-0101'), ('M02', 'BEECH OMAR', 'HILLSIDE', NULL);
    """)
    ghost = "INSERT INTO LOANS VALUES ('L99', 'M99', 'GHOST SAW')"
    print("SQLite", sqlite3.sqlite_version)
    for rule, sql in [("rule  3", "SELECT NAME FROM MEMBERS WHERE PHONE IS NULL"),
                      ("rule  4", "SELECT type, name FROM sqlite_schema WHERE sql IS NOT NULL"),
                      ("rule  6", "UPDATE RIVERTON SET PHONE = '555-0199' WHERE MEMBER = 'M01'"),
                      ("rule 10", ghost),
                      ("rule 10", "DELETE FROM LOANS"),
                      ("rule 10", "PRAGMA foreign_keys = ON"),
                      ("rule 10", ghost)]:
        if "PRAGMA" in sql:
            db.commit()  # the switch does nothing inside a transaction
        print(f"{rule}  {sql}\n         -> {attempt(db, sql)}")


COMMANDS = {"new": new, "back_door": back_door, "sqlite": sqlite}

if __name__ == "__main__":
    if len(sys.argv) != 2 or sys.argv[1] not in COMMANDS:
        sys.exit(__doc__)
    COMMANDS[sys.argv[1]]()
