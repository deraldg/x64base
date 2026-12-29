#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: reports
# layer: tool
# owns: lists the regression tests by parsing kRegressionSpecs in cmd_regression.cpp
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: python tools/reports/regression_index.py --md
# invoked_by: tools/fullstack_docs/run_fullstack_docs.py, tools/reports/serve_dynamic_reports.py, manual
"""Regression index -- wired FROM the engine's own curated registry.

The authoritative list of regression tests is the `kRegressionSpecs` table in
`src/cli/cmd_regression.cpp` -- the REGRESSION command's LIST/ALL surface. This module
PARSES that table so the website and the local /AI report show exactly what the engine
runs, instead of a hand-kept copy that drifts. The runtime `.dts` scripts live under
`dottalkpp/data/scripts/`; the tracked Python `test_*.py` are listed as a second group.

Design note: the registry source (`cmd_regression.cpp`) is tracked, so it is always
linkable; individual `.dts` targets are runtime data and mostly untracked, so a link is
emitted only when the file is actually in git -- otherwise the path is shown plainly and
tagged 'runtime', which is honest rather than a 404.

Usage (from D:\\code\\ccode):
    python tools/reports/regression_index.py --md            # Markdown fragment (site)
    python tools/reports/regression_index.py --html          # HTML fragment (local report)
    python tools/reports/regression_index.py --md --sha <c>  # pin GitHub links to a commit
"""
from __future__ import annotations

import argparse
import html
import re
import subprocess
import sys
from pathlib import Path

REG_CPP = "src/cli/cmd_regression.cpp"
SCRIPT_ROOT = "dottalkpp/data/scripts"
GH = "https://github.com/deraldg/x64base/blob"

# Each entry OPENS { "NAME", "script\\path.dts", "summary", true|false ... and may
# then carry MORE FIELDS. The char class handles escaped quotes and the doubled
# backslashes in Windows-style script paths.
#
# THE TRAILING TOKEN IS `,` OR `}` AND THAT IS THE WHOLE BUG THIS LINE ONCE HAD.
# RegressionSpec has SEVEN members -- name, script, summary, in_default_suite,
# mints_catalog, validator, capture_routed_channel -- and the last three carry
# defaults, so an entry may be written in the 4-field short form OR with any of
# the trailing three supplied. The original pattern ended `(true|false)\s*\}`,
# which matches ONLY the short form. Every richer entry was dropped SILENTLY.
#
# MEASURED 2026-09-05, before the fix: kRegressionSpecs holds 77 entries and this
# parser found 40 -- and the 37 it lost were systematically the MOST INSTRUMENTED
# ones, because supplying a validator or a catalog bracket is exactly what makes
# an entry too long to match. Every SQLSEL_* spec, MWXSHAKE, WSENV, WSLADDER and
# NULLASSERT were invisible. So the page said "no join specs" for the same reason
# the prose pages said "no JOIN": the instrument could not see them.
#
# DEF_FAMILY IS THE PROOF THAT THIS GETS WORSE WITH CARE, not better. It matched
# while it was a bare 4-field entry and appeared on the page as [explicit]. The
# day it gained DefFamilyV1 and capture_routed_channel it DROPPED OUT -- adding a
# grader to a spec removed the spec from the published catalogue. A generator
# whose blind spot grows as the code improves is worse than one that fails loudly.
_STR = r'"((?:[^"\\]|\\.)*)"'
SPEC_RE = re.compile(
    r"\{\s*" + _STR + r"\s*,\s*" + _STR + r"\s*,\s*" + _STR + r"\s*,\s*(true|false)\s*(?:,|\})",
    re.DOTALL,
)


def _unescape(s: str) -> str:
    return s.replace('\\\\', '\\').replace('\\"', '"')


import sys as _sys
from pathlib import Path as _Path
_sys.path.insert(0, str(_Path(__file__).resolve().parents[2] / "tools" / "common"))
import local_paths as _lp  # one authority: tools/common/local_paths.json
_WINPATH = _lp.any_local()  # name kept; no longer Windows-only


def _clean_paths(s: str) -> str:
    """Strip local machine paths (e.g. `D:\\code\\bbs_smoke.ps1`) down to a bare filename.
    The site's public-content guard rejects drive-letter paths in published content, and
    they are machine-specific noise in a public list anyway."""
    return _WINPATH.sub(lambda m: m.group(0).replace('\\', '/').rsplit('/', 1)[-1], s)


