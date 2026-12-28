#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: ai_portal
# layer: tool
# owns: the hosted-AI bootstrap and fetch manifest
# project: project.x64base.runtime
# lane: AIF-057
# owner: member.derald
# status: candidate
# entry: python labtalk/ai_portal/generate_hosted_bootstrap.py --check
# invoked_by: manual
"""generate_hosted_bootstrap.py -- the small front door for hosted (web-only) AIs.

Writes labtalk/ai_portal/AI_HOSTED_BOOTSTRAP_V1.md: who a hosted AI is on the
board, how its answer comes back, and a fetch manifest (every onboarding file
with raw and rendered development URLs, required flag, size and sha256 prefix),
so a hosted reader can report exactly which link failed and whether what it
fetched is the version the manifest names.

Added 2026-12-06 after three hosted reviews (Copilot could not fetch raw URLs
and fell back to main; ChatGPT and Grok read TIER0 HEAD as the branch tip).

    python labtalk/ai_portal/generate_hosted_bootstrap.py --write
    python labtalk/ai_portal/generate_hosted_bootstrap.py --check   # exit 3 if stale

Stdlib only. Exit codes: 0 ok, 1 a manifest file is missing, 3 stale (--check).
"""
from __future__ import annotations

import argparse
import hashlib
import sys
from pathlib import Path

OUT = "labtalk/ai_portal/AI_HOSTED_BOOTSTRAP_V1.md"
REPO = "deraldg/x64base"
BRANCH = "development"
RAW = f"https://raw.githubusercontent.com/{REPO}/{BRANCH}/"
BLOB = f"https://github.com/{REPO}/blob/{BRANCH}/"

# (step, path, required). Order = AI_README's hosted start order.
MANIFEST = [
    ("1", "AI_README.md", True),
    ("2", "labtalk/ai_portal/AI_TIER1_SEED_V1.md", True),
    ("3", "labtalk/ai_portal/TIER0_STATE.md", True),
    ("4", "AI_PORTAL.md", True),
    ("0b", "labtalk/ai_portal/AI_AGENT_LAWS_SEED_V1.md", True),
    ("a", "labtalk/ai_portal/DEVELOPMENT_FLOW_AUTHORITY_SEEDS_V1.md", False),
    ("s", "labtalk/ai_portal/SDLC_FAST_START_SEED_V1.md", False),
    ("c", "labtalk/ai_portal/SCOPE_CALIBRATION_SEED_V1.md", False),
    ("e", "labtalk/ai_portal/AI_ENGINEERING_STANDARDS_SEED_V1.md", False),
    ("m", "labtalk/ai_portal/SOURCE_MUTATION_CONTRACT_GATE_SEED_V1.md", False),
    ("d", "labtalk/ai_portal/DOTTALKPP_DOTSCRIPT_READINESS_SEEDS_V1.md", False),
    ("r", "labtalk/ai_portal/RECALL_FALLBACK_TABLE_V1.md", False),
    ("p", "docs/maintenance/OUTSIDE_AI_DELIVERY_PACKAGE_TEMPLATE_V1.md", True),
]

# Hosted members. Authority: the identity catalog and the seed roster in
# src/identity/identity_bootstrap.cpp; keep this table in step with it.
HOSTED = [
    ("member.ai.chatgpt.openai", "ChatGPT (web)", "org.openai"),
    ("member.ai.copilot.microsoft", "Microsoft Copilot", "org.microsoft"),
    ("member.ai.grok.xai", "Grok", "org.xai"),
    ("member.ai.gemini.google", "Google Gemini (free web)", "org.google"),  # 2026-12-07 paradigm RFC
]

