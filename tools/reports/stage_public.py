#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: reports
# layer: tool
# owns: rebuilds the reports in public mode and stages them to the website
# project: project.x64base.runtime
# lane: AIF-084
# owner: member.derald
# status: candidate
# entry: python tools/reports/stage_public.py [--check | --write]
# invoked_by: tools/fullstack_docs/website_matrix_check.py, manual
"""
stage_public.py -- regenerate the reports in PUBLIC mode and stage them to the website.

Cross-platform by rule: Python 3 + stdlib, ASCII output, no shell. Replaces an earlier
PowerShell version.

WHY THIS EXISTS
  The site's public/reports/ was once populated by a plain COPY of the full internal
  build. A copy cannot apply --public, so nothing enforced the `sensitivity:` marks in
  portal.yaml -- it only happened to be correct that day. Feeding the site by
  REGENERATION means the registry actually governs what ships.

WHAT IS AND IS NOT WITHHELD
  Withheld: any report not marked `sensitivity: public` or `internal` in
  labtalk/registries/portal.yaml, a missing or misspelled mark included -- for example the
  BBS access report (an authentication-surface map) and the rulings report. The build skips
  them; this script checks again and stages nothing if one got through.
  NOT withheld: board.worklog and the RUN=AIPR- agent handoffs. This is an alpha
  open-source project and the agent-coordination surface is the point of the BBS lane
  being visible at all. Per-board redaction, if ever needed, is registry-driven via
  `redacted_boards:` under portal.reports. One post is kept out with `held_posts:` in
  the same section (bbs_public.py).

  python tools/reports/stage_public.py                      # dry run
  python tools/reports/stage_public.py --write
  python tools/reports/stage_public.py --site <path> --write
  python tools/reports/stage_public.py --site <path> --check   # exit 3 = staged copy behind

--check (owner 2026-12-10, website matrix `staged_reports:`): the staged
AI_PORTAL_REPORT.html is behind when an AIF row in the intake queue is missing
from it, or when it shows an AIF number that is not a link to its GitHub home.
Reads only; builds nothing; never writes the site.

--check also reports OVERDUE (owner 2026-12-16 PT, DQ-0043): the staged pages are
refreshed by hand from time to time, so when the "Generated YYYY-MM-DD" stamp on the
staged index.html is older than `review_every_days` in the website content manifest's
`staged_reports:` block, the snapshot is due for a refresh. A staged index with no
stamp is OVERDUE too (owner rule 2026-12-16 PT: "snapshots should carry dates").

Owner: member.derald . steward: member.ai.claude.cowork . lane: AIF-084 . status: candidate
"""
import argparse
import datetime
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from bbs_public import TOKEN_PATH  # noqa: E402
from report_sensitivity import load_marks, why_withheld  # noqa: E402

# Content that must never reach the published copy. Deliberately short: each entry is a
# thing we have a concrete reason to withhold, not a guess.
LEAK_PATTERNS = [
    (re.compile(r'[A-Za-z]:[\\/](code|dev)[\\/]'), 'internal absolute path'),
    (re.compile(r'token set'),                     'credential-state marker'),
]
# Files that must not appear at all, whatever their content.
FORBIDDEN = {'BBS_ACCESS_REPORT.html': 'authentication-surface map (member keys, permission matrix, port)'}


