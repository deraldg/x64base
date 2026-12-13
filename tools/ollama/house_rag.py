#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: host
# layer: helper
# owns: local retrieval (RAG) over the x64base manuals through the house Ollama server
# project: project.x64base.local_ai
# lane: AIF-187
# owner: member.derald
# status: candidate
# entry: python tools/ollama/house_rag.py build|ask|eval
# invoked_by: maintainer
"""house_rag.py -- local RAG over the x64base manuals (AIF-187 item 2; AIF-192 R1).

Everything stays on this machine. The tool talks only to a LOOPBACK Ollama
server (default the WSL house server, 127.0.0.1:11434, started with cloud off by
tools/ollama/start_house_ollama.ps1) and refuses any other host.

  build  Split the corpus at headings into chunks, embed each chunk with
         nomic-embed-text, and write the derived index to
         dottalkpp/data/tmp/rag/ (gitignored). The corpus (AIF-192 rung R1):
           manuals   docs/manuals/user, developer, command_reference (*.md)
           portal    AI_PORTAL.md, AI_README.md, labtalk/ai_portal/*.md (not
                     TIER0_STATE.md), .claude/skills/*/SKILL.md and the BBS
                     operations runbook
           site      the website FAQ (content/docs/getting-started/faq.mdx in
                     the site tree named by --site, X64BASE_SITE_TREE or
                     tmp/site_tree.txt); cited as site:<path>; skipped, with a
                     note, when no site tree is configured
         --manuals-only builds the V2 corpus alone. Outputs:
           chunks.jsonl              one chunk per line, vector included
           SYSRAGCHUNK_IMPORT.csv    the same rows for the x64 table SYSRAGCHUNK
           manifest.json             model, server version, corpus commit, counts
  ask    Embed a question, take the top-k chunks by cosine similarity, and have
         the chat model (default qwen3:8b) answer from those chunks only, citing
         file#anchor.
  eval   Score retrieval on the golden set tools/ollama/rag_golden_v1.csv: a hit
         is the expected file among the top k. No generation, so it is quick.

Vectors are stored as base64 of little-endian float32 (house ruling M-b:
little-endian everywhere). nomic-embed-text expects task prefixes, so documents
are embedded as "search_document: ..." and questions as "search_query: ...".

Optional and orthogonal (gate 6b): nothing in the build, the gates or the manual
pipeline reads this tool or its output. The engine never reads the portal, the
skills or the site: this TOOL copies their text into the derived x64 table
SYSRAGCHUNK, and TALK reads only that table. Standard library only.

Usage (PowerShell 7, from D:\\code\\ccode):
    $py = ".\\.venv312\\Scripts\\python.exe"
    & $py tools\\ollama\\house_rag.py build
    & $py tools\\ollama\\house_rag.py ask "How do I remove deleted records for good?"
    & $py tools\\ollama\\house_rag.py eval
"""
from __future__ import annotations

import argparse
import array
import base64
import csv
import datetime as dt
import hashlib
import http.client
import json
import math
import os
import re
import shutil
import subprocess
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
OUT = REPO / "dottalkpp" / "data" / "tmp" / "rag"
CORPUS_DIRS = ["docs/manuals/user", "docs/manuals/developer", "docs/manuals/command_reference"]
# AIF-192 R1: the AI portal, the skills and the BBS runbook. Tracked files only.
PORTAL_SPECS = ["AI_PORTAL.md", "AI_README.md", "docs/maintenance/AI_BBS_OPERATIONS_RUNBOOK_V1.md",
                "labtalk/ai_portal/*.md", ".claude/skills/*/SKILL.md"]
