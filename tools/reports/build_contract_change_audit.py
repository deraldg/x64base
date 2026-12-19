#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: reports
# layer: generator
# owns: the weekly contract co-change audit report
# project: project.x64base.runtime
# lane: AIF-181
# owner: member.derald
# status: candidate
# entry: python tools/reports/build_contract_change_audit.py --weekly --notify-bbs --notify-email
# invoked_by: task:DotTalkWeeklyContractAudit
"""build_contract_change_audit.py -- the weekly contract co-change audit.

THE QUESTION
  For every C++ source file COMMITTED on the audited ref in the window (default:
  the last 7 days of `development`), does the file carry its contract, and was
  that contract kept in step with the change?

  Professional practice, and the rule this file applies: a contract changes in
  the SAME change set as the behaviour it describes (docs-as-code co-change).
  "Same change set" is read generously as "within the audited window", so a
  contract fixed two commits later still counts. A contract left untouched is
  not automatically wrong -- many edits do not move the surface -- so an
  untouched contract on a large change is REVIEW ("confirm still accurate"),
  and only a mechanical signal of staleness is LIKELY_STALE.

WHAT "CONTRACT" MEANS HERE (measured 2026-12-03, three layers)
  1. In-source: `@dottalk.file v1` on every C++ file under src, include, gui,
     bindings; `@dottalk.usage v1` on command files; every declared command
     registered in include/dotref.hpp. Since AIF-181 slice 3 (2026-12-06) the
     report also has a Scripts section for scripts and build files on the
     script surface (tools/selfdoc/contract_surface.py). It is report-only:
     REVIEW at worst, and kept out of the counts, history row and exit code.
  2. Document contracts: docs/contracts/CONTRACT_REGISTRY_V1.md rows and the
     docs/contracts/*.md documents, which cite the source paths they govern.
  3. The HELP store's saved copy of each usage contract.

NOTHING IS RE-PARSED HERE
  Presence, block bounds and the dotref rule come from
  tools/selfdoc/audit_contracts.py. Header fields come from
  tools/fullstack_docs/source_census.py. Usage-contract parsing and the HELP
  store drift come from tools/fullstack_docs/contract_inventory.py (run as a
  subprocess, --report-only). The only new logic is the co-change verdict.

VERDICTS, worst wins per file
  FAIL          no @dottalk.file; command file with no @dottalk.usage; a
                declared command not in dotref.hpp; a deleted file still cited
                by a contract document; a registry row citing a missing path.
  LIKELY_STALE  usage contract untouched while the code added a keyword
                literal ("NAME") the contract never mentions, or removed one
                the contract still mentions.
  REVIEW        contract untouched on a change of >= --threshold body lines;
                or a contract document citing the file was not touched in the
                window; or the HELP store no longer matches the file's contract.
  OK            contract changed alongside, small change, or new file with a
                complete header.

WHAT IS READ
  COMMITTED content only, via read-only git (log, rev-list, show, ls-tree).
  The working tree is never read for the verdicts, so uncommitted work by
  any session is neither audited nor touched. Exception: the HELP store drift
  section is contract_inventory.py's own measurement, which reads the working
  tree; the report says so.

NO AI. Deterministic, stdlib only, ASCII output. AI review of the report is a
separate, optional step and nothing here depends on it (AI orthogonality ruling,
2026-12-03; tools/staging/check_ai_orthogonality.py).

EXIT CODES (portal convention)
  0  clean
  3  advisory findings (FAIL, LIKELY_STALE or REVIEW present). Never blocks.
  1  the audit could not run (git or the tree could not be read)

USAGE (PowerShell 7)
  cd D:\\code\\ccode
  $py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\\Scripts\\python.exe'
  & $py12 .\\tools\\reports\\build_contract_change_audit.py              # print summary
  & $py12 .\\tools\\reports\\build_contract_change_audit.py --weekly     # dated files
  & $py12 .\\tools\\reports\\build_contract_change_audit.py --days 14 --ref development

  --weekly writes docs/reports/weekly/CONTRACT_CHANGE_AUDIT_<date>.md and .json
  (<date>_<hhmmss> for a second run the same day, so no run overwrites another),
  appends one row to contract_change_audit_history.jsonl and a run.log entry, and
  appends each file whose verdict or newest commit changed to the SYSCONTRACTCHG
  change log (tools/reports/contract_change_log.py).
  docs/reports/weekly/ is gitignored: a perishable local record.

Owner: member.derald . steward: member.ai.claude . status: candidate
"""
from __future__ import annotations

import argparse
import datetime as dt
import difflib
import json
import re
import subprocess
import sys
import threading
import traceback
from pathlib import Path

HERE = Path(__file__).resolve().parent
DEFAULT_ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE.parent / 'selfdoc'))
sys.path.insert(0, str(HERE.parent / 'fullstack_docs'))
import audit_contracts as ac  # noqa: E402
import contract_inventory as ci  # noqa: E402
import source_census as sc  # noqa: E402
import contract_change_log as ccl  # noqa: E402

