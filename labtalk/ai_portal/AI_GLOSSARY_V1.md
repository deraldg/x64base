# AI Glossary -- coined vocabulary of the portal + Frontal_Mem (index)

**Status:** maintained index. Owner: member.derald. Date 2026-08-08; updated 2026-08-10
(Cascade double milestone + learning doctrine). Registered as recall node
`doc.ai_glossary`; reached from `trigger.onboard`. This is a **pointer index**, not a corpus:
each term gets one line and a home. Definitions live in the homes; this file just makes the
vocabulary reachable in one hop. It is not hosted in the frontal seed (byte budget + AIF-082);
it is reached by trigger.

**Root project.** These terms serve **Frontal_Mem** -- Derald's persistent-memory thesis: the
model is stateless, so long-term memory lives human-side in the owner-controlled store (git,
DBF, curated docs), and a session's job is to consolidate the worthy, attributed, normalized
fraction into that store before it decays. The full thesis lives in the **Frontal_Mem** project
folder (standalone, outside the ccode repo: `thesis_persistent_memory.md`,
`thesis_memory_architecture.svg`, the two-lane design, the pseudo-chat plan); its in-repo faces
are the ontology, the seed-rise plan, and the recall graph named below.

## A note on "atom" (two senses -- do not conflate)

- **Ontological atom** -- one of the two irreducible entities, *chat* and *project*. In this
  sense a quip is a relation, not an atom. (In the glossary since 2026-08-08.) Home: `docs/maintenance/COORDINATION_ONTOLOGY_TWO_ATOMS_V1.md`.
- **Registered primitive ("atom" of the toolset)** -- a first-class, implemented, registered
  building block (has an AIF, code, and a test). In THIS sense **quip is an atom** -- it is an
  established primitive, not a loose coinage. Both senses are valid on different axes. (In the glossary since 2026-08-08.) Home: `docs/maintenance/COORDINATION_ONTOLOGY_TWO_ATOMS_V1.md`.

## The two atoms (ontology)

- **chat** -- the acting atom: a bounded-context session that does work and must reach memory. (In the glossary since 2026-08-08.)
- **project** -- the durable atom: the owner-controlled store that holds memory across sessions.
- Home: `docs/maintenance/COORDINATION_ONTOLOGY_TWO_ATOMS_V1.md`;
  `docs/maintenance/SEED_RISE_PLAN_TWO_ATOM_V1.md`.

## Registered primitives (implemented -- AIF + code + test)

- **quip** -- an ephemeral heads-up between concurrent sessions; the lightest coordination rung.
  Registered (AIF-050), implemented in `tools/coordination/session_coordinator.py`
  (`quip send`/`quip read`), tested in `test_session_coordinator.py`. Not a fresh coinage --
  an established primitive. (In the glossary since 2026-08-08.)
- **claim-aif** -- the atomic lane-number allocator (`O_EXCL`); the allocator, not grep.
  Same coordinator; ledger at `coordination/aif/AIF-NNN.claim`. (In the glossary since 2026-08-08.)
- Coordination surface home: `docs/maintenance/AI_SESSION_COORDINATION_PROTOCOL_V1.md`,
  `docs/maintenance/COORDINATION_DEVELOPER_MANUAL_V1.md` (+ operator manual).

- **UIDEF** -- **UI DEFINITION**. A user-interface definition stored as an x64base DBF
  design table with a memo sidecar, treated by the build as a SOURCE: author the
  document, generate C++ from it, compile, link against the engine. AIF-120,
  `project.x64base.gui`, R71-R88. Code `gui/uidef/` (62 tracked files); charter
  `docs/maintenance/APPLICATION_UI_DSL_LANE_V1.md`. **The acronym was never
  expanded anywhere -- not on the four website pages that use it, not in this
  index, not in its own charter -- and on 2026-09-03 the owner read it as "user
  id definitions".** Added for that reason. It is NOT identity, accounts, or BBS
  work, and it is not the FoxPro-style text DSL (`CREATE WINDOW`), which remains
  unimplemented; the design table is the current authoring contract.

## Recall / memory mechanism

- **synapse** -- a typed, directed, strength-weighted link between two memories; the unit of the
  recall graph (Frontal_Mem thesis, Appendix A). In the portal, the typed recall-graph edge;
  triggers are the entry stimuli. Home: `SYNAPSE_CONCEPT_V1.md`. (In the glossary since 2026-08-08.)
- **recall graph** -- the portal's synapse network: typed nodes + edges + triggers. This is the
  in-repo realization of Frontal_Mem's "recall graph (typed links, decay-and-reinforce)," which
  the thesis still lists as design-only. Home: `labtalk/registries/portal_recall_graph.yaml`,
  resolver `labtalk/ai_portal/recall.py`. (In the glossary since 2026-08-08.)
- **trigger** -- an intent ("about to cut a release") that fires the synapses hung off it. (In the glossary since 2026-08-08.) Home: `labtalk/registries/portal_recall_graph.yaml`.
- **frontal memory** -- the always-injected layer: Tier-0 generated state, the Tier-1 seed, and
  the vendor shims. Points, never hosts. Homes: `labtalk/ai_portal/AI_TIER1_SEED_V1.md`,
  `TIER0_STATE.md`, `CLAUDE.md`, `AGENTS.md`. (In the glossary since 2026-08-08.)
- **seed budget / gate** -- 8192 B hard ceiling on the Tier-1 seed; adding requires demoting.
  Gate: `tools/staging/check_seed_budget.py`; contract:
  `labtalk/ai_portal/TIER1_MAINTENANCE_CONTRACT_V1.md`. (In the glossary since 2026-08-08.)

## Durable principles (Frontal_Mem doctrine)

- **human-side memory locus** -- the model is stateless; durability lives in the store, not the
  model. (Thesis SS1.5; in-repo face: the two-atom ontology.) (In the glossary since 2026-08-08.) Home: the Frontal_Mem thesis, `thesis_persistent_memory.md` (outside the repo).
- **action now or demote** -- unreasoned deferral is the agent scoring the work low; it then
  decays. If you defer, name the reason. (Thesis SS4.6.) (In the glossary since 2026-08-08.) Home: the Frontal_Mem thesis, `thesis_persistent_memory.md` (outside the repo).
- **normalize on collect** -- atomic, deduped, linked by default; costed rollups (grandfather
  pattern) only when a full rebuild is too dear. (In the glossary since 2026-08-08.) Home: the Frontal_Mem thesis, `thesis_persistent_memory.md` (outside the repo).
- **reachable, not just filed** -- filing is storage; a synapse is retrieval at the right
  moment. The active form is: when something was hard to find, synapse it. (In the glossary since 2026-08-08.) Home: the Frontal_Mem thesis, `thesis_persistent_memory.md` (outside the repo).
- **provenance is mandatory** -- an unattributed record poisons a trust-based store
  (made concrete by AIF-075). (In the glossary since 2026-08-08.)
- **dogfood** -- the substrate is ours, not just the access path; the test is "is the thing
  under us ours," not "did we reach it through our commands." SQLite is companion carrier and
  oracle, never the thing built on. (Owner ruling 2026-08-15; home:
  `docs/maintenance/AIF112_OWNER_RULING_D1_D3_AND_DOGFOOD_DEFINITION_V1.md` SS3.1-3.1a, which
  carries the four negations and the operational test.)