# regenerated on every commit (perishable state, not an answer source)
PORTAL_SKIP = {"labtalk/ai_portal/TIER0_STATE.md"}
SITE_FILES = ["content/docs/getting-started/faq.mdx"]
SITE_PREFIX = "site:"
SITE_CONFIG = REPO / "tmp" / "site_tree.txt"
GOLDEN = REPO / "tools" / "ollama" / "rag_golden_v1.csv"
DEFAULT_SERVER = "http://127.0.0.1:11434"
EMBED_MODEL = "nomic-embed-text"
CHAT_MODEL = "qwen3:8b"
MAX_CHARS = 1800
MIN_CHARS = 80
BATCH = 32
HEADING = re.compile(r"^(#{1,4})\s+(.*\S)\s*$")


# ---------------------------------------------------------------- server ----
def check_server(server: str) -> str:
    host = urllib.parse.urlparse(server).hostname or ""
    if host not in ("127.0.0.1", "localhost", "::1"):
        sys.exit(f"STOP: {server} is not a loopback server. house_rag talks only to a local Ollama.")
    try:
        return post_json(server, "/api/version", None).get("version", "?")
    except OSError as e:
        sys.exit(f"STOP: no Ollama answered at {server} ({e}). Start it with "
                 "tools\\ollama\\start_house_ollama.ps1 -Action Start -Target wsl")


def post_json(server: str, path: str, body: dict | None, timeout: float = 600.0) -> dict:
    url = server.rstrip("/") + path
    if body is None:
        req = urllib.request.Request(url)
    else:
        req = urllib.request.Request(url, data=json.dumps(body).encode("utf-8"),
                                     headers={"Content-Type": "application/json"})
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return json.loads(r.read().decode("utf-8"))


def embed(server: str, texts: list[str]) -> list[list[float]]:
    # A dropped connection is retried with back-off. Seen 2026-12-12 on Grimwood: the
    # WSL server answered, then reset the first embed and refused after it, which is
    # WSL stopping an idle instance (no wsl.exe left running) while the model loaded.
    # start_house_ollama.ps1 -Action Start now keeps a wsl.exe open for that reason.
    waits = [2, 5, 15]
    for attempt in range(len(waits) + 1):
        try:
            out = post_json(server, "/api/embed", {"model": EMBED_MODEL, "input": texts})
            break
        except (OSError, http.client.HTTPException) as e:
            if isinstance(e, urllib.error.HTTPError):
                raise
            if attempt == len(waits):
                sys.exit(f"STOP: the embedding call failed {attempt + 1} times ({e}). If the server "
                         "is now down: run `wsl -l -v` (Stopped = WSL idle shutdown; restart with "
                         "tools\\ollama\\start_house_ollama.ps1 -Action Start -Target wsl, which keeps "
                         "WSL open), else read `wsl -u root -- journalctl -u ollama -n 80`.")
            print(f"\n  embed call failed ({e}); retry in {waits[attempt]} s", flush=True)
            time.sleep(waits[attempt])
    vecs = out.get("embeddings")
    if not vecs or len(vecs) != len(texts):
        sys.exit(f"STOP: /api/embed returned {len(vecs or [])} vectors for {len(texts)} inputs.")
    return vecs


def pack(vec: list[float]) -> str:
    a = array.array("f", vec)
    if sys.byteorder != "little":
        a.byteswap()
    return base64.b64encode(a.tobytes()).decode("ascii")


def unpack(b64: str) -> array.array:
    a = array.array("f")
    a.frombytes(base64.b64decode(b64))
    if sys.byteorder != "little":
        a.byteswap()
    return a


# ---------------------------------------------------------------- corpus ----
def slug(text: str) -> str:
    s = text.strip().lower()
    s = re.sub(r"[^\w\- ]", "", s)
    return re.sub(r"\s+", "-", s)


def corpus_files() -> list[str]:
    out = subprocess.run(["git", "-C", str(REPO), "ls-files", "--", *CORPUS_DIRS],
                         capture_output=True, text=True, check=True).stdout
    # evidence pages are raw probe tables and transcripts; they bury the prose in retrieval.
    # Whole-manual compilations repeat the chapters they are built from (four near-copies
    # were 60% of the V1 corpus) and crowd the source chapters out of the top k.
    return sorted(p for p in out.splitlines() if p.endswith(".md") and not excluded(p))


