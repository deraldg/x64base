#!/usr/bin/env python3
"""bench_house_ollama.py -- AIF-187 item 4: GPU vs CPU benchmark of a house model.

Same model, prompt, seed, context and output length on each case; only where
the layers run changes. Results feed the Pinocchio section as a teaching row
(what is slower, why, and whether it can improve) and the item 5 student lab.

  cases   gpu   Ollama's default placement (all layers on the NVIDIA GPU if they fit)
          cpu   num_gpu 0 (every layer on the CPU)
          (Arc through Ollama's Vulkan backend needs a separate test start of a
           server; point --server at it and label it with --case-label arc.)

  power   the laptop's mode is not readable from software, so the person running
          the bench says it: --power normal | turbo (the F1 Turbo key). The GPU
          power limit, clocks and draw from nvidia-smi and the Windows power
          scheme and AC/battery state are recorded beside it.

Each case unloads the model first, then runs --runs times: run 1 is cold (it
includes the model load), the rest are warm. Streaming is used so time to first
token is measured on the client; token rates come from Ollama's own counters.

Output (gitignored): dottalkpp/data/tmp/bench/SYSLLMBENCH_IMPORT.csv, one row
per run, appended. Loopback servers only. Python standard library only.

  python tools/ollama/bench_house_ollama.py --power normal
  python tools/ollama/bench_house_ollama.py --power turbo --model qwen3:14b
"""
from __future__ import annotations

import argparse
import csv
import datetime as dt
import json
import platform
import subprocess
import time
import urllib.parse
import urllib.request
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
OUT = REPO / "dottalkpp" / "data" / "tmp" / "bench"
CSV_NAME = "SYSLLMBENCH_IMPORT.csv"
PROMPT = ("Explain, in about 200 words, how a B-tree index lets a database find a "
          "record by key without reading the whole table. Use plain sentences.")
COLUMNS = ["RUN_AT", "CASE", "POWER", "RUN", "COLD", "MODEL", "SERVER", "OLLAMA", "NUM_CTX",
           "NUM_PREDICT", "LOAD_S", "TTFT_S", "PROMPT_TOK", "PROMPT_TPS", "GEN_TOK", "GEN_TPS",
           "TOTAL_S", "SIZE_MB", "VRAM_MB", "GPU_PCT", "GPU_PLIMIT_W", "GPU_DRAW_W",
           "GPU_CLK_MHZ", "GPU_MEM_USED_MB", "AC", "SCHEME", "HOST", "NOTE"]


def loopback(server: str) -> None:
    host = urllib.parse.urlparse(server).hostname
    if host not in ("127.0.0.1", "localhost", "::1"):
        raise SystemExit(f"refusing non-loopback server {server} (AIF-187 local-only rule)")


def get(server: str, path: str) -> dict:
    with urllib.request.urlopen(server + path, timeout=30) as r:
        return json.loads(r.read())


def post(server: str, path: str, body: dict, timeout: float = 900.0) -> dict:
    req = urllib.request.Request(server + path, data=json.dumps(body).encode(),
                                 headers={"Content-Type": "application/json"})
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return json.loads(r.read())


def stream_generate(server: str, body: dict) -> tuple[float, dict]:
    """Returns (seconds to first token, final stats line)."""
    req = urllib.request.Request(server + "/api/generate", data=json.dumps(body).encode(),
                                 headers={"Content-Type": "application/json"})
    t0 = time.perf_counter(); ttft = -1.0; last = {}
    with urllib.request.urlopen(req, timeout=900) as r:
        for raw in r:
            if not raw.strip():
                continue
            msg = json.loads(raw)
            if ttft < 0 and msg.get("response"):
                ttft = time.perf_counter() - t0
            last = msg
    return ttft, last


def nvidia() -> dict:
    q = "power.limit,power.draw,clocks.gr,memory.used"
    try:
        out = subprocess.run(["nvidia-smi", f"--query-gpu={q}", "--format=csv,noheader,nounits"],
                             capture_output=True, text=True, timeout=15).stdout.strip().splitlines()[0]
        lim, draw, clk, mem = [x.strip() for x in out.split(",")]
        return {"GPU_PLIMIT_W": lim, "GPU_DRAW_W": draw, "GPU_CLK_MHZ": clk, "GPU_MEM_USED_MB": mem}
    except Exception:
        return {"GPU_PLIMIT_W": "", "GPU_DRAW_W": "", "GPU_CLK_MHZ": "", "GPU_MEM_USED_MB": ""}


def windows_power() -> dict:
    if platform.system() != "Windows":
        return {"AC": "", "SCHEME": ""}
    try:
        scheme = subprocess.run(["powercfg", "/getactivescheme"], capture_output=True, text=True,
                                timeout=15).stdout.strip()
        scheme = scheme.split("(")[-1].rstrip(")") if "(" in scheme else scheme
        ps = ("$b = Get-CimInstance Win32_Battery; if ($b) { if ($b.BatteryStatus -eq 2) "
              "{ 'AC' } else { 'battery' } } else { 'AC' }")
        ac = subprocess.run(["powershell", "-NoProfile", "-Command", ps], capture_output=True,
                            text=True, timeout=30).stdout.strip()
        return {"AC": ac, "SCHEME": scheme}
    except Exception:
        return {"AC": "", "SCHEME": ""}


