# House model shortlist, Grimwood, December 2026 -- measurements and the default-model ruling

Status: **measured; owner ruled 2026-12-21.** Review-needed until merged.
Owner: `member.derald`. Author: Claude (project thread chan_014MvuW4nTRJxA7dx3ivhXNm, member
`member.ai.claude.chan_014MvuW4nTRJxA7dx3ivhXNm`). Lane: **AIF-187** (house Ollama), item 1 (the
two-tier roster) of `X64BASE_OLLAMA_EXPANSION_SCOPING_V1.md` section 10b. Roster:
`dottalkpp/data/scripts/metadata/SYSMODEL_IMPORT_v1.csv`.

## 1. The ruling

Owner, decision card 2026-12-21 14:40 UTC, "Which model should be the default for BBS CHAT and
TALK?", picked **qwen3:8b default**. The deep tier is **qwen3-coder:30b** (owner, same thread:
"default mimo and deep think is qwen3-coder?", then the measurement; the card settled the default).

| Tier | Model | What changes |
| --- | --- | --- |
| default | `qwen3:8b` | `CHAT` default in `BBS SERVE` (`src/cli/cmd_bbs.cpp`) and `dottalk_bbsd --model` (`src/tools/bbsd_main.cpp`), was `qwen2.5-coder:7b`. `TALK` already defaulted to `qwen3:8b` (`src/cli/cmd_talk.cpp` `kDefaultModel`). |
| deep | `qwen3-coder:30b` | Roster row only. Chosen on request; see section 5. |
| none | `qwen2.5-coder:7b`, `qwen3:14b` | Demoted, still installed. qwen3:14b stays as the item 5 lab case. |
| none | `mimo-v2.6:9b`, `inkling-2-mini:26b-a5b` | Measured challengers, still installed. |

## 2. Setup

Grimwood, WSL Ollama 0.40.21 on `127.0.0.1:11434`, cloud off (`/etc/ollama/house.env`
`OLLAMA_NO_CLOUD=1`; journal "Ollama cloud disabled: true"). RTX 4070 Laptop GPU 8 GiB, on AC,
Windows scheme Balanced, normal power mode. Every run: context 8192, temperature 0, seed 42,
`think` off.

The three new tags were pulled with the owner's OK on 2026-12-21. Derald opened NET EGRESS at 14:12
UTC and closed it at 14:25 UTC, and STATUS read Block afterwards. No Ollama upgrade was needed and
nothing else was downloaded. Licenses were read from each manifest's license layer before the pull.

| Tag | ID | Model layer | Size | License |
| --- | --- | --- | --- | --- |
| `mimo-v2.6:9b` | cc58eacf0e3e | sha256:8f367423ee68 (Q4_K_M) plus a 0.92 GB vision projector | 6.6 GB | MIT |
| `qwen3-coder:30b` | 06c1097efce0 | sha256:1194192cf2a1 (Q4_K_M, `qwen3moe`) | 18.6 GB | Apache-2.0 |
| `inkling-2-mini:26b-a5b` | 7a228e6f7e55 | sha256:cbdf3fa9dc50 (IQ4_NL, `inkling2_loop`) plus a projector and a 0.75 GB `dflash` draft | 19.0 GB | Apache-2.0 |

## 3. Results

Speed comes from `tools/ollama/bench_house_ollama.py --cases gpu` (3 runs; run 1 cold). Rows are in
the gitignored `dottalkpp/data/tmp/bench/SYSLLMBENCH_IMPORT.csv`, NOTE "shortlist 2026-12".

| Model | Loaded MB | GPU share (`ollama ps`) | Gen tok/s warm | Prompt tok/s warm | First token warm | Cold load | Code x/6 | Tools x/3 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| qwen2.5-coder:7b | 4994 | 100% | 47.8 | 2571 | 0.05 s | 29.5 s | 0/6 | 0/3 |
| **qwen3:8b** | 6195 | 100% | 42.2 | 1843 | 0.11 s | 13.6 s | 1/6 | 3/3 |
| mimo-v2.6:9b | 6386 | 88% | 36.4 | 402 | 0.17 s | 37.9 s | 2/6 | 3/3 |
| **qwen3-coder:30b** | 6444 | 97% (misleading, below) | 16.9 | 463 | 0.13 s | 22.3 s | 2/6 | 3/3 |
| inkling-2-mini:26b-a5b | 8442 | 100% | 2.7 | 75 | none | 65.4 s | not run | not run |

Tasks passed: qwen3:8b `seek`; mimo `update`, `seek`; qwen3-coder `groupby`, `loop`.

What the numbers say:

- **qwen3:8b fits on the GPU and MiMo does not.** MiMo's vision projector and the KV cache push it
  to 88%, so it reads prompts about 4.5 times slower than qwen3:8b. TALK puts manual excerpts in
  every prompt, so this matters. That is the reason on the owner's card.
