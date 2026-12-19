#!/usr/bin/env python3
"""Was the engine built before the store, and the catalogs before the engine? Ask the clock.

NAME NOTE, and it is a correction. This was first written as a second
`docpush_preflight.py`, under tools/coordination/, by a steward who did not
check whether one already existed. It did -- tools/fullstack_docs/
docpush_preflight.py, tracked since 2026-08-05, owner member.derald, lane
AIF-088. Two files, one name, one purpose: exactly the R5 defect this same
session spent the day fixing in helpdata_export_dbf.cpp, and exactly what the
--prior-art check added in the same commit exists to prevent. It was never run
on the tool's own name.

The content was complementary, so nothing is thrown away. THAT preflight checks
CONTENT (contract coverage, catalog drift, ASCII). This one checks ORDER (who
was built before what) and is named for it. The one preflight now calls both.

WHY THIS EXISTS. Flush v5 lost cycles to four failures that a transcript cannot
show and a human cannot reliably eyeball. All four are ORDERING facts -- who was
built before what -- and every one of them produced output that looked correct:

  2026-08-12  the store was rebuilt by an exe that PREDATED the dotref commit.
              The transcript was complete, well-formed, and evidence of nothing.
              Cost: a full cycle, plus a wrong theory invented to explain it.

  2026-08-24  CMDHELP BUILD LEGACY and CMDHELP BUILD . <src> were passed as one
              two-element -CommandLines array and ONLY THE FIRST RAN. --script
              is stdin redirection (main.cpp:195-213), so a nested std::cin read
              eats the following line. COMMANDS.dbf moved; HELP_LINE.dbf did
              not. The transcript looked fine. Caught only by comparing mtimes.

  2026-08-24  the exe was built from a DIRTY worktree three commits behind HEAD,
              including another session's uncommitted file, so the store was not
              reproducible from any commit. The banner says so -- "c39d966c
              dirty" -- and nobody read it, because the assertion that would
              have was withdrawn for being unsound and never replaced.

  2026-08-05+ 2,757 HELP_LINE rows carried a blank TOPICKEY, 9.4% of the store,
              through five rebuilds, while CMDHELPCHK said "OK no structural
              issues found" (AIF-126). A single-table gate cannot see a broken
              join.

  2026-12-19  a relink with no source change (the owner's check) made the exe
              newer than a correct store, and "store newer than exe" failed.
              The clock cannot tell that from a stale store. When the store
              carries HELP_PRODUCER_FINGERPRINT.json (help_producer_fingerprint.py
              stamp, run by the driver after each rebuild), the store check is
              decided by CONTENT; the clock rule is the fallback with no record.

Every one is cheap to detect and expensive to miss. This runs in about a second,
reads file times and DBF headers (and, when a fingerprint is recorded, hashes
the mined sources and the store), and needs no engine and no build.

  The last clause used to read "and works in a sandbox that cannot compile".
  Corrected 2026-08-26: THE SANDBOX COMPILES (AIF-130). The virtue here is that
  this check is CHEAP and needs no build -- not that nothing else is possible.

  $py12 tools\\coordination\\help_build_order_check.py         -- direct
  $py12 tools\\fullstack_docs\\docpush_preflight.py           -- THE preflight
  ... --no-git    skip git checks     ... --after    post-rebuild mode
  ... --prior-art "<subject>"   search the lane record before claiming a finding
  ... --store <dir>             check a help.bak-* snapshot instead

Exit codes: 0 all checks pass, 1 a check failed, 2 could not read what it needs.
"""
import argparse
import datetime
import pathlib
import re
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve()
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE.parent))