REGISTRY = 'docs/contracts/CONTRACT_REGISTRY_V1.md'
DOTREF = ac.DOTREF.replace(chr(92), '/')     # chr(92) is the backslash
CONTRACT_DIR = 'docs/contracts/'
STORE = 'dottalkpp/data/help'
WEEKLY = 'docs/reports/weekly'
HISTORY = 'contract_change_audit_history.jsonl'

RANK = {'OK': 0, 'REVIEW': 1, 'LIKELY_STALE': 2, 'FAIL': 3}
BLOCK_START = re.compile(r'^\s*//\s*@dottalk\.')
KEYWORD_LIT = re.compile(r'"([A-Z][A-Z0-9_]{2,31})"')
TICK = re.compile(r'`([^`\s]+)`')
REQUIRED_HEADER = ('owner', 'status')
# A citation of a whole subsystem tree (`src/`, `bindings/`) names a topic, not a
# governing link: measured 2026-12-03, PYTHON_BINDING_TRUST_CONTRACT_V1.md cites
# `src/` and `include/`, which made every C++ file in the window "governed" by it.
# A directory citation counts only when it holds at most this many tracked files.
DIR_CITE_MAX = 40
CONTRACT_REPORTS = 'docs/contracts/reports/'


def asc(s) -> str:
    return str(s).encode('ascii', 'replace').decode('ascii')


# ------------------------------------------------------------------ git
class Git:
    """git for the audit. Blob reads share ONE `git cat-file --batch` process.

    show() used to start one `git show rev:path` per file per side, about 363
    processes for a busy week, which was 60 of the 68 s the live /AI build took
    (measured 2026-12-19). The batch reader returns the same text: bytes decoded
    as UTF-8 with replacement, then newlines translated the way text=True did.
    """

    def __init__(self, root: Path):
        self.root = root
        self._batch = None
        self._batch_lock = threading.Lock()

    def close(self):
        proc, self._batch = self._batch, None
        if proc is not None:
            try:
                proc.stdin.close()
                proc.wait(timeout=10)
            except Exception:  # noqa: BLE001 -- best effort on shutdown
                proc.kill()
            finally:
                proc.stdout.close()

    def __del__(self):
        try:
            self.close()
        except Exception:  # noqa: BLE001
            pass

    def _cat(self, spec: str) -> bytes | None:
        """One object through the shared batch process; None when missing."""
        if '\n' in spec or '\r' in spec:
            return None
        with self._batch_lock:
            if self._batch is None or self._batch.poll() is not None:
                self._batch = subprocess.Popen(
                    ['git', '--no-optional-locks', '-C', str(self.root),
                     'cat-file', '--batch'],
                    stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                    stderr=subprocess.DEVNULL)
            proc = self._batch
            proc.stdin.write(spec.encode('utf-8') + b'\n')
            proc.stdin.flush()
            header = proc.stdout.readline()
            if not header:
                self._batch = None
                raise RuntimeError('git cat-file --batch ended unexpectedly')
            fields = header.rstrip(b'\n').split(b' ')
            if len(fields) != 3 or not fields[2].isdigit():
                return None  # "<spec> missing" / "ambiguous"
            size = int(fields[2])
            data = proc.stdout.read(size)
            proc.stdout.read(1)  # the LF after the object
        if fields[1] != b'blob':
            return None
        return data

    def run(self, *args: str, ok_fail: bool = False) -> str | None:
        r = subprocess.run(['git', '--no-optional-locks', '-C', str(self.root), *args],
                           capture_output=True, text=True, encoding='utf-8',
                           errors='replace')
        if r.returncode != 0:
            if ok_fail:
                return None
            raise RuntimeError('git %s failed: %s' % (' '.join(args), r.stderr.strip()))
        return r.stdout

    def show(self, rev: str, path: str) -> str | None:
        if not rev:
            return None
        data = self._cat('%s:%s' % (rev, path))
        if data is None:
            return None
        # Same text `git show` gave through subprocess text=True.
        return data.decode('utf-8', 'replace').replace('\r\n', '\n').replace('\r', '\n')


def in_scope(path: str) -> bool:
    return path.split('/', 1)[0] in ac.ROOTS and path.endswith(ac.EXTS)


def window_commits(g: Git, ref: str, since: str) -> list[dict]:
    raw = g.run('log', ref, '--since=%s' % since, '--date=short', '-M',
                '--name-status', '--pretty=format:%x01%h%x02%ad%x02%s')
    commits, cur = [], None
    for line in raw.splitlines():
        if line.startswith('\x01'):
            h, d, s = line[1:].split('\x02', 2)
            cur = {'hash': h, 'date': d, 'subject': s, 'files': []}
            commits.append(cur)
            continue
        if not line.strip() or cur is None:
            continue
        parts = line.split('\t')
        status = parts[0][:1]
        if status == 'R' and len(parts) >= 3:
            cur['files'].append(('D', parts[1]))
            cur['files'].append(('A', parts[2]))
        elif len(parts) >= 2:
            cur['files'].append((status, parts[1]))
    return commits