- **qwen3-coder:30b is a MoE model** (30.5B parameters, 3.3B active per token). `ollama ps` reports
  97% GPU at 6.4 GB, but the model is 18.6 GB and the GPU drew about 17 W, against 70 to 95 W for
  the 8B models. Most of its expert weights are most likely read from system RAM. 17 tok/s is
  usable for an opt-in tier.
- **inkling-2-mini does not run on Ollama 0.40.21.** The manifest says it requires 0.40.18. It
  loads, offloads "4/4 layers", and returns EMPTY content at about 3 tok/s, with `think` false and
  with `none` alike. No quality or tool tests were run, because they would score a broken runner.
  Retest after an Ollama upgrade.
- **qwen2.5-coder:7b returns tool calls as JSON text**, not as `tool_calls`, so it cannot drive
  tool use. That is one more reason to demote it.
- **No model knows DotTalk++ out of the box** (2 of 6 at best). The usual errors are xBase-family
  habits: dBase `DO WHILE`/`ENDDO`, `PRINT`, and VFP `{^2026-01-01}` date literals. Models also
  open both tables in one work area before an SQLSEL join, and put a SKIP inside the house WHILE,
  which already advances. Answering from the manual (TALK sources, scoping item 2b) is the lever
  here, more than the choice of model.

## 4. How it was graded

The harness was scratch on Grimwood (`tmp/model_shortlist_2026-12/`, gitignored) and is not
committed.

- **Code, 6 tasks.** The model gets a short reference built from `HELP` and `SQLSEL USAGE`, plus the
  table schemas. Its code block runs with `DOTSCRIPT` through `datarun.ps1` on a fresh copy of
  `dottalkpp/data/dbf/og` (STUDENTS 200, ENROLL 686, COURSES 100). SETPATH DBF, INDEXES, LMDB and
  TMP point into the copy, and the answer is graded on the output.
  - SQLSEL join, CSCI students with grade A: 6 rows, ordered by LNAME.
  - SQLSEL GROUP BY MAJOR: 12 rows.
  - Set GPA to 4.0 for MATH students: a post-check counts 12 and 12, so nothing else changed.
  - INDEX ON SID and SEEK 50000042: shows Harper Miller.
  - COUNT FOR grade A from 2026 on: 33.
  - A loop that prints the MATH surnames: exactly 12, in record order.
- **Grader check.** Each grader was checked against a known-correct answer (all pass). Where an
  obvious wrong answer exists, it was checked against that too (all fail).
- **Tools, 3 tests.** `/api/chat` with a `tools` array: `list_tables`, `describe_table(COURSES)`
  and `read_bbs_board(board.worklog)`, the last one against a frozen snapshot of three posts. All
  three are read-only and local. Pass means a structured tool call with the right arguments, and a
  final answer that uses the result.

## 5. Choosing the deep tier, and what is not built

- **TALK:** `TALK MODEL qwen3-coder:30b` switches the session (`src/cli/cmd_talk.cpp`).
  `DOTTALK_TALK_MODEL` sets it for a process.
- **CHAT:** the model is fixed per server, by `BBS SERVE MODEL qwen3-coder:30b` or
  `dottalk_bbsd --model qwen3-coder:30b`. **A CHAT request cannot ask for the deep tier.** That is a
  follow-up, not built here.
- **SYSMODEL:** nothing reads the `TIER` column at run time yet. The defaults are literals in the
  source, and the roster records them.

## 6. Follow-ups (not done here)

1. **The running daemon still passes `--model qwen2.5-coder:7b`.** The `DotTalkBBSD` scheduled task
   is registered by `D:\code\register-bbsd-startup.ps1`, outside the repository, which sets
   `$model = 'qwen2.5-coder:7b'`. Live CHAT keeps that model until the owner changes the script and
   re-registers the task (elevated), or the task's argument is removed. The new source default
   applies only when no `--model` is given.
2. **A CHAT per-request model** (deep tier on request), for example a `CHAT MODEL` verb or a
   roster lookup by tier.
3. **`start_house_ollama.ps1 -Action Status`** reports WSL `cloud_disabled=UNKNOWN` once the
   "cloud disabled" log line scrolls out of the window it reads, as after a large pull. The server
   is still cloud-off. Status could fall back to `/etc/ollama/house.env` or the journal.
4. **Retest inkling-2-mini** after the next WSL Ollama upgrade.
5. **The live `SYSMODEL` table is not reseeded by this change.** Run `SYSMODEL_SEED_v1.dts` after the
   merge (`EXPECTED AFTER RUN: SYSMODEL 9 records`).

Engine and doc defects found while building the harness are owned and filed by a separate thread,
"Fix bugs found by the model test", and are not repeated here.

## 7. Credits

Qwen3, Qwen3-Coder and Qwen2.5-Coder by the Qwen team (Alibaba Cloud), Apache-2.0. MiMo-V2.6 by
Xiaomi MiMo, MIT. Inkling 2 Mini by Thinking Machines, Apache-2.0. Served by Ollama (MIT) on
ggml / llama.cpp (MIT). Credited in `CREDITS.md` and in each roster row's `CREDIT` column.