EXE = ROOT / "build" / "src" / "Release" / "dottalkpp.exe"
HELP = ROOT / "dottalkpp" / "data" / "help"
CATALOGS = ["include/dotref.hpp", "include/foxref.hpp", "include/edref.hpp"]
LEGACY = ["COMMANDS.dbf", "CMD_ARGS.dbf"]
STORE = ["HELP_LINE.dbf", "HELP_TOPIC.dbf"]
# WHAT --prior-art SEARCHES, DECLARED RATHER THAN IMPLIED.
#
# 2026-08-25. This check answered PASS -- "no prior mention of 'sandbox build'"
# -- five times in a row for a subject that has BOTH a dedicated document
# (docs/agents/HANDOFF_CLAUDE_COWORK_SANDBOX_BUILD_2026-08-12.md) and a
# dedicated recall trigger (trigger.work_in_sandbox). It searched three files,
# all inside one lane, and reported the result as though it had searched the
# repository. The agent believed it and was one step from writing a second
# sandbox-build document -- the same R5 two-answers-to-one-question defect this
# very tool's docstring exists to describe.
#
# Two changes, and the second matters more than the first:
#   1. the search now reaches docs/agents/ and the recall graph, which are where
#      cross-session findings and their routing actually live;
#   2. a PASS now NAMES ITS SCOPE. "no mention in N source(s)" is a bounded
#      claim a reader can check. "no prior mention" is an unbounded claim this
#      function was never in a position to make -- a proxy answering a question
#      it cannot reach, which is the family this lane keeps retiring assertions
#      from. Widening the search alone would have fixed today and left the
#      overstatement in place for tomorrow.
PRIOR_ART = ["labtalk/registries/ai_portal_tasks.yaml",
             "labtalk/registries/portal_recall_graph.yaml"]

# (directory, [glob, ...]) -- searched if the directory exists.
PRIOR_ART_TREES = [
    ("docs/maintenance/lanes/full_stack_documentation/runs",
     ["*/NEXT_PUSH_CONTINUATION*", "*/V6_HINTS*"]),
    ("docs/agents", ["*.md"]),
]

PASS, FAIL, WARN, SKIP = "PASS", "FAIL", "WARN", "skip"


class Report:
    def __init__(self):
        self.rows = []

    def add(self, verdict, name, detail, why=None):
        self.rows.append((verdict, name, detail, why))

    def render(self):
        print("build-order check -- %s" % ROOT)
        print()
        for verdict, name, detail, why in self.rows:
            print("  %-5s %-26s %s" % (verdict, name, detail))
            if why and verdict in (FAIL, WARN):
                for line in why.splitlines():
                    print("        %s" % line)
        bad = [r for r in self.rows if r[0] == FAIL]
        print()
        if bad:
            print("RESULT: %d check(s) FAILED -- %s"
                  % (len(bad), ", ".join(r[1] for r in bad)))
        else:
            warns = [r for r in self.rows if r[0] == WARN]
            print("RESULT: clean%s" % (" (%d warning(s))" % len(warns) if warns else ""))
        return 1 if bad else 0


def mtime(p):
    try:
        return p.stat().st_mtime
    except OSError:
        return None


def stamp(t):
    if t is None:
        return "(missing)"
    return datetime.datetime.fromtimestamp(t).strftime("%Y-%m-%d %H:%M:%S")