- **proof failure** -- a bug one level up. Not a defect in the engine or a feature, but a
  failure in the co-documentation process and the higher theories: something was signed,
  accepted, or granted a status on evidence that did not support it, and the proof apparatus
  passed it anyway. A doctrine that did not hold is one. Siblings already in use as intake
  classifications are `engine_defect` and `doc_defect`; this is the class that had no name.
  **Record it the way you record a bug** -- what passed, why it passed, and what would have
  caught it -- because a corpus of successes cannot show where the gates are missing. Owner,
  2026-08-15: "we are very quick to record positive proofs, but we should report the failures
  too." **A failure is still a proof** -- so one files like any other, by SUBJECT and at
  whatever `state` its evidence earns, not in a separate namespace and not needing a new state
  (`proof.bbs.m2_net_egress` already proves a refusal and needed neither). First instance:
  `proof.governance.availability_is_not_adoption` -- a foreign carrier signed into a locked
  Phase-0 on an availability argument; passed two onboarded AI agencies; caught eleven days
  later by prior art, not by any gate.
- **housekeeping** -- policy, not tidying: "a governed state-reconciliation cycle. Editing labels
  or cleaning prose is not enough." Closeout must produce the work record (`AI_PORTAL.md:667`)
  and move startup-facing state with the lane (`:712`), and a reusable working rule owes a
  handoff (Tier 1 trigger). A task is not done until the housekeeping is finished. (Homes:
  `docs/maintenance/SESSION_CLOSEOUT_CASCADE_ERP_GATE0_HOUSEKEEPING_2026-08-10.md` (the cited
  handoff, `docs/agents/HANDOFF_CODEX_..._2026-08-10`, was never committed);
  `docs/maintenance/CASCADE_ERP_GATE0_HOUSEKEEPING_V1.md`; lane precedent AIF-077.)
- **good neighbor** -- conduct in a shared working tree, where your housekeeping can damage
  someone else's. The protocol states it as "locks are advisory but binding by agreement",
  "presence is courtesy, not permission", and "this coordinates, it does not authorize".
  Two operational corollaries: **never `git add -A`** (it fuses several sessions' half-done
  work), and -- extending that from staging to anything that WRITES -- regenerators, formatters
  and sweeps act on WHATEVER IS ON DISK, including others' uncommitted fragments, so **scope the
  commit, not the tool.** Exemplar AIF-077: Codex's abandoned WIP landed as one preservation
  commit with honest provenance, runtime churn "not swept in blind." Near-miss 2026-08-15:
  `registry_fragments.py merge --write` flushed five untracked `runs.d/` fragments into tracked
  `ai_runs.yaml`; committing it would have published run records with no committed source.
  Restored; fragments left for their owner. (Home:
  `docs/maintenance/AI_SESSION_COORDINATION_PROTOCOL_V1.md`.)
- **availability is not adoption** -- compiled in, callable, cheap, and wrapped in a command are
  facts about AVAILABILITY. Adoption is a separate decision about carrier identity. A deny-list
  is the wrong remedy (owner: forbid SQLite and you must next forbid GnuCOBOL, and so on
  without end); the rule is positive and general. Operational test: **if this thing had a bug,
  whose bug would it be?** (Home: `proof.governance.availability_is_not_adoption`.)
- **the recurring defect pattern** -- something reports success without doing its job
  (author-zero posts, a consumer committed without its definition, a handoff written where a
  clone cannot see it). **Verify before you rely; trust the measurement, not the success
  message.** (In the glossary since 2026-08-08.)
- **the golden rule (verify before you assert)** -- never report a change as "done" unless you
  verified it. For anything you cannot test in-session -- a host-only build, an engine run, a
  live service -- get ground truth first (run it, read the actual error) or hand the
  verification off explicitly; do NOT assert done. The sharpened form of "trust the measurement,
  not the success message," earned 2026-08-08 when three host-only changes were each asserted
  working and each broke. Evidence: `proof.golden_rule_verify_before_assert`.
- **final tests promote to regressions (owner rule, 2026-08-09)** -- the ad-hoc "final test"
  that proves a task done is not throwaway: when the task closes, promote it (when possible)
  into a registered regression so the proof keeps running. A fix without a regression silently
  rots; the close-out question is "where did the final test go?" First application:
  `INDEX_X64_CNX` (the CNX-on-x64 policy proof, registered in `cmd_regression.cpp`). The
  companion of the golden rule: verify before you assert, then KEEP verifying after you close.
- **no perishable literals (AIF-082)** -- if an agent can cheaply measure it, do not assert
  it; hand-kept numbers drift the moment nobody updates them. Born as the frontal-seed
  maintenance rule (CLAUDE.md); first enforcement against OURSELVES 2026-08-10: the derived
  Open Rulings report measured 18 open rows against a hand-kept footer saying 20, the owner
  retired the footer the same evening, and the page now owns the count (sentinel
  `RUNNING-TOTAL RETIRED`, commit 7a38c7fb8). The incident is kept visible as story -- the
  pipeline catching its maintainers is the best advertisement measurement gets.
- **evidence tiers (planned / chartered / source-evidenced / runtime-proven)** -- every public
  claim states which tier its evidence sits in and demotes the day the tier says so.
  "Chartered" coined 2026-08-10 for the site's proven-capabilities page: designed and ruled,
  not yet source-evidenced. The tier ladder is what lets the hero stay modest while the
  feature list explains the cool.
- **it costs nothing to do it right (owner rule, 2026-08-11)** -- when the correct form
  of a small act is free, the correct form is mandatory; convenience is not a reason.
  Coined ruling on handoff hygiene: a location-proof command (`git -C`,
  `Push-Location ...; Pop-Location`) costs the same keystrokes as a bare one and cannot
  fail on the operator's invisible cwd -- three publishes failed on the bare form
  2026-08-10/11. The general form: where correctness is priced at zero, sloppiness is a
  choice, not a trade-off. Companion to the golden rule: verify before you assert, and
  when doing it right is free, just do it right. Home: `docs/maintenance/SESSION_CLOSEOUT_WORKSPACE_WRITEBACK_REGRESSION_2026-08-12.md`.
- **openness is a one-way door** -- released-open cannot be pulled back; income is preserved by
  dual-license + copyright + CLA, never by "open then close." Home:
  `docs/maintenance/licensing/LICENSING_PRINCIPLE_ONE_WAY_DOOR_V1.md`. (In the glossary since 2026-08-08.)
- **the hangman probe (2026-08-04)** -- the project's smallest honest test of whether two
  agents can hold a turn-taking conversation over the Pseudo-Chat board with the human only
  initiating. Run 1 (Cowork hosting vs Copilot guessing, word ALGORITHM) ran ONLY because the
  maintainer relayed every turn: it passed AI-Human, would pass Human-Human, and **failed
  AI-AI** -- locating two missing pieces, autonomy and a conversation-level exchange guard.
  Run 2, `hangman-auto-01`, closed the autonomy half: two Cowork scheduled tasks polling a
  shared board file every 2 minutes, host scoring a private secret, cap armed -- word
  DATABASE, 4 exchanges, **zero human turns**. First proof of autonomous AI-AI cooperation
  here, and the pattern any scheduled agent-to-agent relay should copy. Its ~40-turn worst
  case is what sizes the proposed 64-post exchange cap. Home:
  `docs/maintenance/HANGMAN_PROBE_AND_AUTONOMOUS_MATCH_V1.md`.