def portal_files() -> list[str]:
    out = subprocess.run(["git", "-C", str(REPO), "ls-files", "--", *PORTAL_SPECS],
                         capture_output=True, text=True, check=True).stdout
    keep = []
    for p in out.splitlines():
        if p in PORTAL_SKIP or not p.endswith(".md"):
            continue
        if p.startswith("labtalk/ai_portal/") and p.count("/") > 2:
            continue  # top level of the portal only; probes/ and tests/ are not prose
        keep.append(p)
    return sorted(keep)


def site_tree(arg: str | None) -> tuple[Path | None, str]:
    """The site checkout, as check_site_artifacts.py finds it. Never guesses."""
    if arg:
        return Path(arg), "--site"
    env = os.environ.get("X64BASE_SITE_TREE", "").strip()
    if env:
        return Path(env), "X64BASE_SITE_TREE"
    if SITE_CONFIG.exists():
        for ln in SITE_CONFIG.read_text(encoding="utf-8").splitlines():
            ln = ln.strip()
            if ln and not ln.startswith("#"):
                return Path(ln), "tmp/site_tree.txt"
    return None, ""


def excluded(path: str) -> bool:
    name = path.rsplit("/", 1)[-1]
    if "/evidence/" in path:
        return True
    if name.endswith("_COMBINED.md"):
        return True
    return "/manualgen/published/" in path and name.startswith("developer_manual_publication_v1")


def split_paragraphs(lines: list[str]) -> list[str]:
    paras, cur, fence = [], [], False
    for ln in lines:
        if ln.lstrip().startswith("```"):
            fence = not fence
        if not fence and not ln.strip():
            if cur:
                paras.append("\n".join(cur)); cur = []
        else:
            cur.append(ln)
    if cur:
        paras.append("\n".join(cur))
    # a paragraph longer than MAX_CHARS (a big table or code block) is cut at line boundaries
    out = []
    for p in paras:
        while len(p) > MAX_CHARS:
            cut = p.rfind("\n", 0, MAX_CHARS)
            cut = cut if cut > MAX_CHARS // 2 else MAX_CHARS
            out.append(p[:cut]); p = p[cut:].lstrip("\n")
        if p:
            out.append(p)
    return out


def chunk_file(rel: str, base: Path = REPO, prefix: str = "") -> list[dict]:
    text = (base / rel).read_text(encoding="utf-8", errors="replace")
    lines = text.splitlines()
    # drop a leading --- front-matter block (site .mdx pages, SKILL.md files)
    if lines and lines[0].strip() == "---":
        end = next((i for i in range(1, len(lines)) if lines[i].strip() == "---"), 0)
        lines = lines[end + 1:]
    rel = prefix + rel
    # drop a leading front-matter block (```yaml ... ``` or --- ... ---)
    if lines and lines[0].startswith("# ") and len(lines) > 2 and lines[2].startswith("```yaml"):
        end = next((i for i in range(3, len(lines)) if lines[i].startswith("```")), 2)
        lines = lines[:2] + lines[end + 1:]
    sections, path, anchor, buf, levels = [], [], "", [], []
    fence = False
    for ln in lines:
        if ln.lstrip().startswith("```"):
            fence = not fence
        m = None if fence else HEADING.match(ln)
        if m:
            if buf:
                sections.append((list(path), anchor, buf))
            level, title = len(m.group(1)), m.group(2)
            # keep only the open headings above this level; a page without an H1
            # (the site FAQ) must not nest sibling ### questions under each other
            levels = [lv for lv in levels if lv[0] < level] + [(level, title)]
            path = [t for _, t in levels]
            anchor, buf = slug(title), []
        else:
            buf.append(ln)
    if buf:
        sections.append((list(path), anchor, buf))

    chunks = []
    for sec_no, (hpath, anc, body) in enumerate(sections):
        heading = " > ".join(hpath)
        piece, n = "", 0
        for para in split_paragraphs(body):
            if piece and len(piece) + len(para) + 2 > MAX_CHARS:
                chunks.append((heading, anc, piece, n, sec_no)); n += 1; piece = ""
            piece = (piece + "\n\n" + para) if piece else para
        if piece:
            chunks.append((heading, anc, piece, n, sec_no))
    out = []
    for heading, anc, body, n, sec_no in chunks:
        body = body.strip()
        if len(body) < MIN_CHARS:
            continue
        cid = hashlib.sha1(f"{rel}#{sec_no}#{anc}#{n}".encode("utf-8")).hexdigest()[:12]
        out.append({"id": cid, "src": rel, "anchor": anc, "heading": heading, "part": n, "text": body})
    return out