# ------------------------------------------------------------------ contract split
def split_contract(text: str) -> tuple[str, list[str]]:
    """-> (contract text, body lines). A contract block opens with `// @dottalk.`
    and runs over consecutive // or blank lines, the bound audit_contracts uses."""
    contract, body = [], []
    lines = text.split('\n')
    i = 0
    while i < len(lines):
        if BLOCK_START.match(lines[i]):
            while i < len(lines):
                st = lines[i].strip()
                if st.startswith('//') or st == '':
                    contract.append(lines[i])
                    i += 1
                else:
                    break
            continue
        if lines[i].strip():
            body.append(lines[i].strip())
        i += 1
    # rawstring-form usage contracts live in code; their bodies still count as
    # contract text for the "does the contract mention X" test.
    extra = [b.body for b in ci.extract_blocks(text) if b.form != 'comment']
    return '\n'.join(contract + extra), body


# A contract can opt out of the keyword-drift test ONLY with a stated reason, for a
# file whose quoted literals are data, not command options (REGRESSION: every new
# spec name is a literal, and spec names live in the spec registry, not in the
# usage contract). Measured 2026-12-16 PT: cmd_regression.cpp was LIKELY_STALE on
# every run, so the finding was noise and hid real ones. The REVIEW (body changed,
# contract untouched) check still applies to such a file.
DRIFT_EXEMPT = re.compile(r'^//\s*audit:\s*keyword-drift-exempt\s+\S', re.M)


def drift_exempt(contract: str) -> bool:
    return DRIFT_EXEMPT.search(contract) is not None


def keyword_drift(old_body: list[str], new_body: list[str], contract: str):
    """-> (added keywords the contract never mentions, removed keywords it still
    mentions). A keyword is a whole quoted literal like "NOFOLLOW", the shape a
    command option takes in the parsers. Only literals NEW to the file or GONE
    from it count, so moving a line is not a signal."""
    old_all = set(KEYWORD_LIT.findall('\n'.join(old_body)))
    new_all = set(KEYWORD_LIT.findall('\n'.join(new_body)))
    cu = contract.upper()

    def mention(k):
        return re.search(r'(?<![A-Z0-9_])%s(?![A-Z0-9_])' % k, cu) is not None

    unmentioned = sorted(k for k in new_all - old_all if not mention(k))
    still = sorted(k for k in old_all - new_all if mention(k))
    return unmentioned, still


def declared_commands(text: str) -> list[str]:
    out = []
    for blk in ac.usage_blocks(text):
        for m in ac.CMD_FIELD.finditer(blk):
            for cmd in re.split(r'[,\s|]+', m.group(1).strip()):
                cmd = cmd.strip().upper()
                if cmd and cmd not in out:
                    out.append(cmd)
    return out


def is_helper(text: str) -> bool:
    layer = ac.LAYER_FIELD.search(ac.comment_block(text, ac.FILE_TAG))
    if layer and layer.group(1).strip().lower() == 'helper':
        return True
    st = ac.STATUS_FIELD.search(ac.usage_block(text))
    return bool(st and 'implementation-helper' in st.group(1))


# ------------------------------------------------------------------ document contracts
def doc_citations(g: Git, ref: str) -> tuple[dict, list]:
    """-> ({cited path or dir prefix: set(contract docs)}, [(registry row, missing path)])."""
    cites: dict[str, set] = {}
    missing = []
    tracked = set(g.run('ls-tree', '-r', '--name-only', ref).splitlines())
    dirs = {p.rsplit('/', 1)[0] + '/' for p in tracked if '/' in p}
    for d in list(dirs):
        parts = d.rstrip('/').split('/')
        for n in range(1, len(parts)):
            dirs.add('/'.join(parts[:n]) + '/')

    def under(d: str) -> int:
        return sum(1 for p in tracked if p.startswith(d))

    def norm(tok: str) -> str:
        return re.sub(r':\d+$', '', tok)     # `src/x.cpp:253` cites the file

    def key_for(t: str) -> str | None:
        if (t + '/') in dirs or t.endswith('/'):
            d = t.rstrip('/') + '/'
            if d.rstrip('/') in ac.ROOTS:   # a whole source root is never a link
                return None
            return d if under(d) <= DIR_CITE_MAX else None
        return t

    def exists(tok: str) -> bool:
        t = tok.rstrip('/')
        return t in tracked or (t + '/') in dirs

    def pathlike(tok: str) -> bool:
        return '/' in tok and not tok.startswith(('http', '@', '-')) and \
            re.fullmatch(r'[A-Za-z0-9_.\-/]+', tok) is not None

    reg = g.show(ref, REGISTRY) or ''
    for line in reg.splitlines():
        if not line.startswith('|') or '`' not in line:
            continue
        cells = [c.strip() for c in line.strip('|').split('|')]
        src_cell = cells[-1]
        toks = [norm(t) for t in TICK.findall(src_cell) if pathlike(norm(t))]
        docs = [t for t in toks if t.endswith('.md')] or [REGISTRY]
        for t in toks:
            if not exists(t):
                missing.append((asc(cells[0]), t))
                continue
            key = None if t.endswith('.md') else key_for(t)
            if key is None:
                continue
            for d in docs:
                cites.setdefault(key, set()).add(d)
    for p in sorted(tracked):
        if not (p.startswith(CONTRACT_DIR) and p.endswith('.md')) or p == REGISTRY \
                or p.startswith(CONTRACT_REPORTS):
            continue
        text = g.show(ref, p) or ''
        for t in {norm(x) for x in TICK.findall(text)}:
            if not pathlike(t) or t.endswith('.md') or not exists(t):
                continue
            key = key_for(t)
            if key is not None:
                cites.setdefault(key, set()).add(p)
    return cites, missing