def gap(a, b):
    """Human-readable signed gap b - a."""
    d = int(abs(b - a))
    unit = "%dm" % (d // 60) if d >= 60 else "%ds" % d
    if d >= 3600:
        unit = "%dh%02dm" % (d // 3600, (d % 3600) // 60)
    return unit


def git(args):
    try:
        out = subprocess.run(["git", "--no-optional-locks"] + args,
                             cwd=str(ROOT), capture_output=True, text=True,
                             timeout=30)
        return out.stdout if out.returncode == 0 else None
    except (OSError, subprocess.SubprocessError):
        return None


# --- the ordering checks ---------------------------------------------------
# Each one encodes a failure that actually happened, named in the docstring.

def check_binding(rep):
    """Is the exe reproducible from a commit? The 2026-08-24 failure."""
    head = git(["rev-parse", "--short", "HEAD"])
    if head is None:
        rep.add(SKIP, "binding", "git unavailable")
        return
    head = head.strip()
    dirty = git(["status", "--porcelain", "-uno"])
    if dirty is None:
        rep.add(SKIP, "binding", "could not read worktree state")
        return
    files = [l[3:] for l in dirty.splitlines() if l.strip()]
    if not files:
        rep.add(PASS, "binding", "worktree clean at %s" % head)
        return
    shown = "\n".join("  %s" % f for f in files[:8])
    if len(files) > 8:
        shown += "\n  ... and %d more" % (len(files) - 8)
    rep.add(WARN, "binding",
            "%d tracked file(s) modified at %s" % (len(files), head),
            "A store built now is NOT reproducible from any commit.\n"
            "Record it as runtime-proven against a WORKTREE, never against HEAD,\n"
            "and re-bind once these land:\n" + shown)


def check_exe_after_catalogs(rep):
    """dotref/foxref/edref are compiled IN. A stale exe publishes the old
    catalog silently. The 2026-08-12 failure."""
    exe = mtime(EXE)
    if exe is None:
        rep.add(FAIL, "exe present", "%s is missing" % EXE.name,
                "Nothing downstream can be trusted without it.")
        return None
    late = []
    for rel in CATALOGS:
        t = mtime(ROOT / rel)
        if t is not None and t > exe:
            late.append((rel, t))
    if late:
        rep.add(FAIL, "exe newer than catalogs",
                "exe %s is OLDER than %d catalog(s)" % (stamp(exe), len(late)),
                "\n".join("%s edited %s -- %s AFTER the exe was built"
                          % (rel, stamp(t), gap(exe, t)) for rel, t in late)
                + "\nThe catalogs are COMPILED IN. Rebuild before rebuilding the\n"
                  "store, or the store publishes the previous catalog and the\n"
                  "transcript will not say so.")
    else:
        rep.add(PASS, "exe newer than catalogs", "exe %s" % stamp(exe))
    return exe


def check_store_after_exe(rep, exe):
    """A store rebuilt by a stale exe looks like evidence and is not.

    CONTENT FIRST, CLOCK AS FALLBACK (2026-12-19). When the store carries a
    HELP_PRODUCER_FINGERPRINT.json, the verdict is by content: the files the
    store is mined from, and the store itself, must hash to what was recorded
    when it was built. A relink that changed no source then passes, which the
    clock alone could not tell apart from a stale store. With no record, the
    clock rule below is the whole check, exactly as before.
    """
    if exe is None:
        return None
    times = {n: mtime(HELP / n) for n in STORE}
    missing = [n for n, t in times.items() if t is None]
    if missing:
        rep.add(FAIL, "store present", "missing %s" % ", ".join(missing))
        return None
    oldest = min(times.values())
    try:
        import help_producer_fingerprint as hpf
        verdict, detail = hpf.compare(ROOT, HELP)
    except ImportError:
        verdict, detail = "NONE", "help_producer_fingerprint.py not importable"
    if verdict == "MATCH":
        later = (" (the exe was relinked %s after the store; no mined input changed)"
                 % gap(oldest, exe)) if oldest < exe else ""
        rep.add(PASS, "store current (content)", detail + later)
        return times
    if verdict == "DIFFER":
        rep.add(FAIL, "store current (content)", detail,
                "The store is not the one built from the sources on disk now.\n"
                "Rebuild it (CMDHELP BUILD LEGACY, then CMDHELP BUILD . src include\n"
                "bindings, as two runs), then record it:\n"
                "  $py12 tools\\coordination\\help_producer_fingerprint.py stamp")
        return times
    if oldest < exe:
        rep.add(FAIL, "store newer than exe",
                "store %s predates exe %s" % (stamp(oldest), stamp(exe)),
                "The store was built by an EARLIER exe than the one on disk.\n"
                "Rebuild the store, or any assertion against it is measuring\n"
                "the previous build. This is the 2026-08-12 failure exactly.")
    else:
        rep.add(PASS, "store newer than exe",
                "store %s, %s after exe" % (stamp(oldest), gap(exe, oldest)))
    return times


def check_legacy_then_store(rep, times):
    """CMDHELP BUILD LEGACY then CMDHELP BUILD . <src>, as TWO separate
    datarun invocations. The 2026-08-24 half-run."""
    if not times:
        return
    legacy = {n: mtime(HELP / n) for n in LEGACY}
    if any(t is None for t in legacy.values()):
        rep.add(WARN, "legacy before store", "LEGACY artifacts missing",
                "CMDHELP BUILD LEGACY has never run against this store.")
        return
    newest_legacy = max(legacy.values())
    oldest_store = min(times.values())
    # Tolerance: a single pass that writes all four within a second or two is
    # fine. Only a store that is MEANINGFULLY older than LEGACY means the second
    # command never ran -- tonight's case was two HOURS older.
    if oldest_store < newest_legacy - 2:
        rep.add(FAIL, "legacy before store",
                "LEGACY %s is %s NEWER than the store %s"
                % (stamp(newest_legacy), gap(oldest_store, newest_legacy),
                   stamp(oldest_store)),
                "CMDHELP BUILD LEGACY ran and CMDHELP BUILD . <src> DID NOT.\n"
                "COMMANDS.dbf and CMD_ARGS.dbf moved; HELP_LINE.dbf and\n"
                "HELP_TOPIC.dbf did not. Almost certainly both were passed in\n"
                "one -CommandLines ARRAY: --script is stdin redirection\n"
                "(main.cpp:195-213), so a nested std::cin read in the first\n"
                "command eats the second line and only the first runs.\n"
                "ONE datarun.ps1 INVOCATION PER HELP-MUTATING COMMAND. Never an\n"
                "array. The transcript of a half-run looks complete.")
    else:
        rep.add(PASS, "legacy before store",
                "LEGACY %s -> store %s (%s later)"
                % (stamp(newest_legacy), stamp(oldest_store),
                   gap(newest_legacy, oldest_store)))


def check_store_integrity(rep):
    """The join no single-table gate can see. AIF-126."""
    try:
        import help_store_check as hsc
    except ImportError:
        rep.add(SKIP, "store integrity", "help_store_check.py not importable")
        return
    try:
        d = hsc.inspect(HELP)
    except (IOError, ValueError) as e:
        rep.add(FAIL, "store integrity", "could not read store: %s" % e)
        return
    problems = []
    if d["blank_key_rows"]:
        problems.append("%d line row(s) with a BLANK TOPICKEY" % d["blank_key_rows"])
    if d["orphan_headers"]:
        problems.append("%d header(s) with no lines" % len(d["orphan_headers"]))
    if d["orphan_lines"]:
        problems.append("%d line key(s) with no header" % len(d["orphan_lines"]))
    if problems:
        rep.add(FAIL, "store integrity", "; ".join(problems),
                "CMDHELPCHK reports OK over exactly this condition -- it checks\n"
                "one table at a time and the defect lives in the JOIN.\n"
                "Full detail: $py12 tools\\coordination\\help_store_check.py")
    else:
        rep.add(PASS, "store integrity",
                "%d topics reachable, every line row names one"
                % d["topics_reachable"])
    if d["pending_and_authoritative"]:
        rep.add(WARN, "status coherence",
                "%d row(s) are STATUS=pending and CONFID=AUTHORITATIVE at once"
                % d["pending_and_authoritative"],
                "The store says the same content is settled and unwritten.")


def check_generation_stamp(rep):
    """The DBF header carries its own build date -- free, and it cannot lie
    about a store that did not rebuild."""
    try:
        import help_store_check as hsc
        line = hsc.read_dbf(HELP / "HELP_LINE.dbf", ["TOPICKEY"])
        topic = hsc.read_dbf(HELP / "HELP_TOPIC.dbf", ["TOPICKEY"])
    except (IOError, ValueError, ImportError) as e:
        rep.add(SKIP, "generation stamp", str(e))
        return
    if line["gen"] != topic["gen"]:
        rep.add(FAIL, "generation stamp",
                "HELP_LINE %s but HELP_TOPIC %s" % (line["gen"], topic["gen"]),
                "The two tables were generated on different days. One rebuild\n"
                "did not reach both.")
    else:
        rep.add(PASS, "generation stamp", "both tables %s" % line["gen"])


def check_prior_art(rep, subject):
    """Twice in v5 a 'discovery' was already written down. Cheapest check
    there is -- but see PRIOR_ART above: it is a BOUNDED search and says so."""
    hits = []
    searched = []

    # WHY ALL-TOKENS AND NOT THE PHRASE. Widening the SOURCES on 2026-08-25 was
    # not enough: --prior-art "sandbox build" still read clean, because the
    # document that answers it is titled "a Cowork sandbox CAN build and run the
    # engine" and the contiguous string "sandbox build" appears nowhere. A
    # substring test on a multi-word subject asks whether someone happened to
    # phrase it your way. That is not the question.
    #
    # The costs here are ASYMMETRIC and the matcher should follow them: a false
    # WARN costs one read, a false PASS costs a duplicate document and the
    # session that writes it. So a line hits when EVERY token is present, in any
    # order. Exact-phrase hits are marked so the reader can still see which is
    # which. For a one-word subject this is identical to the old behaviour.
    tokens = [t for t in re.split(r"[^A-Za-z0-9]+", subject.lower()) if t]

    def scan(path, rel):
        searched.append(rel)
        try:
            text = path.read_text(encoding="latin1")
        except OSError:
            return
        for n, ln in enumerate(text.splitlines(), 1):
            low = ln.lower()
            exact = subject.lower() in low
            if exact or (tokens and all(t in low for t in tokens)):
                hits.append("%s%s:%d  %s"
                            % ("* " if exact else "  ", rel, n, ln.strip()[:100]))

    for rel in PRIOR_ART:
        p = ROOT / rel
        if p.exists():
            scan(p, rel)

    for reldir, globs in PRIOR_ART_TREES:
        base = ROOT / reldir
        if not base.exists():
            continue
        seen = set()
        for g in globs:
            for p in sorted(base.glob(g)):
                if p.is_file() and p not in seen:
                    seen.add(p)
                    scan(p, str(p.relative_to(ROOT)).replace("\\", "/"))

    scope = "%d source(s)" % len(searched)
    if hits:
        rep.add(WARN, "prior art",
                "%d mention(s) of %r already on record (searched %s)"
                % (len(hits), subject, scope),
                "\n".join(hits[:10])
                + ("\n... and %d more" % (len(hits) - 10) if len(hits) > 10 else "")
                + "\n(* = exact phrase; the rest matched every token in any order)"
                + "\nRead these before calling it a discovery.")
    else:
        rep.add(PASS, "prior art",
                "no mention of %r in the %s searched" % (subject, scope),
                "This is a BOUNDED negative, not proof of absence. Searched:\n"
                + "\n".join("  " + r for r in searched)
                + "\nA subject documented anywhere else will read as clean here.")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--after", action="store_true",
                    help="post-rebuild mode: ordering checks are FAILs, not warnings")
    ap.add_argument("--no-git", action="store_true")
    ap.add_argument("--prior-art", metavar="SUBJECT",
                    help="search the lane's own record before claiming a finding")
    ap.add_argument("--store", metavar="DIR", default=None,
                    help="check a different help store (e.g. a help.bak-* snapshot)")
    a = ap.parse_args()

    global HELP
    if a.store:
        HELP = pathlib.Path(a.store)
        if not HELP.is_absolute():
            HELP = ROOT / a.store

    if not ROOT.exists():
        sys.stderr.write("help_build_order_check: cannot find repo root\n")
        return 2

    rep = Report()
    if a.prior_art:
        check_prior_art(rep, a.prior_art)
        return rep.render()

    if not a.no_git:
        check_binding(rep)
    exe = check_exe_after_catalogs(rep)
    times = check_store_after_exe(rep, exe)
    check_legacy_then_store(rep, times)
    check_generation_stamp(rep)
    check_store_integrity(rep)
    return rep.render()


if __name__ == "__main__":
    sys.exit(main())