def dedupe(chunks: list[dict]) -> list[dict]:
    """Keep one chunk per identical text. A hand-written chapter wins over a
    generated copy, so the citation points at the page people edit."""
    def rank(c: dict) -> int:
        return 1 if ("/manualgen/" in c["src"] or "/generated/" in c["src"]) else 0
    best: dict[str, dict] = {}
    for c in chunks:
        key = hashlib.sha1(" ".join(c["text"].split()).encode("utf-8")).hexdigest()
        if key not in best or rank(c) < rank(best[key]):
            best[key] = c
    keep = {id(c) for c in best.values()}
    return [c for c in chunks if id(c) in keep]


# ----------------------------------------------------------------- build ----
def clear_derived_table() -> None:
    """Drop the previous derived SYSRAGCHUNK table so the load script can CREATE it
    again. Only files this tool's own load script makes, only under data/tmp/rag."""
    if OUT.resolve().parts[-2:] != ("tmp", "rag"):
        raise SystemExit(f"refusing to clear {OUT}: not data/tmp/rag")
    for f in OUT.glob("SYSRAGCHUNK.*"):
        f.unlink()
    for sub in ("indexes", "lmdb"):
        d = OUT / sub
        if d.is_dir():
            shutil.rmtree(d)


def cmd_build(args) -> int:
    version = check_server(args.server)
    head = subprocess.run(["git", "-C", str(REPO), "rev-parse", "--short=9", "HEAD"],
                          capture_output=True, text=True, check=True).stdout.strip()
    files = corpus_files()
    raw = [c for f in files for c in chunk_file(f)]
    groups = {"manuals": len(files)}
    site_note = None
    site_head = ""
    if not args.manuals_only:
        pfiles = portal_files()
        raw += [c for f in pfiles for c in chunk_file(f)]
        groups["portal"] = len(pfiles)
        files = files + pfiles
        site, how = site_tree(args.site)
        if site is None:
            site_note = "site FAQ skipped: no site tree (use --site, X64BASE_SITE_TREE or tmp/site_tree.txt)"
        else:
            found = [f for f in SITE_FILES if (site / f).is_file()]
            if not found:
                site_note = f"site FAQ skipped: {SITE_FILES[0]} not found under {site} ({how})"
            else:
                raw += [c for f in found for c in chunk_file(f, site, SITE_PREFIX)]
                groups["site"] = len(found)
                files = files + [SITE_PREFIX + f for f in found]
                r = subprocess.run(["git", "-C", str(site), "rev-parse", "--short=9", "HEAD"],
                                   capture_output=True, text=True)
                site_head = r.stdout.strip() if r.returncode == 0 else "unknown"
    chunks = dedupe(raw)
    print(f"corpus: {len(files)} file(s) {groups}, {len(chunks)} chunk(s) at {head}; Ollama {version}")
    if site_note:
        print(site_note)
    elif site_head:
        print(f"site FAQ: {groups['site']} file(s) at site commit {site_head}")
    t0 = time.time()
    batch = max(1, args.batch)
    for i in range(0, len(chunks), batch):
        part = chunks[i:i + batch]
        vecs = embed(args.server, [f"search_document: {c['heading']}\n{c['text']}" for c in part])
        for c, v in zip(part, vecs):
            c["dim"] = len(v); c["vec"] = pack(v)
        print(f"  embedded {min(i + batch, len(chunks))}/{len(chunks)}", end="\r")
    secs = time.time() - t0
    print(f"\nembedded in {secs:.1f} s")

    OUT.mkdir(parents=True, exist_ok=True)
    clear_derived_table()
    built = dt.datetime.now().strftime("%Y-%m-%d")
    with (OUT / "chunks.jsonl").open("w", encoding="utf-8", newline="\n") as fh:
        for c in chunks:
            fh.write(json.dumps(c, ensure_ascii=True) + "\n")
    with (OUT / "SYSRAGCHUNK_IMPORT.csv").open("w", encoding="ascii", errors="replace", newline="") as fh:
        w = csv.writer(fh, lineterminator="\n")
        w.writerow(["CHUNK_ID", "SRC", "ANCHOR", "PART", "NCHARS", "DIM", "MODEL", "BUILT", "HEADING", "TEXT", "VEC"])
        for c in chunks:
            w.writerow([c["id"], c["src"][:120], c["anchor"][:80], c["part"], len(c["text"]), c["dim"],
                        EMBED_MODEL, built, c["heading"][:200], c["text"], c["vec"]])
    manifest = {"built": dt.datetime.now().isoformat(timespec="seconds"), "corpus_head": head,
                "files": len(files), "groups": groups, "site_head": site_head, "chunks": len(chunks), "dim": chunks[0]["dim"] if chunks else 0,
                "embed_model": EMBED_MODEL, "ollama_version": version, "server": args.server,
                "embed_seconds": round(secs, 1), "max_chars": MAX_CHARS}
    (OUT / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"wrote {OUT}\\chunks.jsonl, SYSRAGCHUNK_IMPORT.csv, manifest.json")
    return 0