def repo_root(start=None):
    p = start or Path(__file__).resolve().parents[2]
    try:
        r = subprocess.run(['git', '-C', str(p), 'rev-parse', '--path-format=absolute',
                            '--git-common-dir'], capture_output=True, text=True, timeout=60)
        if r.returncode == 0:
            return Path(r.stdout.strip()).parent
    except Exception:
        pass
    return p


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--root', default=None, help='repo root (default: auto-detect)')
    ap.add_argument('--site', default=None,
                    help='site public/AI dir (default: <repo>/../../dev/x64base-site/public/AI). '
                         'The published views were renamed reports -> AI; pass --site to override.')
    ap.add_argument('--write', action='store_true', help='actually stage (default: dry run)')
    ap.add_argument('--check', action='store_true',
                    help='report whether the staged portal report is behind (exit 3); no build, no write')
    a = ap.parse_args()

    root = Path(a.root).resolve() if a.root else repo_root()
    builder = root / 'tools' / 'reports' / 'build_reports.py'
    if not builder.is_file():
        sys.exit("error: %s not found" % builder)

    site = Path(a.site).resolve() if a.site else \
        (root.parent.parent / 'dev' / 'x64base-site' / 'public' / 'AI')
    if not site.parent.exists():
        sys.exit("error: site public/ not found: %s\n       pass --site <path>" % site.parent)

    if a.check:
        return check_staged(root, site)

    print("\nstage public reports")
    print("  repo:  %s" % root)
    print("  site:  %s" % site)
    print("  mode:  %s\n" % ('WRITE' if a.write else 'dry run (pass --write to stage)'))

    # 1. Build into a clean temp dir. Never generate straight into the site -- a failed
    #    run would leave a half-updated published directory.
    with tempfile.TemporaryDirectory(prefix='x64base-public-') as tmp:
        staging = Path(tmp)
        r = subprocess.run([sys.executable, str(builder), '--root', str(root),
                            '--out', str(staging), '--public'],
                           capture_output=True, text=True, errors='replace', timeout=600)
        sys.stdout.write(r.stdout)
        if r.returncode != 0:
            sys.stderr.write(r.stderr)
            sys.exit("error: build_reports.py exited %d" % r.returncode)

        produced = sorted(p for p in staging.iterdir() if p.is_file())
        if not produced:
            sys.exit("error: the public build produced nothing")

        # 2. Guards. Fail loudly rather than publish something sensitive.
        leaks = []
        marks = load_marks(root)
        for f in produced:
            if f.suffix.lower() == '.html' and why_withheld(marks, f.name):
                leaks.append("%s present -- %s" % (f.name, why_withheld(marks, f.name)))
            if f.name in FORBIDDEN:
                leaks.append("%s present -- %s" % (f.name, FORBIDDEN[f.name]))
            if f.suffix.lower() not in ('.html', '.css', '.js', '.md'):
                continue
            text = f.read_text(encoding='utf-8', errors='replace')
            for rx, why in LEAK_PATTERNS:
                if rx.search(text):
                    leaks.append("%s: %s" % (f.name, why))
            if f.name == 'BBS_BOARDS_REPORT.html' and TOKEN_PATH.search(text):
                leaks.append("%s: names the BBS token folder" % f.name)
        if leaks:
            print("REFUSING TO STAGE -- sensitive content in the public build:")
            for l in leaks:
                print("  %s" % l)
            sys.exit("\nNothing was copied.")
        print("guards passed: no forbidden report, no internal paths, no credential markers")

        print("\nwould stage:" if not a.write else "\nstaging:")
        for f in produced:
            print("  %-34s %8d bytes" % (f.name, f.stat().st_size))

        if not a.write:
            print("\ndry run: site not modified.\n")
            return 0

        # 3. Replace wholesale, so a report deleted upstream also disappears here.
        if site.exists():
            shutil.rmtree(site)
        site.mkdir(parents=True)
        for f in produced:
            shutil.copy2(f, site / f.name)

    print("\nstaged %d file(s) to %s" % (len(produced), site))
    print("""
LOCAL PREVIEW CAVEAT
  next.config.mjs sets trailingSlash:true, so `next dev` redirects /AI/index.html
  to /AI/index.html/ and 404s. That is DEV ONLY -- Apache and GitHub Pages serve
  the file and honour DirectoryIndex. To view locally, open the file directly:
    %s

  Deploying to the live site is a separate step in the site repo.
""" % (site / 'index.html'))
    return 0


AIF_RE = re.compile(r'\bAIF-\d{3,}\b')
# Page text only: links, <title>/<style>/<script> and tag attributes are skipped.
_SKIP = re.compile(r'(<a\b[^>]*>.*?</a>|<(script|style|title)\b.*?</\2>|<[^>]+>)', re.S | re.I)