def _split_entries(body: str) -> list[str]:
    """Split the registry body into top-level { ... } entries, brace-aware.

    A REGEX CANNOT DO THIS AND TWO DIFFERENT REGEXES ALREADY FAILED AT IT.
    The first ended `(true|false)\\s*\\}`, which matched only the 4-field short
    form and silently dropped all 37 entries carrying a validator or a catalog
    bracket. Widening the tail to `,|\\}` recovered 32 of them and still lost
    five, for a SECOND and unrelated reason: a C++ summary may be written as
    ADJACENT STRING LITERALS across several lines, so the scanner meets
    `"..." "..."` where it expects `"...",`.

    Two failures with two causes is the signal to stop widening a pattern and
    parse the structure instead. This walks brace depth while respecting string
    literals and escapes, so neither extra fields nor split literals can hide an
    entry -- and a THIRD field arriving later cannot either.
    """
    entries, depth, start, i, n = [], 0, None, 0, len(body)
    while i < n:
        c = body[i]
        if c == '"':                      # skip a literal whole, escapes included
            i += 1
            while i < n and body[i] != '"':
                i += 2 if body[i] == '\\' else 1
        elif c == '{':
            if depth == 0:
                start = i
            depth += 1
        elif c == '}':
            depth -= 1
            if depth == 0 and start is not None:
                entries.append(body[start:i + 1])
                start = None
        i += 1
    return entries


_LIT = re.compile(r'"((?:[^"\\]|\\.)*)"')
_BOOL = re.compile(r"\b(true|false)\b")


_LINE_COMMENT = re.compile(r"//[^\n]*")


def _literal_runs(entry: str) -> list[tuple[str, int]]:
    """Concatenated adjacent C++ literals with each run's END OFFSET, in order:
    name, script, summary, ...

    THE OFFSET IS RETURNED BECAUSE THE FIRST VERSION OF THIS PARSER SEARCHED FOR
    THE BOOL AFTER THE ENTRY'S *LAST* QUOTE, AND A TRAILING COMMENT CAN CONTAIN
    ONE. DEF_FAMILY's final field carries `// "Unknown command:" is cmdout, not
    cout`, so the scan started inside that comment, found no bool, defaulted to
    false, and reported a DEFAULT-SUITE spec as explicit -- the single wrong row
    in an otherwise complete 77. Caught by diffing the generated default set
    against the 28 specs REGRESSION CURATED SUITE actually ran, rather than by stopping at
    "77 entries, that's all of them."
    """
    runs, cur, start, last_end = [], [], None, None
    for m in _LIT.finditer(entry):
        if last_end is not None and entry[last_end:m.start()].strip(" \t\r\n"):
            runs.append(("".join(cur), last_end)); cur = []   # something broke the run
        cur.append(m.group(1)); last_end = m.end()
    if cur:
        runs.append(("".join(cur), last_end))
    return runs


def parse_specs(root: Path) -> list[dict]:
    """Parse kRegressionSpecs from cmd_regression.cpp into ordered dicts."""
    text = (root / REG_CPP).read_text(encoding="utf-8", errors="replace")
    # "kRegressionSpecs[] = {" since 2026-12-22 PT; the hand-counted std::array form
    # "kRegressionSpecs{{" before it, still read because callers parse older commits.
    block = re.search(r"^constexpr [^\n]*\bkRegressionSpecs(?:\[\] = \{(.*?)\n\};|\{\{(.*?)\n\}\};)",
                      text, re.DOTALL | re.MULTILINE)
    body = (block.group(1) or block.group(2) or "") if block else text
    parsed: list[tuple[str, str, str, str]] = []
    for entry in _split_entries(body):
        runs = _literal_runs(entry)
        if len(runs) < 3:
            continue                                  # not a spec entry
        after = entry[runs[2][1]:]                    # the fields past the SUMMARY
        after = _LINE_COMMENT.sub("", after)          # a comment may say true/false
        b = _BOOL.search(after)
        parsed.append((runs[0][0], runs[1][0], runs[2][0],
                       b.group(1) if b else "false"))
    specs: list[dict] = []
    for name, script, summary, default in parsed:
        rel = _unescape(script).replace('\\', '/')
        cat = rel.split('/', 1)[0] if '/' in rel else "core"
        specs.append({
            "name": _unescape(name),
            "rel": rel,                                   # under dottalkpp/data/scripts
            "path": f"{SCRIPT_ROOT}/{rel}",
            "summary": _clean_paths(_unescape(summary)),
            "default": default == "true",
            "category": cat,                              # domain, from the script folder
        })
    return specs