def docs_citing(cites: dict, path: str) -> set:
    out = set()
    for key, docs in cites.items():
        if path == key or (key.endswith('/') and path.startswith(key)):
            out |= docs
    return out


# ------------------------------------------------------------------ message drift
def message_drift(root: Path, out_json: Path) -> dict:
    """The compiled message registry against the active message store.

    Same shape as store_drift(): report-only, the JSON is the record, and the
    result stays out of 'counts' and the exit code (the messaging lane has its
    own gate, tools/fullstack_docs/message_inventory.py drift).
    """
    r = subprocess.run([sys.executable, str(HERE.parent / 'fullstack_docs' /
                                            'message_inventory.py'),
                        'drift', '--source-root', str(root), '--report-only',
                        '--out-json', str(out_json)],
                       capture_output=True, text=True, encoding='utf-8',
                       errors='replace', timeout=600)
    if r.returncode != 0 or not out_json.exists():
        return {'ran': False, 'reason': 'message_inventory.py drift exit %d: %s'
                % (r.returncode, asc(r.stderr.strip()[-300:]))}
    d = json.loads(out_json.read_text(encoding='utf-8'))['drift']
    return {'ran': True, 'count': d['count'],
            'registry': d['registry_messages'], 'store': d['store_messages'],
            'missing_in_store': len(d['missing_in_store']),
            'stale': len(d['stale_text_hash']),
            'unreferenced': len(d['unreferenced_ids']),
            'locales': {k: {'registry': v['registry'], 'store': v['store'],
                            'untranslated': v['untranslated']}
                        for k, v in d['locales'].items()},
            'exempt': d['exempt_surfaces']}


# ------------------------------------------------------------------ store drift
def store_drift(root: Path, out_json: Path) -> dict:
    store = root / STORE
    if not (store / 'HELP_ARTIFACTS.dbf').exists() and not store.exists():
        return {'ran': False, 'reason': 'HELP store not found at %s' % STORE}
    r = subprocess.run([sys.executable, str(HERE.parent / 'fullstack_docs' /
                                            'contract_inventory.py'),
                        'drift', '--source-root', str(root), '--store', str(store),
                        '--report-only', '--out-json', str(out_json)],
                       capture_output=True, text=True, encoding='utf-8',
                       errors='replace', timeout=600)
    if r.returncode != 0 or not out_json.exists():
        return {'ran': False, 'reason': 'contract_inventory.py drift exit %d: %s'
                % (r.returncode, asc(r.stderr.strip()[-300:]))}
    data = json.loads(out_json.read_text(encoding='utf-8'))
    keys = set(data.get('new_in_source', [])) | set(data.get('gone_from_source', []))
    keys |= {c['cmdkey'] for c in data.get('text_differs', [])}
    return {'ran': True, 'keys': sorted(keys),
            'new_in_source': data.get('new_in_source', []),
            'gone_from_source': data.get('gone_from_source', []),
            'text_differs': sorted({c['cmdkey'] for c in data.get('text_differs', [])})}