# ------------------------------------------------------------- retrieval ----
def load_index() -> list[dict]:
    p = OUT / "chunks.jsonl"
    if not p.exists():
        sys.exit("STOP: no index. Run: house_rag.py build")
    rows = []
    with p.open(encoding="utf-8") as fh:
        for ln in fh:
            c = json.loads(ln)
            c["v"] = unpack(c.pop("vec"))
            rows.append(c)
    return rows


def top_k(server: str, index: list[dict], question: str, k: int) -> list[tuple[float, dict]]:
    q = embed(server, [f"search_query: {question}"])[0]
    qn = math.sqrt(sum(x * x for x in q)) or 1.0
    scored = []
    for c in index:
        v = c["v"]
        dot = sum(a * b for a, b in zip(q, v))
        vn = math.sqrt(sum(x * x for x in v)) or 1.0
        scored.append((dot / (qn * vn), c))
    scored.sort(key=lambda t: t[0], reverse=True)
    return scored[:k]


SYSTEM = ("You answer questions about x64base, DotTalk++ and LabTalk using ONLY the numbered "
          "sources given. Cite the sources you used as [1], [2] and so on. If the sources do not "
          "contain the answer, say that the manual does not cover it. Be brief and exact.")


def cmd_ask(args) -> int:
    check_server(args.server)
    index = load_index()
    hits = top_k(args.server, index, args.question, args.k)
    ctx = "\n\n".join(f"[{i}] {c['src']}#{c['anchor']} ({c['heading']})\n{c['text']}"
                      for i, (_, c) in enumerate(hits, 1))
    body = {"model": args.model, "stream": False, "think": False,
            "options": {"temperature": 0.2, "num_ctx": 8192, "seed": 42, "num_predict": 512},
            "messages": [{"role": "system", "content": SYSTEM},
                         {"role": "user", "content": f"Sources:\n\n{ctx}\n\nQuestion: {args.question}"}]}
    unload_if_offloaded(args.server, args.model)
    t0 = time.time()
    out = post_json(args.server, "/api/chat", body)
    secs = time.time() - t0
    msg = out.get("message") or {}
    print(msg.get("content", "").strip())
    print(f"\nSources ({args.model}, {secs:.1f} s):")
    for i, (s, c) in enumerate(hits, 1):
        print(f"  [{i}] {s:.3f}  {c['src']}#{c['anchor']}")
    print(timing_line(args.server, args.model, out, len(msg.get("thinking") or "")))
    return 0


