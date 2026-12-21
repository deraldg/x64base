# Expanding the house Ollama integration -- measurement, options and scoping V1

Status: **scoping done, rulings decided. No code changed.**
Rulings: **O-a to O-l DECIDED 2026-12-10, all as recommended** (owner: "aif-187
all, yes"), section 10. **O-a, O-b and O-c AMENDED the same day** (owner:
"we are on a cross-development platform ... we can make both cloud optional
at startup"), section 10a. O0 measured, section 11a.
Owner: `member.derald`. Author: `member.ai.claude.cowork` (Claude, project
thread "Expand our Ollama use (new AIF)"). Date: 2026-12-10 (Pacific).
Baseline: `development` at `9efc04ea9`.
Lane: **AIF-187**, claim `coordination/aif/AIF-187.claim`. Project:
`project.x64base.local_ai` in `labtalk/registries/projects.yaml`.
Owner request 2026-12-10: "make an aif for expanding our ollama", with a link to
the Ollama FAQ entry "How do I disable Ollama cloud features?". Owner approved
the plan ("approved aif-187") the same day.

Evidence tiers, per the Tier 1 seed: `source-evidenced` (read in source, cited
`file:line`), `measured` (a command was run and its output is quoted),
`vendor-documented` (read in Ollama's own documentation on 2026-12-10), and
`planned` (this design). Nothing in this document is `runtime-proven` on
Grimwood. Section 11 lists the measurements that come first.

Background work, no deadline, unless the owner rules otherwise (ruling O-l).
ODBC keeps priority.

---

## 0. What this document is, and is not

It records what the house Ollama integration is today, what Ollama itself now
offers, and a menu of candidate expansions. For each expansion it gives the
cost, the dependencies and the risk. It ends with proposed rulings. It does
**not** change the engine, the daemon, the installs on Grimwood, or any
registry other than the AIF-187 intake row, its claim file and the project
entry.

The owner's link points at the Ollama switch that turns cloud features off.
This document therefore treats **local-only, no Ollama cloud** as a likely hard
requirement (ruling O-a) and puts it first.

---

## 1. The one-paragraph answer

Today Ollama is one optional verb. `CHAT` in the BBS daemon sends one
prompt to one hard-coded loopback endpoint, using one default model, with no
conversation state. The daemon serves one connection at a time. Two Ollama
installs on Grimwood compete for the same port, and nothing in the success
path tells you which one answered. Ollama has grown a great deal since the
bridge was written (July 2026). It now has a chat API with roles, embeddings,
tool calling, JSON-schema structured output, "thinking" output, OpenAI- and
Anthropic-compatible endpoints, and **cloud models and web search that
are on unless you switch them off**. The gold-standard path is:

1. Lock the server down first: cloud off, one authoritative install, and a
   verified identity before every use.
2. Make the bridge configurable and move it to `/api/chat`.
3. Then add the capabilities that pay off: a model roster, local retrieval
   (RAG) over the manual and help, read-only tool use shared with the MCP
   lane, and the Ollama agent harness that has been designed since August.

Every step stays optional. AI is orthogonal, and nothing in the build, the
gates or the manual pipeline may come to need Ollama.

---

## 2. What exists today

### 2.1 The CHAT bridge (source-evidenced, `9efc04ea9`)

| Fact | Where |
| --- | --- |
| CHAT is a socket verb of `dottalk_bbsd`, gated by `chat.invoke` | `src/bbs/bbs_server.cpp:216` (`do_chat`), `:365` (dispatch) |
| Minimal raw-socket HTTP/1.1 POST, loopback, plaintext, no TLS | `src/bbs/bbs_server.cpp:177` (`http_post_local`) |
| Host `127.0.0.1`, port `11434`, path `/api/generate` are **literals** | `src/bbs/bbs_server.cpp:220` |
| Error text names its own diagnosis | `src/bbs/bbs_server.cpp:186` |
| Default model `qwen2.5-coder:7b` (changed to `qwen3:8b` 2026-12-21, section 10c); `--model` on the daemon, `MODEL` on `BBS SERVE` | `src/tools/bbsd_main.cpp:37`, `src/cli/cmd_bbs.cpp:207` |
| Accept loop serves **one connection at a time**; a CHAT turn blocks every other client | `src/bbs/bbs_server.cpp` header; `docs/ai-friendly/AI_BBS_LANE_V1.md:76` |
| Per-session identity (M4.1) **not landed**: no `thread_local` in `src/identity` or `src/bbs` | measured 2026-12-10 (grep) |

Single-turn `/api/generate` with `"stream": false`. No system prompt, no
history, no options (`num_ctx`, `temperature`, `seed`, `keep_alive`), and no
check of which server or model answered.

### 2.2 The server side (recorded, perishable)

- `AFB-Ollama-Startup` scheduled task starts the **isolated WSL** Ollama on
  `127.0.0.1:11434` (`CLAUDE.md`; `labtalk/registries/apps.yaml`, entry
  `app.labtalk.afb`, "Arctic Fox Batch").
- A **Windows** Ollama install also exists, and it is not isolated. Whichever
  binds `11434` first wins. `CLAUDE.md` records two version strings that tell
  them apart, but those are perishable. `docs/ai-friendly/AI_BBS_LANE_V1.md`
  already lists "disable Windows Ollama autostart so the WSL service wins" as
  boot-port hygiene. **A successful CHAT is not evidence that the isolated
  server answered** (the "two-install decoy").
- Egress: `NET EGRESS STATUS|OPEN|CLOSE` (`src/cli/cmd_net.cpp`) toggles a
  Hyper-V per-VM `DefaultOutboundAction` on the WSL VM. Loopback stays
  allowed, so CHAT works with egress closed. The source's own term is
  "verified revocable egress isolation, NOT an air-gap".
- Model pulls go through a host-local `pull-with-window.sh` (outside the tree,
  per `apps.yaml`).

### 2.3 Designs already on paper

| Design | State |
| --- | --- |
| M4.1 per-session identity + bounded-worker accept loop (`docs/ai-friendly/AI_BBS_M4_1_PER_SESSION_IDENTITY_DESIGN_V1.md`, `AI_BBS_M4_1_PATCH_V1.md`) | design + patch, not built |
| M4.2 Ollama-as-agent harness, `member.ai.ollama.local` (`docs/ai-friendly/AI_BBS_M4_2_OLLAMA_AGENT_HARNESS_DESIGN_V1.md`, `AI_BBS_M4_2_PATCH_V1.md`) | design + patch, not built; two rulings open (harness home; owner-poked vs board-polled) |
| Build order (`docs/ai-friendly/AI_BBS_M4X_BUILD_RUNSHEET_V1.md`) | runsheet |
| "Local summarize / triage / draft over boards, no harness needed" (`docs/ai-friendly/OLLAMA_GPTBASE_EDUCATION_UPDATE_V1.md`, section 1) | named "best next step" 2026-07-25, not started |
| AIF-183 x64base MCP server (read-only tools first) | backlog |

### 2.4 Two inconsistencies found while reading

1. `CREDITS.md` and `OLLAMA_GPTBASE_EDUCATION_UPDATE_V1.md` call the egress
   block "the AFB air-gap property". The source (`src/cli/cmd_net.cpp`), the
   M4.2 design and `apps.yaml` say it is **not** an air-gap. Ruling O-k.
2. The education update says "if you find yourself about to create
   `member.ai.ollama.local`, stop". The M4.2 design creates exactly that row,
   with a harness that supplies the missing agency legs. The two agree once
   the harness exists. The row must not land before the harness (ruling O-i).

---

## 3. What Ollama offers now (vendor-documented, read 2026-12-10)

Sources: <https://docs.ollama.com/faq>, <https://docs.ollama.com/> and the API
reference. Re-read before building; this moves fast.

**Cloud features and the off switch.** Ollama now ships cloud models and web
search. The FAQ says it "can run in local only mode by disabling Ollama's cloud
features". Two equivalent switches:

    ~/.ollama/server.json   ->  { "disable_ollama_cloud": true }
    environment             ->  OLLAMA_NO_CLOUD=1

Restart the server. The log then shows `Ollama cloud disabled: true`. Turning
it off removes cloud models and web search. The FAQ's privacy note: running
locally, Ollama does not see prompts or data. Cloud-hosted models process
prompts on Ollama's servers.

**APIs.**
- `/api/chat` takes a `messages` array (system, user, assistant and tool
  roles). `/api/generate` takes a single `prompt`. Both stream by default.
- `/api/embed` returns L2-normalized vectors and accepts one string or a
  batch. `/v1/embeddings` is the OpenAI-compatible form.
- Tool calling is supported, including parallel calls. Results go back as
  `tool` role messages. `tool_choice` is not supported.
- Structured output: `format` takes a JSON schema. The docs say Ollama's
  cloud does not support it.
- Thinking: the `think` field returns `message.thinking` (chat) or `thinking`
  (generate). `/api/show` reports each model's support.
- OpenAI-compatible `http://localhost:11434/v1` and an Anthropic-compatible
  `/v1/messages`.

**Server settings (environment).**

| Variable | Default / meaning |
| --- | --- |
| `OLLAMA_HOST` | bind address, default `127.0.0.1:11434` |
| `OLLAMA_ORIGINS` | extra allowed browser origins; 127.0.0.1 and 0.0.0.0 allowed by default |
| `OLLAMA_KEEP_ALIVE` | how long a model stays loaded, default 5 minutes; API `keep_alive` overrides |
| `OLLAMA_NUM_PARALLEL` | parallel requests per model; more parallel requests use more memory |
| `OLLAMA_MAX_LOADED_MODELS` | models resident at once |
| `OLLAMA_MAX_QUEUE` | queued requests, default 512 |
| `OLLAMA_CONTEXT_LENGTH` | default context window, 4096 tokens; API `num_ctx` overrides |
| `OLLAMA_MODELS` | model store location |
| `HTTPS_PROXY` | used for pulls; the FAQ advises against `HTTP_PROXY` |

**License.** Ollama is MIT-licensed (`github.com/ollama/ollama`; pkg.go.dev
shows "License: MIT"). Model weights carry **their own** licenses, which
differ per model. See E5 and section 8.

---

## 4. The requirement: local-only, in depth

If ruling O-a is taken, local-only is enforced in four independent layers. No
single layer is trusted alone:

1. **Server switch.** Every house install sets **both**
   `"disable_ollama_cloud": true` in `server.json` **and**
   `OLLAMA_NO_CLOUD=1` in the service environment (WSL systemd unit or
   startup script). The two are belt and braces: one survives an environment
   reset, the other survives a config-file reset.
2. **Proof at start.** The startup task, and a `CHAT STATUS`-style probe (E1),
   read the server log for `Ollama cloud disabled: true`. A server that does
   not say it is treated as **not** cloud-off.
3. **Client refusal.** The bridge refuses any model that Ollama reports as a
   cloud model (the `-cloud` name suffix today; the exact `/api/show` marker
   is to be measured in O0, not assumed). A refusal names the reason.
4. **Network.** The existing revocable egress isolation stays the outer
   wall: closed by default, opened only for a pull window.

Not an air-gap, and the docs must not call it one. A model pulled while egress
is open is a supply-chain input: record its digest (E5).

---

## 5. Candidate expansions

Each item gives what it is, why, rough cost, dependencies and risk. "Layer"
uses the four-layer map: x64base engine, DotTalk++ surface, LabTalk process,
xAIbase.

### E1 -- Cloud-off hardening and a status probe (Layer: DotTalk++ + host)
- Apply section 4 layers 1 and 2 on Grimwood's WSL install. Add a read-only
  probe verb that reports which server answered (`/api/version`), the cloud
  flag, loaded models (`/api/ps`), and the configured model's presence. The
  verb name must be checked against `SYSCMD` first, never invented in docs.
- Cost: small. Host change plus one read-only verb. Risk: low.

### E2 -- End the two-install decoy (Layer: host)
- Options: (a) uninstall the Windows Ollama; (b) keep it but move it off
  `11434` and switch its cloud off too; (c) only disable its autostart (the
  current advice, which still loses on a boot race).
- The bridge also records an **expected server identity** (version plus a
  host marker) and refuses or warns when a different server answers. That
  closes the decoy even if a second install comes back.
- Cost: small. Risk: removing an install someone uses for something else.

### E3 -- Configuration instead of literals (Layer: DotTalk++)
- Host, port, model, timeout, `num_ctx`, `keep_alive` and the API path come
  from one config source (daemon flags, then environment, then a config file
  in the data root), printed in the serve banner like the idle timeout.
- **Loopback-only enforced in code**: a non-loopback host is refused unless a
  separate owner ruling allows it (see E10 and AIF-097).
- Cost: small to medium. Risk: low.

### E4 -- Move CHAT to `/api/chat`, with optional context (Layer: DotTalk++)
- System prompt (house voice, "you are a local model and may be wrong"),
  multi-turn history carried by the caller or rebuilt from a BBS thread
  (Lane 1 stays the persistence substrate), and deterministic options
  (`temperature`, `seed`) for tests.
- Keep `"stream": false` while the accept loop is serial. Streaming would hold
  the single slot longer. Keep `/api/generate` working for one release.
- Cost: medium. Depends on E3.

### E5 -- A house model roster (Layer: LabTalk registry, dogfooded)
- One record per model: name, tag, **digest**, size, quantization, purpose
  (coder, general, embedding, small-host), **license and source**, date
  pulled, host(s). Dogfood it as x64 tables (`SYSMODEL`), like
  `SYSBUILDOPT`/`SYSBUILDMX`, with a CSV seed in the tree.
- Candidate purposes: keep `qwen2.5-coder:7b` for code; add one general chat
  model and one embedding model. Actual picks wait on the O0 measurement of
  Grimwood's GPU and RAM headroom and on each model's license.
- Cost: small. Gives the credits rule (section 8) a source.

### E6 -- Local retrieval (RAG) over the manual and help (Layer: xAIbase tool, optional)
- Corpus: the user and developer manuals, `HELP` topics, `SYSCMD`/`SYSARGS`
  usage, release notes. Chunk, embed with `/api/embed`, store, and answer with
  citations (file and anchor) through `/api/chat`.
- Store: (a) an x64 table of chunks plus vectors (dogfood, teachable,
  brute-force cosine is fine for a few thousand chunks), or (b) a sidecar
  file such as SQLite. A slower x64 search is a teaching opportunity in the
  Pinocchio sense, not a failure.
- **Orthogonality**: the index is a derived, optional artifact. The manual
  build and every gate must work with no Ollama present. Nothing under the
  build reads it.
- Prompt-injection note: retrieved text is data. Answers carry citations so a
  person can check them.
- Cost: medium. Highest user-visible value after E1 to E4.

### E7 -- Structured output and read-only tool use (Layer: DotTalk++ + xAIbase)
- Use `format` (JSON schema) wherever a machine reads the answer, for example
  triage labels for board posts.
- Tool calling with **read-only** tools first: `HELP`, `LIST`-style catalog
  reads, `SQLSEL` reads. Share one tool-definition source with the AIF-183
  MCP server, so the house has one tool contract, not two.
- No write tools without a separate ruling. Small local models call tools
  unreliably, so every call is validated against the schema before it runs.
- Cost: medium. Depends on E4; pairs with AIF-183.

### E8 -- The Ollama agent harness (M4.1 then M4.2) (Layer: DotTalk++)
- Already designed: per-session identity and a bounded-worker accept loop
  (M4.1), then `member.ai.ollama.local` with role `AI_PARTNER` and a harness
  that reads a board, invokes the model and posts as itself (M4.2).
- First cut owner-poked, single turn. A first job that needs no new authority:
  the 2026-07-25 "local summarize / triage / draft over boards".
- Cost: large (M4.1 touches the daemon's accept loop and identity). M4.1 and
  M4.2 stay AIF-052 milestones; AIF-187 tracks them as dependencies.

### E9 -- Throughput: get the model call off the single slot (Layer: DotTalk++)
- A slow generation stalls every BBS client today. Options: M4.1's worker
  loop, or run CHAT on its own worker with a queue and a reply-by-post. Tune
  `OLLAMA_NUM_PARALLEL` and `OLLAMA_MAX_LOADED_MODELS` to measured memory.
- Cost: folds into M4.1.

### E10 -- Other hosts (Layer: host)
- **Surface** (4 GB RAM, 64 GB SSD, demo only): a 7B model does not fit.
  Options: no local model (CHAT fails cleanly there), or a very small model on
  the E: card. Reaching Grimwood's server from the Surface means binding
  beyond loopback, which needs the AIF-097 gateway and a security review
  first.
- **Linux / WSL builds**: the bridge is plain sockets and should port as is.
  Prove it in the Linux CI row with Ollama absent (clean failure).
- **Mainframe (AIF-186)**: Ollama ships no s390x build. CHAT must fail
  cleanly; nothing in that lane may depend on it.
- Cost: small, mostly proof.

### E11 -- Regression and evaluation (Layer: LabTalk)
- A `CHAT` regression spec that **skips, never fails**, when Ollama is absent,
  and otherwise checks: the cloud flag is on, the expected server answered,
  the refusal paths work (cloud model, non-loopback host, missing model), and
  a fixed prompt with `seed` and `temperature 0` returns well-formed output.
  It also records latency.
- A small golden question set over the manual for E6, scored for citation
  hits, not wording.
- Cost: small to medium.

### E12 -- Teaching (Layer: LabTalk)
- Exercises: watch CHAT answer with egress closed; flip the cloud switch and
  read the log line; compare a local 7B answer with a hosted AI's answer and
  explain the gap (latency, context size, quality), which turns "slower" into
  a lesson; trace a RAG answer back to its cited chunk.
- Home: the existing agency lesson and the manual's BBS chapter (dev-38).

---

## 6. Security notes

- **Bind**: keep `OLLAMA_HOST=127.0.0.1:11434`. Any wider bind is a separate,
  reviewed decision.
- **Browser origins**: do not add `*` to `OLLAMA_ORIGINS`. A web page in a
  local browser can otherwise script the local server.
- **Supply chain**: pull only in an egress window, record the digest in the
  roster, and refuse a model whose digest changed without a roster update.
- **Prompt injection**: board posts and retrieved chunks are untrusted input
  to the model. With tools (E7), only read-only tools until a ruling says
  otherwise. The harness stays bounded to `AI_PARTNER` by the permission
  check, not by the model's good behavior.
- **No secrets in prompts**: tokens and credentials never go into a prompt or
  a stored chat transcript.

---

## 7. Orthogonality (gate 6b)

All of AIF-187 is optional product AI, the case
`tools/staging/check_ai_orthogonality.py` already allows: "BBS CHAT talks to a
local Ollama and reports an error when it is not running". Rules for this
lane:
- No CMake file, build script, gate or manual-build step may call Ollama or
  read its index.
- Every Ollama-dependent test skips cleanly without Ollama.
- Any RAG index is derived and rebuildable, never a source of truth.

---

## 8. Credits

- **Ollama** (MIT, `github.com/ollama/ollama`): the local model server. Its
  inference runs on **ggml / llama.cpp** (MIT). Added to `CREDITS.md` with
  AIF-187.
- **Nathaniel A. Strickland**: already credited for the house Ollama server.
- Every model added to the roster gets a credit line with its publisher and
  license, for example Qwen2.5-Coder (Alibaba Qwen team). Each model's
  license must be checked when it is added, never assumed.

---

## 9. Phases

| Phase | Content | Gate to leave |
| --- | --- | --- |
| O0 | Measure Grimwood (section 11); no changes | measurements recorded here |
| O1 | E1 + E2: cloud off on every house install, one authoritative server, status probe | log line seen; probe reports the expected server; CHAT works with egress closed |
| O2 | E3 + E4: config surface, `/api/chat`, refusal paths | E11 spec green; curated suite green |
| O3 | E5 + E6: roster, embedding model, RAG over manual and help | golden questions scored; build and gates pass with Ollama stopped |
| O4 | E7 with AIF-183: read-only tools, one tool contract | tool calls schema-validated; no write path exists |
| O5 | E8 + E9 (AIF-052 M4.1, M4.2) | M4.2 proof plan sections 6.1 to 6.6 |
| O6 | E10 + E12: other hosts, teaching | per host, clean failure or proven answer |

---

## 10. Rulings (DECIDED 2026-12-10, all as recommended)

Owner, 2026-12-10: "aif-187 all, yes". Every row below is now the decision.
**O-a, O-b and O-c are superseded by section 10a.**

| # | Question | Decision |
| --- | --- | --- |
| O-a | Is local-only (Ollama cloud off) a hard requirement for every house install? | **Yes**, four layers (section 4). Cloud models and web search never reach CHAT. |
| O-b | The Windows Ollama install: uninstall, move off `11434`, or only disable autostart? | **Uninstall it**, unless it serves something else; then move it to another port with cloud off too. Either way the bridge checks the expected server identity. |
| O-c | Configurable host, port and model, with loopback enforced in code? | **Yes.** A non-loopback host needs its own ruling and the AIF-097 gateway. |
| O-d | Move CHAT to `/api/chat`? | **Yes**, keeping `/api/generate` for one release. |
| O-e | Where the model roster lives | **x64 table `SYSMODEL`** with a CSV seed, like `SYSBUILDOPT`. |
| O-f | Which models to add | **Decide after O0.** Keep the coder model; add one general and one embedding model, each with license checked and credited. |
| O-g | RAG store: x64 table or a sidecar such as SQLite? | **x64 table** (dogfood and teach); measure, and record any slowness as a lesson. |
| O-h | Tool use scope | **Read-only tools only**, one shared contract with AIF-183; writes need a separate ruling. |
| O-i | Harness ownership | M4.1 and M4.2 **stay AIF-052 milestones**; AIF-187 lists them as dependencies. `member.ai.ollama.local` lands only with the harness. |
| O-j | The Surface | **No local model** there; CHAT fails cleanly. Remote use waits on AIF-097 plus a security review. |
| O-k | Fix "air-gap" wording in `CREDITS.md` and the education update | **Yes**: "verified revocable egress isolation, not an air-gap". Done in the rulings commit (`CREDITS.md`, `OLLAMA_GPTBASE_EDUCATION_UPDATE_V1.md`). |
| O-l | Priority | **Background, no deadline**, like AIF-180. ODBC keeps priority. |

---

## 10a. Amendment 2026-12-10: both servers, cloud optional at startup

Owner, 2026-12-10, after O0 and on being asked why cloud was being removed:
"before i decide it looks like you are eliminating cloud features, why, and as
always why not optional?", then "we are on a cross-development platform. the
ollama server should be maintained for both, we can make both cloud optional
at startup". This replaces O-a, O-b and O-c. The rest of section 10 stands.

| # | Decision (amended) |
| --- | --- |
| O-a | Cloud is **optional, chosen at startup, default OFF**, on each server separately. Off = `OLLAMA_NO_CLOUD=1` in that server's environment for that start; nothing persistent in `server.json`. The start is proven by Ollama's own log line `Ollama cloud disabled: <true/false>`; a mismatch stops the start. CHAT refuses a cloud model unless the server it reaches was started with cloud on (O2 engine work). |
| O-b | **Keep both installs, matched versions.** WSL on `127.0.0.1:11434` (CHAT's default, behind NET EGRESS); Windows on `127.0.0.1:11435` (not covered by NET EGRESS). The Windows tray app's Startup shortcut is moved aside so it cannot take 11434 at logon. WSL is upgraded from 0.9.5 to the Windows version. |
| O-c | CHAT's endpoint comes from config with WSL as the default and Windows as the named alternative; loopback still enforced in code. The status probe reports which server answered and its cloud state. |

Why cloud-on cannot be the WSL default: NET EGRESS blocks the WSL VM's
outbound traffic, so a cloud model on the WSL server fails whenever egress is
closed, which is the normal state. The Windows server is the practical home for
a cloud-on start; it is not egress-isolated, and the docs must say so.

Tool: `tools/ollama/start_house_ollama.ps1`
(`-Action Status|Start|Stop|Install -Target wsl|windows|both -Cloud off|on`).
`-Install` writes the WSL systemd drop-in
`/etc/systemd/system/ollama.service.d/house.conf` (reads
`/etc/ollama/house.env`) and moves the Windows Startup shortcut aside. WSL
commands run through `wsl -u root`, so no sudo password is needed.

O1 proven 2026-12-10 (commits `3ef483c09`, `3e72839df`): WSL upgraded 0.9.5 to
0.40.21 in an egress window, both servers up at 0.40.21 with
`cloud_disabled=true`, egress back to Block. Logon: the scheduled task
`x64base-Ollama-Start` (`tools/ollama/register_ollama_logon_task.ps1`) runs
`-Action Start -Target both` 45 s after logon, so both servers start with cloud
off every time; log in `%LOCALAPPDATA%\x64base\ollama\logon-start.log`. A
cloud-on start is a deliberate manual step.

---

## 10b. Queued work, in order (owner 2026-12-10)

Owner said yes to queuing these five items in AIF-187, starting with 1 and 2
after the two-server setup (O1). They refine E5, E6, E8, E11 and E12.

**Hardware baseline (Grimwood).** NVIDIA GeForce RTX 4070 Laptop GPU, 8 GiB
(8188 MiB; 6.6 to 6.9 GiB free when idle), compute capability 8.9, driver
610.74 (measured; Ollama's NVIDIA minimum is met). Intel Core Ultra 9 185H,
22 threads, AVX2 (owner, CPU-Z). Intel Arc iGPU (Vulkan only; left OFF for
normal serving). 63.5 GiB RAM.

| Order | Item | Refines | Shape |
| --- | --- | --- | --- |
| 1 | Two-tier model roster | E5 | `SYSMODEL` x64 table. **Default tier**: one 7-8B model at Q4, fully GPU-resident, pinned with a long `keep_alive`, context set explicitly (8192 to start; the Windows server was found at 262144, which wastes VRAM on KV cache). **Deep tier**: one 14B model at Q4 (about 9 GiB, so part of it is offloaded to the CPU), used on request, short `keep_alive`. `OLLAMA_MAX_LOADED_MODELS=1` so the tiers never fight for VRAM. Each model's license checked and credited before it is pulled. |
| 2 | Local RAG over the manual and help | E6 | One small embedding model beside the default tier; chunks and vectors in an x64 table (O-g); answers cite file and anchor; a golden question set scored on citation hits. Optional and rebuildable; nothing in the build or gates reads it. |
| 3 | Ollama BBS agent | E8 | M4.2 `member.ai.ollama.local` after M4.1; stays an AIF-052 milestone (O-i). First job: summarize and triage boards, owner-poked. |
| 4 | GPU vs CPU vs Arc benchmark | E11 | Same model, quantization, prompt, seed and context on each: NVIDIA GPU, CPU only (`num_gpu` 0), and Arc through Ollama's Vulkan backend on a separate test start only. Measure prompt-eval and generation tokens per second and time to first token. Run every case twice, in the laptop's normal mode and in its Turbo mode (owner: a Turbo key on F1, which raises the CPU and GPU power limits), and record the power mode, AC or battery, and GPU clock and power draw (`nvidia-smi`) with each result. Results go into the Pinocchio section as a teaching row: what is slower, why, and whether it can improve. |
| 5 | Student lab: what a laptop GPU can run | E12 | VRAM arithmetic (parameters x bits / 8, plus KV cache for the chosen context), then run 3B, 7B and 14B models and watch `/api/ps` `size_vram` and the offload. Uses the benchmark's numbers. |

Item 1 V1 (2026-12-10): `SYSMODEL` seeded from
`dottalkpp/data/scripts/metadata/SYSMODEL_IMPORT_v1.csv` by
`SYSMODEL_SEED_v1.dts`, 6 rows: `qwen2.5-coder:7b` live; `qwen3:8b` (default,
general), `qwen3:14b` (deep) and `nomic-embed-text` (embed) planned, all
Apache-2.0; `mistral` found (Apache-2.0); `llama3` found and proposed for
removal (Meta community license, not OSI open source). Planned rows get size
and digest when pulled.

Item 2 V1 (2026-12-10): `tools/ollama/house_rag.py` (Python standard library
only; refuses any server that is not loopback). `build` reads the tracked
Markdown of the user manual, developer manual and command reference
(evidence folders left out), splits it at headings into chunks of at most
1800 characters, embeds each with `nomic-embed-text` on the WSL server and
writes `dottalkpp/data/tmp/rag/` (gitignored): `chunks.jsonl`,
`SYSRAGCHUNK_IMPORT.csv` and `manifest.json`.
`dottalkpp/data/scripts/metadata/SYSRAGCHUNK_LOAD_v1.dts` loads the CSV into
the x64 table `SYSRAGCHUNK` under `tmp/rag` (text and vector in memo fields;
the vector is base64 little-endian float32). The table is derived and
rebuilt, never a fixture. `ask` ranks chunks by cosine similarity and has
`qwen3:8b` answer from the top 5 only, citing file and anchor. `eval` scores
the 22-question golden set `tools/ollama/rag_golden_v1.csv` by whether an
expected source is in the top k. V1 retrieval reads `chunks.jsonl`, the
same rows as the table; reading the table directly waits on a DotTalk++
path that can return memo text to Python.

Item 2b (2026-12-11, owner: "Go, sources on by default"): TALK answers from
the manual. `src/cli/cmd_talk.cpp` reads `SYSRAGCHUNK` once per session from
`<TMP>/rag` (memo text and vector through the x64 memo store), embeds each
question with the store's embedding model on the same loopback server, gives
the model the 5 closest chunks as numbered sources with a rule to name only
commands that appear in them, and prints `Sources: [n] file#anchor` after the
reply. Only the current question carries sources; the kept history holds
questions and answers. `TALK SOURCES ON|OFF` switches it; `TALK STATUS` shows
the store. With no store or no embedding model TALK says so once and answers
without sources. Ranking was checked offline against `house_rag.py` (same
top 5 and scores on 300 random 768-dimension vectors).

Item 4 V1 (2026-12-10, Grimwood, on AC, Windows scheme Balanced, Windows
Ollama server stopped): `tools/ollama/bench_house_ollama.py`, `qwen3:8b`
(6195 MB loaded), context 8192, 256 tokens out, seed 42, temperature 0, three
runs per case (run 1 cold). Rows go to gitignored
`dottalkpp/data/tmp/bench/SYSLLMBENCH_IMPORT.csv`.

| Case | Mode | Generate (tok/s, warm) | Prompt (tok/s, warm) | First token (warm) | Cold load | GPU draw |
| --- | --- | --- | --- | --- | --- | --- |
| GPU, all layers | normal | 44.8 to 45.0 | 1861 to 1998 | 0.07 to 0.09 s | 9.1 s | 91 to 97 W |
| GPU, all layers | Turbo | 44.9 to 45.3 | 1485 to 1853 | 0.09 to 0.10 s | 3.8 s | 91 to 96 W |
| CPU only (`num_gpu` 0) | normal | 7.4 | 250 to 450 | 0.18 to 0.25 s | 8.7 s | 5 W (idle GPU) |
| CPU only (`num_gpu` 0) | Turbo | 7.9 to 8.2 | 330 to 425 | 0.18 to 0.21 s | 8.9 s | 5 W (idle GPU) |

Pinocchio teaching row (draft for the site's Pinocchio section; site text
waits for the owner's dev review):

- **What is slower:** the CPU generates about 6 times slower than the
  laptop GPU (7.4 to 8.2 against 45 tokens a second).
- **Why:** generating each token reads every weight once, so speed is set by
  memory bandwidth, not arithmetic. About 4.9 GB of weights at 45 tokens a
  second is about 220 GB/s, close to the RTX 4070 Laptop's rated 256 GB/s.
  The CPU reaches about 39 GB/s from system RAM. Prompt reading is
  arithmetic-bound, where the GPU's lead is wider still.
- **Turbo:** no measurable change to generation on either side. The GPU
  already runs near its memory roof, and the Turbo key did not change the
  Windows power scheme or the GPU clock range seen. The faster cold load in the
  Turbo run is the file cache (the model file was read seconds earlier), not
  Turbo. nvidia-smi reports no power limit on this laptop (`[N/A]`).
- **Can it improve:** on the GPU only by moving fewer bytes per token (a
  smaller model or a smaller quantization) or by speculative decoding; the
  hardware is near its ceiling. On the CPU, thread placement (performance
  cores against low-power cores) is worth a measured try; it cannot pass
  system-RAM bandwidth.
- **Why others are better:** desktop and data-centre GPUs have 2 to 10 times
  this memory bandwidth (and more VRAM, so bigger models stay resident).

Not yet measured: the Arc iGPU through Ollama's Vulkan backend (needs a
separate test start of a server) and CPU package power.

Items 1 and 2 begin after O1 is proven (both servers up, cloud off, matched
versions). Items 3 to 5 stay background work, no deadline (O-l).

---

## 10c. Default and deep tier ruling (owner 2026-12-21)

The roster was measured again with three new open models (MiMo-V2.6 9B, Qwen3-Coder 30B, Inkling 2
Mini) on 2026-12-21. Owner, decision card: **`qwen3:8b` is the default model for CHAT and TALK**,
and **`qwen3-coder:30b` is the deep tier**. `qwen2.5-coder:7b` is demoted (it was the CHAT default;
it returns tool calls as text) and so is `qwen3:14b` (the old deep tier, kept for the item 5 lab).
CHAT's source default (`BBS SERVE`, `dottalk_bbsd --model`) is now `qwen3:8b`; TALK already was.
Measurements, method and follow-ups (the scheduled task still passes the old model; CHAT has no
per-request model): `X64BASE_HOUSE_MODEL_SHORTLIST_2026-12_V1.md`.

---

## 11. O0 measurements (run on Grimwood; nothing changes)

PowerShell 7 (x64) on Grimwood:

    curl.exe -s http://127.0.0.1:11434/api/version
    curl.exe -s http://127.0.0.1:11434/api/tags
    curl.exe -s http://127.0.0.1:11434/api/ps
    Get-Command ollama -ErrorAction SilentlyContinue | Select-Object Source
    Get-Process ollama* -ErrorAction SilentlyContinue | Select-Object Id, Path
    Get-ScheduledTask -TaskName 'AFB-Ollama-Startup' | Select-Object State
    nvidia-smi --query-gpu=name,memory.total,memory.used --format=csv

WSL:

    wsl -- ollama --version
    wsl -- cat ~/.ollama/server.json
    wsl -- bash -lc 'systemctl cat ollama 2>/dev/null; env | grep ^OLLAMA_'
    wsl -- bash -lc 'journalctl -u ollama --no-pager 2>/dev/null | grep -i "cloud disabled" | tail -3'

What to record: which install answered, both versions, whether cloud is
already off, the models present and their sizes, and GPU memory headroom.
These answers decide O-b and O-f.

---

## 11a. O0 results (measured 2026-12-10 on Grimwood, read-only)

- **The Windows install held `127.0.0.1:11434`**: `ollama.exe serve` under
  the tray app, version **0.40.21**, autostarted by `Ollama.lnk` in the
  Startup folder (no HKCU Run entry). It took the port on 2026-12-08 at 10:59.
  Its `server.log` says `Ollama cloud disabled: false`, with
  `OLLAMA_CONTEXT_LENGTH` 262144.
- **The WSL install (0.9.5) has been crash-looping since then**:
  `ollama.service` `activating (auto-restart)`, journal
  `bind: address already in use`. It last listened at 2026-12-08 10:41.
  0.9.5 predates the cloud setting. Unit: `ExecStart=/usr/local/bin/ollama
  serve`, `Restart=always`, no `OLLAMA_*` lines; context 4096.
- So **CHAT has been reaching the non-isolated, cloud-on Windows server since
  2026-12-08**. The two-install decoy happened, exactly as the xbbs skill warns.
- No `server.json` on either side; `OLLAMA_NO_CLOUD` and `OLLAMA_HOST` unset at
  User and Machine scope.
- Models: Windows `qwen2.5-coder:7b` only (4.4 GiB, Q4_K_M, digest
  `dae161e27b0e`, capabilities completion/tools/insert, license field empty,
  no remote marker). WSL has manifests for llama3, mistral and qwen2.5-coder.
- Hardware: NVIDIA GeForce RTX 4070 Laptop GPU, 8188 MiB (about 6.6 GiB free),
  driver 610.74, plus an Intel Arc iGPU; 63.5 GiB RAM. `nvidia-smi` is only on
  the WSL path.
- `/api/show` has no field that marks a local model as cloud; a cloud model is
  recognised by its `-cloud` name suffix or remote fields, to be confirmed on a
  cloud-on start in O1.

---

## 12. Ties

- `docs/ai-friendly/AI_BBS_LANE_V1.md`, `AI_BBS_M4X_BUILD_RUNSHEET_V1.md`,
  `AI_BBS_M4_1_PER_SESSION_IDENTITY_DESIGN_V1.md`,
  `AI_BBS_M4_2_OLLAMA_AGENT_HARNESS_DESIGN_V1.md` (AIF-052)
- `docs/ai-friendly/OLLAMA_GPTBASE_EDUCATION_UPDATE_V1.md` (AIF-058/060)
- `docs/ai-friendly/AI_ROLES_TAXONOMY_V1.md` (the four layers)
- `docs/manuals/developer/dev/dev-38-bbs-chat-daemon.md` (CHAT in the manual)
- AIF-097 (gateway), AIF-183 (MCP server), AIF-186 (mainframe)
- `CREDITS.md`

Owner: `member.derald`. Steward: `member.ai.claude.cowork`.