GENERATED_RE = re.compile(r'Generated (\d{4})-(\d{2})-(\d{2})')
REVIEW_RE = re.compile(r'review_every_days:\s*(\d+)')


def review_every_days(root):
    """The cadence from the manifest's staged_reports: block (stdlib only, so a
    line scan rather than a YAML load); None when the block does not set one."""
    manifest = root / 'tools' / 'fullstack_docs' / 'website_content_manifest.yaml'
    if not manifest.is_file():
        return None
    inside = False
    for line in manifest.read_text(encoding='utf-8', errors='replace').splitlines():
        if line.startswith('staged_reports:'):
            inside = True
            continue
        if inside and line and not line[0].isspace() and not line.startswith('#'):
            break
        m = REVIEW_RE.search(line) if inside else None
        if m:
            return int(m.group(1))
    return None


def snapshot_age(site, today=None):
    """(generated date, age in days) from the staged index.html; (None, None) when
    there is no stamp."""
    index = site / 'index.html'
    if not index.is_file():
        return None, None
    m = GENERATED_RE.search(index.read_text(encoding='utf-8', errors='replace'))
    if not m:
        return None, None
    stamp = datetime.date(int(m.group(1)), int(m.group(2)), int(m.group(3)))
    today = today or datetime.datetime.now(datetime.timezone.utc).date()
    return stamp, (today - stamp).days


def check_age(root, site, today=None):
    """Lines to print and whether the snapshot is overdue."""
    days = review_every_days(root)
    if days is None:
        return [], False
    stamp, age = snapshot_age(site, today)
    if stamp is None:
        return ["staged-reports: OVERDUE -- the staged index.html carries no "
                "'Generated YYYY-MM-DD' date (snapshots must carry dates)"], True
    if age > days:
        return ["staged-reports: OVERDUE -- snapshot generated %s, %d days ago; review "
                "every %d days. Refresh: python tools/reports/stage_public.py --write"
                % (stamp.isoformat(), age, days)], True
    return ["staged-reports: snapshot generated %s, %d day(s) ago (review every %d days)"
            % (stamp.isoformat(), age, days)], False


def check_staged(root, site, today=None):
    """Exit 3 when the staged portal report is behind the intake queue or overdue
    for its periodic refresh; 0 when current."""
    age_lines, overdue = check_age(root, site, today)
    for line in age_lines:
        print(line)
    queue = root / 'docs' / 'ai-friendly' / 'AI_INTERACTION_INTAKE_QUEUE_V1.md'
    staged = site / 'AI_PORTAL_REPORT.html'
    if not staged.is_file():
        print("staged-reports: no staged %s -- run stage_public.py --write" % staged.name)
        return 3
    rows = set()
    for line in queue.read_text(encoding='utf-8', errors='replace').splitlines():
        m = re.match(r'^\|\s*(AIF-\d+)', line)
        if m:
            rows.add(m.group(1))
    html = staged.read_text(encoding='utf-8', errors='replace')
    shown = set(AIF_RE.findall(html))
    text = _SKIP.sub(lambda m: '' if m.group(0)[:2].lower() == '<a' or m.group(2) else ' ', html)
    bare = sorted(set(AIF_RE.findall(text)), key=lambda x: (len(x), x))
    missing = sorted(rows - shown, key=lambda x: (len(x), x))
    if not missing and not bare:
        print("staged-reports: CURRENT -- %d intake AIF rows shown, all linked" % len(rows))
        return 3 if overdue else 0
    print("staged-reports: BEHIND -- restage with: python tools/reports/stage_public.py --write")
    if missing:
        print("  %d intake AIF row(s) not in the staged report: %s%s"
              % (len(missing), ', '.join(missing[:12]), ' ...' if len(missing) > 12 else ''))
    if bare:
        print("  %d AIF number(s) shown without a GitHub link: %s%s"
              % (len(bare), ', '.join(bare[:12]), ' ...' if len(bare) > 12 else ''))
    return 3


if __name__ == '__main__':
    raise SystemExit(main())