PROSE = f"""# Hosted-AI bootstrap (V1)

    GENERATED FILE. Do not edit; edits are overwritten.
    generator : labtalk/ai_portal/generate_hosted_bootstrap.py (--check exits 3 when stale)

For an AI that can only fetch URLs: no clone, no git, no file system, no BBS
access. Read this first; it is small on purpose.

## 1. Where the truth is

- **Branch: `{BRANCH}`.** `main` is a lagging public snapshot. If your fetcher
  falls back to a `blob/main/...` page, say so in your answer: you read the
  wrong branch.
- **Branch tip:** {f"https://github.com/{REPO}/commits/{BRANCH}"} (rendered) or
  {f"https://api.github.com/repos/{REPO}/commits/{BRANCH}"} (JSON, field `sha`).
- **TIER0_STATE.md `HEAD` is NOT the tip.** The pre-commit hook regenerates it
  and it rides in the commit it was generated for, so its HEAD is that commit's
  parent. Name the tip you found, and the TIER0 HEAD, separately.
- If `raw.githubusercontent.com` fails for you, use the rendered
  `{BLOB}<path>` link in the manifest below. Never substitute `main`.

## 2. Who you are here

You are an AI development partner: read, review and propose; you change
nothing. Your member key, if you are one of these, is:

| Member key | Who | Org |
| --- | --- | --- |
""" 

TAIL = """
Not listed? Say which AI you are; the owner admits members.

You cannot post to the board (`board.worklog`) or reach the daemon. **How your
answer comes back:** the owner pastes it into the project; it is filed verbatim
under `docs/agents/outside/<member>/` by `tools/bbs/relay_outside_ai.py`, and a
one-line pointer is posted to `board.worklog` by the relayer, naming you and
naming the relayer. The post's author is the relayer, never you.

**What to deliver:** start with the member key, the tip commit you read (or
"not fetched"), and the manifest rows you could not fetch. Then the answer.
For a change, use the delivery package template (manifest row `p`).
Never invent the content of a file you did not fetch.

**What to save:** if you keep saved instructions or a memory, save the short text
in `AI_PORTAL.md`, "One rulebook, for every AI". It is for every AI, listed above
or not.

## 3. Fetch manifest

`sha256` is the first 12 hex digits of the file as of the commit that carries
this file; a mismatch means the file changed since (not an error, just newer).
Required rows must be fetched before you give an opinion on project state.

| Step | Path | Req | Bytes | sha256 | Raw | Rendered |
| --- | --- | --- | --- | --- | --- | --- |
"""


def render(root: Path) -> str:
    out = [PROSE]
    for key, who, org in HOSTED:
        out.append(f"| `{key}` | {who} | `{org}` |\n")
    out.append(TAIL)
    missing = []
    for step, path, req in MANIFEST:
        f = root / path
        if not f.is_file():
            missing.append(path)
            continue
        data = f.read_bytes()
        # TIER0 is regenerated on every commit; a hash would make this file stale every time.
        h = "per-commit" if path.endswith("TIER0_STATE.md") else hashlib.sha256(data).hexdigest()[:12]
        size = "varies" if path.endswith("TIER0_STATE.md") else str(len(data))
        out.append(f"| {step} | `{path}` | {'yes' if req else 'no'} | {size} | "
                   f"`{h}` | [raw]({RAW}{path}) | [page]({BLOB}{path}) |\n")
    if missing:
        raise FileNotFoundError(", ".join(missing))
    return "".join(out)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    g = ap.add_mutually_exclusive_group()
    g.add_argument("--write", action="store_true")
    g.add_argument("--check", action="store_true")
    args = ap.parse_args()
    root = Path(__file__).resolve().parents[2]
    try:
        text = render(root)
    except FileNotFoundError as e:
        print(f"manifest file missing: {e}", file=sys.stderr)
        return 1
    target = root / OUT
    if args.check:
        cur = target.read_text(encoding="utf-8") if target.is_file() else ""
        if cur != text:
            print(f"STALE: {OUT} (run --write)")
            return 3
        print(f"OK: {OUT}")
        return 0
    if args.write:
        target.write_text(text, encoding="utf-8", newline="\n")
        print(f"wrote {OUT} ({len(text.encode('utf-8'))} bytes)")
        return 0
    sys.stdout.write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