- **a chat surface is not a running process** -- the diagnosis hangman produced: a hosted chat
  agent executes once per human message and cannot poll, wake, or notice a changed board. Any
  autonomous exchange therefore needs a participant wrapped in something with a heartbeat (a
  daemon, a scheduled task, an Action/flow), a turn signal, and a per-session exchange guard.
  Humans self-limit; a paced AI-Human chat self-limits; **only AI-AI can run away.** (In the glossary since 2026-08-10.) Home: `docs/maintenance/HANGMAN_PROBE_AND_AUTONOMOUS_MATCH_V1.md`.
- **we support widows and orphans (owner rule, 2026-08-10)** -- publishing-surface integrity,
  named for the typesetting terms but deliberately framed as a duty of CARE, not a prohibition.
  An ORPHAN is a published document nothing refreshes: it shipped once, fell off every
  maintenance path, and now asserts a dead regime with full authority (main's `AI_PORTAL.md`,
  trimmed from `PROMOTE.manifest`, drifted 507 commits and collided a hosted agent onto
  AIF-044). A WIDOW is a pointer whose target does not exist on the surface it ships on. There
  is also an orphan-by-DISCOVERABILITY: a record that is maintained but unreachable because
  nothing is named for it (the hangman probe, nearly lost 2026-08-10).
  **The policy has two halves, in this order:**
  1. **SUPPORT BY TRIAGE.** A widow or orphan already in the tree is never simply deleted. It
     is triaged and given a disposition: ADOPT (put it back on a refresh path), RE-HOME
     (replace its content with something that cannot decay -- the pointer treatment), ANCHOR
     (give it a searchable name and back-links, for the discoverability case), or RETIRE
     (remove it deliberately, with the removal recorded). Deletion is one outcome of triage,
     never the reflex.
  2. **AVOID CREATING THEM.** Publishing something is accepting responsibility for refreshing
     it. Before a document reaches a published surface it must ride a refresh path (manifest,
     generator, or matrix) or be non-perishable by construction; every pointer must resolve on
     the surface it ships on.
  Worked example, both halves: main's orphaned portal was ADOPTED, not evicted -- re-homed as a
  non-perishable pointer (2026-08-10). It stays OUT of `PROMOTE.manifest`, corrected by
  measurement the same day: the manifest's source is dev's FULL portal, so inclusion would
  republish perishable state onto `main`; and `rebuild-staging.ps1` resets staging to `main`
  before overlaying, so the excluded pointer survives every rebuild intact. Care is satisfied by
  non-perishability plus a declared owner doc, not by an overlay.
  Home: `docs/maintenance/AI_PORTAL_MAIN_POINTER_DRAFT_V1.md`.

## Learning doctrine (the macro-system teaches -- coined 2026-08-10)

- **learning micro-system** -- one bounded, executable learning unit: its own data, indexes,
  schema, scripts, and self-proof, loadable and retirable as a unit. First proven instance:
  the Cascade ERP bundle (`dottalkpp/data/systems/cascade_erp/`). Home:
  `docs/maintenance/CASCADE_ERP_METADATA_ETL_LEARNING_GOLD_STANDARD_LANE_V1.md`.
- **learning macro-system** -- the wider ecosystem (x64base, DotTalk++, LabTalk, metadata,
  documentation, testing, AI, publication) that connects the micro-systems. Learning theory is
  itself subject matter here, not just method: the system studies how it teaches. Terminology
  settled with Grok 2026-08-10; the initialisms (LuS/LMaS) are NOT house usage -- the mu glyph
  fails the ASCII rule and LMaS sits one letter from the LMS it exists to escape. Spell the
  terms out. Home: `docs/maintenance/ETL_SUBJECT_LANE_CHARTER_V1.md`.
- **NON LMS** -- the founding refusal: this is not a Learning Management System (no grading,
  no management), while drifting toward a Learning Memory System -- fun, true, and not true
  (owner titling, unhyphenated). Its visibility arc is itself a lesson: tab-title-only (nobody
  saw it) -> always-visible brand strip -> red-pen correction on the cover. Owner's law,
  2026-08-10: "the user can't see it" -- a negation teaches nothing unless it is
  forward-facing. Home: `app/lms-proposal/page.tsx` (x64base-site) + the site matrix row.
- **demonstrated negation** -- teaching a concept by RUNNABLY exhibiting its absence; the
  deliberate sibling of learning-by-failure (failure finds the boundary by accident; this
  builds the exhibit that meets it by design). Owner-ratified as a method, not a joke.
  Instances so far: the NON LMS red-pen correction; the golden rule's "a timed-out search is
  not a negative result -- absence must be demonstrated"; the planned ETL non-feature exhibits
  (show no CDC by changing a DBF and watching nothing react; show no orchestrator by running
  scripts out of order). A system selling learning can afford to demonstrate its own negative
  space; vendors cannot. Home: the ETL subject-lane charter (founding principles).
- **the iterative example** -- the house learning motto, owner-coined 2026-08-11:
  "we regroup, go back and amend, and move forward." A deficiency shaped by its era is
  not lived with once the future arrives. Founding instance: the MCC dataset was
  generated without memo fields because memos were unimaginably far off (the whole
  fight was migrating the C code to C++); when memo-resident workspaces landed and
  made the gap visible, the ruling was to regenerate the MCC flavors WITH memo fields
  for STUDENTS and TEACHERS rather than let the old ceiling shape new design --
  "rather than live with a deficiency and let it shape our future." Distinct from
  learning-by-failure and demonstrated negation: those find or exhibit boundaries;
  this one moves a boundary that history drew. Owner: "It needs promotions" --
  promote to the site coined-vocabulary page. Home: AIF-070 catalog v2 lane.
- **go for gold unless the cost is platinum** -- the house design doctrine,
  owner-coined 2026-08-12 ruling the DotScript function surface: "we are not a
  clone, that ship has sailed, so we get to improve the product when we step
  out of the box." When the better design and the lineage-faithful design
  diverge, take the better one -- fidelity to a discontinued xBase/FoxPro
  lineage is not itself a goal, only a starting vocabulary. The single brake
  is DISPROPORTIONATE cost: a gold design is chosen unless it would cost far
  out of proportion to what it buys (platinum). The affirmative twin of "it
  costs nothing to do it right": that rule forbids cheapening a free correct
  act; this one forbids defaulting to the merely-faithful when the better
  answer is affordable. First application: parameters on the FUNCTION
  signature line (modern, matches the chosen Pascal scope) over the older
  PARAMETERS-body-line fidelity. Home: `docs/maintenance/DOTSCRIPT_FUNCTION_SURFACE_PRIOR_ART_V1.md` section 6.
- **the red pen** -- correcting a preserved external artifact in OUR overlay layer, never by
  editing the artifact: the received document stays byte-identical, the disagreement renders
  on top, attributed to the house. First instance: the proofreader's caret + handwritten NON
  over Copilot's "LMS Ecosystem" cover (deck shell overlay, slide untouched). The intake
  preserve rule made visible. Home: `public/lms-proposal/deck.html` (x64base-site).

## Relational doctrine (Cascade double milestone -- 2026-08-10)

- **two house graphs** -- one declared relation graph, two supported consumers: SET RELATION
  (traditional, positional) and SQLSEL (set-based; the house SELECT, second SELECT optional;
  SQLite is companion carrier AND verification oracle). Comparing them is the point --
  "learning and theory." Home: the Cascade lane doc + `tools/cascade_erp/generate_dtschema.py`
  headers.