def by_category(specs: list[dict]) -> list[tuple[str, list[dict]]]:
    """Group specs by domain category, categories alphabetical, defaults first within."""
    cats: dict[str, list[dict]] = {}
    for s in specs:
        cats.setdefault(s["category"], []).append(s)
    for items in cats.values():
        items.sort(key=lambda s: (not s["default"], s["name"]))
    return sorted(cats.items())


def _git_lines(root: Path, *args: str) -> list[str]:
    try:
        out = subprocess.check_output(
            ["git", "-C", str(root), *args],
            text=True, stderr=subprocess.DEVNULL, timeout=20)
    except (OSError, subprocess.SubprocessError):
        return []
    return [ln.strip() for ln in out.splitlines() if ln.strip()]


def tracked_set(root: Path) -> set[str]:
    return set(_git_lines(root, "--no-optional-locks", "ls-files"))


def python_tests(tracked: set[str]) -> list[str]:
    return sorted(p for p in tracked
                  if p.endswith(".py") and Path(p).name.startswith("test_"))


# ---------------------------------------------------------------- renderers

def _blob(sha: str, path: str) -> str:
    return f"{GH}/{sha}/{path}"


def _mdx(s: str) -> str:
    """Escape the characters MDX parses as JSX/HTML, so a summary containing `{`,
    `<`, or `>` (e.g. '{}/$a[n]', '16-bit') does not break the site build."""
    return (s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
             .replace("{", "&#123;").replace("}", "&#125;"))


def render_markdown(root: Path, sha: str) -> str:
    specs = parse_specs(root)
    tracked = tracked_set(root)
    tests = python_tests(tracked)
    grouped = by_category(specs)
    default_n = sum(1 for s in specs if s["default"])

    def row(s: dict) -> str:
        if s["path"] in tracked:
            link = f"[`{s['rel']}`]({_blob(sha, s['path'])})"
        else:
            link = f"`{s['rel']}` _(runtime script -- not in the public tree)_"
        tag = "default" if s["default"] else "explicit"
        return f"- **{_mdx(s['name'])}** `[{tag}]` -- {_mdx(s['summary'])}<br/>{link}"

    out: list[str] = []
    out.append(
        "The list below is generated from the engine's own registry -- the "
        f"`kRegressionSpecs` table in [`src/cli/cmd_regression.cpp`]({_blob(sha, REG_CPP)}), "
        f"the same set `REGRESSION LIST` / `REGRESSION CURATED SUITE` drive ({len(specs)} entries, "
        f"{default_n} in the default suite), grouped by domain. It cannot drift from what "
        "the engine runs, because it is parsed from that source. Regenerate with "
        "`python tools/reports/regression_index.py --md`.")
    out.append("")
    for cat, items in grouped:
        d = sum(1 for s in items if s["default"])
        out.append(f"<details>\n<summary><strong>{_mdx(cat)}</strong> "
                   f"({len(items)}; {d} default)</summary>\n")
        out.extend(row(s) for s in items)
        out.append("\n</details>")
        out.append("")
    out.append(f"<details>\n<summary><strong>Python test scripts</strong> "
               f"({len(tests)}; tracked, CI-style)</summary>\n")
    out.extend(f"- [`{t}`]({_blob(sha, t)})" for t in tests)
    out.append("\n</details>")
    out.append("")
    return "\n".join(out)