def placement(server: str, model: str) -> tuple[str, str, str]:
    for m in get(server, "/api/ps").get("models", []):
        if m.get("name") == model or m.get("model") == model:
            size, vram = m.get("size", 0), m.get("size_vram", 0)
            pct = f"{100 * vram / size:.0f}" if size else ""
            return f"{size / 1e6:.0f}", f"{vram / 1e6:.0f}", pct
    return "", "", ""


def run_case(a, case: str, num_gpu: int | None, version: str, host: str) -> list[dict]:
    post(a.server, "/api/generate", {"model": a.model, "keep_alive": 0})  # unload: run 1 is cold
    time.sleep(2)
    rows = []
    for n in range(1, a.runs + 1):
        opts = {"seed": 42, "temperature": 0, "num_ctx": a.num_ctx, "num_predict": a.num_predict}
        if num_gpu is not None:
            opts["num_gpu"] = num_gpu
        body = {"model": a.model, "prompt": PROMPT, "stream": True, "think": False,
                "keep_alive": "5m", "options": opts}
        ttft, s = stream_generate(a.server, body)
        ns = 1e9
        pe, pd = s.get("prompt_eval_count", 0), s.get("prompt_eval_duration", 0)
        ge, gd = s.get("eval_count", 0), s.get("eval_duration", 0)
        size, vram, pct = placement(a.server, a.model)
        row = {"RUN_AT": dt.datetime.now().isoformat(timespec="seconds"), "CASE": case,
               "POWER": a.power, "RUN": n, "COLD": "T" if n == 1 else "F", "MODEL": a.model,
               "SERVER": a.server, "OLLAMA": version, "NUM_CTX": a.num_ctx,
               "NUM_PREDICT": a.num_predict, "LOAD_S": f"{s.get('load_duration', 0) / ns:.2f}",
               "TTFT_S": f"{ttft:.2f}", "PROMPT_TOK": pe,
               "PROMPT_TPS": f"{pe / (pd / ns):.1f}" if pd else "", "GEN_TOK": ge,
               "GEN_TPS": f"{ge / (gd / ns):.1f}" if gd else "",
               "TOTAL_S": f"{s.get('total_duration', 0) / ns:.2f}", "SIZE_MB": size,
               "VRAM_MB": vram, "GPU_PCT": pct, "HOST": host, "NOTE": a.note}
        row.update(nvidia()); row.update(windows_power())
        rows.append(row)
        print(f"{case:4} run {n} {'cold' if n == 1 else 'warm'}: load {row['LOAD_S']} s, "
              f"first token {row['TTFT_S']} s, prompt {row['PROMPT_TPS']} tok/s, "
              f"gen {row['GEN_TPS']} tok/s, on GPU {pct}%, draw {row['GPU_DRAW_W']} W")
    return rows


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--server", default="http://127.0.0.1:11434")
    ap.add_argument("--model", default="qwen3:8b")
    ap.add_argument("--power", required=True, choices=["normal", "turbo"])
    ap.add_argument("--cases", default="gpu,cpu", help="comma list of gpu,cpu")
    ap.add_argument("--case-label", default="", help="override the CASE label (e.g. arc)")
    ap.add_argument("--runs", type=int, default=3)
    ap.add_argument("--num-ctx", type=int, default=8192)
    ap.add_argument("--num-predict", type=int, default=256)
    ap.add_argument("--note", default="")
    a = ap.parse_args()
    loopback(a.server)
    version = get(a.server, "/api/version").get("version", "?")
    host = platform.node()
    print(f"bench: {a.model} on {a.server} (Ollama {version}), power {a.power}, {a.runs} run(s) per case")
    rows = []
    try:
        for case in [c.strip() for c in a.cases.split(",") if c.strip()]:
            if case not in ("gpu", "cpu"):
                raise SystemExit(f"unknown case {case}")
            rows += run_case(a, a.case_label or case, 0 if case == "cpu" else None, version, host)
    finally:
        # A CPU-only instance left resident is reused by the next caller that does not
        # name num_gpu (house_rag ask, CHAT), which then runs at CPU speed. Unload it.
        post(a.server, "/api/generate", {"model": a.model, "keep_alive": 0})
        print(f"unloaded {a.model}")
    OUT.mkdir(parents=True, exist_ok=True)
    path = OUT / CSV_NAME
    new = not path.exists()
    with path.open("a", encoding="ascii", errors="replace", newline="") as fh:
        w = csv.DictWriter(fh, fieldnames=COLUMNS, lineterminator="\n")
        if new:
            w.writeheader()
        w.writerows(rows)
    print(f"appended {len(rows)} row(s) to {path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