# ------------------------------------------------------------------ audit
def audit(root: Path, ref: str, days: int, threshold: int, drift_json: Path | None,
          with_drift: bool = True) -> dict:
    g = Git(root)
    since = '%d days ago' % days
    head = g.run('rev-parse', ref).strip()
    base = (g.run('rev-list', '-1', '--before=%s' % since, ref) or '').strip()
    commits = window_commits(g, ref, since)

    touched: dict[str, list] = {}
    script_touched: dict[str, list] = {}
    all_window_paths = set()
    for c in commits:
        for st, p in c['files']:
            all_window_paths.add(p)
            if in_scope(p):
                touched.setdefault(p, []).append('%s %s' % (c['hash'], c['date']))
            elif ac.surface.is_script_surface(p):
                script_touched.setdefault(p, []).append('%s %s' % (c['hash'], c['date']))

    # ac.DOTREF is os.path.join'd -- a BACKSLASH on Windows, which `git show`
    # does not resolve. The first run here silently skipped every dotref check
    # because of it; the unit test caught it. Absent is refused, never "clean".
    dotref = set(ac.DOTREF_ENTRY.findall(g.show(ref, DOTREF) or ''))
    if not dotref:
        raise RuntimeError('%s not readable at %s; refusing to report a clean '
                           'dotref check' % (DOTREF, ref))
    cites, registry_missing = doc_citations(g, ref)

    drift = {'ran': False, 'reason': 'skipped (--no-drift)'}
    if with_drift and drift_json is not None:
        drift = store_drift(root, drift_json)
    msg_drift = {'ran': False, 'reason': 'skipped (--no-drift)'}
    if with_drift and drift_json is not None:
        msg_drift = message_drift(root, drift_json.with_name(
            drift_json.stem + '_messages.json'))
    drift_keys = set(drift.get('keys', []))

    files = []
    for path in sorted(touched):
        old = g.show(base, path)
        new = g.show(head, path)
        f = {'path': path, 'commits': touched[path], 'findings': []}

        def add(verdict, msg):
            f['findings'].append((verdict, msg))

        if new is None and old is None:
            continue
        if new is None:
            f['change'] = 'DELETED'
            for d in sorted(docs_citing(cites, path)):
                add('FAIL', 'deleted, but contract document %s still cites it' % d)
            files.append(f)
            continue
        f['change'] = 'NEW' if old is None else 'MODIFIED'

        new_c, new_body = split_contract(new)
        old_c, old_body = split_contract(old or '')
        diff = [ln for ln in difflib.unified_diff(old_body, new_body, lineterm='', n=0)
                if ln[:1] in '+-' and not ln.startswith(('+++', '---'))]
        body_delta = len(diff)
        contract_changed = new_c != old_c
        f['body_lines_changed'] = body_delta
        f['contract_changed'] = contract_changed

        # 1. presence (audit_contracts rules, on committed text)
        if ac.FILE_TAG not in new:
            add('FAIL', 'no @dottalk.file header')
        else:
            hdr = sc.parse_banner_fields(ac.comment_block(new, ac.FILE_TAG))
            empty = [k for k in REQUIRED_HEADER if not hdr.get(k)]
            if empty:
                add('FAIL', '@dottalk.file header has empty %s' % ', '.join(empty))
        cmd_file = ac.is_command_file(path)
        helper = is_helper(new)
        has_usage = ac.USAGE_TAG in new
        if cmd_file and not helper and not has_usage:
            add('FAIL', 'command file with no @dottalk.usage contract')
        if cmd_file and not helper:
            for cmd in declared_commands(new):
                if cmd not in dotref:
                    add('FAIL', 'declares %s, not registered in %s (no help page)'
                        % (cmd, DOTREF))

        # 2. co-change
        if f['change'] == 'MODIFIED' and body_delta and not contract_changed:
            if has_usage and not helper and not drift_exempt(new_c):
                unmentioned, still = keyword_drift(old_body, new_body, new_c)
                if unmentioned:
                    add('LIKELY_STALE', 'code added keyword(s) %s; usage contract '
                        'untouched and does not mention them' % ', '.join(unmentioned))
                if still:
                    add('LIKELY_STALE', 'code removed keyword(s) %s; usage contract '
                        'still mentions them' % ', '.join(still))
            if body_delta >= threshold:
                add('REVIEW', '%d body lines changed, contract untouched -- confirm '
                    'it is still accurate' % body_delta)

        # 3. document contracts citing this file
        if f['change'] == 'NEW' or body_delta >= threshold:
            for d in sorted(docs_citing(cites, path)):
                if d in all_window_paths:
                    add('OK', 'contract document %s updated in window' % d)
                else:
                    add('REVIEW', 'contract document %s cites this file and was not '
                        'touched in the window' % d)

        # 4. HELP store
        if drift_keys and has_usage:
            mine = sorted({c.key for c in ci.contracts_in_text(path, new) if c.key}
                          & drift_keys)
            if mine:
                add('REVIEW', 'HELP store differs from this contract (%s); rebuild '
                    'with CMDHELP' % ', '.join(mine))

        files.append(f)

    for f in files:
        f['verdict'] = max((v for v, _ in f['findings']), key=RANK.get, default='OK')

    counts = {k: sum(1 for f in files if f['verdict'] == k) for k in RANK}
    scripts = script_findings(g, base, head, script_touched, cites, all_window_paths)
    return {
        'provenance': {
            'ref': ref, 'head': head[:12], 'base': base[:12] or '(none)',
            'window': since, 'commits': len(commits), 'threshold': threshold,
            'generated': dt.datetime.now().astimezone().isoformat(timespec='seconds'),
            'scope': '%s under %s' % ('/'.join(ac.EXTS), ', '.join(ac.ROOTS)),
        },
        'counts': counts,
        'files': files,
        'registry_missing': registry_missing,
        'drift': drift,
        'message_drift': msg_drift,
        'commits': [{k: c[k] for k in ('hash', 'date', 'subject')} for c in commits],
        # AIF-181 slice 3. Report-only: kept out of 'counts', the summary line,
        # the history row and the exit code, so the C++ signal is unchanged.
        'scripts': scripts,
        'script_counts': {k: sum(1 for f in scripts if f['verdict'] == k)
                          for k in ('REVIEW', 'OK')},
    }


