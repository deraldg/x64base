# DEV-36 Agent Skills and Recall Routing

```yaml
page_id: DEV-36
title: Agent Skills and Recall Routing
status: ACCEPTED
review: ACCEPT
accepted_by: member.derald (2026-12-01)
anchor: ANCHOR-AGENT-SKILLS
last_verified: 2026-12-01
evidence_classes: [SOURCE, MEASURED]
lane: AIF-082
```

How an AI agent working in this tree is routed to the right material: the six
supporting agent tools, the registries that make them reachable, how free-text
recall chooses a trigger, and the procedure for adding a new skill.

**This chapter was written from the registries and tools, not from memory.** Every
trigger, node, path and command below was read out of
`labtalk/registries/portal_recall_graph.yaml`, `labtalk/registries/apps.yaml`,
`labtalk/ai_portal/recall.py`, `labtalk/ai_portal/PORTAL_SEARCH_MAP_V1.md` and
`tools/staging/check_seed_budget.py` at commit `9febd328a` (2026-11-30), the
commit that registered xAIBase, SelfDoc and MDO. It carries **no counts and no
byte sizes**: those move. Section 8 gives the command that measures each one.

## 1. Why this exists

A session has no memory; the tree does. The portal's answer is retrieval by
intent: an agent names what it is about to do, and the recall graph returns the
smallest set of documents that restores competence. Agent skills sit on top of
that graph as short, budgeted, task-shaped entry points.

The gap this chapter closes was measured on 2026-11-30. The tree held two
in-tree skills (x64base and xbbs). SelfDoc, MDO/manualgen and the Python
companions had no recall trigger, no search map row and no skill, so an agent
could reach their documentation only by scanning. The SelfDoc material alone was
spread over five homes with nothing routing to any of them. A document that
cannot be reached is, functionally, a document that does not exist.

## 2. The six supporting agent tools

All six are members of the umbrella `app.labtalk.agent_skills` in
`labtalk/registries/apps.yaml`. The umbrella adds no authority of its own, and
none of its members grants execution, promotion or lane authority.

| Tool | Kind | Where it lives | What it is for | Reached from |
| --- | --- | --- | --- | --- |
| **xAIBase** | in-tree skill | `.claude/skills/xai-base/SKILL.md` | Orient or resume an AI Portal session: Tier 1 rules, Tier 0 freshness check, Tier 2 recall by task. Read-only. | `review_lane` |
| **x64base** | in-tree skill | `.claude/skills/x64base/SKILL.md` | Which table is authoritative when several look alike, reading a DBF (`t.live`), proving a mutation by its `mutates` class, search traps. | `where_is`, `read_write_dbf`, `use_reference_authority`, `use_bbs_or_chat` |
| **xbbs** | in-tree skill | `.claude/skills/xbbs/SKILL.md` | The BBS subsystem, what `dottalk_bbsd` binds and who can reach it, CHAT and the house Ollama bridge, egress isolation. | `use_bbs_or_chat` |
| **SelfDoc** | in-tree skill | `.claude/skills/selfdoc/SKILL.md` | Pointers to the provenance layer: the workflow, DEV-15, `selfdoc/` manifests and registries, `tools/selfdoc/` validators, metacollect, diagrams. | `selfdoc`, `fullstack_doc_push` |
| **MDO** | in-tree skill | `.claude/skills/mdo/SKILL.md` | Pointers to the Master Document Organizer (manualgen): the ACTIVE pointer files, the engine, stage contracts, the MAN catalog. | `manualgen`, `fullstack_doc_push` |
| **GPTbase** | hosted advisor | `D:/dev/gptbase` (instructions, not a runtime) | Public-safe orientation through a hosted Custom GPT. Its knowledge is a snapshot; verify its advice and never send it private inputs. | none (outside the tree) |

The apps registry records each one individually as well:
`app.labtalk.xai_base`, `app.labtalk.x64base_skill`, `app.labtalk.xbbs_skill`,
`app.labtalk.selfdoc_skill`, `app.labtalk.mdo_skill`, `app.labtalk.gptbase`.