def render_html(root: Path, sha: str, *, script_href) -> str:
    """HTML fragment for the local /AI report. `script_href(rel)` builds the link a
    .dts should point at (the local server serves them from disk, so untracked scripts
    still resolve locally)."""
    specs = parse_specs(root)
    tracked = tracked_set(root)
    tests = python_tests(tracked)
    grouped = by_category(specs)

    def li(s: dict) -> str:
        badge = ('<span class="default">default</span>' if s["default"]
                 else '<span class="explicit">explicit</span>')
        return (f'<li><a href="{html.escape(script_href(s["rel"]))}"><code>'
                f'{html.escape(s["rel"])}</code></a> [{badge}] &mdash; '
                f'{html.escape(s["summary"])}</li>')

    def block(title: str, sub: str, inner: str) -> str:
        return (f'<details><summary><strong>{html.escape(title)}</strong> '
                f'{html.escape(sub)}</summary><ul>{inner}</ul></details>')

    parts = ['<section style="margin-top:1.5rem">', '<h2>Regression tests</h2>',
             f'<p>Generated from the engine registry '
             f'<a href="{_blob(sha, REG_CPP)}"><code>cmd_regression.cpp</code></a> '
             '(<code>REGRESSION LIST/CURATED SUITE</code>), grouped by domain; links open the '
             'real script.</p>']
    for cat, items in grouped:
        d = sum(1 for s in items if s["default"])
        parts.append(block(cat, f"({len(items)}; {d} default)",
                           "".join(li(s) for s in items)))
    parts.append(block("Python test scripts", f"({len(tests)}; tracked)",
                       "".join(f'<li><a href="{_blob(sha, t)}"><code>'
                               f'{html.escape(t)}</code></a></li>' for t in tests)))
    parts.append('</section>')
    return "".join(parts)


# Auto-generation into a maintained MDX page: the generated list lives between these
# MDX-comment markers so the page can be regenerated (never hand-edited) and cannot drift.
MDX_BEGIN = "{/* regression-index:begin -- generated by tools/reports/regression_index.py; do not edit between markers */}"
MDX_END = "{/* regression-index:end */}"


def write_mdx(root: Path, sha: str, target: Path) -> str:
    frag = render_markdown(root, sha)
    block = f"{MDX_BEGIN}\n\n{frag}\n{MDX_END}"
    text = target.read_text(encoding="utf-8")
    if MDX_BEGIN in text and MDX_END in text:
        pre = text[: text.index(MDX_BEGIN)]
        post = text[text.index(MDX_END) + len(MDX_END):]
        new = pre + block + post
        action = "replaced generated block"
    else:
        new = text.rstrip() + "\n\n" + block + "\n"
        action = "appended generated block (markers not found)"
    target.write_text(new, encoding="utf-8", newline="\n")
    return action


_PIN = re.compile(re.escape(GH) + r"/[0-9a-zA-Z_.-]+/")


def check_mdx(root: Path, target: Path) -> list[str]:
    """What the page's generated block has wrong, [] when it is current.

    The commit the links are pinned to is ignored: it moves on every commit, and
    a pinned link keeps working. Only the list itself is compared.
    """
    text = target.read_text(encoding="utf-8") if target.is_file() else ""
    if MDX_BEGIN not in text or MDX_END not in text:
        return [f"no generated block in {target}"]
    have = text[text.index(MDX_BEGIN) + len(MDX_BEGIN):text.index(MDX_END)]
    want = render_markdown(root, "PIN")
    have_l = _PIN.sub(f"{GH}/PIN/", have).strip().splitlines()
    want_l = want.strip().splitlines()
    if have_l == want_l:
        return []
    return [f"{len(set(want_l) - set(have_l))} line(s) missing or changed, "
            f"{len(set(have_l) - set(want_l))} line(s) no longer in the engine tree"]


def _default_sha(root: Path) -> str:
    got = _git_lines(root, "--no-optional-locks", "rev-parse", "HEAD")
    return got[0] if got else "development"


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--root", default=".")
    ap.add_argument("--sha", default=None, help="commit to pin GitHub links to")
    ap.add_argument("--md", action="store_true")
    ap.add_argument("--html", action="store_true")
    ap.add_argument("--write-mdx", metavar="PATH", default=None,
                    help="regenerate the marked block inside an MDX page (auto-generate)")
    ap.add_argument("--check-mdx", metavar="PATH", default=None,
                    help="change nothing; exit 1 when the page's generated block is behind")
    a = ap.parse_args(argv)
    root = Path(a.root).resolve()
    sha = a.sha or _default_sha(root)
    if a.check_mdx:
        wrong = check_mdx(root, Path(a.check_mdx))
        print("regression_index: " + (f"BEHIND -- {'; '.join(wrong)}" if wrong else "current"))
        return 1 if wrong else 0
    if a.write_mdx:
        action = write_mdx(root, sha, Path(a.write_mdx))
        print(f"regression_index: {action} in {a.write_mdx}  (pinned {sha[:9]})")
    elif a.html:
        print(render_html(root, sha, script_href=lambda rel: f"/AI/script/{rel}"))
    else:
        print(render_markdown(root, sha))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
