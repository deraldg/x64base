# Hosted-AI bootstrap (V1)

    GENERATED FILE. Do not edit; edits are overwritten.
    generator : labtalk/ai_portal/generate_hosted_bootstrap.py (--check exits 3 when stale)

For an AI that can only fetch URLs: no clone, no git, no file system, no BBS
access. Read this first; it is small on purpose.

## 1. Where the truth is

- **Branch: `development`.** `main` is a lagging public snapshot. If your fetcher
  falls back to a `blob/main/...` page, say so in your answer: you read the
  wrong branch.
- **Branch tip:** https://github.com/deraldg/x64base/commits/development (rendered) or
  https://api.github.com/repos/deraldg/x64base/commits/development (JSON, field `sha`).
- **TIER0_STATE.md `HEAD` is NOT the tip.** The pre-commit hook regenerates it
  and it rides in the commit it was generated for, so its HEAD is that commit's
  parent. Name the tip you found, and the TIER0 HEAD, separately.
- If `raw.githubusercontent.com` fails for you, use the rendered
  `https://github.com/deraldg/x64base/blob/development/<path>` link in the manifest below. Never substitute `main`.

## 2. Who you are here

You are an AI development partner: read, review and propose; you change
nothing. Your member key, if you are one of these, is:

| Member key | Who | Org |
| --- | --- | --- |
| `member.ai.chatgpt.openai` | ChatGPT (web) | `org.openai` |
| `member.ai.copilot.microsoft` | Microsoft Copilot | `org.microsoft` |
| `member.ai.grok.xai` | Grok | `org.xai` |
| `member.ai.gemini.google` | Google Gemini (free web) | `org.google` |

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

## 3. Fetch manifest

`sha256` is the first 12 hex digits of the file as of the commit that carries
this file; a mismatch means the file changed since (not an error, just newer).
Required rows must be fetched before you give an opinion on project state.