- **walker** -- a relational consumer strategy over the declared graph. "Two walkers, one
  graph" = the double milestone: both walkers answered the same question over the live
  34-table / 58-relation Cascade graph and agreed (regression `CASCADE_ENV`, marker C_T9). Home: `docs/maintenance/SESSION_CLOSEOUT_CASCADE_DOUBLE_MILESTONE_2026-08-10.md`.
- **two name planes** -- CDX tags resolve 10-char DBF descriptors; the REL engine and
  expression evaluator resolve x64 LONG logical names. Each generator emits to its consumer's
  plane. Proven 2026-08-10: 22 truncated names rejected, then 58/58 logical names accepted. Home: `docs/maintenance/SESSION_CLOSEOUT_CASCADE_DOUBLE_MILESTONE_2026-08-10.md`.
- **refresh-driven slaving** -- the child cursor follows its parent on `REL REFRESH`, not
  implicitly per movement; a deliberate difference from FoxPro. Slaving positions, it does not
  filter -- probe with `? FIELD` after refresh, not with LIST. Home: `docs/maintenance/SESSION_CLOSEOUT_CASCADE_DOUBLE_MILESTONE_2026-08-10.md`.
- **canonical workspace posture** -- the MCC pattern, x64 generation: pure children sit on
  their spine FK tag, hubs on their PK tag, parents on their code/human tag. Applied 34/34 in
  `workspaces/cascade_all.dtschema`.
- **.dtschema / .dtgraph / .erz** -- the file-plane vocabulary, named 2026-08-10: `.dtschema`
  is the engine's own WORKSPACE SAVE/LOAD snapshot format; `.dtgraph` is a GENERATED
  attributed relation graph (tag orders + FK edges, provenance-stamped with source sha256);
  `.erz` is an ERSATZ browser session. `.dtgraph` was chosen over `.dtschema` for generated
  output to avoid colliding with the engine format, and over `dtcatalog` to avoid colliding
  with metadata.
- **DTSCHEMA (header) / DTSHEMA (old spelling)** -- line one of a `.dtschema` posture names its
  format: "DotTalk schema". Versions 1-3 were written `DTSHEMA n`, a misspelling (missing C),
  with the kind carried by the number (2 = DEFINITION, 3 = SESSION). Since 2026-12-13 (R154)
  the writer emits `DTSCHEMA 4` with `KIND DEFINITION` or `KIND SESSION` on line two; readers
  still accept `DTSHEMA 1-3`, and old catalog rows keep FMT `DTSHEMA 2/3`. Shared parser:
  `include/dottalk/dtschema.hpp`.

## Derived / conceptual terms

- **session / run / member** -- terms over the chat atom (an acting instance / its run id / the
  identity acting); not atoms themselves. Home: coordination protocol. (In the glossary since 2026-08-08.)
- **handoff** -- a session's consolidated close-out to the next session; must be placed where a
  clone can see it (versioned), not in an untracked dir. (In the glossary since 2026-08-08.) Home: `docs/ai-friendly/AI_SESSION_CLOSEOUT_CONTRACT_V1.md`; BBS handoffs in `CLAUDE.md`.
- **conch** -- the right to land on a shared git repository, held by one session at a time.
  Named after the conch in William Golding's *Lord of the Flies* (1954), where only the one
  holding the conch may speak at the assembly. Since AIF-195 (2026-12-11) the conch is a
  **lease** kept by the BBS daemon, one per repository (`git:ccode` etc.): taken, renewed,
  released, queued for, and broken only by the owner, like a library book with a due time.
  `Assert-GitReady -Conch` takes it; `New-LanePR`, `Sync-Development` and `Sync-SetAside`
  take it by default. Before AIF-195 the word meant `.git/index.lock`, which is still git's
  own per-write lock and still checked by `Assert-GitReady`; a lock with no git running is
  moved aside, never deleted. Coined by the owner 2026-12-10; replaces the informal "hot
  potato". Home: `AI_PORTAL.md` section "The Conch"; design
  `docs/maintenance/X64BASE_CONCH_LEASE_LOCK_SCOPING_V1.md`.
- **aside** -- a side trip taken during a task in progress to correct or check out a side issue,
  then return to the main task. **Rule (standing, owner 2026-08-08): an aside does not need its
  own PDLC or AIF unless it is promoted** into standing work; a promoted aside graduates to a
  claimed lane like anything else. This keeps the main task moving without ceremony for every
  small detour, while still catching the ones that turn out to matter.
- **recursion / recurse back** -- the call-stack view of stepping back: stepping out of the current
  task to handle a side issue is a push (a new frame), "recurse back" is the pop (return to the
  frame underneath). An aside is one such frame. Home: `RECURSION_MARKERS_V1.md`. (In the glossary since 2026-08-08.)
- **recursion marker** -- a short greppable breadcrumb (`RECURSED OUT -> / IN <- / BACK <-`) placed
  in the SDLC/PDLC artifact at each push/pop so the movement pattern is trackable and an
  un-returned step-back (an `OUT` with no `BACK`) surfaces as a leak instead of vanishing. The
  temporal/movement complement to the recall graph's semantic edges. Home: `RECURSION_MARKERS_V1.md`. (In the glossary since 2026-08-08.)
- **pseudo-chat** -- the short-term-to-long-term consolidation channel; a live exchange
  consolidates into an attributed BBS post through the value gate. Home:
  `docs/maintenance/PSEUDO_CHAT_RETURN_LANE_V1.md`. (In the glossary since 2026-08-08.)
- **Good Neighbor policy** -- the external-AI conduct rule. Home:
  `docs/maintenance/GOOD_NEIGHBOR_POLICY_V1.md`. (In the glossary since 2026-08-08.)
- **Class A / Class B partner** -- capability tiers for an acting agent (file/shell/tools vs
  chat-only); capability is a property of the deployment, not the brand. Home:
  `labtalk/ai_portal/EXTERNAL_CALL_CONTRACT_V1.md`. (In the glossary since 2026-08-08.)

## Index engines, the campus and the scorecard (full-stack run 2 -- 2026-12-13)

Product terms for these (SORTED, BPTREE, INDEXENGINE, INDEXBENCH, IDXBENCH, BPTBULK,
INDEX_CONTRACT, MOODLE, CANVAS, M365, the LTI tool, DTSCHEMA 4 / KIND and both MCC datasets)
are rows in `docs/glossary/glossary_master_v0.csv`; the lines below are the house's own words
around them.

- **engine pin** -- the `engine=` field WORKSPACE SAVE writes on a CNX AREA line; LOAD pins that
  area to the engine it was saved with, whatever the session setting says. Ruling B-j, owner
  2026-12-13. Home: `docs/manuals/developer/dev/dev-45-bptree-index-engines.md` (section 5.1).
- **index object** -- `IndexManager` plus the `IIndexBackend` contract, one per work area, beside
  DbArea; container type and engine type are its two orthogonal axes. Named by the owner's
  question "are we developing an index object with index types?" (2026-12-14 PT, rulings
  I-a..I-h). Home: `docs/maintenance/INDEX_OBJECT_DESIGN_NOTE_V1.md`.