def script_findings(g, base: str, head: str, script_touched: dict, cites: dict,
                    all_window_paths: set) -> list[dict]:
    """Scripts and build files committed in the window (AIF-181 slice 3).

    Phase A of the AIF-181 ratchet: report-only, so the worst verdict a script
    can get is REVIEW. Two checks, the ones the plan names for scripts: does it
    carry @dottalk.file with owner and status, and was a contract document that
    cites it touched in the window. No usage contract, no dotref rule.
    """
    out = []
    for path in sorted(script_touched):
        new = g.show(head, path)
        old = g.show(base, path)
        if new is None:
            continue                       # deleted scripts: nothing to grade yet
        f = {'path': path, 'commits': script_touched[path], 'findings': [],
             'change': 'NEW' if old is None else 'MODIFIED',
             'group': ac.surface.script_group(path)}
        rec = ac.surface.script_record(path, new)
        if not rec['has_banner']:
            f['findings'].append(('REVIEW', 'no @dottalk.file header'))
        elif rec['empty_required']:
            f['findings'].append(('REVIEW', '@dottalk.file header has empty %s'
                                  % ', '.join(rec['empty_required'])))
        for d in sorted(docs_citing(cites, path)):
            if d not in all_window_paths:
                f['findings'].append(('REVIEW', 'contract document %s cites this file '
                                      'and was not touched in the window' % d))
        f['verdict'] = 'REVIEW' if f['findings'] else 'OK'
        out.append(f)
    return out


# ------------------------------------------------------------------ render
def render_md(r: dict) -> str:
    p, c = r['provenance'], r['counts']
    out = ['# Contract Change Audit -- %s' % p['generated'][:10], '',
           'Weekly, deterministic, no AI. Generator: '
           '`tools/reports/build_contract_change_audit.py`.', '',
           '| | |', '| --- | --- |',
           '| Ref | `%s` at `%s` |' % (p['ref'], p['head']),
           '| Window | %s (%d commits; base `%s`) |' % (p['window'], p['commits'], p['base']),
           '| Scope | %s |' % p['scope'],
           '| Review threshold | %d changed body lines |' % p['threshold'],
           '| Generated | %s |' % p['generated'], '',
           '## Summary', '',
           '| Verdict | Files |', '| --- | --- |']
    for k in ('FAIL', 'LIKELY_STALE', 'REVIEW', 'OK'):
        out.append('| %s | %d |' % (k, c[k]))
    out.append('| Registry rows citing a missing path | %d |' % len(r['registry_missing']))
    out.append('')

    for k in ('FAIL', 'LIKELY_STALE', 'REVIEW'):
        rows = [f for f in r['files'] if f['verdict'] == k]
        if not rows:
            continue
        out += ['## %s' % k, '']
        for f in rows:
            out.append('### `%s`' % f['path'])
            out.append('%s; body lines changed: %s; contract changed: %s; commits: %s'
                       % (f['change'], f.get('body_lines_changed', '-'),
                          'yes' if f.get('contract_changed') else 'no',
                          ', '.join(f['commits'])))
            out.append('')
            for v, m in f['findings']:
                if v != 'OK':
                    out.append('- **%s** %s' % (v, m))
            out.append('')

    ok = [f for f in r['files'] if f['verdict'] == 'OK']
    if ok:
        out += ['## OK', '', '| File | Change | Body lines | Contract changed |',
                '| --- | --- | --- | --- |']
        for f in ok:
            out.append('| `%s` | %s | %s | %s |' % (
                f['path'], f['change'], f.get('body_lines_changed', '-'),
                'yes' if f.get('contract_changed') else 'no'))
        out.append('')

    if r['registry_missing']:
        out += ['## Contract registry rows citing a missing path', '',
                '| Contract | Missing path |', '| --- | --- |']
        for row, path in r['registry_missing']:
            out.append('| %s | `%s` |' % (row, path))
        out.append('')

    sc_rows = r.get('scripts', [])
    if sc_rows:
        sc_c = r['script_counts']
        out += ['## Scripts (AIF-181, report-only)', '',
                'Scripts and build files committed in the window. Not counted in the '
                'Summary above, the history row or the exit code. REVIEW %d, OK %d.'
                % (sc_c['REVIEW'], sc_c['OK']), '',
                '| Script | Change | Verdict | Finding |', '| --- | --- | --- | --- |']
        for f in sc_rows:
            msg = '; '.join(m for _, m in f['findings']) or '-'
            out.append('| `%s` | %s | %s | %s |' % (f['path'], f['change'],
                                                   f['verdict'], msg))
        out.append('')

    d = r['drift']
    out += ['## HELP store drift', '']
    if not d.get('ran'):
        out.append('Not measured: %s' % d.get('reason'))
    else:
        out.append('Measured by `contract_inventory.py drift --report-only` against the '
                   'WORKING TREE (not the ref). %d command key(s) differ: %d new in source, '
                   '%d gone from source, %d with changed text.'
                   % (len(d['keys']), len(d['new_in_source']), len(d['gone_from_source']),
                      len(d['text_differs'])))
        if d['keys']:
            out.append('')
            out.append(', '.join('`%s`' % k for k in d['keys']))
    out.append('')

    m = r.get('message_drift', {})
    out += ['## Message store drift', '']
    if not m.get('ran'):
        out.append('Not measured: %s' % m.get('reason'))
    else:
        out.append('Measured by `message_inventory.py drift --report-only`: compiled '
                   'registry %d message(s), store %d; %d missing in the store, %d stale '
                   'text(s), %d id(s) nothing references; %d drift item(s) in all.'
                   % (m['registry'], m['store'], m['missing_in_store'], m['stale'],
                      m['unreferenced'], m['count']))
        out.append('')
        out.append('| locale | registry | store | untranslated |')
        out.append('| --- | ---: | ---: | ---: |')
        for loc, v in sorted(m['locales'].items()):
            out.append('| %s | %d | %d | %d |' % (loc, v['registry'], v['store'],
                                                v['untranslated']))
        for prefix, why in sorted(m['exempt'].items()):
            out.append('')
            out.append('Exempt: `%s` -- %s' % (prefix, why))
    out.append('')

    out += ['## Commits in window', '']
    for cm in r['commits']:
        out.append('- `%s` %s %s' % (cm['hash'], cm['date'], cm['subject']))
    out += ['', '## Method', '',
            '- FAIL: no `@dottalk.file`; empty owner/status; command file with no '
            '`@dottalk.usage`; declared command not in `include/dotref.hpp`; deleted file '
            'still cited by a contract document; registry row citing a missing path.',
            '- LIKELY_STALE: usage contract untouched while the code added a quoted '
            'keyword literal the contract never mentions, or removed one it still mentions.',
            '- REVIEW: contract untouched on a change of >= threshold body lines; a '
            'contract document citing the file not touched in the window; HELP store '
            'differs from the file\'s contract.',
            '- Verdicts read committed content only (`git show`), never the working tree.',
            '- A REVIEW is a prompt, not a defect: many changes do not move the contract.',
            '- Scripts (AIF-181 phase A): REVIEW for a missing or incomplete '
            '`@dottalk.file`, or a citing contract document not touched; never FAIL.',
            '']
    return asc('\n'.join(out))