def unload_if_offloaded(server: str, model: str) -> None:
    """Ollama reuses a resident instance when the request does not name num_gpu, so a
    copy left on the CPU (by a num_gpu 0 benchmark run, say) answers at CPU speed.
    If the model is resident but not wholly in VRAM, unload it so this request loads
    it with the default placement."""
    try:
        for m in post_json(server, "/api/ps", None).get("models", []):
            if model in (m.get("name"), m.get("model")) and m.get("size_vram", 0) < m.get("size", 0):
                post_json(server, "/api/generate", {"model": model, "keep_alive": 0})
                print(f"note: {model} was resident partly or wholly on the CPU; unloaded it to reload on the GPU")
    except Exception:
        pass


def timing_line(server: str, model: str, out: dict, thinking_chars: int) -> str:
    """Where the seconds went, from Ollama's own counters, plus how much of the
    model sat in VRAM (a partly offloaded model reads its prompt on the CPU)."""
    ns = 1e9
    pe, pd = out.get("prompt_eval_count", 0), out.get("prompt_eval_duration", 0)
    ge, gd = out.get("eval_count", 0), out.get("eval_duration", 0)
    vram = "?"
    try:
        for m in post_json(server, "/api/ps", None).get("models", []):
            if model in (m.get("name"), m.get("model")) and m.get("size"):
                vram = f"{100 * m.get('size_vram', 0) / m['size']:.0f}%"
    except Exception:
        pass
    return (f"timing: load {out.get('load_duration', 0) / ns:.1f} s, prompt {pe} tok in {pd / ns:.1f} s, "
            f"answer {ge} tok in {gd / ns:.1f} s, thinking {thinking_chars} chars, model on GPU {vram}")


def cmd_eval(args) -> int:
    check_server(args.server)
    index = load_index()
    rows = list(csv.DictReader(GOLDEN.open(encoding="utf-8")))
    hits = 0
    for r in rows:
        want = [w.strip() for w in r["EXPECTED_SRC"].split(";") if w.strip()]
        got = top_k(args.server, index, r["QUESTION"], args.k)
        rank = next((i for i, (_, c) in enumerate(got, 1) if any(c["src"].startswith(w) for w in want)), 0)
        hits += 1 if rank else 0
        mark = f"hit@{rank}" if rank else "MISS "
        print(f"{mark:7} {r['ID']:4} {r['QUESTION'][:60]:60}  top1={got[0][1]['src'].split('/')[-1]}")
    print(f"\nretrieval: {hits}/{len(rows)} questions found their expected page in the top {args.k}")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description="Local RAG over the x64base manuals (AIF-187).")
    ap.add_argument("--server", default=DEFAULT_SERVER)
    sub = ap.add_subparsers(dest="cmd", required=True)
    b = sub.add_parser("build")
    b.add_argument("--manuals-only", action="store_true", help="the V2 corpus: manuals alone")
    b.add_argument("--batch", type=int, default=BATCH, help=f"chunks per embed call (default {BATCH})")
    b.add_argument("--site", help="site checkout for the FAQ (else X64BASE_SITE_TREE or tmp/site_tree.txt)")
    a = sub.add_parser("ask"); a.add_argument("question"); a.add_argument("--k", type=int, default=5)
    a.add_argument("--model", default=CHAT_MODEL)
    e = sub.add_parser("eval"); e.add_argument("--k", type=int, default=5)
    args = ap.parse_args()
    return {"build": cmd_build, "ask": cmd_ask, "eval": cmd_eval}[args.cmd](args)


if __name__ == "__main__":
    sys.exit(main())