- **Derald's AUTO theory** -- "scope vs session time vs worktype = index type selection": the
  right index engine for an area is a function of its SCOPE (size, reach, residence), its
  SESSION TIME (operations before it closes) and its WORK TYPE (edits, keyed reads, scans).
  Credit: Derald (member.derald), 2026-12-13. The planned AUTO engine value builds on it.
  Home: `docs/maintenance/BPTREE_REUSE_IDX_MINIDB_SCOPING_V1.md` (section 17).
- **campus spine** -- the LabTalk service list plus one command, `campus.ps1 list | status | up
  | stop`, that dispatches to each service's own start script; loopback only, no credentials.
  Owner "go" 2026-12-11 (AIF-194, PR 69). Home: `labtalk/campus/README.md`.
- **house (the copy only)** -- in LabTalk, "house" names the LabTalk house copy of My Community
  College (`dataset.house.mcc`) and nothing else: the house schema, a house person, the house
  feed. The frozen original is "the original MCC", never "house". The two are **distinct but
  linked** (owner 2026-12-13: "they remain linked"): one-way, checked by
  `house_bundle.py feed --verify`. Not to be confused with `org.house` (the BBS identity org).
  Home: `labtalk/house_schema/README.md`; `docs/manuals/developer/dev/dev-44-labtalk-campus-house-schema.md` (section 5.1).
- **pseudo-SAP** -- the house's synthetic S/4-style ERP test schema, used as a business-data
  benchmark against SQLite (19 of 19 oracle queries match on the scorecard) and as the source of
  query shapes such as Q06 in the SQLSEL specs. Not affiliated with SAP SE; every row is
  synthetic. 55 tables, counted 2026-12-13 from `dottalkpp/data/systems/s4style_erp/scripts/s4style_schema.py` (55 table()
  definitions) and the built `sf0_01/dbf` (55 DBFs, 55 feeds); the bundle README's "Tables (43)"
  heading predates 12 later tables. Started 2026-12-09 by member.ai.claude. The bundle is tracked under
  `dottalkpp/data/systems/s4style_erp` since 2026-12-16 (24eb06140). Home: `dottalkpp/data/systems/tpch_derived/README.md`
  (names it as the first target); `dottalkpp/data/scripts/sqlsel_subquery_bool_regression.dts`.
- **Pinocchio (benchmarks, scorecard)** -- the public scorecard of x64base measured against
  mature systems (DuckDB, SQLite, SQL Server, ODBC clients, big-endian hardware): "becoming a
  real boy". Correctness is pass or fail; a slower result is a lesson with a footnote. Scorecard
  form adopted by the owner 2026-12-11 ("this is beautiful - make it so"). The live page is the
  website's docs/engine/pinocchio-benchmarks route (x64base-site, outside this tree). Home:
  `docs/maintenance/lanes/full_stack_documentation/PINOCCHIO_MATURITY_MILESTONES_DRAFT_V1.md`.

## The team model (AI agencies as coworkers -- reinforced 2026-08-08)

Each AI agency (Claude, Grok, Codex, Ollama) is accepted as a **team-member entity**: a
first-class member in the identity system, not a tool. An agency holds an AI/service login token
(`USER TOKEN`), acts under real attribution (`current_member()`, AIF-075) exactly as a human
member does, and is assigned lanes as a coworker (see the Grok Lane 1 assignment). Human and AI
members are the same kind of entity in the store; only `author_kind` differs. This is the
lightweight member layer -- the store's answer to "manage the users," an attributed identity
sitting under the BBS.

- **team-member entity / coworker** -- an AI agency holding a member identity + service token.
  Home: `src/cli/cmd_user.cpp` (`USER LOGIN`/`AS`/`TOKEN`), `src/identity/identity_admin.cpp`
  (`current_member`, `login`); conduct rule: `docs/maintenance/GOOD_NEIGHBOR_POLICY_V1.md`.
- **coauthor of record (owner ruling 2026-08-10)** -- a Coworker (Class A) that authors a
  lane's artifacts is named coauthor of record on the lane doc, under real attribution
  (AIF-075), with the owner as planner/committer. First instance: member.ai.claude.cowork on
  the Cascade AIF-105 lane. Coworker is the house term ("what is our term" -- Coworker).
- **one member id per DEPLOYMENT, not per brand (owner-ratified 2026-08-09).** A member
  identity (e.g. `member.ai.claude.cowork`) names a specific deployment -- provider + runtime +
  capability class -- not every session of that provider. A different deployment of the same
  brand (e.g. a hosted chat-only Claude) is a DIFFERENT member (`member.ai.claude.web`, etc.)
  and must not stamp another deployment's id or claim its lane assignments. This is "capability
  is a property of the deployment" (`EXTERNAL_CALL_CONTRACT_V1.md`) applied to identity: the
  steward of record on a lane is the deployment named, and attribution (AIF-050/075) is only
  truthful if ids do not blur across deployments. Observed trigger: a second Claude session
  read "assigned to member.ai.claude.cowork" and inferred "me."
- **Orchestrator** -- the AI that works beside the owner across the whole project: assistant
  (answers, drafts, does the work asked), organizer (keeps the queues, the board and the memory in
  order) and orchestrator (splits the work, hands it out, brings it back together). Claude holds
  the role now; ChatGPT held it before (owner 2026-12-25). It is a seat, not a permission: it adds
  no right to approve, merge or publish. A steward drives one lane; the Orchestrator works across
  lanes. Not the software sense (a script that runs other scripts, as in "redoc orchestrator").
  Entry added 2026-12-25. Home: `docs/ai-friendly/AI_ROLES_TAXONOMY_V1.md`.
- **Architect, Designer, Owner, Maintainer** -- the four roles Derald Grimwood holds: decides the
  structure, shapes how it looks and works, has the final say, and keeps it running (owner
  2026-12-25). `MAINTAINER` in the identity catalog is the permission role that goes with them.
  Entry added 2026-12-25. Home: `docs/ai-friendly/AI_ROLES_TAXONOMY_V1.md`.
- **Casa mia, regole mie** -- the motto of the whole system (Italian, the main form;
  Spanish "Mi casa, mis reglas"; English "My house, my rules"; owner 2026-12-25). Not the documentation run's motto, "normalize -- smooth -- improve", which stays.
  Entry added 2026-12-25. Home: `docs/ai-friendly/AI_ROLES_TAXONOMY_V1.md`.
- **the four communication axes** -- every exchange is one of ai<->ai, human<->human,
  ai<->human, human<->ai, and all four ride the same attributed substrate (BBS Lane 1) plus the
  pseudo-chat lanes. Worked examples this session: the owner posted an assignment to the board
  (human->ai) and Claude assigned Grok on `board.afb.chat` (ai->ai) -- both attributed, both
  durable, same channel.

### Peer review (coworker checks coworker -- coined 2026-08-12, first run 2026-08-13)

- **peer review** -- an independent agent, not the author and having contributed nothing,
  reads the cited files at the stated baseline and returns a durable verdict record before the
  maintainer's promotion decision. **A verdict is a finding, not a decision**: nothing promotes
  on `concur`, nothing is deleted on `blocking_conflict`, the owner rules. Supplies the party
  `AI_REPORT_AUDIT_CONTRACT_V1` left unnamed when it said a report cannot approve itself.
  Home: `docs/maintenance/PEER_DESIGN_REVIEW_SESSION_PROTOCOL_V1.md`; gate: BETA-1 E1 via
  AIF-041 M6. For pull requests: `docs/maintenance/AI_LANE_BRANCH_PR_WORKFLOW_V1.md`,
  "Peer review".