def summary_line(r: dict) -> str:
    c = r['counts']
    return asc('contract-change-audit %s@%s window=%s files=%d FAIL=%d LIKELY_STALE=%d '
               'REVIEW=%d OK=%d registry_missing=%d' % (
                   r['provenance']['ref'], r['provenance']['head'], r['provenance']['window'],
                   len(r['files']), c['FAIL'], c['LIKELY_STALE'], c['REVIEW'], c['OK'],
                   len(r['registry_missing'])))


def notify(a, root: Path, stamp: str, counts, registry_missing: int, prov,
           report, log, error: str | None = None) -> list[str]:
    """Best-effort BBS post and summary email. Each channel returns a status line
    that is printed and logged; none of them can change the audit's exit code."""
    if not (a.notify_bbs or a.notify_email):
        return []
    try:
        return _notify(a, root, stamp, counts, registry_missing, prov, report, log, error)
    except Exception as e:   # a notifier bug must never change the audit's exit code
        msg = asc('notify: FAILED -- %s: %s' % (type(e).__name__, e))
        print(msg)
        if log:
            log.write(msg + '\n')
        return [msg]


def _notify(a, root, stamp, counts, registry_missing, prov, report, log, error):
    import report_notify as rn

    def shown(path):
        try:
            return path.relative_to(root).as_posix()
        except ValueError:
            return str(path)
    if counts is None:
        head = 'FAILED TO RUN: %s' % error
        bbs_body = 'RUN=CONTRACT-AUDIT-%s | STATE=failed to run | OPEN=%s' % (stamp, error)
    else:
        head = 'FAIL=%d LIKELY_STALE=%d REVIEW=%d OK=%d registry_missing=%d' % (
            counts['FAIL'], counts['LIKELY_STALE'], counts['REVIEW'], counts['OK'],
            registry_missing)
        bbs_body = ('RUN=CONTRACT-AUDIT-%s | STATE=FAIL=%d STALE=%d REVIEW=%d OK=%d | '
                    'DID=weekly contract co-change audit %s@%s, %s | REPORT=%s' % (
                        stamp, counts['FAIL'], counts['LIKELY_STALE'], counts['REVIEW'],
                        counts['OK'], prov['ref'], prov['head'][:9], prov['window'],
                        shown(report) if report else '(not written)'))
    out = []
    if a.notify_bbs:
        out.append(rn.post_bbs(a.bbs_member, a.bbs_board, 'CONTRACT-AUDIT', asc(bbs_body),
                               dry_run=a.notify_dry_run))
    if a.notify_email:
        body = 'Weekly contract co-change audit, %s\n\n%s\n\nReport: %s\n' % (
            stamp, head, report if report else '(not written)')
        out.append(rn.send_email(root, asc('[x64base] Contract audit %s: %s' % (stamp, head)),
                                 asc(body), dry_run=a.notify_dry_run))
    for s in out:
        print(asc(s))
        if log:
            log.write(asc(s) + '\n')
    return out