### 2.1 Division of labour

The skills route to each other instead of overlapping:

```text
cold start / resume ........ xAIBase  -> hands engine work to x64base, BBS work to xbbs
which source is true ....... x64base
BBS, CHAT, egress .......... xbbs
provenance, validation ..... SelfDoc  -> hands assembly and publication to MDO
manual assembly, promotion . MDO      -> hands "which table is true" to x64base
a full documentation push .. recall trigger fullstack_doc_push (fires SelfDoc and MDO)
```

The documentation doctrine SelfDoc and MDO share, from
`docs/HELP_METADATA_SELFDOC_WORKFLOW_v1.md`:

```text
Runtime proves. Source defines. HELP explains. Metadata organizes.
CMDHELPCHK validates. SelfDoc preserves provenance.
Manuals and diagrams are promoted views, not authority.
```

### 2.2 Why xAIBase is not on the cold-start path

`trigger.onboard` walks only one level deep so the cold-start reading set stays
small and matches the fallback table. xAIBase is therefore linked from
`review_lane` only. Moving it to `onboard` is a one-edge change in the recall
graph; it was left off deliberately, not forgotten.

## 3. What "registered" means: five surfaces

A skill is registered when all five of these agree. Missing any one leaves it
present but unreachable, over budget, or invisible to a clean clone.

| Surface | File | What it does | Enforced by |
| --- | --- | --- | --- |
| The skill itself | `.claude/skills/<name>/SKILL.md` | Frontmatter `name` + `description` (the description is what an agent harness matches on), then the body | `labtalk/ai_portal/check_mandatory_tracked.py` fails on an untracked file under `.claude/skills/` |
| Size budget | `tools/staging/check_seed_budget.py`, `DEFAULT_TARGETS` | Each skill declares `budget : 16384 B` in its header; the gate measures it | the same script; over budget blocks |
| Recall graph | `labtalk/registries/portal_recall_graph.yaml` | a `doc.*` node with the skill's path, and a `fires_at` edge from at least one trigger | `recall.py --validate` fails on a dangling edge or an unreachable node |
| Fallback table | `labtalk/ai_portal/RECALL_FALLBACK_TABLE_V1.md` | the no-Python view of the graph | generated by `recall.py --write-fallback`; never hand-edit |
| Search map | `labtalk/ai_portal/PORTAL_SEARCH_MAP_V1.md` | a one-hop row: "looking for X, go straight to Y" | none; the map's own rule is "a scan you did not record is a scan the next agent repeats" |

`apps.yaml` is the sixth, catalog-level record: the skill's `agent_skill` entry
and its membership in `app.labtalk.agent_skills`.