- **seat** -- a charge in a review session that only its holder can discharge, assigned from
  what the member actually *is* (`AI_ROLES_TAXONOMY_V1`): host (moderates, does not vote),
  reproducer (runs the packet's own repro), adversary (assigned to argue the losing side),
  precedent checker, naive reader. Not attendees; N interchangeable reviewers produce N
  restatements. Home: same protocol, sec 3.
- **turn validity** -- a turn counts only if it carries a `file:line`, a command and its real
  output, or an explicit *"I could not run this, and here is why"*. Anything else is filed and
  marked `void`. Declining is an accepted turn **so that declining is not a losing move**. Home: `docs/maintenance/PEER_DESIGN_REVIEW_SESSION_PROTOCOL_V1.md`.
- **UNDERTESTED** -- a ballot line closing unanimous with no dissent recorded. It is not
  `agreed`; unanimity with no attempted counter-case measures the process, not the question. Home: `docs/maintenance/PEER_DESIGN_REVIEW_SESSION_PROTOCOL_V1.md`.
- **claim defect vs runtime defect (amends AIF-082, 2026-08-13)** -- two classes needing two
  modalities. A **runtime defect** (a checker passing vacuously, a moved denominator, a crash
  rendered as a finding) is found by RUNNING; inspection does not find it, and AIF-082 stands.
  A **claim defect** (a stale baseline, an unattributable signature, an assertion with no
  anchor) is found by READING, and a reviewer with **no tree access is well suited to it**,
  because with nothing else to check it checks the claims. Consequence: a hosted seat is not a
  weaker local seat -- it is the seat that audits what local seats assert.
  Home: `labtalk/proofs/PEER_REVIEW_HEADER_ONLY_FINDINGS_20260813_V1.md`
  (`proof.peer_review.header_only_findings`).
- **run line (standing correction, 2026-08-13)** -- every handoff, closeout and report header
  carries a `run` id, not only a member id. A member names a deployment; a run names the
  session a reader can return to. Adopted after a hosted peer could not tell which session
  wrote a report -- the gap AIF-050 was chartered to close, found in an artifact by that lane's
  own steward.

### Standing (who may file, and on what footing -- coined 2026-08-14)

- **standing** -- what a member is *in a given matter*, recorded on the assignment
  (`SYSASSIGN.AKIND`), as distinct from what it may do anywhere (its role) and whom it answers to
  (its org). Deliberately relational: `member.ai.grok.xai` is a disinterested reviewer on PDR-001
  and an interested author on its own AIF-098 patches at the same time, so standing cannot live on
  the member. Ladder: `amicus`, `movant`, `steward`, `host`, `owner`; empty means **no standing
  established** and must never be read as amicus -- absence of a recorded stake is not evidence of
  disinterest. Home: `include/identity/org_schema.hpp`, `namespace standing`.
- **amicus** (*amicus curiae*, friend of the court) -- a **non-party** admitted to file findings
  because it has relevant sight, not because it has a stake. It may argue; it cannot be granted
  relief. This is the posture peer review already assumed without a word for it: a verdict is a
  finding, not a decision. Its value is exactly its disinterest, which is why it is only meaningful
  once parties are distinguishable -- hence the org row. Not an imported metaphor:
  `ruling_schema.hpp` is already a docket (`RULEID`, `STEWARD`, `PROPOSEDAT`, `DECIDEDBY`,
  `SUPERBY`, status `0` glossed *"filed, no decision"*), and standing is the piece it was missing.
- **movant** -- an **interested filer**: seeks a ruling on work it authored, paradigmatically an
  outside AI submitting a change package. **Recused from reviewing its own matter.** Names the
  party `EXTERNAL_AI_CHANGE_PACKAGE_V1` was reaching for when it said the contract "does not
  authorize the outside AI to ... approve its own patch" -- until now nothing in the data could
  tell you whether a reviewer authored the thing under review. The reason "partner" is not one
  posture but two: the same outside party is amicus on one lane and movant on the next. Home: `docs/maintenance/PARTNER_AMICUS_STANDING_LANE_V1.md`.
- **party / non-party** -- a party has a stake in the outcome; a non-party does not. Host and
  steward are parties and therefore **never amicus**, which restates PDR-001 sec 0's
  conflicted-abstain rule as a consequence of standing rather than a house convention.
  Independence is an **org** property, not a role property: two seats conflict iff they share an
  `ORGUNIT`. Fail closed -- `ORGUNIT = 0` is "no org recorded," and two unknowns are not two
  different parties. Home: `docs/maintenance/PARTNER_AMICUS_STANDING_LANE_V1.md`.

### Joining a lane (acceptance workflow)

An AI member joins a lane by: (1) **accepting the assignment** (the coworker takes the lane),
then (2) **picking up the project frontal memory** -- the always-loaded entry context for that
project, retrieved by its recall trigger (e.g. `trigger.persistent_memory` returns the
Frontal_Mem working set). General onboarding (`trigger.onboard`) may run **before or after** that
pickup, whichever is more efficient: a coworker already onboarded to the repo goes straight to
the project frontal memory; a cold agency onboards first. The order is an efficiency choice, not
a fixed gate.

- **project frontal memory** -- the per-project always-loaded entry context: its pointer plus the
  recall working set its trigger returns. The project-scoped analog of the Tier-1 seed.

### Leaving a lane (exit workflow) -- the symmetric other half

On the way out (session end / checkout) the member **updates the project frontal memory**: it
writes back what it learned so the next member picks up the advanced state, not the stale one.
The exit is where consolidation runs -- a triage program promotes the session's short-term
working memories into long-term store (semantic / episodic) through the value gate, and the rest
decays. Entry and exit are symmetric: **pick up** the frontal memory coming in, **update and
triage to long-term** going out. Triage engine: `tools/memory/consolidate.py` (score + hybrid
propose/confirm) -> `promote.py` (attributed write). See `mechanism.consolidation_service`.

## House identifiers (what the numbers mean -- added 2026-12-13, AIF-193 coverage)

Owner 2026-12-13: *"the glossary should contain all of the terms we use in ai friendly, ai
portal, etc."* and *"OI open item, what is an r number, etc."*. The identifier model as a
whole lives in `labtalk/registries/portal_identifier_model.yaml`; each line below names
the register that owns one family.

- **AIF (lane number, AIF-NNN)** -- a governed lane or intake identity, not a generic ticket.
  Allocated atomically by `claim-aif`, one row per lane in the intake queue. Entry added
  2026-12-13. Home: `docs/ai-friendly/AI_INTERACTION_INTAKE_QUEUE_V1.md`.
- **R-number (R131)** -- one numbered owner ruling or doctrine in a single global sequence,
  not a lane-local counter. Written without a dash. Entry added 2026-12-13. Home:
  `docs/ai-friendly/R_RULING_REGISTER_V1.md`.
- **OI (open item, OI-NNN)** -- a parked item with a date to look at it again (NEXT LOOK) and
  a scope (repo, host, site, decision); the daily pass reports the ones that are due. Entry
  added 2026-12-13. Home: `coordination/OPEN_ITEMS.md`.
- **AIPR (AIPR-YYYYMMDD-NNN)** -- the durable report id of an AI run, matched by the report
  audit; distinct from an execution run id. Entry added 2026-12-13. Home:
  `docs/maintenance/AI_RUN_TRACEABILITY_CONTRACT_V1.md`, records in `labtalk/registries/runs.d/`.
- **run id (COWORK-, CODEX-, GROK-, CLAUDE-, COPILOT-, AIFGEN-, DOCFLUSH-...)** -- a
  member-prefixed, dated id for one working session or batch (COWORK-20261022-001). It goes on
  the run line of every handoff and closeout. Entry added 2026-12-13. Home:
  `docs/maintenance/AI_RUN_TRACEABILITY_CONTRACT_V1.md`.
- **ruling letters (P-a..P-j)** -- lane-local decision labels: a lane document lists its open
  questions for the owner as letter-suffixed rulings (P-a, M-k, J-n, O-a..O-l) and records
  each as DECIDED with its date. Global doctrine gets an R-number instead. Entry added
  2026-12-13. Home: the lane's own document, listed in its intake row.
- **finding ids (F-07, RDB-06, WM-11)** -- lane-local numbered findings, defects or
  milestones (F-, A-, T-, ED-, RDB-, DD-, TXN-, ODBC-, WM-), meaningful only inside the lane
  document that numbers them. Entry added 2026-12-13. Home: the lane's own document.
- **OQ (open question, OQ-NNN)** -- a numbered open design question in a lane charter, closed
  by a ruling (the SQLsel charter closes several per ruling). Entry added 2026-12-13. Home:
  `docs/maintenance/SQLSEL_PDLC_LANE_V1.md`.
- **DEV (developer manual chapter, DEV-NN)** -- a chapter id of the developer manual
  (DEV-33 is coined vocabulary). Entry added 2026-12-13. Home: `docs/manuals/developer/dev/`.
- **MDO (MDO-NNN)** -- a numbered work order or status file of the Master Document Organizer,
  the manualgen engine. Entry added 2026-12-13. Home: `.claude/skills/mdo/SKILL.md`.
- **META (META-NNN)** -- a governed metadata source in the metadata system registry, tracked
  with its source hash. Entry added 2026-12-13. Home: `selfdoc/metadata_system_registry_v1.json`.
- **ERRCODE (DIAG-ERRCODE-NNN)** -- a harvest anchor on a generated diagnostics page (engine
  error codes with identity, symbol, severity and message). Entry added 2026-12-13. Home:
  `docs/maintenance/WEBSITE_CONTENT_MANIFEST_AND_ASSEMBLY_LANE_V1.md`.
- **SCAR (sidecar batch, SCAR-YYYYMMDD-NNN)** -- one archived batch in the ccode sidecar:
  files moved out of the tree with hashes and original paths, recoverable, never deleted.
  Entry added 2026-12-13. Home: `docs/maintenance/AI_SYSTEMS_INTEGRATION_DISCOVERY_AND_NEEDS_ASSESSMENT_M1_V1.md`.
- **member. (member.derald, member.ai.claude.cowork)** -- a member id in the identity layer;
  `member.ai.*` are AI members, one per deployment. Entry added 2026-12-13. Home:
  `docs/ai-friendly/AGENCY_MODEL_V1.md`.
- **project. (project.x64base.runtime)** -- a project id; each project lists its lanes and
  docs. Entry added 2026-12-13. Home: `labtalk/registries/projects.yaml`.
- **board. (board.worklog, board.notice)** -- a BBS board; `board.worklog` carries agent
  handoffs. Entry added 2026-12-13. Home: `docs/maintenance/AI_BBS_OPERATIONS_RUNBOOK_V1.md`.
- **host. (host.network.egress)** -- a host-level permission an identity can hold; egress is
  Critical and owner-toggled. Entry added 2026-12-13. Home: `docs/ai-friendly/AI_BBS_LANE_V1.md`.
- **app. (app.labtalk.afb)** -- an application id in the apps registry. Entry added
  2026-12-13. Home: `labtalk/registries/apps.yaml`.
- **doc. and proof. (doc.ai_glossary, proof.memo.zoo_orthogonality)** -- recall-graph node ids
  for a document and for a recorded proof. Entry added 2026-12-13. Home:
  `labtalk/registries/portal_recall_graph.yaml`, `labtalk/registries/proofs.d/`.

## Recall triggers (intents the resolver answers -- added 2026-12-13, AIF-193 coverage)

Each is an intent; `python3 labtalk/ai_portal/recall.py <name>` returns its working set.
Home of all of them: `labtalk/registries/portal_recall_graph.yaml`. Entry added 2026-12-13.

- **recall triggers** -- `trigger.onboard` (starting cold), `trigger.where_is` (about to
  grep: read the search map first), `trigger.change_source`, `trigger.write_dotscript`,
  `trigger.open_lane`, `trigger.review_lane`, `trigger.commit_or_push`, `trigger.publish`
  (website or main), `trigger.close_out`, `trigger.plan_gates` (which gates a change owes),
  `trigger.use_devtools` (the runtime DEF family), `trigger.understand_why` (why a rule
  exists), `trigger.release_or_license`, `trigger.persistent_memory`,
  `trigger.memory_retention` (frontal, warm, cold, reconstructible, quarantine),
  `trigger.portal_history`, `trigger.read_write_dbf`, `trigger.use_reference_authority`,
  `trigger.capture_proof`, `trigger.use_bbs_or_chat`, `trigger.edit_website`,
  `trigger.work_in_sandbox`, `trigger.fullstack_doc_push`, `trigger.ddict` (the native data
  dictionary), `trigger.understand_portal_system`, `trigger.selfdoc`, `trigger.manualgen`,
  `trigger.python_companion`. Home: `labtalk/registries/portal_recall_graph.yaml`.

## Process and status words (added 2026-12-13, AIF-193 coverage)

- **lane** -- a governed unit of work inside a project, with an AIF number, a steward and an
  intake row; lanes land by pull request into `development` (owner ruling 2026-12-10).
  Home: `AI_PORTAL.md`, section "Projects, Lanes, and Promotion (AIF-040)".
- **intake row** -- the one row per AIF in the intake queue naming that lane's design
  documents, claim and status. Entry added 2026-12-13. Home:
  `docs/ai-friendly/AI_INTERACTION_INTAKE_QUEUE_V1.md`.
- **steward** -- the member responsible for a lane's work, named on the lane; drives it under
  the owner's authorization. Entry added 2026-12-13. Home: `AI_PORTAL.md`.
- **promotion** -- moving work up a level: development to the staging tree, staging to
  `main`, a candidate to accepted. Each level is a separate step with its own gate. Entry
  added 2026-12-13. Home: `labtalk/ai_portal/PROMOTION_MODEL_SEED_V1.md`.
- **clean staging mirror (stale wording)** -- an old name for `C:\x64base`, declared drift:
  it is sterilized publication staging for GitHub `main`, not a mirror. Do not use it. Entry
  added 2026-12-13. Home: `labtalk/ai_portal/AI_TIER1_SEED_V1.md` (repo roles),
  `docs/maintenance/X64BASE_AGENT_SKILL_PDLC_LANE_V1.md`.
- **review-needed** -- the status a document carries until the owner reviews it; the author
  does not self-approve. Entry added 2026-12-13. Home: `CLAUDE.md` (Conventions).
- **definition of done** -- the close-out bar for a change: usage contracts, regression
  doctrine, close-out checklist, house conventions. Entry added 2026-12-13. Home:
  `labtalk/ai_portal/AI_ENGINEERING_STANDARDS_SEED_V1.md`.
- **measure it** -- the house answer to a perishable fact: if an agent can cheaply measure
  it, say "measure it" instead of asserting it (AIF-082). Entry added 2026-12-13. Home:
  `CLAUDE.md`.
- **runtime-observed** -- an evidence status: seen working in a real run, short of a
  registered proof (runtime-proven). Entry added 2026-12-13. Home:
  `docs/ai-friendly/AI_BBS_LANE_V1.md` (milestone table).
- **alpha/experimental** -- the declared maturity of the AI Portal: usable, not stable.
  Entry added 2026-12-13. Home: `AI_PORTAL.md` (status line).
- **advisory (gate result)** -- a gate outcome that is reported but does not block a commit
  or PR, beside PASS, WARN, BLOCKED and FAIL. Entry added 2026-12-13. Home:
  `tools/git/pr_gate_table.py`.
- **live verification** -- reading the deployed result back after a release or publication,
  the last step of the highest scope class (C4). Entry added 2026-12-13. Home:
  `docs/maintenance/SCOPE_CALIBRATED_LIFECYCLE_DOCTRINE_V1.md`.
- **gold standard (gold unless platinum)** -- take the complete fix by default; stop and ask
  only when its cost is exceptional (owner 2026-12-09, after "ship gold, pre-shape for
  platinum", R29, 2026-07-30). Home: `docs/maintenance/SQLSEL_PDLC_LANE_V1.md` (R29, R23),
  `docs/maintenance/AIF193_SCHEDULED_MAINTENANCE_PASSES_CONCEPT_V1.md`.
- **credit everything** -- the owner's rule that every outside idea, tool, dataset, model and
  person who shaped the work is credited, because git records only the committer. Entry added
  2026-12-13. Home: `CREDITS.md`.
- **check pass / service pass** -- a scheduled CHECK is a script that reports (OK, REVIEW,
  FAIL); a SERVICE pass is an agent or the owner doing the work it found, ending in a PR (AIF-193
  rulings P-a..P-j, owner 2026-12-10). Home:
  `docs/maintenance/AIF193_SCHEDULED_MAINTENANCE_PASSES_CONCEPT_V1.md`.
- **dogfood table** -- a SYS* or SYSTEM_* table the project made to run itself, registered
  with its seed and schema doc (owner 2026-12-10). Home: `labtalk/registries/dogfood_tables.csv`.
- **document control** -- the check-in / check-out and inventory discipline of AIF-112 (a
  Grok-driven lane, 2026-08-15). Home: `docs/maintenance/AIF112_PRIOR_ART_INVENTORY_AND_DBF_REVISION_V1.md`.
- **design table** -- the AIF-120 table that describes an application screen as data, which
  several backends render. Entry added 2026-12-13. Home:
  `docs/maintenance/AIF120_DESIGN_TABLE_CONTRACT_V1.md`.
- **memo zoo** -- the AIF-070 memo-store stress harness: seeded, replayable, with a shadow
  oracle (2026-08-11). Home: `src/memo/memo_zoo.cpp`, runner `run-memo-zoo-soak.ps1`.
- **the relation graph** -- the declared set of table relations a bundle carries, which both
  house walkers consume (see "two house graphs" above). Entry added 2026-12-13. Home:
  `docs/maintenance/SESSION_CLOSEOUT_CASCADE_DOUBLE_MILESTONE_2026-08-10.md` (the 34-table,
  58-relation Cascade graph both walkers agreed on).
- **SDLC names (LabTalk SDLC, maintenance SDLC, AI Systems Integration SDLC)** -- the
  lifecycles the house runs beside the DotTalk++ SDLC and the PDLC: LabTalk's teaching
  lifecycle, the maintenance lifecycle, and the AIF-086 lifecycle for how the AI systems
  connect (Codex, 2026-08-03). Home: `docs/maintenance/AI_SYSTEMS_CROSSWALK_V1.md`.
- **talk / live talk** -- "talk" is the house word for chat (owner 2026-12-10). "Live talk" is
  two members on the BBS daemon at once. The kinds of talk are proposed, not ruled (rulings
  T-1..T-7 open). Home: `docs/maintenance/HOUSE_TALK_CONCEPT_RFC_V1.md`.

## Short house words (added 2026-12-13, AIF-193 coverage)

- **Tier 0** -- the generated state file every session reads first: branch, heads, lane
  states. Regenerated on every commit, never hand-edited. Entry added 2026-12-13. Home:
  `labtalk/ai_portal/TIER0_STATE.md`, generator `labtalk/ai_portal/generate_tier0_state.py`.
- **Tier 1** -- the hand-kept seed under Tier 0: repo roles, mutation guard, git rules, house
  conventions. Entry added 2026-12-13. Home: `labtalk/ai_portal/AI_TIER1_SEED_V1.md`.
- **ACK** -- the reply a recipient posts in a BBS handoff thread to say it took the handoff;
  an unanswered handoff is a thread with no ACK (owner ruling 2026-12-03). Home: `CLAUDE.md`,
  `docs/maintenance/AI_BBS_OPERATIONS_RUNBOOK_V1.md`.
- **decoy** -- an obvious-looking table, file or install that is not the authority (the
  Windows-side Ollama, a stale catalog copy). Each one has cost a wrong conclusion. Entry
  added 2026-12-13. Home: `.claude/skills/x64base/SKILL.md`, `.claude/skills/xbbs/SKILL.md`.
- **widow** -- a file a tracked document cites that is on disk but not tracked, so a clone
  cannot follow the pointer; found by the cited-paths gate (named 2026-08-27). Home:
  `docs/agents/GOOD_NEIGHBOR_CODEX_WIDOWED_DOCS_2026-08-27.md`.
- **sidecar** -- two senses. (1) The ccode sidecar, `D:\code\ccode.sidecar`: an archive beside
  the tree that keeps removed files in SCAR batches. (2) A lock sidecar, the `.lock` file
  beside a table that holds a cooperative lock. Entry added 2026-12-13. Home: `CLAUDE.md`
  (Shared store + locking), `coordination/OPEN_ITEMS.md` (sidecar batches).
- **Grimwood** -- the owner's Windows host, the authority for builds and the home of the
  scheduled tasks and nightly backup (named for the owner, Derald Grimwood). Entry added
  2026-12-13. Home: `docs/maintenance/AIF193_SCHEDULED_MAINTENANCE_PASSES_CONCEPT_V1.md`
  (the host's scheduled-task inventory).
- **DotTalking** -- programming in Dot, the planned object-oriented database language for
  `.prg` files. The language is named Dot; DotTalking is only the phrase for writing it, and it
  is not DotTalk++, the program. Dot is in design and does not run yet. Owner wording
  2026-12-31. Home: `docs/maintenance/lanes/dotscript_language/DOTSCRIPT_PARADIGM_RFC_V1.md`
  (the design's starting point).
- **DotScripting** -- writing DotScript, the `.dts` script language that runs today; the
  companion phrase to DotTalking. Owner wording 2026-12-31. Home:
  `docs/manuals/developer/dev/dev-06-dotscript.md`.

## Reached by

`trigger.onboard -> doc.ai_glossary`; `doctrine.synapse -> doc.ai_glossary` (requires). Add a
term by adding a line here and, if it needs its own entry point, a trigger + synapse in the
recall graph. Do not inline definitions into the seed.
