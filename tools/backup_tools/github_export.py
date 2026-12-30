#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: backup
# layer: tool
# owns: the export of GitHub-only material (pull requests, reviews, releases and their files) and the shipped index
# project: project.x64base.runtime
# lane: AIF-190
# owner: member.derald
# status: candidate
# entry: python tools/backup_tools/github_export.py --out <dir> --cache <dir>
# invoked_by: tools/backup_tools/grimwood_backup.ps1
"""github_export.py -- keep what only GitHub holds.

The nightly backup already carries every repository as a git bundle. What a
bundle cannot carry lives only on GitHub: pull request bodies (they hold the
gate tables and the reasons behind changes), their comments and reviews, and
release pages with their downloadable files (ODBC driver builds, beta zips).

This tool writes all of it under --out:

    github/<owner>__<repo>/pulls/<number>.json   PR, issue comments, reviews, review comments
    github/<owner>__<repo>/releases/<tag>/release.json
    github/<owner>__<repo>/releases/<tag>/assets/<file>
    github/shipped.json                          the shipped index (see below)
    github/README.txt

--cache is a folder that survives between runs. Release files are downloaded
into it once (keyed by asset id and size) and PR detail is re-fetched only when
the PR's updated_at changes, so a nightly run fetches only what is new.

GitHub sometimes answers late or not at all. A call that fails that way is tried
four times. If one PR or release still cannot be read, it is named as an error and
the rest is exported all the same; of a PR, the copy from an earlier night is kept.

The shipped index is one entry per merged PR and per published release:
repository, number or tag, title, date, AIF ids, gate result counts parsed
from the PR body's gate table, and the GitHub URL. It holds no local paths, so
it is safe to publish. --shipped-out writes a second copy (JSON plus a short
Markdown page) for the AI portal feed `feed.github.shipped`.

Uses the `gh` CLI with whatever account it is signed in as. Exit 0 = complete,
1 = something failed (the message names it), 2 = bad arguments.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import shutil
import subprocess
import sys
import tempfile
import time
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

DEFAULT_REPOS = ["deraldg/x64base", "deraldg/dottalkpp"]
AIF_RE = re.compile(r"\bAIF-(\d{3})\b", re.IGNORECASE)
GATE_ROW_RE = re.compile(r"^\|[^|\n]*\|\s*(PASS|FAIL|ADVISORY|SKIP|WARN|RED|GREEN|BLOCKED)\s*\|", re.MULTILINE)


WAITS = (5, 20, 60)             # seconds before the second, third and fourth try
JSON_LIMIT, FILE_LIMIT = 300, 1800
PATIENCE = 900                 # seconds lost to failed calls in one run; then GitHub is taken to be down
_lost = 0.0
# An answer that will be the same next time: no such thing, not allowed, not signed in.
FINAL_RE = re.compile(r"HTTP 4(?!08|29)\d\d|gh auth login")


class ExportError(RuntimeError):
    pass


def gh(what: str, args: list[str], limit: int, dest: Path | None = None) -> bytes:
    """Run gh, again when GitHub did not answer. -> its output, or b"" when it went to `dest`."""
    global _lost
    for wait in (*WAITS, None):
        if _lost > PATIENCE:
            raise ExportError(f"{what} was not asked for: GitHub has not been answering tonight")
        began = time.monotonic()
        with (dest.open("wb") if dest else tempfile.TemporaryFile()) as out:
            try:
                proc = subprocess.run(["gh", "api", *args], stdout=out, stderr=subprocess.PIPE, timeout=limit)
                if proc.returncode == 0:
                    if dest:
                        return b""
                    out.seek(0)
                    return out.read()
                why = f"exited {proc.returncode}: {proc.stderr.decode('utf-8', 'replace').strip()}"
            except subprocess.TimeoutExpired:
                why = f"gave no answer in {limit} s"
        _lost += time.monotonic() - began + (wait or 0)
        limited = "rate limit" in why.lower()
        if wait is None or (FINAL_RE.search(why) and not limited):
            break
        print(f"  {what} {why}; trying again in {wait} s", flush=True)
        time.sleep(wait)
    raise ExportError(f"{what} {why}")


def gh_json(endpoint: str, paginate: bool = False) -> Any:
    """GET a GitHub API endpoint through gh; paginated lists are flattened."""
    args = ["-H", "Accept: application/vnd.github+json", endpoint]
    if paginate:
        args += ["--paginate", "--slurp"]
    data = json.loads(gh(f"gh api {endpoint}", args, JSON_LIMIT).decode("utf-8"))
    if paginate:
        flat: list[Any] = []
        for page in data:
            flat.extend(page if isinstance(page, list) else [page])
        return flat
    return data


def gh_download_asset(repo: str, asset_id: int, dest: Path) -> None:
    tmp = dest.with_name(dest.name + ".part")
    tmp.parent.mkdir(parents=True, exist_ok=True)
    try:
        gh(f"asset {asset_id} of {repo}",
           ["-H", "Accept: application/octet-stream", f"repos/{repo}/releases/assets/{asset_id}"], FILE_LIMIT, tmp)
    except ExportError:
        tmp.unlink(missing_ok=True)
        raise
    tmp.replace(dest)


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def safe_name(text: str) -> str:
    return re.sub(r"[^A-Za-z0-9._-]+", "_", text).strip("_") or "_"


def write_json(path: Path, data: Any) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


def aif_ids(*texts: str | None) -> list[str]:
    found: list[str] = []
    for t in texts:
        for m in AIF_RE.finditer(t or ""):
            ident = f"AIF-{m.group(1)}"
            if ident not in found:
                found.append(ident)
    return found


def gate_counts(body: str | None) -> dict[str, int]:
    counts: dict[str, int] = {}
    for m in GATE_ROW_RE.finditer(body or ""):
        key = m.group(1).upper()
        counts[key] = counts.get(key, 0) + 1
    return counts


def export_pulls(repo: str, repo_dir: Path, cache_dir: Path, log, errors: list[str]) -> list[dict[str, Any]]:
    try:
        pulls = gh_json(f"repos/{repo}/pulls?state=all&per_page=100", paginate=True)
    except ExportError as exc:
        have = sorted((cache_dir / "pulls" / safe_name(repo)).glob("*.json"), key=lambda f: -int(f.stem))
        pulls = [json.loads(f.read_text(encoding="utf-8"))["pull"] for f in have]
        errors.append(f"{repo}: the list of PRs could not be read ({exc}); the {len(pulls)} of earlier nights are kept")
        log(f"  FAILED {errors[-1]}")
    shipped: list[dict[str, Any]] = []
    fetched = 0
    for pr in pulls:
        n = pr["number"]
        cached = cache_dir / "pulls" / safe_name(repo) / f"{n}.json"
        old = json.loads(cached.read_text(encoding="utf-8")) if cached.exists() else None
        record = old if old and old.get("pull", {}).get("updated_at") == pr.get("updated_at") else None
        if record is None:
            try:
                record = {
                    "pull": gh_json(f"repos/{repo}/pulls/{n}"),
                    "issue_comments": gh_json(f"repos/{repo}/issues/{n}/comments?per_page=100", paginate=True),
                    "reviews": gh_json(f"repos/{repo}/pulls/{n}/reviews?per_page=100", paginate=True),
                    "review_comments": gh_json(f"repos/{repo}/pulls/{n}/comments?per_page=100", paginate=True),
                }
                write_json(cached, record)
                fetched += 1
            except ExportError as exc:
                errors.append(f"{repo} PR {n}: {exc}; " + ("the copy of an earlier night is kept" if old else "only its body is kept"))
                log(f"  FAILED {errors[-1]}")
                # Never cached, so the next night asks again.
                record = old or {"pull": pr, "issue_comments": [], "reviews": [], "review_comments": [], "incomplete": True}
        write_json(repo_dir / "pulls" / f"{n}.json", record)
        p = record["pull"]
        if p.get("merged_at"):
            shipped.append({
                "kind": "pr",
                "repo": repo,
                "id": str(n),
                "title": p.get("title") or "",
                "date": p["merged_at"],
                "merged_by": (p.get("merged_by") or {}).get("login"),
                "base": (p.get("base") or {}).get("ref"),
                "head": (p.get("head") or {}).get("ref"),
                "aif": aif_ids(p.get("title"), (p.get("head") or {}).get("ref"), p.get("body")),
                "gates": gate_counts(p.get("body")),
                "comments": len(record["issue_comments"]) + len(record["review_comments"]),
                "reviews": len(record["reviews"]),
                "url": p.get("html_url"),
            })
    log(f"  {repo}: {len(pulls)} PRs ({fetched} fetched, {len(pulls) - fetched} from cache), {len(shipped)} merged")
    return shipped


def export_releases(repo: str, repo_dir: Path, cache_dir: Path, log, errors: list[str]) -> list[dict[str, Any]]:
    releases = gh_json(f"repos/{repo}/releases?per_page=100", paginate=True)
    shipped: list[dict[str, Any]] = []
    downloaded = 0
    total_bytes = 0
    for rel in releases:
        tag = rel.get("tag_name") or str(rel["id"])
        rel_dir = repo_dir / "releases" / safe_name(tag)
        write_json(rel_dir / "release.json", rel)
        asset_rows = []
        for a in rel.get("assets", []):
            cached = cache_dir / "assets" / safe_name(repo) / str(a["id"]) / safe_name(a["name"])
            try:
                if not cached.exists() or cached.stat().st_size != a["size"]:
                    gh_download_asset(repo, a["id"], cached)
                    downloaded += 1
                if cached.stat().st_size != a["size"]:
                    raise ExportError(f"{cached.stat().st_size} bytes, GitHub says {a['size']}")
            except ExportError as exc:
                errors.append(f"{repo} {tag} {a['name']}: {exc}")
                log(f"  FAILED {errors[-1]}")
                continue
            dest = rel_dir / "assets" / safe_name(a["name"])
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(cached, dest)
            total_bytes += a["size"]
            asset_rows.append({"name": a["name"], "bytes": a["size"], "sha256": sha256(dest)})
        write_json(rel_dir / "assets.json", asset_rows)
        if not rel.get("draft"):
            shipped.append({
                "kind": "release",
                "repo": repo,
                "id": tag,
                "title": rel.get("name") or tag,
                "date": rel.get("published_at") or rel.get("created_at"),
                "prerelease": bool(rel.get("prerelease")),
                "aif": aif_ids(rel.get("name"), rel.get("body")),
                "assets": len(asset_rows),
                "bytes": sum(r["bytes"] for r in asset_rows),
                "url": rel.get("html_url"),
            })
    log(f"  {repo}: {len(releases)} releases, {total_bytes / 1048576:.1f} MB of files ({downloaded} downloaded, rest from cache)")
    return shipped


def shipped_markdown(index: dict[str, Any]) -> str:
    lines = [
        "# What shipped (GitHub merged PRs and releases)",
        "",
        f"Generated {index['generated_at_utc']} by `tools/backup_tools/github_export.py` (AIF-190).",
        "Registered as AI portal feed `feed.github.shipped`. Newest first. Full PR bodies,",
        "comments, reviews and release files are in the nightly backup's `github.zip`.",
        "",
        "| Date (UTC) | Repo | Item | Title | AIF | Gates |",
        "| --- | --- | --- | --- | --- | --- |",
    ]
    for e in index["items"]:
        item = f"[PR {e['id']}]({e['url']})" if e["kind"] == "pr" else f"[{e['id']}]({e['url']})"
        gates = ", ".join(f"{k} {v}" for k, v in sorted(e.get("gates", {}).items())) if e["kind"] == "pr" else f"{e['assets']} files"
        title = (e["title"] or "").replace("|", "/")
        lines.append(f"| {e['date'][:10]} | {e['repo'].split('/')[-1]} | {item} | {title} | {' '.join(e['aif'])} | {gates} |")
    return "\n".join(lines) + "\n"


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out", required=True, type=Path, help="folder to write github/ into")
    ap.add_argument("--cache", required=True, type=Path, help="persistent cache folder (release files, PR detail)")
    ap.add_argument("--repo", action="append", dest="repos", help="owner/name; repeat. Default: x64base and dottalkpp")
    ap.add_argument("--shipped-out", type=Path, help="folder for the portal feed copy: shipped_latest.json and .md")
    args = ap.parse_args(argv)
    repos = args.repos or DEFAULT_REPOS

    def log(msg: str) -> None:
        print(msg, flush=True)

    root = args.out / "github"
    if root.exists():
        shutil.rmtree(root)
    root.mkdir(parents=True)
    items: list[dict[str, Any]] = []
    errors: list[str] = []
    whole_lists = True
    for repo in repos:
        repo_dir = root / safe_name(repo.replace("/", "__"))
        for step in (export_pulls, export_releases):
            try:
                items.extend(step(repo, repo_dir, args.cache, log, errors))
            except ExportError as exc:
                whole_lists = False
                errors.append(f"{repo} {step.__name__}: {exc}")
                log(f"  FAILED {repo} {step.__name__}: {exc}")
    items.sort(key=lambda e: (e["date"] or "", e["repo"], e["id"]), reverse=True)
    index = {
        "schema": "x64base.github.shipped.v1",
        "generated_at_utc": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "repos": repos,
        "complete": not errors,
        "errors": errors,
        "items": items,
    }
    write_json(root / "shipped.json", index)
    (root / "README.txt").write_text(
        "GitHub-only material exported by tools/backup_tools/github_export.py (AIF-190).\n"
        "pulls/<n>.json: the PR as GitHub returns it, plus issue_comments, reviews, review_comments.\n"
        "releases/<tag>/: release.json, assets.json (sha256 of each file), assets/ (the files).\n"
        "shipped.json: one entry per merged PR and published release, newest first.\n",
        encoding="utf-8")
    if args.shipped_out and not whole_lists:
        log(f"  the shipped index in {args.shipped_out} stays as it was: this one has gaps")
    elif args.shipped_out:
        args.shipped_out.mkdir(parents=True, exist_ok=True)
        write_json(args.shipped_out / "shipped_latest.json", index)
        (args.shipped_out / "shipped_latest.md").write_text(shipped_markdown(index), encoding="utf-8")
    n_pr = sum(1 for e in items if e["kind"] == "pr")
    log(f"shipped index: {n_pr} merged PRs, {len(items) - n_pr} releases; complete={not errors}")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