**Why a skill under review lives outside the tree.** Because
`check_mandatory_tracked.py` fails on any untracked file under `.claude/skills/`,
a draft cannot sit there while it waits for approval. Drafts are kept in
`D:\dev\coop\skill-drafts\<name>\` and copied in at registration. The xAIBase
review copy is still there.

## 4. The recall graph

`portal_recall_graph.yaml` (schema `portal-recall-graph-v1`, lane AIF-082) has
three sections:

- **triggers** -- what an agent is about to do (`id`, `label`).
- **nodes** -- documents (`id`, `label`, `path`, `class`, `enforced_by`,
  `hard_fails`, `tier`). Skills are `class: semantic`, `tier: 2`.
- **edges** -- `fires_at` (trigger -> node, the retrieval edge), `requires`,
  `evidenced_by`, `supersedes`.

### 4.1 Triggers added on 2026-11-30

| Trigger | Label (abridged) | Fires at |
| --- | --- | --- |
| `selfdoc` | SelfDoc provenance: source contracts, HELP/META lineage, CMDHELPCHK validation, metacollect, the selfdoc manifests and validators | `doc.selfdoc_skill`, `doc.selfdoc_workflow` |
| `manualgen` | generate, assemble, review or promote a manual with MDO / manualgen | `doc.mdo_skill`, `doc.manualgen_readme` |
| `python_companion` | a Python companion: pycrud, the pydottalk binding, or the UIDEF GUI | `doc.pydottalk_starter`, `contract.python_binding_trust`, `doc.pycrud_readme`, `doc.uidef_readme` |

Existing triggers gained edges in the same change: `review_lane` -> xAIBase, and
`fullstack_doc_push` -> SelfDoc and MDO.

### 4.2 Using it

```powershell
cd (git rev-parse --show-toplevel)
$py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
& $py12 .\labtalk\ai_portal\recall.py                                   # list triggers
& $py12 .\labtalk\ai_portal\recall.py manualgen                         # explicit trigger id
& $py12 .\labtalk\ai_portal\recall.py "regenerate the developer manual" # free text
& $py12 .\labtalk\ai_portal\recall.py --validate
& $py12 .\labtalk\ai_portal\recall.py --write-fallback
```

Exit codes: 0 ok, 1 registry unreadable, 2 validation failed, 3 no unique
trigger match. An ambiguous query prints the tied triggers and asks for an
explicit one rather than guessing.

## 5. How free-text recall chooses a trigger

`best_triggers()` in `recall.py`, introduced 2026-11-30:

1. **An explicit id wins outright.** `review_lane` or `trigger.review_lane`
   returns that trigger and nothing else.
2. **Filler words are dropped.** `QUERY_FILLER` holds common words ("a", "do",
   "how", "that", "the", "to" ...). A query of only filler matches nothing.
3. **Rare terms weigh more.** Each remaining word is weighted by how few
   triggers contain it (trigger count divided by the number of triggers whose
   id or label contains the word). A word shared by many triggers carries
   little information.
4. **A word in the curated id counts again.** A match in the trigger's id is
   more specific than one only in its explanatory label.
5. **A query that is exactly a trigger's id or label ranks first** (compared
   after filler is dropped), ahead of any weighted score. Ties at the top are
   reported as ambiguous.
6. `open_lane` is only eligible when the query says open, claim or create.

**The bug this replaced.** The previous matcher counted raw token overlap, so
filler carried as much weight as content. "How do I verify that a DBF write
landed" scored on "a", "or" and "to" and resolved to `use_bbs_or_chat`. It now
resolves to `read_write_dbf`. The regression test is
`labtalk/ai_portal/tests/test_recall_scoring.py`, which runs against the live
graph:

```powershell
& $py12 -m unittest labtalk.ai_portal.tests.test_recall_scoring -v
```

The scoring rewrite was Codex's uncommitted work, adopted into the
registration commit on the owner's instruction and announced on
`docs/ai-friendly/PSEUDO_CHAT_BOARD.md` under the good-neighbor policy.

## 6. Python companions

The routing added for Python systems that previously had none:

| System | Project id | Start at |
| --- | --- | --- |
| pydottalk (pybind11 binding, co-sourced with the engine) | `project.pydottalk` | `bindings/PYDOTTALK_STARTER_README.md`; trust boundary `docs/contracts/PYTHON_BINDING_TRUST_CONTRACT_V1.md` |
| pycrud (SQLAlchemy/Tk CRUD companion) | `project.pycrud` | `pycrud/README.md` |
| UIDEF GUI (DBF design table, four backends) | `project.x64base.gui` | `gui/README.md`; DEV-22 |
| metacollect (C++ source-reflection collector; not Python, but had no route) | full-stack documentation lane | `docs/maintenance/lanes/full_stack_documentation/METACOLLECT_RUNBOOK_V1.md` |

**Two registered projects are not routed.** `project.db_converter` and
`project.sqlite_gui` in `labtalk/registries/projects.yaml` name root folders
that do not exist in the development clone (measured 2026-11-30). Routing to
them would send an agent to nothing. Their registry rows need the owner's
decision: restore the folders, re-point the roots, or retire the rows.

### 6.1 The interpreter

Python tooling runs under the repo venv `.venv312`, as `CLAUDE.md` declares.
`tools/manualgen/README.md` previously named the vcpkg Python, which has no
PyYAML; it was corrected on 2026-11-30. Older MDO packets and run records still
name the vcpkg path. If a tool fails on a missing module, report the interpreter
used before calling it a defect.

## 7. Adding a skill

1. **Draft outside the tree** in `D:\dev\coop\skill-drafts\<name>\SKILL.md`.
   Frontmatter `name` and `description`; the description says what it is for,
   when to use it, and which sibling skill to use instead.
2. **Keep it a pointer document.** Do not restate `CLAUDE.md` or the Tier 1
   seed (AIF-082 6.8: two shims that restate will diverge). No counts; give the
   command that measures. No em-dashes.
3. **Check every cited path is tracked.** The pre-push gate's cited-paths check
   lists a WIDOW for a path on disk but not in git. A clean clone will not have
   it. Either stage the file or mark the citation as untracked.
4. **On approval, register on all five surfaces** (section 3) plus apps.yaml,
   in one change set.
5. **Run the gates** (section 8) and stage the paths explicitly, never with
   `git add -A`.

## 8. Verifying the registration

```powershell
cd (git rev-parse --show-toplevel)
$py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
& $py12 .\tools\staging\check_seed_budget.py              # every skill within budget
& $py12 .\labtalk\ai_portal\check_mandatory_tracked.py    # every skill tracked
& $py12 .\labtalk\ai_portal\recall.py --validate          # no dangling edge, no orphan
& $py12 -m unittest labtalk.ai_portal.tests.test_recall_scoring
& $py12 .\tools\staging\prepush_gate.py                   # staged change set
```

`check_seed_budget.py` prints each skill's measured size and headroom. That is
the place to read sizes, not this chapter.

## 9. Known gaps

- **Untracked citations.** `docs/governance/02_selfdoc_and_mdo_roles.md` and
  `docs/manuals/developer/manualgen/published/README.md` were tracked on
  2026-12-01, followed the same day by
  `MANUALGEN_ASSEMBLY_WORKSPACE_SELECTION_CONTRACT_V1.md` and the MDO-295E,
  MDO-381E and MDO-382E review packets the publication README cites. Those
  packets in turn cite publication-lane section files that are still untracked;
  that is the same open item as the largely untracked developer manual (OI-011),
  and it is not chased further here.
- **Systems still without a route** (measured 2026-11-30): DotTalk web UI
  prototypes, LMS, the LabTalk labs, ArcticTalk/retro, `tools/messaging`,
  `tools/locale`, `tools/vfp`, `tools/cascade_erp`. SQLsel, identity/RBAC and
  regression groups have search map rows but no recall node.
- **Anchor.** `ANCHOR-AGENT-SKILLS` in
  `docs/manuals/anchors/manual_generation_anchor_map_v1.csv` (state `observed`),
  with the MD map regenerated by `tools/fullstack_docs/derive_anchor_map.py`.
  When a skill or trigger is added, re-verify sections 2 and 4 against the
  recall graph.

## 10. Sources

- `labtalk/registries/portal_recall_graph.yaml`
- `labtalk/registries/apps.yaml` (`app.labtalk.agent_skills`)
- `labtalk/ai_portal/recall.py` (`QUERY_FILLER`, `query_terms`, `best_triggers`, `validate`, `write_fallback`)
- `labtalk/ai_portal/tests/test_recall_scoring.py`
- `labtalk/ai_portal/PORTAL_SEARCH_MAP_V1.md`
- `labtalk/ai_portal/RECALL_FALLBACK_TABLE_V1.md`
- `tools/staging/check_seed_budget.py`
- `labtalk/ai_portal/check_mandatory_tracked.py`
- `.claude/skills/{xai-base,x64base,xbbs,selfdoc,mdo}/SKILL.md`
- `docs/maintenance/GOOD_NEIGHBOR_POLICY_V1.md`
- Commit `9febd328a`