def report_stamp(weekly: Path, generated: str) -> str:
    """The dated report name. A second run on the same day used to overwrite the
    first one's report; it now gets the run's time, so every run keeps its own."""
    stamp = generated[:10]
    if (weekly / ('CONTRACT_CHANGE_AUDIT_%s.md' % stamp)).exists():
        stamp += '_' + generated[11:19].replace(':', '')
    return stamp


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--root', default=str(DEFAULT_ROOT))
    ap.add_argument('--ref', default='development')
    ap.add_argument('--days', type=int, default=7)
    ap.add_argument('--threshold', type=int, default=20)
    ap.add_argument('--weekly', action='store_true',
                    help='write dated .md/.json, history row and run.log to %s' % WEEKLY)
    ap.add_argument('--out-md', help='write the Markdown report here')
    ap.add_argument('--out-json', help='write the JSON payload here')
    ap.add_argument('--no-drift', action='store_true', help='skip the HELP store drift run')
    ap.add_argument('--notify-bbs', action='store_true',
                    help='post a one-line summary to the BBS (best effort)')
    # NOT member.derald: USER TOKEN replaces a member's single credential, so a
    # token minted for the owner would replace the owner's password. The robot
    # posts as its own SERVICE member (USER ADD ... SERVICE; USER TOKEN ...).
    ap.add_argument('--bbs-member', default='member.svc.contract_audit',
                    help='SERVICE member to post as; its own token must exist')
    ap.add_argument('--bbs-board', default='board.worklog')
    ap.add_argument('--notify-email', action='store_true',
                    help='email the summary line + report path to git config user.email')
    ap.add_argument('--notify-dry-run', action='store_true',
                    help='build the notifications and log them; send nothing')
    a = ap.parse_args(argv)

    root = Path(a.root).resolve()
    weekly = root / WEEKLY
    log = None
    if a.weekly:
        weekly.mkdir(parents=True, exist_ok=True)
        log = (weekly / 'run.log').open('a', encoding='ascii', errors='replace')
        log.write('=== %s (%s)\n' % (dt.datetime.now().astimezone().isoformat(
            timespec='seconds'), sys.executable))
    try:
        scratch = (weekly if a.weekly else root / 'tmp')
        scratch.mkdir(parents=True, exist_ok=True)
        drift_json = scratch / '_contract_change_audit_drift.json'
        r = audit(root, a.ref, a.days, a.threshold, drift_json, not a.no_drift)
        for scratch_json in (drift_json, drift_json.with_name(
                drift_json.stem + '_messages.json')):
            if scratch_json.exists():
                scratch_json.unlink()
        md = render_md(r)
        js = json.dumps(r, indent=2, sort_keys=True, default=list)
        stamp = r['provenance']['generated'][:10]
        if a.weekly:
            stamp = report_stamp(weekly, r['provenance']['generated'])
            (weekly / ('CONTRACT_CHANGE_AUDIT_%s.md' % stamp)).write_text(md, encoding='ascii')
            (weekly / ('CONTRACT_CHANGE_AUDIT_%s.json' % stamp)).write_text(
                asc(js), encoding='ascii')
            with (weekly / HISTORY).open('a', encoding='ascii') as h:
                h.write(asc(json.dumps({'date': stamp[:10], 'report': stamp,
                                        **r['provenance'], **r['counts'],
                                        'registry_missing': len(r['registry_missing'])},
                                       sort_keys=True)) + '\n')
            # Which files changed, run to run: SYSCONTRACTCHG (contract_change_log.py).
            # Best effort, after the report is safely written; never changes the exit code.
            msg = ccl.log_weekly(root, json.loads(js), '%s/CONTRACT_CHANGE_AUDIT_%s.md' % (WEEKLY, stamp))
            print(msg)
            log.write(msg + '\n')
        if a.out_md:
            Path(a.out_md).write_text(md, encoding='ascii')
        if a.out_json:
            Path(a.out_json).write_text(asc(js), encoding='ascii')
        line = summary_line(r)
        print(line)
        if log:
            log.write(line + '\n')
        c = r['counts']
        report = (weekly / ('CONTRACT_CHANGE_AUDIT_%s.md' % stamp)) if a.weekly else \
            (Path(a.out_md).resolve() if a.out_md else None)
        notify(a, root, stamp, c, len(r['registry_missing']), r['provenance'],
               report, log)
        return 3 if (c['FAIL'] or c['LIKELY_STALE'] or c['REVIEW']
                     or r['registry_missing']) else 0
    except Exception:  # a scheduled task has no console: record, then fail loudly
        tb = asc(traceback.format_exc())
        print(tb, file=sys.stderr)
        if log:
            log.write('FAILED\n' + tb)
        notify(a, root, dt.date.today().isoformat(), None, 0, None, None, log,
               error=tb.strip().splitlines()[-1])
        return 1
    finally:
        if log:
            log.close()


if __name__ == '__main__':
    raise SystemExit(main())