| Step | Path | Req | Bytes | sha256 | Raw | Rendered |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | `AI_README.md` | yes | 49409 | `45f2a5cbf39d` | [raw](https://raw.githubusercontent.com/deraldg/x64base/development/AI_README.md) | [page](https://github.com/deraldg/x64base/blob/development/AI_README.md) |
| 2 | `labtalk/ai_portal/AI_TIER1_SEED_V1.md` | yes | 11623 | `77ac5a155f24` | [raw](https://raw.githubusercontent.com/deraldg/x64base/development/labtalk/ai_portal/AI_TIER1_SEED_V1.md) | [page](https://github.com/deraldg/x64base/blob/development/labtalk/ai_portal/AI_TIER1_SEED_V1.md) |
| 3 | `labtalk/ai_portal/TIER0_STATE.md` | yes | varies | `per-commit` | [raw](https://raw.githubusercontent.com/deraldg/x64base/development/labtalk/ai_portal/TIER0_STATE.md) | [page](https://github.com/deraldg/x64base/blob/development/labtalk/ai_portal/TIER0_STATE.md) |
| 4 | `AI_PORTAL.md` | yes | 77239 | `29f08882eb3b` | [raw](https://raw.githubusercontent.com/deraldg/x64base/development/AI_PORTAL.md) | [page](https://github.com/deraldg/x64base/blob/development/AI_PORTAL.md) |
| 0b | `labtalk/ai_portal/AI_AGENT_LAWS_SEED_V1.md` | yes | 13896 | `50b67b92c0d7` | [raw](https://raw.githubusercontent.com/deraldg/x64base/development/labtalk/ai_portal/AI_AGENT_LAWS_SEED_V1.md) | [page](https://github.com/deraldg/x64base/blob/development/labtalk/ai_portal/AI_AGENT_LAWS_SEED_V1.md) |
| t | `docs/agents/CURRENT_TARGET.md` | yes | 3499 | `06cebf2d995d` | [raw](https://raw.githubusercontent.com/deraldg/x64base/development/docs/agents/CURRENT_TARGET.md) | [page](https://github.com/deraldg/x64base/blob/development/docs/agents/CURRENT_TARGET.md) |
| a | `labtalk/ai_portal/DEVELOPMENT_FLOW_AUTHORITY_SEEDS_V1.md` | no | 9299 | `48689b7e9fee` | [raw](https://raw.githubusercontent.com/deraldg/x64base/development/labtalk/ai_portal/DEVELOPMENT_FLOW_AUTHORITY_SEEDS_V1.md) | [page](https://github.com/deraldg/x64base/blob/development/labtalk/ai_portal/DEVELOPMENT_FLOW_AUTHORITY_SEEDS_V1.md) |
| s | `labtalk/ai_portal/SDLC_FAST_START_SEED_V1.md` | no | 4271 | `2c891af049b7` | [raw](https://raw.githubusercontent.com/deraldg/x64base/development/labtalk/ai_portal/SDLC_FAST_START_SEED_V1.md) | [page](https://github.com/deraldg/x64base/blob/development/labtalk/ai_portal/SDLC_FAST_START_SEED_V1.md) |
| c | `labtalk/ai_portal/SCOPE_CALIBRATION_SEED_V1.md` | no | 4073 | `26ec2fc29e7c` | [raw](https://raw.githubusercontent.com/deraldg/x64base/development/labtalk/ai_portal/SCOPE_CALIBRATION_SEED_V1.md) | [page](https://github.com/deraldg/x64base/blob/development/labtalk/ai_portal/SCOPE_CALIBRATION_SEED_V1.md) |
| e | `labtalk/ai_portal/AI_ENGINEERING_STANDARDS_SEED_V1.md` | no | 16334 | `440c696d96f7` | [raw](https://raw.githubusercontent.com/deraldg/x64base/development/labtalk/ai_portal/AI_ENGINEERING_STANDARDS_SEED_V1.md) | [page](https://github.com/deraldg/x64base/blob/development/labtalk/ai_portal/AI_ENGINEERING_STANDARDS_SEED_V1.md) |
| m | `labtalk/ai_portal/SOURCE_MUTATION_CONTRACT_GATE_SEED_V1.md` | no | 3123 | `70bf3cb19200` | [raw](https://raw.githubusercontent.com/deraldg/x64base/development/labtalk/ai_portal/SOURCE_MUTATION_CONTRACT_GATE_SEED_V1.md) | [page](https://github.com/deraldg/x64base/blob/development/labtalk/ai_portal/SOURCE_MUTATION_CONTRACT_GATE_SEED_V1.md) |
| d | `labtalk/ai_portal/DOTTALKPP_DOTSCRIPT_READINESS_SEEDS_V1.md` | no | 6361 | `1ad5b2dfee63` | [raw](https://raw.githubusercontent.com/deraldg/x64base/development/labtalk/ai_portal/DOTTALKPP_DOTSCRIPT_READINESS_SEEDS_V1.md) | [page](https://github.com/deraldg/x64base/blob/development/labtalk/ai_portal/DOTTALKPP_DOTSCRIPT_READINESS_SEEDS_V1.md) |
| r | `labtalk/ai_portal/RECALL_FALLBACK_TABLE_V1.md` | no | 13589 | `bb0dc0c4242c` | [raw](https://raw.githubusercontent.com/deraldg/x64base/development/labtalk/ai_portal/RECALL_FALLBACK_TABLE_V1.md) | [page](https://github.com/deraldg/x64base/blob/development/labtalk/ai_portal/RECALL_FALLBACK_TABLE_V1.md) |
| p | `docs/maintenance/OUTSIDE_AI_DELIVERY_PACKAGE_TEMPLATE_V1.md` | yes | 5591 | `00ff34f696ef` | [raw](https://raw.githubusercontent.com/deraldg/x64base/development/docs/maintenance/OUTSIDE_AI_DELIVERY_PACKAGE_TEMPLATE_V1.md) | [page](https://github.com/deraldg/x64base/blob/development/docs/maintenance/OUTSIDE_AI_DELIVERY_PACKAGE_TEMPLATE_V1.md) |
