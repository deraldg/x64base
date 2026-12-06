# @dottalk.file v1
# subsystem: bindings
# layer: tool
# owns: historical one-shot AIF-177 patch preparation; do not run or extend
# project: project.x64base.odbc
# lane: AIF-177
# owner: member.derald
# status: retired
"""Prepare an AIF-177-only patch; validate with a temporary Git index.

Does not stage, commit, reset, or modify the working tree's source files.
Run from D:/code/ccode with .venv312/Scripts/python.exe tools/odbc/prepare_commit.py.
"""
from pathlib import Path
import difflib
import hashlib
import json
import os
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
BASELINE = '83afc4490b0a9feff5309f9fddb1ee3e423558a9'


def git(*args, env=None):
    return subprocess.check_output(['git', *args], cwd=ROOT, env=env)


def read(path):
    return (ROOT / path).read_text(encoding='utf-8-sig')


def block(text, pattern):
    matches = list(re.finditer(pattern, text, re.M | re.S))
    if len(matches) != 1:
        raise RuntimeError(f'Expected exactly one lane block: {pattern}')
    return matches[0].group()


def main():
    assert git('branch', '--show-current').strip() == b'development', 'Wrong branch'
    assert not git('diff', '--cached', '--name-only').strip(), 'Existing staged work; stop'
    base = git('rev-parse', 'HEAD').decode().strip()
    assert base == BASELINE, 'HEAD moved; re-review package ownership before updating baseline'
    full = [
        'include/xbase.hpp', 'src/xbase/dbarea.cpp', 'src/xbase/dbf_file.cpp',
        'src/xbase/record_view.cpp', 'src/xbase/x64_field_meta.cpp', 'src/xbase/xbase_locks.cpp',
        'coordination/aif/AIF-177.claim',
        'docs/contracts/X64BASE_ODBC_SPIKE_CONTRACT_V1.md',
        'docs/contracts/CONTRACT_REGISTRY_V1.md',
        'labtalk/ai_portal/PORTAL_SEARCH_MAP_V1.md',
        'tools/odbc/prepare_commit.py',
    ]
    # These directories/patterns belong exclusively to AIF-177. Expand to an
    # explicit reviewed path manifest; never pass a directory to git add.
    patterns = [
        'bindings/odbc/**/*', 'docs/maintenance/*ODBC*.md',
        'labtalk/registries/runs.d/CODEX-20261201-ODBC-*.yaml',
        'labtalk/registries/proofs.d/proof.x64base.odbc.*.yaml',
        'labtalk/proofs/runs/20261201_aif177_*/*.txt',
    ]
    for pattern in patterns:
        full += [p.relative_to(ROOT).as_posix() for p in ROOT.glob(pattern) if p.is_file()]
    shared = {
        'labtalk/registries/projects.yaml': ('projects:\n',
            r'  - id: project\.x64base\.odbc\n.*?(?=  - id:)'),
        'labtalk/registries/ai_portal_tasks.yaml': ('tasks:\n',
            r'  - id: task\.x64base\.odbc\.connection_spike\n.*?(?=  - id:)'),
    }
    desired = {p: read(p) for p in sorted(set(full))}
    tracked = set(git('ls-files').decode().splitlines())
    old = {}

    def baseline(path):
        return git('show', f'{base}:{path}').decode('utf-8-sig').replace('\r\n', '\n') if path in tracked else ''

    for path, (anchor, pattern) in shared.items():
        before = baseline(path)
        assert before.count(anchor) == 1 and 'id: project.x64base.odbc\n' not in before
        desired[path] = before.replace(anchor, anchor + block(read(path), pattern), 1)
    path = 'labtalk/registries/proofs.yaml'
    records = re.findall(r'^- id: proof\.x64base\.odbc\.[^\n]+\n.*?(?=^- id:|\Z)', read(path), re.M | re.S)
    assert len(records) == 3
    desired[path] = baseline(path).rstrip() + '\n' + ''.join(records)
    for path, marker, heading, anchor in [
        ('docs/ai-friendly/AI_FRIENDLY_DASHBOARD_V1.md', 'CODEX-20261201-ODBC-', '## Session Log\n', '| --- | --- | --- | --- |\n'),
        ('docs/ai-friendly/AI_INTERACTION_INTAKE_QUEUE_V1.md', '| AIF-177 |', '## Seed Rows\n', '| --- | --- | --- | --- | --- | --- | --- |\n'),
    ]:
        lines = [line for line in read(path).splitlines(True) if line.startswith('|') and marker in line]
        assert lines and baseline(path).count(heading) == 1
        prefix, section = baseline(path).split(heading)
        assert anchor in section
        desired[path] = prefix + heading + section.replace(anchor, anchor + ''.join(lines), 1)
    patch = []
    for path, after in sorted(desired.items()):
        before = old[path] = baseline(path)
        if before == after:
            continue
        patch.append(f'diff --git a/{path} b/{path}\n')
        if path not in tracked:
            patch.append('new file mode 100644\n')
        patch += difflib.unified_diff(before.splitlines(True), after.splitlines(True),
            fromfile=f'a/{path}' if path in tracked else '/dev/null', tofile=f'b/{path}')
    payload = ''.join(patch).encode('utf-8')
    out = ROOT / 'build-odbc-spike/review-package'
    out.mkdir(parents=True, exist_ok=True)
    patch_path = out / 'aif177.patch'
    patch_path.write_bytes(payload)
    expected = sorted(p for p in desired if old[p] != desired[p])
    index_path = ROOT / git('rev-parse', '--git-path', 'index').decode().strip()
    index_before = index_path.read_bytes()
    with tempfile.TemporaryDirectory(prefix='aif177-index-') as tmp:
        env = dict(os.environ, GIT_INDEX_FILE=str(Path(tmp) / 'index'))
        git('read-tree', base, env=env)
        git('apply', '--cached', '--check', str(patch_path), env=env)
        git('apply', '--cached', str(patch_path), env=env)
        actual = sorted(git('diff', '--cached', '--name-only', env=env).decode().splitlines())
        assert actual == expected, 'Patch scope differs from manifest'
        # Preserve captured transcripts byte-for-byte, including their terminal
        # blank lines. Still reject trailing spaces and space-before-tab errors.
        git('-c', 'core.whitespace=blank-at-eol,space-before-tab,-blank-at-eof', 'diff', '--cached', '--check', env=env)
        tree = git('write-tree', env=env).decode().strip()
    assert index_path.read_bytes() == index_before, 'Real index changed concurrently; inspect'
    manifest = dict(baseline=base, candidate_tree=tree,
        patch_sha256=hashlib.sha256(payload).hexdigest(), paths=expected,
        working_sha256={p: hashlib.sha256((ROOT / p).read_bytes()).hexdigest() for p in expected})
    (out / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
    print(f'PASS: {len(expected)} explicit paths; temporary-index apply and diff checks passed')
    print(f'Baseline: {base}\nPatch: {patch_path}\nSHA256: {manifest["patch_sha256"]}')
    print('Real index unchanged. Owner reviews patch/manifest before staging; no commit or push performed.')


if __name__ == '__main__':
    main()
