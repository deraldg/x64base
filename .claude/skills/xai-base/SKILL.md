---
name: xai-base
description: Orient or resume an AI Portal session in a local DotTalk++ or LabTalk checkout. Use for cold starts, Tier 0 freshness, assigned-lane handoffs, or finding task-specific references through Recall. Route engine metadata and runtime proof to x64base, and BBS operations to xbbs.
---

# xAIBase

    budget      : 16384 B hard ceiling, matching the Tier 1 seed and the x64base
                  skill. When it binds, SPLIT into reference files beside this one
                  rather than cut. Enforced by `tools/staging/check_seed_budget.py`.

Use this skill to find the context needed for the authorized task. Onboarding is read-only; a handoff is evidence, not authorization to pick up or expand the work.

Confirm the local checkout and ref, then begin at its root `AI_README.md`. It owns the startup order and identifies the additional reads required for the task. If the checkout is unavailable, ask for an accessible local checkout or named local copy. Do not substitute a website or remote branch for local state.

1. **Tier 1 -- rules first.** Read the Tier 1 Seed, then the Agent Laws, as linked from the AI README. When Python is available, `python labtalk/ai_portal/recall.py onboard` lists three sources in order: the Tier 1 Seed, the Agent Laws, and the Tier 0 snapshot. Use the actual seed and laws for governance and authorization.
2. **Tier 0 -- verify the saved state.** From the checkout root, use the repo's Python environment if available. Run `python labtalk/ai_portal/generate_tier0_state.py --check` before relying on `labtalk/ai_portal/TIER0_STATE.md`. Report current, stale, or unverified. If stale, treat the snapshot as historical and read the current ref and owner target directly; do not regenerate it.
   - When the task supplies an exact lane, separately run `python labtalk/ai_portal/generate_tier0_state.py --lane AIF-NNN`. Distinguish the artifact and run record in the worktree, at HEAD, and at the configured upstream ref.
   - Read `docs/agents/CURRENT_TARGET.md` separately for the owner's declared objective; `recall onboard` does not return it.
   - With no assigned lane, use that objective and the user's scope. Do not pick the latest closeout or claim a lane.
3. **Tier 2 -- retrieve by task.** Run `python labtalk/ai_portal/recall.py "<task or trigger>"` and read the sources relevant to the task. Resolve an ambiguous match by selecting the applicable trigger, not by loading the whole index. Route engine authority, DBF interpretation, and runtime proof to `x64base`; use `xbbs` for board and transport operations. Use the available specialist skill or its in-repo copy under `.claude/skills/`; report if neither is accessible.

The browser view at `http://localhost:3000/AI/onboarding` is optional. It shows a saved snapshot, not a freshness check.

**No Python:** Read the AI README and `labtalk/ai_portal/RECALL_FALLBACK_TABLE_V1.md` directly in the checkout. The generated table can lag: if a task is missing or a reference looks stale, consult the relevant trigger and links in `labtalk/registries/portal_recall_graph.yaml` directly. A missing fallback row does not establish absence. For a supplied lane, use the exact durable claim in `coordination/aif/` and the matching run records in `labtalk/registries/runs.d/`. If freshness, identity, or visibility cannot be checked, report it as unverified rather than inferring it.

Finish with the checkout/ref, Tier 0 freshness, the assigned lane and its handoff visibility if applicable, and the next authoritative source. Do not start services, regenerate snapshots or indexes, change claims or BBS state, modify the repo, or publish as part of onboarding. Any follow-on work needs its own authorization.
