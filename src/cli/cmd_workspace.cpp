// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_workspace.cpp
//
// WORKSPACE (legacy DBF areas)
//
// Commands:
//   WORKSPACE                                   : List open areas.
//   WORKSPACE OPEN [<dir>]                      : Open all .dbf in <dir> (non-recursive).
//   WORKSPACE OPEN <dir> recursive              : (STUB) Accepts 'recursive'; falls back to non-recursive.
//   WORKSPACE OPEN <file.dbf>                   : Open a single .dbf into the CURRENT area.
//   WORKSPACE ADD <file.dbf>                    : Add one .dbf into the first free area without closing others.
//
//   WORKSPACE OPEN <target> CNX [FALLBACK] [recursive] [TABLE]
//   WORKSPACE OPEN <target> INX [FALLBACK] [recursive] [TABLE]
//   WORKSPACE OPEN <target> CDX [FALLBACK] [recursive] [TABLE]
//   WORKSPACE ADD <target> AUTO|CNX|INX|IDX|CDX|NOINDEX [FALLBACK] [TABLE]
//
//   NOTE:
//   - If CNX/INX/CDX is NOT specified, WORKSPACE OPEN uses the table flavor:
//     true x64/v128 -> CDX(LMDB), classic VFP/v32 -> CNX. Use NOINDEX to suppress this.
//     (DBF sidecars like memo are handled by the DBF open path, not by WORKSPACE.)
//   - TABLE flag will TABLE-ON each opened workarea (open DBF areas only).
//
//   WORKSPACE CLOSE                             : Close all.
//   WORKSPACE CLOSE <n> [m ...]                 : Close by area index(es).
//   WORKSPACE CLOSE <name|file|stem|alias>[,...]: Close by name(s)/alias(es); case-insensitive.
//   WORKSPACE SAVE <file>                       : Save layout (+relations if available), including index type + active tag.
//   WORKSPACE LOAD <file>                       : Close all, load layout (+relations), resolve relative/cross-OS paths, and restore tags.
//   WORKSPACE TUPLES [LIMIT n] [OFFSET n] [AREA n] : Print ordered tuple rows from an open area.
//
// Notes:
// - filename() is treated as "open" truth; we set it on open so LIST/CLOSE work uniformly.
// - Alias is optional; we only read/write/set it if DbArea exposes the API.
// - OPEN resolves indexes like LOAD: sibling first, then INDEXES slot.
// - CNX resolves .cnx first, then .cdx for compatibility.
// - Relations integration is optional and zero-cost when headers absent.
//
// IMPORTANT SYNTAX RULE:
// - The directory/target is always the first argument after OPEN.
//   Examples:
//     WORKSPACE OPEN dbf TABLE
//     WORKSPACE OPEN dbf CNX TABLE
//     WORKSPACE OPEN table TABLE
//     WORKSPACE OPEN DBF CNX TABLE
//
// PATH RULE:
// - Relative OPEN targets are resolved against the configured path slots,
//   primarily the DBF slot established by INIT / SETPATH.
// - Common shorthand such as `WORKSPACE OPEN dbf` and `WORKSPACE OPEN students`
//   are treated as DBF-slot-relative requests.
//
// @dottalk.usage v1
// owner: DOT|WORKSPACE
// command: WORKSPACE
// category: workspace
// status: supported
// noargs: report
// effect: session
// mutates: session
// usage-access: WORKSPACE USAGE
// summary:
//   Report and manage live work-area/session layout, and the path environment
//   each workspace carries (R131).
//
// usage:
//   WORKSPACE
//   WORKSPACE USAGE
//   WORKSPACE ALL
//   WORKSPACE REGISTRY
//   WORKSPACE NEW <name> [UNDER <parent-name-or-handle>]
//   WORKSPACE SWITCH <name-or-handle>   -- ALSO MOVES THE PATH SLOTS; see notes
//   WORKSPACE DESTROY <name-or-handle>  -- resolves in the SESSION; see notes
//   WORKSPACE DELETE <name>             -- resolves in the CATALOG; heavier
//   WORKSPACE PURGE <name>              -- retained ALIAS of DELETE; see notes
//   WORKSPACE OPEN DBF
//   WORKSPACE OPEN <dir>
//   WORKSPACE OPEN <dir> AS <name>
//   WORKSPACE OPEN <file.dbf>
//   WORKSPACE ADD <file.dbf>
//   WORKSPACE ADD <target> CNX [FALLBACK] [TABLE]
//   WORKSPACE ADD <target> INX|IDX [FALLBACK] [TABLE]
//   WORKSPACE ADD <target> CDX [FALLBACK] [TABLE]
//   WORKSPACE OPEN <target> CNX [FALLBACK] [recursive] [TABLE]
//   WORKSPACE OPEN <target> INX|IDX [FALLBACK] [recursive] [TABLE]
//   WORKSPACE OPEN <target> CDX [FALLBACK] [recursive] [TABLE]
//   WORKSPACE CLOSE
//   WORKSPACE CLOSE ALL
//   WORKSPACE CLOSE <n> [m ...]
//   WORKSPACE CLOSE <name|file|stem|alias>[,...]
//   WORKSPACE SAVE <file> [V2]         -- the CANONICAL SCHEMA (DTSCHEMA 4, KIND DEFINITION)
//   WORKSPACE SAVE <file> V3           -- the SESSION (DTSCHEMA 4, KIND SESSION)
//   WORKSPACE SAVE <name> MEMO [V2|V3]
//
//   V2 IS THE DEFAULT AND IS ALSO SPELLABLE. Saying it changes nothing about
//   what is written; it changes whether a reader can tell a DECISION from a
//   default. V2 and MINIDB together are REFUSED rather than upgraded.
//   WORKSPACE SAVE <name> MEMO MINIDB
//
//   INDEX EDITS TRAVEL WITH A MINIDB (DQ-0251, 2026-12-22). SAVE ... MEMO MINIDB
//   and WRITEBACK ... WITH INDEXES first save index edits still in memory, so the
//   carried order holds every row the table holds.
//   FIELD RULES TRAVEL WITH A MINIDB (AIF-184 P3, 2026-12-08). SAVE ... MEMO
//   MINIDB carries schemas/SYSRULE.dbf and schemas/SYSRULEBIND.dbf, derived at
//   save: the in-scope tables' live bindings and every rule they name,
//   flattened from wherever in the folder chain it is defined (ORIGIN names
//   the folder), no history. LOAD ... MEMO RAM carries the same pair, and a
//   RAM table's rule chain is sealed at the mount root (it no longer climbs
//   onto the data root's schemas). RULE BIND may write the RAM catalog.
//
//   V2 IS THE CANONICAL WORKSPACE SCHEMA; V3 IS THE SESSION (AIF-124,
//   owner 2026-08-24). They are two different artifacts and the file says
//   which it is at the top. Since DTSCHEMA 4 (owner 2026-12-13) line one is
//   "DTSCHEMA 4" and line two is KIND DEFINITION or KIND SESSION; before it,
//   the version number carried the kind (and the header was misspelled):
//     DTSHEMA 2 -- AREA, RELATION, VIEW, KEY. The DEFINITION. Relative paths, no
//                  cursor, portable, and the one to commit.
//     DTSHEMA 3 -- adds FLAVOR / DBFROOT / IDXROOT / LMDBROOT (where it
//                  resolved from) and CURSOR / CURRENT (where it stood).
//                  Machine-specific BY NATURE: a session happened on a
//                  machine, so where it resolved from is part of it.
//   V3 IS ACCEPTED FOR A PLAIN FILE TOO, not only the MEMO form -- the
//   parser strips the trailing keyword either way. The help said otherwise
//   by omission until 2026-08-24.
//   A posture is NOT byte-stable and is not meant to be (owner ruling,
//   2026-08-24): WSID carries a per-save stamp because a posture records an
//   INSTANCE. Byte-identity belongs to MINIDB, which carries table bytes.
//   EVERY SAVE NOW RECORDS PAYLOAD_SHA, the SHA-256 of the payload as written
//   (owner, 2026-10-13). Read it with WORKSPACE CATALOG. It is the identity of
//   those bytes, so two MINIDB rows with one SHA hold one container -- and two
//   POSTURE rows will usually differ even for an unchanged desk, because the
//   per-save WSID stamp above is part of the bytes. That is the ruling above
//   showing through, not a defect: a posture records an instance, a container
//   records content. Rows saved before 2026-10-13 are blank and are NOT
//   backfilled -- blank means the identity was never recorded.
//   WORKSPACE LOAD <file>
//   WORKSPACE LOAD <name> MEMO
//   WORKSPACE LOAD <name> MEMO RAM
//   WORKSPACE LOAD <file|name [MEMO]> PARTIAL
//   WORKSPACE WRITEBACK <name> [TO <root>] [WITH INDEXES] [CONFIRM]
//   WORKSPACE CATALOG
//   WORKSPACE TUPLES [LIMIT <n>] [OFFSET <n>] [AREA <n>]
//   WORKSPACE TUPLE|VIEW|ROWS ...      -- retained ALIASES of TUPLES
//   WORKSPACE HELP | WORKSPACE ?       -- retained ALIASES of USAGE
//
// notes:
//   WORKSPACE with no arguments is a report: it lists current open work areas.
//   WORKSPACE ALL lists all area slots, including closed slots.
//   WORKSPACE OPEN DBF scans the configured DBF path slot and opens tables into work areas.
//   WORKSPACE OPEN <dir> scans a specific directory and opens DBFs into work areas.
//   WORKSPACE OPEN <file.dbf> opens a single table into the current work area.
//   WORKSPACE ADD <file.dbf> opens one table into the first free work area without closing existing areas.
//   WORKSPACE OPEN IS ADDITIVE (R128, owner 2026-08-26; built d7ca31d6b). It was
//   replacement-style until then, and this line said so until 2026-09-02. It does
//   NOT close, reset, or discard area membership. Compose replacement explicitly:
//   WORKSPACE CLOSE ALL, then WORKSPACE OPEN <dir>.
//   WORKSPACE ADD is additive and preserves existing open areas.
//   WHY THIS CORRECTION IS A REWRITE AND NOT AN APPENDED NOTE. The stale claim
//   survived FOUR later edits to this block -- 2026-08-28, -29 and TWO on -30,
//   including `018cf0b92` ("the contract did not know about R131") and
//   `a83d8f9e2` ("the contract said relations were unscoped"), both of which
//   exist SOLELY to repair drift in this header. Each asked "does the contract
//   know about MY ruling?"; none asked "does the contract contradict itself?".
//   R128's drift was the OLDEST in the block and therefore the least likely to
//   be swept, because the ruling that would prompt it was furthest in the past.
//   A dated note appended below does not retract the sentence above it: a reader
//   stops at the first statement, not the newest. So correct in place.
//   MULTIPLE WORKSPACES (AIF-078 stage 3, added to this block 2026-08-24).
//   NEW / SWITCH / REGISTRY / CLOSE ALL had all been shipping and NONE of them
//   appeared here, so WORKSPACE USAGE showed a single-workspace command while
//   the engine ran a tree of them. Same contract drift this header exists to
//   prevent, and the second time it has happened to this file -- see the
//   MEMO/MINIDB note above, dated 2026-08-12.
//   A workspace is a NAMED GROUP OF WORK AREAS. You always start in one; it is
//   called DEFAULT and you did not create it. An area joins whichever workspace
//   is CURRENT when the area is OPENED, so the model is SWITCH-then-open, never
//   open-then-assign.
//   WORKSPACE NEW <name> creates and enters one. Names must be unique: a name is the
//   handle a person uses, and two of them is an ambiguity, not a convenience.
//   UNDER <parent> nests the new workspace under an existing one. Both the
//   parent token and SWITCH's target accept a NAME or a numeric HANDLE.
//   NEW IS DURABLE, NOT RUNTIME-ONLY (D10.1, owner 2026-08-23). It either
//   adopts the durable identity its name already means in the catalog or writes
//   a birth row to mint one, so a workspace can be referred to from outside
//   this process without being SAVED first. WORKSPACES.dbf remains the
//   persistence authority. Ordering is deliberate: the durable identity is
//   allocated BEFORE the runtime handle exists, so a catalog refusal leaves
//   nothing half-born.
//   WORKSPACE SWITCH <name-or-handle> changes which workspace is current, and
//   therefore which one the NEXT opened area joins.
//   Owner flow ruling 2026-09-18: SWITCH selects the destination's lowest open
//   engine area. Empty NEW/SWITCH selects an unused area with no table open;
//   if every area is occupied, entry is refused before changing state.
//   SWITCH ALSO RESTORES THE WORKSPACE'S PATH ENVIRONMENT (R131, implemented
//   2026-08-29). This sentence is new because the two above were the WHOLE
//   truth until then and are now only half of it. A workspace OWNS its DBF,
//   INDEXES and LMDB slots; SWITCH writes that workspace's stamped roots into
//   the global slots on the way in, so a table opened after the switch
//   resolves under the workspace you switched TO. Before R131 the slots were
//   GLOBAL and SWITCH moved membership without moving them, which is the
//   founding defect: with two systems open, a table in one resolved its
//   container under the other -- measured as MCC's STUDENTS answering
//   `openCdx: LMDB env missing: ...SYSTEMS\CASCADE_ERP\LMDB\STUDENTS.cdx.d`
//   because Cascade had been opened last.
//   THE THREE SLOTS MOVE AS A SET and there is deliberately no per-slot
//   setter on the membership table, because a HALF-STAMPED workspace resolves
//   tables under one system and indexes under another, which IS the founding
//   defect rather than a lesser version of it.
//   SWITCH ANNOUNCES EVERY SLOT IT MOVES, deliberately and at some cost in
//   noise: this is the one part of R131 that can change what an EXISTING
//   script does, and a run where a spec breaks because its slots moved under
//   it should say so in its own transcript rather than leave a reader
//   inferring it from a failed open three screens later.
//   DEFAULT IS STAMPED LAZILY, ON THE WAY OUT, because it is built inside
//   xbase before any command runs and so has no stamp to inherit at startup.
//   The ORDER is load-bearing: `ensure_stamped(CURRENT)` runs BEFORE
//   `set_current_handle(h)`. Stamping the TARGET instead would capture
//   whatever the workspace being LEFT had set, and DEFAULT would inherit a
//   foreign environment the first time anyone switched back.
//   WHAT IS NOT RULED: whether the LIVE stamp and the DURABLE columns are one
//   thing or two. R131 sec 11.8. `WORKSPACES.dbf` carries DBF_ROOT and
//   IDX_ROOT and has NO LMDB COLUMN -- LMDB is derived (owner, 2026-08-29) and
//   rides the live stamp only -- and both catalog write sites still record the
//   SESSION slot rather than the workspace's stamp. Gated by spec WSENV, which
//   asserts the LIVE stamp and reads no catalog.
//   WORKSPACE REGISTRY reports RUNTIME membership -- which areas belong to
//   which workspace right now, plus current handle, recursion state, parent and
//   depth. It is NOT the catalog: WORKSPACES.dbf answers what has been SAVED,
//   REGISTRY answers what is open.
//   BARE CLOSE IS SCOPED to the current workspace and costs one walk of ITS
//   members rather than a sweep of every area slot. With one workspace open
//   this is byte-identical to the old behaviour; with two it is the difference
//   between closing your workspace and closing someone else's. CLOSE ALL keeps
//   the old everywhere meaning and is the only form that also reconciles
//   unregistered areas. This note previously said bare CLOSE "closes all open
//   work areas", which stopped being true at stage 3.
//   SET RECURSION ON|OFF (a SET verb, not a WORKSPACE one -- see cmd_set.cpp)
//   decides whether a CLOSE DESCENDS into nested workspaces. It does not gate
//   whether nesting may EXIST: OFF still permits multiple workspaces, they are
//   simply parallel rather than swept together, and a skipped child is always
//   reported rather than silently left open.
//   ONE FILE CAN BE OPEN IN SEVERAL WORKSPACES, and this is the case that
//   separates a per-workspace registry from a global one. A bare USE is REFUSED
//   for a file that already has a work area; USE <table> AGAIN is the explicit
//   way to ask for a second handle. Closing one workspace must not release the
//   other's handle -- gated by WSM_T2 in
//   dottalkpp/data/scripts/workspace_multi_regression.dts.
//   A WORKSPACE NAME CANNOT BE RECLAIMED within a session. CLOSE ALL releases
//   every area everywhere, and afterwards the registry STILL lists every
//   workspace at members 0; NO VERB REMOVES A WORKSPACE FROM THE RUNTIME
//   REGISTRY. This sentence read "there is no DROP, DELETE or REMOVE verb"
//   until 2026-08-30 and had been false since 2026-08-24, when WORKSPACE
//   DELETE landed: the claim was always about the RUNTIME registry, and it was
//   written before a durable verb existed to collide with its wording. DELETE
//   and DESTROY both act on the CATALOG; neither takes a name back out of this
//   session's registry. A script
//   that declares workspaces is therefore idempotent per PROCESS, not per
//   session -- run it once, or restart rather than trusting a second pass.
//   RELATIONS ARE WORKSPACE-SCOPED. A scoped close clears the relations of the
//   workspaces it ACTUALLY CLOSED and nothing else; CLOSE ALL still clears
//   everywhere, deliberately and through a function that says so. The store is
//   partitioned by workspace handle (set_relations.hpp: clear_all_relations_for
//   takes one workspace, clear_all_relations_everywhere takes all), and the key
//   never leaves its workspace -- which is also why same-named parents in two
//   workspaces cannot collide.
//   THIS PARAGRAPH SAID THE OPPOSITE UNTIL 2026-08-30, and had been false since
//   2026-08-23. It read: "Relations are still cleared GLOBALLY on a scoped
//   close: the relation graph is not workspace-scoped yet, so closing one
//   workspace clears relations belonging to areas still open elsewhere. The
//   engine reports that, naming the count. AIF-078 stage 3 limitation, not a
//   defect in the caller." AIF-078 I1.2 landed that prerequisite, and the
//   implementation comment at the close path in THIS FILE has said so since --
//   "THE OVER-REACH THIS USED TO STATE IS GONE". So the contract and the code
//   contradicted each other, in the same file, for a week, and the contract is
//   what a reader consults first. Kept on the record rather than deleted,
//   because a reader who remembers the old behaviour needs to know when it
//   stopped being true.
//   NO EDGE CROSSES WORKSPACES TODAY, MEASURED 2026-08-30 -- AND THAT IS AN
//   ARTIFACT, NOT A RULE. The paragraph that stood here first warned a crossed
//   edge could dangle; the paragraph that REPLACED it over-corrected and said
//   an edge "cannot" cross and the scoping argument was therefore SOUND.
//   Corrected again 2026-08-30 on the owner's reading: "I don't think we are
//   saying relations can't exist outside of workspace, even nested, I think we
//   mean we haven't developed it yet, or decided whether to leave that gate
//   open." NOTHING DECIDED THIS. add_relation() (set_relations.cpp:608)
//   resolves both endpoints with find_open_area_in_workspace_ci(...,
//   current_handle()), so an endpoint open in ANOTHER workspace is not
//   REFUSED -- it is INVISIBLE, and the diagnostic then reports invisibility
//   as absence. There is no gate here. There is a scoped lookup, and a message
//   that misnames its own result.
//   SO THE SCOPING ARGUMENT ABOVE IS CONDITIONAL, NOT PROVEN. It holds for
//   exactly as long as that resolver stays scoped, which makes it a DEPENDENCY
//   of the resolver-split lane rather than a fact that lane can ignore. Read
//   this before widening find_open_area_by_name_ci: the close path's reasoning
//   is downstream of a lookup nobody chose as a policy.
//   CROSSING IS INTENDED AND UNDEVELOPED, AND WHETHER THE GATE STAYS OPEN IS
//   ITSELF UNDECIDED (owner 2026-08-30: "set relation can cross workspace, we
//   just have told x64base it has the tools", and "whether to leave that gate
//   open for if I ever get help"). Undeveloped is not the same as forbidden,
//   and writing a limitation as prose is how the second becomes readable as
//   the first. The tools are named future work, not live capability:
//   set_relations.cpp:498 charters "the wider split of
//   find_open_area_by_name_ci into scoped / given-handle / EXPLICIT-CROSS
//   across its 36 call sites. That is its own lane." That lane is AIF-149.
//   TWO SILENCES SIT ON THE WAY THERE, and they are the useful part:
//     - add_relation answers RelDiagAddFailedNotOpen -- "not open" -- for a
//       child that IS open, in another workspace. The same words for "does not
//       exist" and "exists elsewhere". AIF-118's shape; AIF-147 recorded the
//       sibling, a correct refusal delivered as an internal error.
//     - refresh_from_parent_name does `if (!child) continue;`, so an edge that
//       did span would be skipped by traversal without a word.
//   RETIREMENT AND REMOVAL ARE TWO DIFFERENT VERBS AND THE DIFFERENCE IS THE
//   WHOLE DESIGN (added to this block 2026-08-28 -- see the drift note below).
//   WORKSPACE DESTROY <name> RETIRES a durable identity: it supersedes the
//   name's live catalog row so the name has NO live row, and a later
//   WORKSPACE NEW of that name mints a FRESH WS_ID instead of ADOPTING the old
//   one. The rows all stay: a destroyed workspace leaves a RECORD, not a hole.
//   The runtime handle is NOT reused either -- a stale handle held by an area
//   must resolve to "gone" and never to somebody else. DESTROY refuses three
//   things rather than cascading: DEFAULT (invariant I1 needs it to outlive
//   every other workspace), a workspace still HOLDING AREAS, and a workspace
//   with NESTED CHILDREN. Destroy the child first. Children are counted in this
//   session AND in the catalog, so a child another session declared also stops
//   it; DELETE asks the catalog the same question. Because it never cascades,
//   it can never be the thing that silently orphaned an open area.
//   THERE IS A FOURTH WAY DESTROY DOES NOT RUN AND IT IS NOT A REFUSAL, IT IS
//   NAME RESOLUTION (measured 2026-08-30). The three above are refusals about
//   LIVE STATE. This one is scope: DESTROY resolves a name against RUNTIME
//   MEMBERSHIP, so a CATALOG-ONLY HEAD -- a name holding a live durable row
//   with no handle in this session -- is invisible to it. The verb USED TO
//   answer `WORKSPACE DESTROY: no such workspace: <name>`, which is true about
//   the session and reads as false about the catalog, and a reader who checked
//   the catalog first will not believe it. Measured on a residue head left by
//   an interactive run: WORKSPACES.dbf carried WS_ID 269 name `dbf`
//   SUPERSEDED 0, and DESTROY said no such workspace. Measured AGAIN 2026-09-06
//   on WS_ID 280 name MWXORD, minted by an interactive paste.
//   SINCE 2026-09-06 THE REFUSAL PROBES THE CATALOG AND SAYS SO: no live row
//   still gives the bare `no such workspace` line the specs rely on for a clean
//   start, and a live row names the WS_ID and prints adopt-then-DESTROY. See
//   catalog_live_head_id().
//   THE REMEDY IS ADOPT-THEN-DESTROY, and it is two lines:
//       WORKSPACE NEW <name>       -- reports ADOPTED, same WS_ID
//       WORKSPACE DESTROY <name>   -- supersedes it; NO NEW ROW IS WRITTEN
//   NEW gives the catalog-only head a runtime handle, which is exactly what
//   DESTROY needs to resolve it. Measured on the same head: NEW reported
//   `ADOPTED the durable identity this name already holds`, WS_ID 269 kept;
//   DESTROY retired it; SUPERSEDED went 0 -> 1 and the record count stayed at
//   271. The alternative is WORKSPACE DELETE <name>, which reaches a
//   catalog-only head WITHOUT adoption -- but it is the heavier instrument and
//   the paragraph below says why to prefer adopt-then-DESTROY for residue.
//   WHY THIS IS IN THE CONTRACT AND NOT ONLY IN THE PROSE: adopt-then-DESTROY
//   was already documented below, under the R131 naming paragraph, and was
//   still missed by a reader who took DESTROY off the usage list and ran it.
//   A synopsis that lists two verbs without their SCOPE sends that reader to
//   the wrong one. THE FAILURE MESSAGE NOW CORRECTS THE MISTAKE -- it did not,
//   through three sightings of this shape, which is what finally moved the fix
//   out of the comment and into the code.
//
//   CHOOSING A RETIREMENT VERB -- the whole decision, in one place, because the
//   facts needed to make it were spread over four paragraphs and a usage list:
//
//     the name has a LIVE HANDLE in this session
//         -> WORKSPACE DESTROY <name>
//            Subject to the three refusals above: not DEFAULT, not while it
//            HOLDS AREAS, not while it has NESTED CHILDREN.
//
//     the name is a CATALOG-ONLY HEAD and is ordinary residue, and you want
//     the history to stay readable
//         -> WORKSPACE NEW <name>  then  WORKSPACE DESTROY <name>
//            NEW reports ADOPTED and keeps the WS_ID. DESTROY supersedes.
//            No new row is written and no delete flag is set. PREFERRED.
//
//     the name is a CATALOG-ONLY HEAD and you want its rows invisible under
//     SET DELETED ON as well as superseded
//         -> WORKSPACE DELETE <name>
//            Needs no adoption -- it resolves in the catalog. Heavier: sets
//            the delete flag AS WELL as SUPERSEDED. The rows STAY ON DISK.
//
//     the name is DECLARED IN THIS SESSION
//         -> WORKSPACE DESTROY <name>. DELETE REFUSES this case deliberately,
//            because deleting a declared workspace's rows would leave it
//            running with no durable identity.
//
//     you want the row GONE FROM THE FILE
//         -> NOT AVAILABLE, and the absence is deliberate. There is no
//            WORKSPACE PACK: allocation is max(WS_ID)+1 over the surviving
//            rows, so deleted rows MUST keep being counted or the next
//            WORKSPACE NEW would inherit a deleted workspace's durable
//            identity. The high-water mark is preserved and DELETE says so.
//
//   WHAT NONE OF THEM DO: take a name back out of the RUNTIME registry. See
//   the name-reclamation paragraph above.
//   WORKSPACE DELETE <name> FLAGS the name's rows deleted AND superseded, and
//   THEY STAY ON DISK PERMANENTLY. THERE IS DELIBERATELY NO WORKSPACE PACK:
//   allocation is max(WS_ID)+1 derived from the surviving rows, so the deleted
//   rows MUST keep being counted or the next WORKSPACE NEW would inherit a
//   deleted workspace's durable identity. The high-water mark is preserved and
//   the verb says so when it runs. What stops an adoption is SUPERSEDED, not
//   the delete flag. DELETE refuses a workspace DECLARED IN THIS SESSION:
//   retire it with DESTROY first, because deleting a declared workspace's rows
//   would leave it running with no durable identity.
//   PURGE IS A RETAINED ALIAS AND ITS NAME IS WRONG. The verb was called PURGE
//   until the owner read its output: "how could you ever locate a purged row,
//   it is gone forever, delete is a flag and that means the row still exists
//   just ignored." In xBase the pair is exact -- DELETE flags and the row is
//   ignored, PACK removes it -- so "purge" belongs on the PACK side and this
//   verb is on the flag side. The alias still dispatches so existing scripts
//   and habits keep working; prefer DELETE in anything new. Gated by PG_T5 in
//   workspace_purge_regression.dts, which asserts the alias still reaches the
//   verb rather than assuming it.
//   OPEN <dir> AS <name> IS THE ONLY NAMING FORM (R131, 2026-08-29; supersedes
//   the leaf-naming half of R128). A BARE `OPEN <dir>` opens into the CURRENT
//   workspace and names nothing. `AS <name>` makes or re-enters the workspace
//   called <name>; two DIFFERENT directories asking for one name is still
//   refused, and the refusal points at this clause.
//   AS IS ALSO THE MINTING FORM: like NEW, it births a catalog row, which is
//   why a spec using it accumulates durable rows even with no NEW and no SAVE.
//   A bare OPEN mints nothing -- which is the trade R131 took knowingly, and
//   the reason DEFAULT still reports WS_ID (none yet).
//   TUPLE, VIEW and ROWS are retained ALIASES of TUPLES; HELP and ? are
//   retained aliases of USAGE. Listed because a reflection surface that
//   enumerates this block would otherwise report four verbs the dispatcher
//   accepts as unknown.
//   THIS IS THE THIRD CONTRACT DRIFT ON THIS FILE, and the two before it are
//   recorded above in their own words -- MEMO/MINIDB/RAM/WRITEBACK
//   (2026-08-12, "shipping and unlisted") and NEW/SWITCH/REGISTRY/CLOSE ALL
//   (2026-08-24, "WORKSPACE USAGE showed a single-workspace command while the
//   engine ran a tree of them"). MEASURED 2026-08-28 by parsing the dispatcher
//   rather than reading this header: 21 subcommands are dispatched, SIX of
//   them appeared nowhere here -- DESTROY, DELETE, PURGE, TUPLE, VIEW, ROWS --
//   plus the OPEN ... AS clause. DESTROY has been shipping since 2026-08-23
//   and DELETE since 2026-08-24, so both were absent from the contract for
//   FOUR DAYS while WORKSPACE USAGE reported a verb set that could not retire
//   or remove anything. The pattern is not that this header is neglected; it
//   is that a header is a SECOND DECLARATION of what the dispatcher already
//   says, and a second declaration drifts unless something compares them. The
//   comparison is one grep -- `sub_command == "..."` -- and it is worth
//   running whenever this file gains a branch.
//   RESIDUE IS INVISIBLE UNLESS YOU LOOK, AND THERE IS A SCRIPT FOR LOOKING.
//   Every WORKSPACE NEW and every OPEN ... AS writes a durable row, so a HAND
//   session at this prompt mints into the PRODUCTION catalog with no
//   instrument around it -- REGRESSION brackets a spec into a scratch root,
//   but nothing brackets a person. What that leaves behind is not the rows
//   (they are history by design) but LIVE HEADS: a name still holding a live
//   row, which the next WORKSPACE NEW of that name will ADOPT rather than
//   mint fresh. NEW says ADOPTED when it happens; the point is to not be
//   surprised by it.
//     do l1census    -- read-only. Counts rows, superseded, and LIVE HEADS,
//                       and lists them by name. Reads through the WORKSPACES
//                       slot, so it censuses whatever catalog is in force.
//     do l1verify    -- the scratch-root arm.
//     do l1cleanup   -- retires names, and it WRITES. Read it before running.
//   Retire what you declared before you leave: WORKSPACE DESTROY <name>,
//   children first.
//   AND IF YOU ALREADY LEFT, DESTROY CANNOT REACH IT. DESTROY resolves its
//   target through the RUNTIME registry (resolve_workspace_token), so a live
//   head left by a PREVIOUS PROCESS answers "no such workspace" -- the name is
//   live in the catalog and absent from this session, and DESTROY only knows
//   the second. Measured 2026-08-28 by walking into it: WSP and WSC were
//   minted in one session and DESTROY refused them in the next.
//   RE-ADOPT IT FIRST. `WORKSPACE NEW <name>` on a name that still holds a
//   live row ADOPTS that identity rather than minting a new one -- it says
//   ADOPTED when it does -- and the workspace is then declared here and
//   DESTROY can retire it:
//       WORKSPACE NEW <name>       (reports ADOPTED, same WS_ID)
//       WORKSPACE DESTROY <name>   (supersedes it; no new row is written)
//   WORKSPACE DELETE <name> also reaches a catalog-only head, and needs no
//   adoption, because it refuses only names DECLARED IN THIS SESSION. It is
//   the heavier instrument: it sets the delete flag AS WELL as SUPERSEDED, so
//   the rows go invisible under SET DELETED ON. Prefer adopt-then-DESTROY when
//   the row is ordinary residue and you want the history to stay readable.
//   THIS ASYMMETRY IS WHY DELETE REFUSES ON "DECLARED HERE" RATHER THAN ON
//   "LIVE". The design first proposed refusing any name with a live catalog
//   row and sending the caller to DESTROY -- which would have fenced off
//   exactly the catalog-only heads the verb exists to reach, since DESTROY
//   cannot see them either. Recorded in workspace_purge_regression.dts's
//   PG_T4. Seven live heads are INTENTIONAL and should stay --
//   mcc_x64, mcc_v3, sess_cursor, mcc_db, mcc_minidb_memo (real saved
//   workspaces) and x64, x32 (directory identities, where adoption IS the
//   feature). Anything else live is probably yours.
//   Worked usage: dottalkpp/data/scripts/workspace_multi_demo.dts (narrated
//   tour, asserts nothing) and workspace_multi_regression.dts (the gate).
//   WORKSPACE owns live areas, aliases, index/tag bindings, and relation/session layout.
//   Default index policy is flavor-aware: true x64/v128 uses CDX(LMDB), classic VFP/v32 uses CNX.
//   DDL owns schema/definition work; WORKSPACE owns live session/work-area state.
//   MEMO/MINIDB/RAM/WRITEBACK added to this block 2026-08-12. They had been
//   shipping and unlisted, so HELP and the reflection surfaces described a verb
//   that predated its own memo-resident lane -- the contract drift this comment
//   header exists to prevent.
//   SAVE <name> MEMO stores a POSTURE (tables stay on disk); SAVE <name> MEMO
//   MINIDB stores a CONTAINER whose payload IS the database (table bytes ride
//   along). MINIDB implies V3: the embedded posture must be self-locating to
//   survive being re-pointed at RAM. Trailing keywords parse in any order.
//   Reads are residence-aware, so a RAM-resident working set can be saved whole.
//   LOAD <name> MEMO RAM hydrates a MINIDB container into the mounted VDISK
//   with zero disk reads. Plain LOAD ... MEMO REFUSES a MINIDB payload by
//   design: its tables have no disk home, and standing up empty areas over
//   missing files is the silent-success failure this codebase hunts.
//   CATALOG reports the memo catalog read-only: name, FMT, size, areas,
//   timestamp, author, and which rows are superseded. FMT is the PAYLOAD
//   (DTSHEMA 2/3 carry a posture, MINIDB 1 carries the table bytes). Every
//   catalogued row is the MEMO carrier by construction, so carrier is stated
//   once rather than columned; the FILE carrier is the .dtschema files in the
//   same directory, which this table does not track and the footer counts.
//   Added 2026-08-12 in place of a proposed "DTSHEMA 2.5" version, which would
//   have put a placement fact in the format namespace and claimed a byte
//   difference that does not exist. The CARRIER column shipped in that first
//   release and was removed 2026-08-13 after it printed "-" for every row.
//   LOAD REFUSES A SHORTFALL (owner-directed 2026-08-12): the declared dbf
//   members are resolved and probed BEFORE anything is closed, so a load that
//   cannot be completed leaves the CURRENT session standing rather than
//   destroying it and then reporting the wreckage. Until this landed, LOAD
//   closed every area, failed every open, and still said "restored 0 area(s)"
//   -- the same manifest WRITEBACK refuses a shortfall on. Indexes are NOT
//   checked (derived and rebuildable; the choice travels in the posture).
//   PARTIAL opts back into the old permissive behaviour explicitly.
//   WRITEBACK requires <name>. The dispatcher comment spells it "[<name>]",
//   which reads as optional; it is not. The TO parse looks for a " to " with a
//   token before it, so a leading "TO <root>" is swallowed as the NAME and
//   fails looking for a catalog row of that name (measured 2026-08-12).
//   WRITEBACK is the return leg (RAM/memo -> real disk). Enumeration comes from
//   the POSTURE's AREA lines, never the session's attach order; a shortfall
//   ABORTS having written nothing, empty directories included. CONFIRM is
//   required to replace existing files and replaced files are kept as
//   <name>.__wbak. WITH INDEXES copies index container BYTES only -- LMDB is
//   not carried (owner rule: lmdb only for disks), so the destination needs
//   BUILDLMDB before SET ORDER TO TAG will work.
//   TO <root> resolves like every other path token (paths::resolve_in_slot):
//   absolute stays absolute, separators mean DATA-root-relative, a bare name
//   sits in the DBF slot. Corrected 2026-08-12; it previously followed the
//   process CWD while SET PATH followed DATA.
//   Operator manual: docs/maintenance/RAM_MINIDB_MEMO_WORKSPACE_OPERATIONS_V1.md
//   Mechanism and design: docs/maintenance/MEMO_RESIDENT_MINIDB_V1.md
//
// risk:
//   Added 2026-08-12. WORKSPACE had NO risk block while ERASE, VDISK,
//   REGRESSION, SMARTLIST and ZAP all carried one -- and WORKSPACE had
//   meanwhile grown the most destructive surface of the group. The absence was
//   not a judgement that the verb is safe; it predated WRITEBACK entirely.
//   reads_table_records: yes
//   mutates_session: CLOSE discards live areas. OPEN, ADD and LOAD are ADDITIVE
//     and discard nothing (R128 owner 2026-08-26 for OPEN, built d7ca31d6b;
//     R130 owner 2026-08-27 for LOAD, built 7a3b23828).
//   closes_all_open_areas: NONE. CLOSE ALL is the only form that closes
//     everything; bare CLOSE closes the current workspace only.
//     CORRECTED 2026-09-02. This field named BOTH of the verbs that had stopped
//     closing anything -- LOAD and OPEN -- one day apart, and went on naming
//     them for a week. A risk block that overstates destruction is not
//     harmlessly conservative: it is the field a reader consults to decide
//     whether a command is safe to run, so a false "this closes everything"
//     teaches an operator to compose a defensive CLOSE ALL that now really does
//     destroy the areas the additive verb was meant to preserve.
//   writes_filesystem: WRITEBACK only
//   overwrites_existing_files: WRITEBACK ... CONFIRM, which is required to
//     replace and keeps every replaced file as <name>.__wbak
//   destroys_prior_backup: yes -- .__wbak is ONE generation deep and kept
//     indefinitely; a second confirmed writeback discards the first backup
//     silently. Measured 2026-08-12.
//   writes_catalog_rows: SAVE ... MEMO (append-history; reruns supersede)
//   refuses_rather_than_partial: LOAD (shortfall, before closing anything) and
//     WRITEBACK (manifest shortfall, before writing anything)
//   mutates_table_data: no
//   no_transaction_or_rollback: yes -- a completed WRITEBACK is not undone by
//     anything except the .__wbak copies it left
//
// related:
//   DBAREA
//   DBAREAS
//   DDL
//   REL
//   STATUS
//   VDISK
//
#include "dottalk/scratch_sidecar.hpp"
#include <algorithm>
#include "xbase/workspace_membership.hpp"
#include "xbase/durable.hpp"
#include <cctype>
#include <climits>
#include <cstdlib>
#include <filesystem>
#include <chrono>
#include <fstream>
#include <atomic>
#include "xbase/ramfs.hpp"
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <type_traits>
#include <unordered_set>
#include <map>
#include <set>
#include <cstdint>
#include <vector>

#include "xbase.hpp"
#include "cli/inx_null.hpp"
#include "common/disk_case.hpp"     // old_datetime_inx
#include "cli/append_fence.hpp"
#include "xbase_64.hpp"
#include "memo/memo_auto.hpp"   // cli_memo::memo_auto_on_use / memo_auto_on_close
#include "dottalk/minidb.hpp"       // AIF-120: the MINIDB 1 container scanner
#include "dottalk/minidb_hydrate.hpp" // AIF-120: materialise + re-point, shared with the GUI
#include "cli/vdisk_config.hpp"     // AIF-120: hydration admission budget
#include "cli/rule_catalog.hpp"       // AIF-184 P3: field rules ride with the tables
#include "cli/rule_catalog_write.hpp"
// AIF-070 M2 (memo carrier) dependencies:
#include "xbase/dbf_create.hpp"          // create the WORKSPACES catalog (X64, memo field)
#include "xbase/field_name_policy.hpp"   // descriptor-name planning (two name planes)
#include "xbase/fields.hpp"              // fields::findFieldCI (public; DbArea's member is private)
#include "xbase_locks.hpp"               // cooperative FLOCK for catalog appends
#include "identity/identity_admin.hpp"   // AIF-075: current_member attribution
#include <ctime>
#if DOTTALK_HAS_XINDEX
#include "xindex/index_manager.hpp"
#include "xindex/cdx_native_backend.hpp"   // DQ-0155: images carry index keys
#include "xindex/attach.hpp"
#include "xindex/index_engine.hpp"
#endif
#include "cli/dirty_prompt.hpp"
#include "cli/order_state.hpp"
#include "cli/path_resolver.hpp"
#include "cli/table_index_locate.hpp"
#include "cli/workspace_definition.hpp"
#include "cli/workspace_views.hpp"       // DQ-0263
#include "dottalk/dtschema.hpp"          // posture header: DTSCHEMA 4 + legacy DTSHEMA 1-3
#include "cli/cmd_setpath.hpp"
#include "relations_boot.hpp"
#include "tuple_builder.hpp"
#include "cli/unique_registry.hpp"
// R131 retired this file's only caller of name_for_directory(). The include is
// kept because workspace_naming.hpp is the shared home of the naming rule and
// this file still documents it; nothing here calls it today.
#include "xbase/workspace_naming.hpp"
#include "workarea_util.hpp"
#include "cli/workspace_image_event.hpp"
#include "security/token_crypto.hpp"   // sha256_hex -- payload identity

#define HAVE_PATHS 1

#if __has_include("set_relations.hpp")
  #include "set_relations.hpp"
#include "xbase/relation_wire.hpp"
#include "xbase/workspace_membership.hpp"
  #define HAVE_RELATIONS 1
#else
  #define HAVE_RELATIONS 0
#endif

#if __has_include("cli/table_state.hpp")
  #include "cli/table_state.hpp"
  #define HAVE_TABLE 1
#else
  #define HAVE_TABLE 0
#endif

#if __has_include("cli/order_iterator.hpp")
  #include "cli/order_iterator.hpp"
  #define HAVE_ORDER_ITERATOR 1
#else
  #define HAVE_ORDER_ITERATOR 0
#endif

namespace fs = std::filesystem;
using std::string;

namespace cli {
static WorkspaceImageObserver workspace_image_observer;
WorkspaceImageObserver set_workspace_image_observer(WorkspaceImageObserver observer) {
    auto previous = std::move(workspace_image_observer);
    workspace_image_observer = std::move(observer);
    return previous;
}
}

static std::string& last_loaded_workspace_file() {
    static std::string path;
    return path;
}

// CNX (compound) extensions

// --------- Utilities --------------------------------------------------------

static inline string trim_copy(string s) {
    auto is_space = [](unsigned char ch){ return std::isspace(ch) != 0; };
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), [&](unsigned char c){ return !is_space(c); }));
    s.erase(std::find_if(s.rbegin(), s.rend(), [&](unsigned char c){ return !is_space(c); }).base(), s.end());
    return s;
}

static inline string to_lower(string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c){ return std::tolower(c); });
    return s;
}

static inline string to_upper(string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c){ return std::toupper(c); });
    return s;
}

static inline bool ci_equal(const string& a, const string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) return false;
    }
    return true;
}

static inline std::string s8(const fs::path& p) {
#if defined(_WIN32)
    auto u = p.u8string();
    return std::string(u.begin(), u.end());
#else
    return p.string();
#endif
}

static inline bool ieq_ext(const fs::path& p, const char* extDotLower) {
    std::string e = p.extension().string();
    const size_t nRef = std::char_traits<char>::length(extDotLower);
    if (e.size() != nRef) return false;
    for (size_t i = 0; i < nRef; ++i) {
        unsigned char A = static_cast<unsigned char>(e[i]);
        unsigned char B = static_cast<unsigned char>(extDotLower[i]);
        if (std::tolower(A) != std::tolower(B)) return false;
    }
    return true;
}


static inline bool try_parse_int(const string& s, int& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    long v = std::strtol(s.c_str(), &end, 10);
    if (end == s.c_str() || *end != '\0') return false;
    if (v < INT_MIN || v > INT_MAX) return false;
    out = static_cast<int>(v);
    return true;
}

static std::vector<string> split_tokens(const string& s) {
    std::vector<string> out;
    string cur;
    for (char c : s) {
        if (c == ',' || std::isspace(static_cast<unsigned char>(c))) {
            if (!cur.empty()) {
                out.push_back(cur);
                cur.clear();
            }
        } else {
            cur.push_back(c);
        }
    }
    if (!cur.empty()) out.push_back(cur);
    for (auto& t : out) t = trim_copy(t);
    out.erase(std::remove_if(out.begin(), out.end(), [](const string& t){ return t.empty(); }), out.end());
    return out;
}

static inline bool parse_fallback_ci(const std::string& token) {
    return ci_equal(token, "fallback") || ci_equal(token, "--fallback");
}

static inline bool parse_recursive_ci(const std::string& token) {
    return ci_equal(token, "recursive") || ci_equal(token, "--recursive") || ci_equal(token, "-r");
}

static inline bool parse_table_ci(const std::string& token) {
    return ci_equal(token, "table") || ci_equal(token, "--table");
}

// Cross-OS path recognition / translation for LOAD.
static bool looks_like_windows_abs(const fs::path& p) {
    const std::string s = s8(p);
    return s.size() >= 3 &&
           std::isalpha(static_cast<unsigned char>(s[0])) &&
           s[1] == ':' &&
           (s[2] == '\\' || s[2] == '/');
}

static bool looks_like_posix_abs(const fs::path& p) {
    const std::string s = s8(p);
    return !s.empty() && s[0] == '/';
}

static fs::path translate_cross_os_absolute(const fs::path& p) {
    const std::string s = s8(p);

#if defined(_WIN32)
    // /mnt/x/... -> X:\...
    if (s.size() >= 7 &&
        s[0] == '/' && s[1] == 'm' && s[2] == 'n' && s[3] == 't' && s[4] == '/' &&
        std::isalpha(static_cast<unsigned char>(s[5])) &&
        s[6] == '/') {
        char drive = static_cast<char>(std::toupper(static_cast<unsigned char>(s[5])));
        std::string tail = s.substr(7);
        std::replace(tail.begin(), tail.end(), '/', '\\');
        return fs::path(std::string(1, drive) + ":\\" + tail);
    }
    return p;
#else
    // X:\... -> /mnt/x/...
    if (looks_like_windows_abs(p)) {
        char drive = static_cast<char>(std::tolower(static_cast<unsigned char>(s[0])));
        std::string tail = s.substr(2);
        while (!tail.empty() && (tail[0] == '\\' || tail[0] == '/')) {
            tail.erase(tail.begin());
        }
        std::replace(tail.begin(), tail.end(), '\\', '/');
        return fs::path("/mnt") / std::string(1, drive) / tail;
    }
    return p;
#endif
}

// Engine access
extern "C" xbase::XBaseEngine* shell_engine();

static xbase::DbArea& get_area_0based(int slot0) {
    auto* eng = shell_engine();
    if (!eng) throw std::runtime_error("WORKSPACE: engine not available");
    if (slot0 < 0 || slot0 >= xbase::MAX_AREA) throw std::out_of_range("WORKSPACE: area out of range");
    return eng->area(slot0);
}

static int get_area_index(xbase::DbArea& areaRef) {
    // AIF-120 I1.1 sweep completed 2026-08-22 (AIF-078 GUI design sec 8, O5).
    // This was a MAX_AREA pointer-identity scan. The engine stamps the same
    // number into DbArea::_engine_slot once at construction, so the scan
    // recovered a value the area already carried. Body only -- the signature
    // and every call site are unchanged, which is how I1.1 did it.
    return cli::slot_of_area(&areaRef);
}

static bool select_engine_area(int slot0) {
    auto* eng = shell_engine();
    if (!eng) return false;
    if (slot0 < 0 || slot0 >= xbase::MAX_AREA) return false;
    try {
        eng->selectArea(slot0);
        return true;
    } catch (...) {
        return false;
    }
}

static int first_open_area_index() {
    auto* eng = shell_engine();
    if (!eng) return -1;
    for (int i = 0; i < xbase::MAX_AREA; ++i) {
        try {
            if (!eng->area(i).filename().empty()) return i;
        } catch (...) {}
    }
    return -1;
}

static int first_closed_area_index() {
    auto* eng = shell_engine();
    if (!eng) return -1;
    for (int i = 0; i < xbase::MAX_AREA; ++i) {
        try {
            if (eng->area(i).filename().empty()) return i;
        } catch (...) {}
    }
    return -1;
}

// Entering a workspace moves both navigation cursors (owner ruling 2026-09-18).
// SELECT remains independent. An empty workspace selects an unused area without
// claiming or opening it; the next directory OPEN can start there normally.
static int workspace_entry_area(std::uint64_t handle) {
    auto* eng = shell_engine();
    if (!eng) return -1;
    int first = xbase::MAX_AREA;
    for (const auto slot : xbase::workspace::members(handle)) {
        if (slot >= 0 && slot < first && eng->area(slot).isOpen()) first = slot;
    }
    if (first < xbase::MAX_AREA) return first;
    for (int slot = 0; slot < xbase::MAX_AREA; ++slot) {
        if (!eng->area(slot).isOpen()) return slot;
    }
    return -1;
}

static bool same_path_best_effort(const fs::path& a, const fs::path& b) {
    auto normalize = [](const fs::path& p) {
        std::error_code ec;
        fs::path out = fs::weakly_canonical(p, ec);
        if (ec) {
            ec.clear();
            out = fs::absolute(p, ec);
        }
        if (ec) out = p;
#if defined(_WIN32)
        auto u = out.u8string();
        return std::string(u.begin(), u.end());
#else
        return out.string();
#endif
    };
    std::string sa = normalize(a);
    std::string sb = normalize(b);
#if defined(_WIN32)
    return ci_equal(sa, sb);
#else
    return sa == sb;
#endif
}

static int find_open_area_for_path(const fs::path& dbf_path) {
    auto* eng = shell_engine();
    if (!eng) return -1;
    for (int i = 0; i < xbase::MAX_AREA; ++i) {
        try {
            const std::string filename = eng->area(i).filename();
            if (!filename.empty() && same_path_best_effort(fs::path(filename), dbf_path)) {
                return i;
            }
        } catch (...) {}
    }
    return -1;
}

static void normalize_selected_area_after_workspace_change(int preferred_area0 = -1) {
    if (preferred_area0 >= 0 && preferred_area0 < xbase::MAX_AREA) {
        try {
            xbase::DbArea& preferred = get_area_0based(preferred_area0);
            if (!preferred.filename().empty()) {
                (void)select_engine_area(preferred_area0);
                return;
            }
        } catch (...) {}
    }

    const int first_open = first_open_area_index();
    if (first_open >= 0) {
        (void)select_engine_area(first_open);
        return;
    }

    (void)select_engine_area(0);
}

// Optional alias support
template <typename T>
using has_setLogicalName_t = decltype(std::declval<T&>().setLogicalName(std::declval<std::string>()));

template <typename T, typename = has_setLogicalName_t<T>>
static inline void setLogicalNameIf(T& a, const std::string& s, int) { a.setLogicalName(s); }

template <typename T>
static inline void setLogicalNameIf(T&, const std::string&, long) {}

template <typename T>
using has_setName_t = decltype(std::declval<T&>().setName(std::declval<std::string>()));

template <typename T, typename = has_setName_t<T>>
static inline void setLegacyNameIf(T& a, const std::string& s, int) { a.setName(s); }

template <typename T>
static inline void setLegacyNameIf(T&, const std::string&, long) {}

template <typename T>
using has_name_t = decltype(std::declval<T&>().name());

template <typename T, typename = has_name_t<T>>
static inline std::string getNameIf(T& a, int) { return a.name(); }

template <typename T>
static inline std::string getNameIf(T&, long) { return {}; }

// Optional order/tag support
template <typename Area>
static inline std::string getOrderNameSafe(Area& a) {
    try { return orderstate::orderName(a); } catch (...) { return {}; }
}

template <typename Area>
static inline std::string getActiveTagSafe(Area& a) {
    if constexpr (requires(Area& aa) { orderstate::activeTag(aa); }) {
        try { return orderstate::activeTag(a); } catch (...) {}
    }
    try {
#if DOTTALK_HAS_XINDEX
        if (auto* im = xindex::manager_if_attached(a)) return im->activeTag();
#endif
    } catch (...) {}
    return {};
}

static inline std::string xindex_engine_session_name() {
#if DOTTALK_HAS_XINDEX
    return xindex::engine::name(xindex::engine::get());
#else
    return "SORTED";
#endif
}

// Ruling B-j (owner 2026-12-13, "only where more than one engine is possible";
// card "CNX areas, always"): the engine a CNX area runs, as recorded by
// `engine=` on its AREA line. Empty when the area has no CNX backend, which is
// exactly when no `engine=` is written.
template <typename Area>
static inline std::string getCnxEngineSafe(Area& a) {
    try {
#if DOTTALK_HAS_XINDEX
        if (auto* im = xindex::manager_if_attached(a)) {
            if (const auto* be = im->backend())
                return be->engineName();   // empty for a one-engine backend
        }
#else
        (void)a;
#endif
    } catch (...) {}
    return {};
}

// Write an area's pending index edits to its container, so a caller can copy
// the container's bytes. True when there is nothing to save, which includes a
// build without the index library (DOTTALK_INDEX_MODE=NONE).
static inline bool save_pending_index_edits(xbase::DbArea& a, std::string& err) {
#if DOTTALK_HAS_XINDEX
    if (auto* im = xindex::manager_if_attached(a)) return im->saveIndex(&err);
#else
    (void)a;
    (void)err;
#endif
    return true;
}

// Pin one area's CNX backend to an engine (WORKSPACE LOAD of `engine=`).
// False when the area has no CNX backend.
template <typename Area>
static inline bool pinCnxEngineSafe(Area& a, bool bptree) {
    try {
#if DOTTALK_HAS_XINDEX
        // attach_workspace_index() has already opened the CNX backend; the
        // pin goes on the area's manager so it survives SET ORDER reopening
        // the backend (see IndexManager::pinCnxEngine).
        const std::string path = orderstate::orderName(a);
        if (path.empty()) return false;
        auto* im = xindex::manager_if_attached(a);
        if (!im || !im->isCnx()) return false;
        im->pinCnxEngine(im->containerPath(), bptree);
        return im->cnxEnginePin() >= 0;
#else
        (void)a; (void)bptree;
#endif
    } catch (...) {}
    return false;
}

template <typename Area>
static inline bool setActiveTagSafe(Area& a, const std::string& tag) {
    if (tag.empty() || ci_equal(tag, "none")) return true;
    if constexpr (requires(Area& aa, const std::string& s) { orderstate::setActiveTag(aa, s); }) {
        try { orderstate::setActiveTag(a, tag); return true; } catch (...) {}
    }
    return false;
}

static inline std::string infer_index_type_from_path(const std::string& path) {
    if (path.empty() || ci_equal(path, "none")) return "NONE";
    fs::path p(path);
    if (ieq_ext(p, ".inx")) return "INX";
    if (ieq_ext(p, ".cnx")) return "CNX";
    if (ieq_ext(p, ".cdx")) return "CDX";
    return "UNKNOWN";
}

// Paths helpers
namespace paths = dottalk::paths;

static inline fs::path dbf_root()       { return paths::get_slot(paths::Slot::DBF); }
static inline fs::path idx_root()       { return paths::get_slot(paths::Slot::INDEXES); }
static inline fs::path data_root()      { return paths::get_slot(paths::Slot::DATA); }
static inline fs::path WORKSPACE_root()   { return paths::get_slot(paths::Slot::WORKSPACES); }

// RAM-aware existence for an index container named by a posture (2026-12-14,
// owner "yes" to the RAM-posture reattach fix). A file on the VDISK lives in
// the in-process ramfs, which std::filesystem cannot see; asking only the OS
// made WORKSPACE LOAD skip a RAM table's CNX without a word, so its order came
// back only at the next SET ORDER and edits in between went unindexed.
static bool index_file_exists(const fs::path& p) {
    const std::string sp = p.string();
    if (xbase::ramfs::is_virtual(sp)) return xbase::ramfs::exists(sp);
    std::error_code ec;
    return fs::exists(p, ec) && !ec;
}

static inline fs::path resolve_relative_to_root(const fs::path& p) {
    if (p.is_absolute()) return p;
    return fs::weakly_canonical(dbf_root() / p);
}

static inline bool area_open(xbase::DbArea& A) {
    return !A.filename().empty();
}

static fs::path resolve_workspace_file_path(const fs::path& file, bool for_save) {
    // File kind chooses the root, never existence in cwd. Explicit relative
    // paths are DATA-relative, as for DBF and scripts. The legacy plural
    // extension is accepted only in this same directory, when omitted.
    fs::path p = paths::resolve_in_slot(WORKSPACE_root(), file.string());
    if (p.has_extension()) return p;
    if (!for_save) {
        for (const char* ext : {".dtschema", ".dtschemas"}) {
            auto candidate = p; candidate.replace_extension(ext);
            std::error_code ec;
            if (fs::is_regular_file(candidate, ec) && !ec) return candidate;
        }
    }
    p.replace_extension(".dtschema");
    return p;
}

// --------- OPEN target resolution ------------------------------------------

static bool file_exists(const fs::path& p) {
    std::error_code ec;
    return fs::exists(p, ec) && !ec && fs::is_regular_file(p, ec) && !ec;
}

static bool dir_exists(const fs::path& p) {
    std::error_code ec;
    return fs::exists(p, ec) && !ec && fs::is_directory(p, ec) && !ec;
}

static fs::path resolve_open_target(const fs::path& raw) {
    if (raw.empty()) return dbf_root();

    // Every candidate below is tried under its ON-DISK spelling, so
    // `dbf/SANDBOX/OJCB` opens dbf/sandbox/ojcb on a case-sensitive file
    // system (disk_case.hpp). Identity on Windows.
    using dottalk::diskcase::on_disk;
    if (raw.is_absolute()) return on_disk(raw);

    const std::string rawStr = s8(raw);
    const std::string rawLow = to_lower(rawStr);
    const fs::path dbfRoot = dbf_root();

    // Slot shorthand must win before testing an existing relative path.
    //
    // WORKSPACE OPEN DBF is a command-level request for the configured DBF
    // slot, not for a literal relative directory named "dbf" under the current
    // process working directory.  This preserves the traditional SETPATH/DO
    // workflow:
    //
    //   DO X64      -> SETPATH DBF ...\DBF\x64
    //   WORKSPACE OPEN DBF
    //
    // and likewise for SANDBOX/X32/etc.  Explicit relative paths still work
    // below for non-slot names such as DBF/X64 or some/custom/path.
    if (rawLow == "dbf")        return dbfRoot;
    if (rawLow == "data")       return data_root();
    if (rawLow == "indexes")    return idx_root();
    if (rawLow == "schemas")    return paths::get_slot(paths::Slot::SCHEMAS);
    if (rawLow == "scripts")    return paths::get_slot(paths::Slot::SCRIPTS);
    if (rawLow == "tests")      return paths::get_slot(paths::Slot::TESTS);
    if (rawLow == "help")       return paths::get_slot(paths::Slot::HELP);
    if (rawLow == "logs")       return paths::get_slot(paths::Slot::LOGS);
    if (rawLow == "tmp")        return paths::get_slot(paths::Slot::TMP);
    if (rawLow == "workspaces") return paths::get_slot(paths::Slot::WORKSPACES);

    // Existing explicit relative path.  This intentionally comes after known
    // slot shorthand so that DBF/INDEXES/etc. keep their configured meaning.
    {
        const fs::path r = on_disk(raw);
        if (dir_exists(r) || file_exists(r)) return r;
    }

    // DBF slot-relative directory/file.
    {
        fs::path cand = on_disk(dbfRoot / raw);
        if (dir_exists(cand) || file_exists(cand)) return cand;
    }

    // If user passed an index filename, map to DBF stem.
    if (ieq_ext(raw, ".inx") || ieq_ext(raw, ".cnx") || ieq_ext(raw, ".cdx")) {
        fs::path stem = raw.stem();
        fs::path cand = on_disk((dbfRoot / stem).concat(".dbf"));
        if (file_exists(cand)) return cand;
    }

    // Bare stem conveniences:
    //   <DBF>/<stem>.dbf
    //   <DBF>/<stem>/<stem>.dbf
    if (!raw.has_extension()) {
        fs::path cand1 = on_disk((dbfRoot / raw).concat(".dbf"));
        if (file_exists(cand1)) return cand1;

        fs::path inner = raw.filename();
        inner.replace_extension(".dbf");
        fs::path cand2 = on_disk(dbfRoot / raw / inner);
        if (file_exists(cand2)) return cand2;

        fs::path candDir = on_disk(dbfRoot / raw);
        if (dir_exists(candDir)) return candDir;
    }

    // Final fallback: DBF-slot-relative.
    return dbfRoot / raw;
}

// --------- Index selection --------------------------------------------------

// IndexMode, the mode rules and the index search live in
// cli/table_index_locate.hpp (metadata refactor R2, DQ-0100), shared with
// DESCRIBE DATABASE.
using cli::tableidx::IndexMode;
using cli::tableidx::find_index_for_open_area;

static inline std::optional<IndexMode> parse_index_mode_ci(const std::string& token) {
    if (ci_equal(token, "auto")) return IndexMode::Auto;
    if (ci_equal(token, "cnx")) return IndexMode::ForceCnx;
    if (ci_equal(token, "inx")) return IndexMode::ForceInx;
    if (ci_equal(token, "idx")) return IndexMode::ForceInx;
    if (ci_equal(token, "cdx")) return IndexMode::ForceCdx;
    return std::nullopt;
}

static inline bool parse_noindex_ci(const std::string& token) {
    return ci_equal(token, "noindex") || ci_equal(token, "noindexes") ||
           ci_equal(token, "none") || ci_equal(token, "physical");
}


static bool attach_workspace_index(xbase::DbArea& A,
                                   const fs::path& indexPath,
                                   std::string& err) {
#if !DOTTALK_HAS_XINDEX
    (void)A;
    (void)indexPath;
    err = "index engine not compiled in this table-only build";
    return false;
#else
    err.clear();

    fs::path ip = indexPath;
    if (!ip.is_absolute()) ip = resolve_relative_to_root(ip);

    if (!index_file_exists(ip)) {
        err = "index file not found: " + s8(ip);
        return false;
    }

    std::string backend_err;
    const std::string path = s8(ip);
    const std::string ext = to_lower(ip.extension().string());

    try { xindex::ensure_manager(A).close(); } catch (...) {}
    try { orderstate::clearOrder(A); } catch (...) {}

    // DQ-0250 step 2: a T index without the time is not attached.
    err = dottalk::inxnull::old_datetime_inx(A, path);
    if (!err.empty()) return false;

    try {
        orderstate::setOrder(A, path);
        orderstate::setAscending(A, true);
        orderstate::setActiveTag(A, "");
    } catch (const std::exception& ex) {
        err = ex.what();
        return false;
    } catch (...) {
        err = "failed to seed order state";
        return false;
    }

    bool opened = false;
    if (ext == ".cdx") {
        opened = xindex::ensure_manager(A).openCdx(path, {}, &backend_err);
    } else if (ext == ".cnx") {
        opened = xindex::ensure_manager(A).openCnx(path, {}, &backend_err);
    } else if (ext == ".inx") {
        opened = xindex::ensure_manager(A).load_json(path);
        if (!opened) backend_err = "load_json failed for INX sidecar";
    } else {
        backend_err = "unsupported index extension: " + ext;
    }

    if (!opened) {
        try { xindex::ensure_manager(A).close(); } catch (...) {}
        try { orderstate::clearOrder(A); } catch (...) {}
        err = backend_err.empty() ? "index backend open failed" : backend_err;
        return false;
    }

    try {
        const std::string active = xindex::ensure_manager(A).activeTag();
        if (!active.empty()) orderstate::setActiveTag(A, active);
    } catch (...) {}

    return true;
#endif
}

// --------- OPEN helpers -----------------------------------------------------

struct OpenResult {
    int area = -1;
    fs::path dbf;
    std::optional<fs::path> indexFile;
    bool opened = false;
    bool indexAttached = false;
    string error;
    string indexError;
};

// Workspace opens DBFs through several helper paths instead of cmd_USE.
// Keep memo sidecar attach/close centralized here so x64 DTX memo fields do
// not fall back to raw memo pointer display after WORKSPACE OPEN/LOAD.
static bool workspace_area_has_memo_fields(xbase::DbArea& A) {
    for (const auto& f : A.fields()) {
        if (f.type == 'M' || f.type == 'm') return true;
    }
    return false;
}

static void workspace_memo_auto_close_before_dbf_close(xbase::DbArea& A) {
    try { cli_memo::memo_auto_on_close(A); } catch (...) {}
}

static void workspace_memo_auto_attach_after_dbf_open(xbase::DbArea& A,
                                                      const fs::path& dbf,
                                                      const char* context) {
    const bool hasMemoFields = workspace_area_has_memo_fields(A);
    if (!hasMemoFields) return;

    const std::string openedPath = A.filename().empty()
        ? fs::absolute(dbf).string()
        : A.filename();

    std::string memo_err;
    if (!cli_memo::memo_auto_on_use(A, openedPath, true, memo_err)) {
        std::cout << (context ? context : "WORKSPACE")
                  << ": memo attach failed for "
                  << s8(dbf.filename())
                  << ": " << memo_err << "\n";
    }
}

#if HAVE_TABLE
static void table_enable_for_area_if_open(int area0) {
    if (area0 < 0 || area0 >= xbase::MAX_AREA) return;
    try {
        auto* eng = shell_engine();
        if (!eng) return;
        if (eng->area(area0).filename().empty()) return;
        dottalk::table::set_enabled(area0, true);
        dottalk::table::set_dirty(area0, false);
        dottalk::table::set_stale(area0, false);
    } catch (...) {}
}

static int table_enable_for_results(const std::vector<OpenResult>& results) {
    int n = 0;
    for (const auto& r : results) {
        if (r.area >= 0 && r.opened) {
            table_enable_for_area_if_open(r.area);
            ++n;
        }
    }
    return n;
}
#endif


// R128. WHICH AREA, IF ANY, ALREADY HOLDS THIS FILE.
//
// Needed by the re-entry rule: a second OPEN of the same directory adds what is
// new and touches nothing else, so it has to be able to ask the question. It is
// the same question a bare USE already answers when it refuses a file that has
// a work area -- asked here over the whole array rather than over one slot.
//
// COMPARISON IS BY CANONICAL PATH, case-insensitively on Windows, because the
// two spellings that reach here are not the same string: the caller holds a
// directory_entry path and the area holds whatever string it was opened with.
// Comparing the raw strings would answer NO for a file that is plainly open,
// and a wrong NO here reopens an area someone is working in.
static int area_holding_dbf(const fs::path& want_in) {
    std::error_code ec;
    fs::path want = fs::weakly_canonical(want_in, ec);
    if (ec) want = want_in;
    const std::string wants = s8(want);

    for (int area0 = 0; area0 < xbase::MAX_AREA; ++area0) {
        try {
            xbase::DbArea& A = get_area_0based(area0);
            if (!area_open(A)) continue;
            std::error_code ec2;
            fs::path have = fs::weakly_canonical(fs::path(A.filename()), ec2);
            if (ec2) have = fs::path(A.filename());
#if defined(_WIN32)
            if (ci_equal(s8(have), wants)) return area0;
#else
            if (s8(have) == wants) return area0;
#endif
        } catch (...) {}
    }
    return -1;
}

static std::vector<OpenResult> workspace_open_directory(const fs::path& dir, IndexMode mode, bool fallback) {
    std::vector<OpenResult> results;

    if (!fs::exists(dir) || !fs::is_directory(dir)) {
        OpenResult r;
        r.error = "Not a directory: " + s8(dir);
        results.push_back(std::move(r));
        return results;
    }

    // The walk is shared with DESCRIBE DATABASE (cli::tableidx::list_dbfs):
    // .dbf files only, engine scratch tables left out, lower-case name order.
    const std::vector<fs::path> dbfs = cli::tableidx::list_dbfs(dir);

    // R128 (owner, 2026-08-26: "open should be additive"). THIS LOOP USED TO
    // ASSUME IT OWNED THE AREA SPACE. It walked area0 = 0,1,2..N-1 and CLOSED
    // whatever sat in each slot, which was safe only because the caller ran
    // workspace_close_all() first. Take that close away to make OPEN additive and
    // this loop stops being additive-neutral and becomes actively destructive:
    // it would stomp the low slots, which is exactly where another workspace's
    // areas live. So the fix is not "remove the close" -- it is "stop assuming"
    // and ASK THE ALLOCATOR, the same workspace-aware allocator USE has used
    // since AIF-078 (IN FREE, owner ruling 2026-08-22). Areas therefore land in
    // the CURRENT workspace's own contiguous run.
    //
    // From a clean session the answers are still 0,1,2... so nothing that
    // depended on the first table landing in area 0 has moved.
    std::vector<fs::path> already_open;
    bool exhausted = false;
    bool broke_contiguity_any = false;

    for (size_t idx = 0; idx < dbfs.size(); ++idx) {
        const fs::path& dbf_path = dbfs[idx];

        // RE-ENTRY (R128, owner: "add only what is new"). A second OPEN of a
        // directory already open must not reopen what is already there --
        // reopening would close and reopen an area the user may be sitting in,
        // which is the destructive act this ruling exists to stop.
        if (area_holding_dbf(dbf_path) >= 0) {
            already_open.push_back(dbf_path);
            continue;
        }

        bool broke = false;
        const int area0 = cli::find_free_area_for_current_workspace(broke);
        if (area0 < 0 || area0 >= xbase::MAX_AREA) { exhausted = true; break; }
        if (broke) broke_contiguity_any = true;

        OpenResult r;
        r.area = area0;
        r.dbf = dbf_path;

        try {
            xbase::DbArea& A = get_area_0based(area0);
            try { orderstate::clearOrder(A); } catch (...) {}
            workspace_memo_auto_close_before_dbf_close(A);
            try { A.close(); } catch (...) {}

            const string dbfStr = s8(r.dbf);
            A.open(dbfStr);
            A.setFilename(dbfStr);
            workspace_memo_auto_attach_after_dbf_open(A, r.dbf, "WORKSPACE OPEN");

            r.opened = true;

            r.indexFile = find_index_for_open_area(A, r.dbf, mode, fallback);
            if (r.indexFile.has_value()) {
                r.indexAttached = attach_workspace_index(A, *r.indexFile, r.indexError);
            }
        } catch (const std::exception& ex) {
            r.error = ex.what();
        } catch (...) {
            r.error = "Unknown error.";
        }

        results.push_back(std::move(r));
    }

    // WHAT IT DID NOT DO, IT SAYS. A bounded operation that stays quiet about
    // its bound is indistinguishable from one that looked and found nothing.
    if (!already_open.empty()) {
        std::cout << "WORKSPACE OPEN: " << already_open.size()
                  << " table(s) already open; left as they were.\n";
    }
    if (broke_contiguity_any) {
        std::cout << "WORKSPACE OPEN: this workspace's run of areas is no longer "
                     "contiguous; the allocator took the lowest free slot instead.\n";
    }
    if (exhausted) {
        std::cout << "WORKSPACE OPEN: no free work area left (" << xbase::MAX_AREA
                  << " slots); the remaining tables in this directory were NOT opened.\n";
    }

    return results;
}

static std::vector<OpenResult> workspace_open_directory_recursive(const fs::path& dir, IndexMode mode, bool fallback) {
    std::cout << "WORKSPACE OPEN: 'recursive' requested -- stubbed; falling back to flat scan.\n";
    return workspace_open_directory(dir, mode, fallback);
}

static OpenResult workspace_open_single_into_current(xbase::DbArea& current, const fs::path& dbfPath, IndexMode mode, bool fallback) {
    OpenResult r;
    r.dbf = dbfPath;
    r.area = get_area_index(current);

    try {
        try { orderstate::clearOrder(current); } catch (...) {}
        workspace_memo_auto_close_before_dbf_close(current);
        try { current.close(); } catch (...) {}

        const string dbfStr = s8(dbfPath);
        current.open(dbfStr);
        current.setFilename(dbfStr);
        workspace_memo_auto_attach_after_dbf_open(current, dbfPath, "WORKSPACE OPEN");

        r.opened = true;

        r.indexFile = find_index_for_open_area(current, dbfPath, mode, fallback);
        if (r.indexFile.has_value()) {
            r.indexAttached = attach_workspace_index(current, *r.indexFile, r.indexError);
        }
    } catch (const std::exception& ex) {
        r.error = ex.what();
    } catch (...) {
        r.error = "Unknown error.";
    }

    return r;
}

static bool open_into_area(int area0,
                           const fs::path& dbf,
                           const std::optional<fs::path>& index,
                           string* err,
                           bool* index_attached = nullptr,
                           string* index_error = nullptr,
                           const char* context = "WORKSPACE LOAD") {
    if (index_attached) *index_attached = false;
    if (index_error) index_error->clear();
    try {
        xbase::DbArea& A = get_area_0based(area0);
        try { orderstate::clearOrder(A); } catch (...) {}
        workspace_memo_auto_close_before_dbf_close(A);
        try { A.close(); } catch (...) {}

        const string dbfStr = s8(dbf);
        A.open(dbfStr);
        A.setFilename(dbfStr);
        workspace_memo_auto_attach_after_dbf_open(A, dbf, context);

        if (index && !index->empty()) {
            fs::path ip = *index;
            if (!ip.is_absolute()) ip = resolve_relative_to_root(ip);
            if (index_file_exists(ip)) {
                std::string attach_err;
                const bool attached = attach_workspace_index(A, ip, attach_err);
                if (index_attached) *index_attached = attached;
                if (index_error && !attached) *index_error = attach_err;
            } else if (index_error) {
                *index_error = "index file not found: " + s8(ip);
            }
        }
        return true;
    } catch (const std::exception& ex) {
        if (err) *err = ex.what();
        return false;
    } catch (...) {
        if (err) *err = "Unknown error.";
        return false;
    }
}

// --------- Printing / List --------------------------------------------------

static void print_open_results(const std::vector<OpenResult>& results) {
    int openedCount = 0;
    int first = -1;
    int last = -1;

    for (const auto& r : results) {
        if (r.area < 0 && !r.error.empty()) {
            std::cout << "  ! " << r.error << "\n";
            continue;
        }

        std::cout << "  Area " << r.area << ": ";
        if (!r.opened) {
            std::cout << "FAILED to open '" << s8(r.dbf.filename()) << "'";
            if (!r.error.empty()) std::cout << " (" << r.error << ")";
            std::cout << "\n";
            continue;
        }

        if (first < 0) first = r.area;
        last = r.area;
        ++openedCount;

        std::cout << "opened '" << s8(r.dbf.filename()) << "'";
        if (r.indexFile.has_value()) {
            std::cout << "  [index: " << s8(r.indexFile->filename())
                      << (r.indexAttached ? ", attached" : ", found (not attached)") << "]";
            if (!r.indexAttached && !r.indexError.empty()) {
                std::cout << " (" << r.indexError << ")";
            }
        }
        std::cout << "\n";
    }

    std::cout << "WORKSPACE: " << openedCount << " table(s) opened";
    if (openedCount > 0) std::cout << " into area(s) " << first << ".." << last;
    const int capacity = xbase::MAX_AREA;
    if (openedCount >= capacity) std::cout << " (capped at MAX_AREA=" << capacity << ")";
    std::cout << ".\n";
}

static void workspace_list_open(bool show_all) {
    std::cout << "WORKSPACE: Listing open work areas...\n";

    int open_count = 0;
    for (int area0 = 0; area0 < xbase::MAX_AREA; ++area0) {
        xbase::DbArea& A = get_area_0based(area0);
        if (!A.isOpen()) {
            if (show_all) {
                std::cout << "  Area " << area0 << ": --- closed ---\n";
            }
            continue;
        }
        ++open_count;
        std::cout << "  Area " << area0 << ": " << A.filename() << "\n";
    }

    if (show_all) {
        std::cout << "WORKSPACE: " << open_count << " of " << xbase::MAX_AREA << " area(s) in use.\n";
    } else {
        std::cout << "WORKSPACE: " << open_count << " area(s) open.\n";
    }
}

#if HAVE_RELATIONS
static inline void clear_relations_for_workspace_safe(std::uint64_t ws) {
    try { relations_api::clear_all_relations_for(ws); } catch (...) {}
}
static inline void clear_relations_all_safe() {
    try { relations_api::clear_all_relations_everywhere(); } catch (...) {}
    try { relations_api::set_current_parent_name(""); } catch (...) {}
}
#else
static inline void clear_relations_all_safe() {}
static inline void clear_relations_for_workspace_safe(std::uint64_t) {}
#endif

#if HAVE_RELATIONS
static inline void refresh_relations_if_enabled_safe() {
    try { relations_api::refresh_if_enabled(); } catch (...) {}
}
#else
static inline void refresh_relations_if_enabled_safe() {}
#endif

// --------- CLOSE helpers ----------------------------------------------------

static bool close_area_if_open(int area0) {
    try {
        xbase::DbArea& A = get_area_0based(area0);
        if (!area_open(A)) return false;

        try { orderstate::clearOrder(A); } catch (...) {}

        try {
#if DOTTALK_HAS_XINDEX
            const auto* im = xindex::manager_if_attached(A);
            if (im && im->hasBackend()) {
                xindex::ensure_manager(A).close();
            }
#endif
        } catch (...) {}

        // Close DTX memo sidecar backend owned by memo_auto.cpp before
        // DbArea::close() clears runtime identity. This prevents .dtx files
        // from remaining locked after WORKSPACE CLOSE / reload cycles.
        try { cli_memo::memo_auto_on_close(A); } catch (...) {}

        try { A.close(); } catch (...) {}
        try { A.setFilename(""); } catch (...) {}

#if HAVE_TABLE
        try {
            dottalk::table::set_enabled(area0, false);
            dottalk::table::set_dirty(area0, false);
            dottalk::table::set_stale(area0, false);
        } catch (...) {}
#endif
        return true;
    } catch (...) {
        return false;
    }
}

// ---------------------------------------------------------------------------
// AIF-078 stage 3. CLOSE BECOMES SCOPED.
//
// WHAT WAS WRONG WITH THE OLD ONE. It read
//     for (int area0 = 0; area0 < xbase::MAX_AREA; ++area0)
// which is a sweep of the whole engine, and it was correct only because
// exactly one workspace has ever existed. The owner named the defect directly:
// "close_all needs to be SCOPED to a specific workspace instead of
// 0-max_areas. workspaces have to know the group of areas that belong to
// them." Stage 2 built that group; this is the first consumer of it.
//
// IT IS ALSO A COST BOUND, not only a correctness one. MAX_AREA is 512 for
// testing and the owner has stated the real ceiling is not 512 -- "can you
// imagine how long it would take to give you a dotscript results of a 10
// trillion max_area pass." A close that is O(MAX_AREA) cannot survive that
// sentence; a close that is O(members) does not care what MAX_AREA is.
//
// POST-ORDER, and the reason is not aesthetics: a parent workspace may hold
// relations INTO a child's areas, so the child's areas must go first or the
// parent's teardown is reaching into slots that are half gone. Children first,
// then self, is the same order the memo cycle walk uses.
//
// THE GUARD ANNOUNCES. Both guards -- the visited set and the depth cap --
// print when they fire. This is the whole lesson of the relation depth cap
// (set_relations.cpp, hardcoded 24, twice, returning SILENTLY): a traversal
// that stops early and says nothing is indistinguishable from one that
// finished, and a caller cannot tell a complete answer from a truncated one.
// ---------------------------------------------------------------------------

// Close every area belonging to ONE workspace. The member list is SNAPSHOTTED
// first because DbArea::close() calls workspace::leave(), which mutates the
// very vector we would otherwise be iterating (stage 2 wired that, and this is
// the first place it bites).
static int close_workspace_members(std::uint64_t h) {
    const std::vector<std::int32_t> snapshot = xbase::workspace::members(h);
    int closed = 0;
    for (const auto slot : snapshot) {
        if (slot < 0) continue;                 // vacated local slot
        if (slot >= xbase::MAX_AREA) continue;  // defensive; membership is engine-stamped
        if (close_area_if_open(static_cast<int>(slot))) closed++;
    }
    return closed;
}

// Post-order walk. Returns areas closed; reports workspaces visited through
// ws_visited so the caller can say what it actually did.
static int close_workspace_tree(std::uint64_t h,
                                bool recursive,
                                int depth,
                                std::set<std::uint64_t>& seen,
                                int& ws_visited) {
    if (!xbase::workspace::exists(h)) return 0;

    if (!seen.insert(h).second) {
        std::cout << "WORKSPACE CLOSE: cycle detected at handle " << h
                  << " (" << xbase::workspace::name_of(h)
                  << "); that branch was already closed and is not revisited.\n";
        return 0;
    }

    if (depth > xbase::workspace::kMaxWorkspaceDepth) {
        std::cout << "WORKSPACE CLOSE: recursion depth cap "
                  << xbase::workspace::kMaxWorkspaceDepth
                  << " reached at handle " << h
                  << "; deeper workspaces were NOT closed and remain open.\n";
        return 0;
    }

    int closed = 0;

    if (recursive) {
        for (const auto c : xbase::workspace::children(h)) {
            closed += close_workspace_tree(c, recursive, depth + 1, seen, ws_visited);
        }
    } else {
        const auto kids = xbase::workspace::children(h);
        if (!kids.empty()) {
            std::cout << "WORKSPACE CLOSE: SET RECURSION is OFF; " << kids.size()
                      << " nested workspace(s) under " << xbase::workspace::name_of(h)
                      << " were left open.\n";
        }
    }

    closed += close_workspace_members(h);
    ws_visited++;
    return closed;
}

// The integrity check that keeps this change honest.
//
// Membership is stamped by DbArea::open(). If an area is open and NOT a member
// of any workspace, the stamp was missed, and a member-list close would walk
// past it and leave a live file handle behind while reporting success. The old
// full sweep would have caught it by brute force.
//
// So the sweep survives -- as a RECONCILE that runs only on a full close, and
// that PRINTS what it found instead of quietly absorbing it. An orphan here is
// a defect in the registration path, and this is the line that would name it.
// If this never prints, membership and reality agree, which is the claim
// stage 2's verification made on 14 areas and this keeps making on every run.
static int reconcile_unregistered_areas() {
    std::set<int> registered;
    for (const auto h : xbase::workspace::handles()) {
        for (const auto slot : xbase::workspace::members(h)) {
            if (slot >= 0) registered.insert(static_cast<int>(slot));
        }
    }

    int orphans = 0;
    for (int area0 = 0; area0 < xbase::MAX_AREA; ++area0) {
        if (registered.count(area0)) continue;
        try {
            xbase::DbArea& A = get_area_0based(area0);
            if (!area_open(A)) continue;
        } catch (...) { continue; }

        std::cout << "WORKSPACE CLOSE: area " << area0
                  << " was open but belongs to NO workspace -- closing it, and this is a\n"
                     "  defect in workspace registration, not in this close.\n";
        if (close_area_if_open(area0)) orphans++;
    }
    return orphans;
}

// THE OVER-REACH THIS USED TO STATE IS GONE (AIF-078 I1.2, 2026-08-23).
//
// It used to read: "The relation graph is process-global ... so a SCOPED close
// still has to clear ALL relations ... a scoped close currently costs relations
// belonging to workspaces it did not touch. This is a real limitation of stage
// 3, not a design choice." It printed that apology whenever another workspace
// still held areas, and it named its own fix: "Making the relation graph
// workspace-scoped is the named prerequisite."
//
// That prerequisite landed. The store is partitioned by workspace handle, so a
// scoped close clears the relations of THE WORKSPACES IT ACTUALLY CLOSED and
// nothing else. The reasoning that forced the over-reach still holds and is
// what makes the scoping correct rather than merely narrower: leaving an edge
// pointing into an area this close just emptied is the dangling-parent shape,
// and a dangling relation is worse than an over-eager clear. The set of areas
// this close emptied is exactly the closed workspaces' members, so clearing
// exactly those workspaces' maps leaves nothing dangling.
//
// CLOSE ALL still clears EVERYWHERE -- deliberately now, through a function
// that says so, rather than because clearing everywhere was the only thing the
// store could do.
static void collect_workspace_subtree(std::uint64_t h,
                                      std::vector<std::uint64_t>& out,
                                      int depth = 0) {
    // Bounded and non-recursive past the cap, for the same reason every other
    // walk in this lane is: a cycle the structural guard missed must not hang
    // a close.
    if (depth > xbase::workspace::kMaxWorkspaceDepth) return;
    if (std::find(out.begin(), out.end(), h) != out.end()) return;
    out.push_back(h);
    for (const auto k : xbase::workspace::children(h))
        collect_workspace_subtree(k, out, depth + 1);
}

static void close_common_teardown(int close_count, bool scoped) {
#if HAVE_RELATIONS
    if (scoped) {
        // Exactly the workspaces this close emptied: the current one plus its
        // descendants. Under SET RECURSION OFF the nested ones were left open,
        // so clearing their maps would be the old over-reach in miniature --
        // but their areas are still open, so their edges are not dangling and
        // they are not ours to clear. member_count() is what tells them apart.
        std::vector<std::uint64_t> subtree;
        collect_workspace_subtree(xbase::workspace::current_handle(), subtree);
        for (const auto h : subtree) {
            if (h != xbase::workspace::current_handle() &&
                xbase::workspace::member_count(h) != 0) {
                continue;   // still open: not emptied by this close, not ours
            }
            cli::views::clear(h);   // DQ-0263: views go where relations go
            clear_relations_for_workspace_safe(h);
        }
    } else {
        clear_relations_all_safe();
        cli::views::clear_all();
    }
#endif

#if HAVE_TABLE
    try { dottalk::table::reset_all(); } catch (...) {}
#endif

    normalize_selected_area_after_workspace_change(0);

    std::cout << "WORKSPACE: " << close_count << " area(s) closed.\n";
}

// EVERY workspace. This is what the structural reset paths (WORKSPACE OPEN,
// WORKSPACE LOAD) mean by "close all", and what WORKSPACE CLOSE ALL means:
// leave nothing open anywhere. Roots are walked post-order; children reached
// through their parents are skipped by the visited set.
static void workspace_close_all() {
    std::cout << "WORKSPACE CLOSE: Closing all work areas...\n";

    std::set<std::uint64_t> seen;
    int close_count = 0;
    int ws_visited  = 0;

    for (const auto h : xbase::workspace::handles()) {
        if (xbase::workspace::parent_of(h) != 0) continue;   // reached via its parent
        close_count += close_workspace_tree(h, /*recursive=*/true, 0, seen, ws_visited);
    }
    // Any workspace not reachable from a root (a broken parent edge) still has
    // to be closed. Announce, because an unreachable workspace is a defect.
    for (const auto h : xbase::workspace::handles()) {
        if (seen.count(h)) continue;
        std::cout << "WORKSPACE CLOSE: workspace " << h << " (" << xbase::workspace::name_of(h)
                  << ") was not reachable from any root; closing it directly.\n";
        close_count += close_workspace_tree(h, /*recursive=*/true, 0, seen, ws_visited);
    }

    close_count += reconcile_unregistered_areas();

    // AIF-120 I1.3a. A full close is the boundary of a measurement: nothing is
    // open afterwards, so no name can still be ambiguous, and a ledger carried
    // across it would attribute one script's collisions to the next. The .dts
    // specs open with WORKSPACE CLOSE ALL for exactly this reason.
    cli::ambiguity_reset();

    close_common_teardown(close_count, /*scoped=*/false);
}

// The CURRENT workspace only. Bare WORKSPACE CLOSE. Descends into nested
// workspaces per SET RECURSION -- owner ruling: OFF still permits multiple
// workspaces, it just keeps them parallel instead of nested.
static void workspace_close_current() {
    const std::uint64_t h = xbase::workspace::current_handle();
    const bool recursive  = xbase::workspace::recursion_enabled();

    std::cout << "WORKSPACE CLOSE: closing workspace " << h
              << " (" << xbase::workspace::name_of(h) << ")"
              << (recursive ? " and any nested workspaces" : " only (RECURSION OFF)")
              << "...\n";

    std::set<std::uint64_t> seen;
    int ws_visited  = 0;
    int close_count = close_workspace_tree(h, recursive, 0, seen, ws_visited);

    // Only a full close reconciles: the sweep is O(MAX_AREA) and a scoped close
    // exists precisely to not pay that. Stated rather than silently skipped --
    // a bounded operation should say what it did not look at.
    if (ws_visited > 1) {
        std::cout << "WORKSPACE: " << ws_visited << " workspace(s) closed.\n";
    }
    close_common_teardown(close_count, /*scoped=*/true);
}

static int workspace_close_matching_token(const string& token) {
    const string t = to_lower(token);
    int close_count = 0;

    for (int area0 = 0; area0 < xbase::MAX_AREA; ++area0) {
        try {
            xbase::DbArea& A = get_area_0based(area0);
            if (!area_open(A)) continue;

            fs::path p = fs::path(A.filename());
            const string full  = to_lower(s8(p));
            const string base  = to_lower(s8(p.filename()));
            const string stem  = to_lower(s8(p.stem()));
            const string alias = to_lower(getNameIf(A, 0));

            if (full == t || base == t || stem == t || (!alias.empty() && alias == t)) {
                if (close_area_if_open(area0)) close_count++;
            }
        } catch (...) {}
    }
    return close_count;
}

// --------- RELATIONS IO (optional) ------------------------------------------

// R124, 2026-08-24. ONE FORMATTER, AND THIS FILE STOPPED BEING THE FOURTH.
//
// What stood here: a hand-rolled `<parent> <child> ON <csv> [TO <csv>]` builder
// with its own same_field_list_ci and join_csv, and a caller that prepended the
// word RELATION. That made FOUR implementations of one grammar -- this one, the
// GUI's posture writer, the GUI's posture reader, and the GUI's scraper over
// REL LIST text -- and the round trip between the first two was correct only by
// inspection.
//
// They can share now because R124 put the record somewhere both sides reach:
// xbase::relwire, which both dottalkpp and dottalk_gui_core already link.
//
// BEHAVIOUR IS PRESERVED, INCLUDING THE PART THAT IS EASY TO LOSE. The old
// same_field_list_ci compared NAKED, UPPER-CASED names, so `ON A.SID TO B.SID`
// counted as one key and emitted NO ` TO ` clause. A conversion that let the
// formatter compare the finished strings instead would have started emitting
// that clause and quietly changed what WORKSPACE SAVE writes. The rule moved
// WITH the formatter -- relwire::relation_field_lists_match -- and
// make_relation_record applies it before the strings are built, which is the
// only place it can be applied correctly.
//
// The lines now come back COMPLETE, with the RELATION keyword, because splitting
// a grammar across a producer and its caller is how the child key got dropped
// the first time.
#if HAVE_RELATIONS
static std::vector<string> export_relations_lines() {
    std::vector<string> lines;
    try {
        for (const auto& rs : relations_api::export_relations()) {
            // The legacy `fields` projection is the fallback for both sides,
            // which is what the previous code did and is preserved verbatim:
            // an older relation file carries only that.
            const std::vector<std::string>& parent_fields =
                !rs.parent_fields.empty() ? rs.parent_fields : rs.fields;
            const std::vector<std::string>& child_fields =
                !rs.child_fields.empty() ? rs.child_fields : rs.fields;

            const auto record = xbase::relwire::make_relation_record(
                xbase::workspace::current_handle(),
                rs.parent, rs.child, parent_fields, child_fields);

            std::string line;
            if (xbase::relwire::format_relation_posture_line(record, line)) {
                lines.push_back(line);
            }
        }
    } catch (...) {}
    return lines;
}
#else
static std::vector<string> export_relations_lines() { return {}; }
#endif

static bool apply_relation_line(const std::string& body) {
#if HAVE_RELATIONS
    auto trim_copy_local = [](std::string s) {
        auto is_space = [](unsigned char ch){ return std::isspace(ch) != 0; };
        s.erase(s.begin(), std::find_if(s.begin(), s.end(), [&](unsigned char c){ return !is_space(c); }));
        s.erase(std::find_if(s.rbegin(), s.rend(), [&](unsigned char c){ return !is_space(c); }).base(), s.end());
        return s;
    };

    auto up_token = [](std::string s) {
        for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return s;
    };

    std::istringstream rss(body);
    std::string parent, child, on;
    rss >> parent >> child >> on;

    if (parent.empty() || child.empty() || up_token(on) != "ON") {
        std::cout << "  ! RELATION skipped (bad syntax): " << body << "\n";
        return false;
    }

    std::string rest;
    std::getline(rss, rest);
    rest = trim_copy_local(rest);
    if (rest.empty()) {
        std::cout << "  ! RELATION skipped (no fields): " << body << "\n";
        return false;
    }

    // Workspace relation lines support both legacy same-field form:
    //   RELATION PARENT CHILD ON FIELD1,FIELD2
    // and asymmetric metadata/system-dictionary form:
    //   RELATION PARENT CHILD ON PARENT_FIELD TO CHILD_FIELD
    std::string parent_csv;
    std::string child_csv;
    bool saw_to = false;
    {
        std::istringstream toks(rest);
        std::string tok;
        while (toks >> tok) {
            if (up_token(tok) == "TO") {
                saw_to = true;
                continue;
            }
            std::string& dest = saw_to ? child_csv : parent_csv;
            if (!dest.empty()) dest += ' ';
            dest += tok;
        }
    }

    std::vector<std::string> parent_fields = split_tokens(parent_csv);
    std::vector<std::string> child_fields  = saw_to ? split_tokens(child_csv) : parent_fields;

    if (parent_fields.empty() || child_fields.empty()) {
        std::cout << "  ! RELATION skipped (no fields): " << body << "\n";
        return false;
    }

    bool ok = false;
    if (saw_to) {
        ok = relations_api::add_relation(parent, child, parent_fields, child_fields);
    } else {
        ok = relations_api::add_relation(parent, child, parent_fields);
    }

    if (!ok) {
        std::cout << "  ! RELATION rejected by engine: " << body << "\n";
        return false;
    }

    return true;
#else
    (void)body;
    return false;
#endif
}

// --------- SAVE / LOAD ------------------------------------------------------

// AIF-070 M1: serialization split from file I/O -- one format, two carriers.
// ---------------------------------------------------------------------------
// R128 (owner, 2026-08-26: "selective close/save"). THE SCOPE OF A SAVE.
//
// workspace_save_to_string() swept all MAX_AREA slots and took every open area in
// the process, with NO workspace discriminator anywhere in it. That was
// harmless only while one workspace could be populated at a time, and AIF-078
// stage 3 ended that on 2026-08-24 -- from then on WORKSPACE SAVE mcc_db could
// write ANOTHER workspace's areas into a posture named mcc_db. THE COUNT
// DISCIPLINE: a set taken from an authority that holds more than one KIND,
// with no discriminator applied.
//
// SCOPE IS COMPUTED ONCE AND CONSULTED FOUR TIMES. The serializer has three
// enumerations of its own (AREA, KEY, CURSOR) and measure_open_flavor() is a
// fourth -- and that fourth matters as much as the others: a FLAVOR measured
// over every open area reports MIXED because SOMEBODY ELSE'S workspace holds a
// different one. Four copies of one predicate is four chances to disagree,
// which is R5's shape, so the walk happens here and every consumer asks the
// same object.
//
// SCOPED MEANS WHAT BARE CLOSE MEANS, DELIBERATELY. CLOSE walks the current
// workspace TREE and honours SET RECURSION (close_workspace_tree, above). A
// SAVE that meant something else by "this workspace" would give one question
// two answers across two verbs.
//
// WHAT IT SKIPS, IT SAYS. A scoped save cannot see (a) areas in another
// workspace or (b) areas in NO workspace -- CLOSE ALL's comment records that
// unregistered areas exist and that only the full sweep reconciles them. Both
// are counted and reported. A bounded operation that does not say what it did
// not look at is indistinguishable from one that looked and found nothing.
// ---------------------------------------------------------------------------
struct SaveScope {
    bool all = true;                 // ALL: the pre-R128 sweep, every open area
    std::set<int> slots;             // scoped: engine slots of the current tree
    int in_scope = 0;                // open areas this save WILL write
    int skipped_other = 0;           // open areas owned by another workspace
    int skipped_unregistered = 0;    // open areas owned by no workspace at all

    bool contains(int area0) const { return all || slots.count(area0) != 0; }
};

// Mirrors close_workspace_tree's walk: same children(), same recursion switch,
// same depth cap, same cycle guard. It collects instead of closing.
static void collect_scope_slots(std::uint64_t h, bool recursive, int depth,
                                std::set<std::uint64_t>& seen,
                                std::set<int>& out_slots) {
    if (!xbase::workspace::exists(h)) return;
    if (!seen.insert(h).second) return;                      // cycle: already walked
    if (depth > xbase::workspace::kMaxWorkspaceDepth) return; // same cap as CLOSE
    if (recursive) {
        for (const auto c : xbase::workspace::children(h)) {
            collect_scope_slots(c, recursive, depth + 1, seen, out_slots);
        }
    }
    for (const auto slot : xbase::workspace::members(h)) {
        if (slot < 0 || slot >= xbase::MAX_AREA) continue;   // vacated / defensive
        out_slots.insert(static_cast<int>(slot));
    }
}

static SaveScope compute_save_scope(bool all) {
    SaveScope sc;
    sc.all = all;
    if (!all) {
        std::set<std::uint64_t> seen;
        collect_scope_slots(xbase::workspace::current_handle(),
                            xbase::workspace::recursion_enabled(),
                            0, seen, sc.slots);
    }
    // The counts are measured over the SAME sweep the serializer used to do,
    // so "skipped" is a real observation about real open areas and not an
    // arithmetic difference between two numbers from two places.
    for (int area0 = 0; area0 < xbase::MAX_AREA; ++area0) {
        try {
            xbase::DbArea& A = get_area_0based(area0);
            if (!area_open(A)) continue;
            if (sc.contains(area0)) { sc.in_scope++; continue; }
            if (A.wsHandle() == 0) sc.skipped_unregistered++;
            else                   sc.skipped_other++;
        } catch (...) {}
    }
    return sc;
}

static void report_save_scope(const SaveScope& sc) {
    if (sc.all) {
        std::cout << "WORKSPACE SAVE: ALL -- " << sc.in_scope
                  << " open area(s), every workspace.\n";
    } else {
        const std::uint64_t h = xbase::workspace::current_handle();
        std::cout << "WORKSPACE SAVE: workspace " << h
                  << " (" << xbase::workspace::name_of(h) << ")"
                  << (xbase::workspace::recursion_enabled()
                        ? " and any nested workspaces"
                        : " only (RECURSION OFF)")
                  << " -- " << sc.in_scope << " area(s).\n";
        if (sc.skipped_other > 0) {
            std::cout << "  NOT saved: " << sc.skipped_other
                      << " open area(s) in other workspaces."
                         " WORKSPACE SAVE <name> ALL takes everything.\n";
        }
        if (sc.skipped_unregistered > 0) {
            std::cout << "  NOT saved: " << sc.skipped_unregistered
                      << " open area(s) belonging to no workspace"
                         " (only ALL reconciles those).\n";
        }
    }
    // NOT a refusal, and that is a decision rather than an oversight: the
    // pre-R128 verb also wrote an empty posture when nothing was open, and
    // turning that into a refusal is a behaviour change nobody ruled. It is
    // said LOUDLY because an empty posture written over a live catalog row is
    // the expensive version of this mistake.
    if (sc.in_scope == 0) {
        std::cout << "  WARNING: nothing is in scope. This posture will be EMPTY.\n";
    }
}

// workspace_save_to_string() is the SINGLE serializer; the file writer below
// (and the future memo carrier, M2) are thin shells around it. The returned
// text is the byte-exact .dtschema payload (LF line endings, as the binary
// file writer has always produced). Behavior of WORKSPACE SAVE: unchanged.
static std::string measure_open_flavor(const SaveScope& sc);  // defined below (carrier section)

// version: 2 = the proven format (default, untouched); 3 = owner-chartered
// 2026-08-11, valid for all flavors -- SAME body as 2 plus declarative lines
// (FLAVOR now; residence/TARGET arrives with the hydration step that gives it
// semantics -- a line with no consumer is a paper claim). Coexistence rule:
// v3 is opt-in per save; every v2 producer and consumer keeps working.
static std::string workspace_save_to_string(int version, const SaveScope& sc) {
    std::ostringstream out;

    auto weak_can = [](const fs::path& p) -> fs::path {
        std::error_code ec;
        fs::path r = fs::weakly_canonical(p, ec);
        return ec ? p : r;
    };

    auto comp_eq = [](const fs::path& a, const fs::path& b) -> bool {
#if defined(_WIN32)
        return ci_equal(s8(a), s8(b));
#else
        return s8(a) == s8(b);
#endif
    };

    auto is_under = [&](const fs::path& absP, const fs::path& root) -> bool {
        fs::path p = absP;
        fs::path r = root;
        auto pit = p.begin();
        auto rit = r.begin();
        for (; rit != r.end(); ++rit, ++pit) {
            if (pit == p.end()) return false;
            if (!comp_eq(*pit, *rit)) return false;
        }
        return true;
    };

    auto rel_if_under = [&](const fs::path& pIn, const fs::path& root) -> std::string {
        fs::path p = weak_can(pIn);
        fs::path r = weak_can(root);
        if (!r.empty() && p.is_absolute() && is_under(p, r)) {
            fs::path rel = p.lexically_relative(r);
            if (!rel.empty() && rel.native() != p.native()) return s8(rel);
        }
        return s8(p);
    };

    const fs::path rootDbf = dbf_root();
    const fs::path rootIdx = idx_root();

    // DTSCHEMA 4 (owner 2026-12-13, rulings S-a/S-c): the right spelling, and
    // the kind on line two instead of in the version number. The caller's
    // version still says which kind it wants: 3 = SESSION (roots + cursor),
    // anything else = DEFINITION. Readers keep accepting DTSHEMA 1-3.
    out << dottalk::dtschema::kHeaderToken << ' ' << dottalk::dtschema::kCurrentVersion << "\n"
        << "KIND " << (version == 3 ? "SESSION" : "DEFINITION") << "\n";
    if (version == 3) {
        // v3 declarative lines (owner-chartered 2026-08-11). Roots make the
        // posture SELF-LOCATING: the v3 loader resolves relative dbf/index
        // entries against these instead of demanding a pre-set environment.
        // LMDB root is recorded for disk residence; RAM lmdb is per-mount and
        // transient, so its application stays chartered (owner: "lmdb only
        // for disks").
        const std::string fl = measure_open_flavor(sc);
        if (!fl.empty()) out << "FLAVOR " << fl << "\n";
        out << "DBFROOT " << s8(rootDbf) << "\n";
        out << "IDXROOT " << s8(rootIdx) << "\n";
        out << "LMDBROOT " << s8(paths::get_slot(paths::Slot::LMDB)) << "\n";
    }

    for (int area0 = 0; area0 < xbase::MAX_AREA; ++area0) {
        try {
            xbase::DbArea& A = get_area_0based(area0);
            if (!area_open(A)) continue;
            if (!sc.contains(area0)) continue;   // R128: scope of this save

            fs::path dbfPath = fs::path(A.filename());
            std::string index = getOrderNameSafe(A);
            std::string tag   = getActiveTagSafe(A);
            std::string indexType = infer_index_type_from_path(index);
            const std::string alias = getNameIf(A, 0);

            std::string dbfOut = rel_if_under(dbfPath, rootDbf);
            std::string idxOut = index.empty() ? "none" : rel_if_under(fs::path(index), rootIdx);

            out << "AREA " << area0
                << " | dbf="       << dbfOut
                << " | index="     << (idxOut.empty() ? "none" : idxOut)
                << " | indextype=" << (indexType.empty() ? "NONE" : indexType)
                << " | tag="       << (tag.empty() ? "none" : tag);

            if (!alias.empty()) out << " | alias=" << alias;
            // B-j: CNX is the one index type with a choice of engine, so its
            // AREA lines always say which; every other line stays as it was.
            if (indexType == "CNX") {
                std::string eng = getCnxEngineSafe(A);
                if (eng.empty()) eng = xindex_engine_session_name();
                out << " | engine=" << eng;
            }
            out << "\n";
        } catch (...) {}
    }

    // The keyword is part of the line now (R124) -- see export_relations_lines.
    for (const auto& rline : export_relations_lines()) {
        out << rline << "\n";
    }

    // DQ-0263: VIEW <name> AS SELECT ... -- the current workspace's saved
    // SELECTs, scoped as the RELATION lines above are. Older loaders skip them.
    for (const auto& view : cli::views::list(xbase::workspace::current_handle())) {
        out << "VIEW " << view.name << " AS " << view.text << "\n";
    }

    // AIF-074 P1.1: persist unique/primary key declarations (unique_reg Phase 2).
    // KEY <table> <field> UNIQUE|PRIMARY -- older loaders skip unknown line kinds.
    for (int area0 = 0; area0 < xbase::MAX_AREA; ++area0) {
        try {
            xbase::DbArea& A = get_area_0based(area0);
            if (!area_open(A)) continue;
            if (!sc.contains(area0)) continue;   // R128: scope of this save
            const std::string tname = getNameIf(A, 0);
            if (tname.empty()) continue;
            const std::string prim = unique_reg::primary_field(A);
            // AIF-184 P4 (R-f): a UNIQUE the table's database holds durably
            // (SYSRULEBIND) is not written here; the catalog is its home and
            // wins on LOAD. Session-only and PRIMARY declarations still are.
            const auto held = dottalk::constraints::rules::own_database_is_catalog(A)
                ? dottalk::constraints::rules::unique_fields_for_area(A)
                : std::vector<std::string>{};
            for (const auto& f : unique_reg::list_unique_fields(A)) {
                if (f != prim && std::find(held.begin(), held.end(), f) != held.end()) continue;
                out << "KEY " << tname << " " << f
                    << (f == prim ? " PRIMARY" : " UNIQUE") << "\n";
            }
        } catch (...) {}
    }

    if (version == 3) {
        // Session state (owner requirement 2026-08-11): cursor positions and
        // the selected area, so a restore resumes EXACTLY where the session
        // stood -- not at row 1. PHYSICAL recno is recorded (the GPS prior
        // art: physical is the anchor, logical row is derived from it under
        // the active order); GPS is the natural post-restore verifier.
        for (int area0 = 0; area0 < xbase::MAX_AREA; ++area0) {
            try {
                xbase::DbArea& A = get_area_0based(area0);
                if (!area_open(A)) continue;
                if (!sc.contains(area0)) continue;   // R128: scope of this save
                const std::uint64_t rn = A.recno64();
                if (rn > 0) out << "CURSOR " << area0 << " " << rn << "\n";
            } catch (...) {}
        }
        try {
            auto* eng = shell_engine();
            if (eng) out << "CURRENT " << eng->currentArea() << "\n";
        } catch (...) {}
    }

    return out.str();
}

// Instance identity (owner rule 2026-08-11): every serialized posture carries
// a unique WSID line whose PREFIX is its carrier flavor -- F<utc-stamp> for
// file/RAM saves, M<catalog ws_id> for memo saves. This does NOT replace the
// format version line. The FORMAT is identical across carriers; the INSTANCE
// is identified. Old loaders skip the line unharmed (the KEY-line tolerance
// precedent); the current loader echoes it.
//
// DTSCHEMA 4: the WSID goes AFTER the KIND line, never between the header and
// it -- a v4 reader requires KIND as line two and refuses the file otherwise.
static std::string stamp_ws_id(std::string payload, const std::string& id) {
    if (payload.find('\n') == std::string::npos) return payload;
    payload.insert(dottalk::dtschema::header_block_end(payload), "WSID " + id + "\n");
    return payload;
}

// FLAVOR is MEASURED from the open areas at save time, never declared
// (owner nod 2026-08-11). versionByte 0x64 / kind V128 = X64; version
// 0x30-0x32 = VFP; kind V32 (0x03/0x83/0xF5) = X32. All areas agree ->
// that flavor; disagree -> MIXED; nothing open -> empty (claim withheld).
static std::string measure_open_flavor(const SaveScope& sc) {
    std::string fl;
    for (int area0 = 0; area0 < xbase::MAX_AREA; ++area0) {
        try {
            xbase::DbArea& A = get_area_0based(area0);
            if (!area_open(A)) continue;
            if (!sc.contains(area0)) continue;   // R128: scope of this save
            std::string f = "OTHER";
            const std::uint8_t vb = A.versionByte();
            if (vb == xbase::DBF_VERSION_64 || A.kind() == xbase::AreaKind::V128) f = "X64";
            else if (vb == 0x30 || vb == 0x31 || vb == 0x32) f = "VFP";
            else if (A.kind() == xbase::AreaKind::V32) f = "X32";
            if (fl.empty()) fl = f;
            else if (fl != f) return "MIXED";
        } catch (...) {}
    }
    return fl;
}

static std::string file_carrier_wsid() {
    std::time_t t = std::time(nullptr);
    char buf[20] = {0};
    std::tm tmv{};
#if defined(_WIN32)
    gmtime_s(&tmv, &t);
#else
    gmtime_r(&t, &tmv);
#endif
    std::strftime(buf, sizeof(buf), "%Y%m%dT%H%M%SZ", &tmv);
    return std::string("F") + buf;
}

static void workspace_save_to_file(const fs::path& file, int version, const SaveScope& sc) {
    fs::path outPath = resolve_workspace_file_path(file, true);

    {
        std::error_code ec;
        if (outPath.has_parent_path() && !outPath.parent_path().empty()) {
            fs::create_directories(outPath.parent_path(), ec);
        }
    }

    std::ofstream out(outPath, std::ios::binary);
    if (!out.good()) {
        std::cout << "WORKSPACE SAVE: cannot write file: " << s8(outPath) << "\n";
        return;
    }

    out << stamp_ws_id(workspace_save_to_string(version, sc), file_carrier_wsid());
    out.flush();
    std::cout << "WORKSPACE SAVE: wrote " << s8(outPath) << "\n";
}

// Residence-aware existence probe. A RAM-resident source must be asked through
// ramfs, NEVER std::filesystem: the VFS is in-process, so an OS probe does not
// see a hydrated file at all and would report a perfectly good RAM workspace as
// missing. Same rule, same reason, as read_all_bytes() below.
static bool member_exists(const fs::path& p) {
    const std::string sp = s8(p);
    if (xbase::ramfs::is_virtual(sp)) return xbase::ramfs::exists(sp);
    std::error_code ec;
    return fs::exists(p, ec) && !ec;
}

static fs::path weak_canonical_or_self(const fs::path& p) {
    std::error_code ec;
    fs::path r = fs::weakly_canonical(p, ec);
    return ec ? p : r;
}

// ONE resolver, used by BOTH the preflight and the load itself. Deliberately
// not duplicated: a preflight that resolved even slightly differently from the
// loader would pass a member the loader then fails to open, or refuse one it
// would have found -- two components that must agree, which is precisely the
// drift this codebase spends its days hunting.
static fs::path resolve_member_dbf(const fs::path& rootDbf, const fs::path& p) {
    fs::path q = translate_cross_os_absolute(p);
    if (q.is_absolute() || looks_like_windows_abs(q) || looks_like_posix_abs(q)) {
        return weak_canonical_or_self(dottalk::diskcase::on_disk(q));
    }
    // A posture written on Windows says BUILDING.DBF for a file named
    // BUILDING.dbf. Take the on-disk spelling, as USE does (disk_case.hpp).
    // Identity on Windows.
    return weak_canonical_or_self(dottalk::diskcase::on_disk(rootDbf / q));
}

// Field extraction for an AREA line ("AREA n | dbf=... | index=... | ...").
// Shared with the loader for the same no-drift reason as the resolver.
// WHOLE-KEY match (DTSCHEMA 4 ruling S-d, owner 2026-12-13). An AREA line is
// "AREA <n> | key=value | key=value ...". This used to find(key) anywhere in
// the line, so "dbf=" would also match inside any later key ending in "dbf="
// -- harmless only while no such key existed. v4 promises that readers ignore
// AREA fields they do not know (so B-j's engine= can land without a bump),
// and that promise needs a lookup that reads each segment's own key. Keys
// compare case-insensitively, as the GUI reader (session.cpp) already does.
static std::string posture_area_field(const std::string& line, const char* key) {
    std::string want = to_lower(std::string(key));          // "dbf="
    if (!want.empty() && want.back() == '=') want.pop_back();
    std::size_t start = line.find('|');                      // skip "AREA <n>"
    while (start != std::string::npos) {
        const std::size_t end = line.find('|', start + 1);
        const std::string seg = line.substr(start + 1,
            end == std::string::npos ? std::string::npos : end - start - 1);
        const std::size_t eq = seg.find('=');
        if (eq != std::string::npos && to_lower(trim_copy(seg.substr(0, eq))) == want)
            return trim_copy(seg.substr(eq + 1));
        start = end;
    }
    return {};
}

// ---- LOAD shortfall preflight (owner ruling 2026-08-12) ---------------------
//
// THE ASYMMETRY THIS CLOSES. WORKSPACE WRITEBACK enumerates from the posture
// and REFUSES a shortfall: "the posture declares 13 table(s); 12 are not open
// ... Nothing was written." WORKSPACE LOAD enumerated from the SAME posture and
// accepted any shortfall in silence. Measured 2026-08-12 against a v3 posture
// whose declared DBFROOT had been deleted: 13 areas declared, 13 opens failed,
// and the summary line read "WORKSPACE LOAD: restored 0 area(s)". The verb
// reported success having restored nothing. Per-area failures were printed, but
// the sentence a script or an operator reads last was a success sentence.
//
// RESOLVE-ALL-BEFORE-CLOSING, the mirror of writeback's proven
// gather-all-before-writing. The declared members are resolved and probed
// BEFORE workspace_close_all() runs, so a refused load leaves the CURRENT session
// standing. That ordering is the whole point: the old code closed every area
// first and only then discovered it could not refill them, so even an honest
// error message would have been reporting damage already done.
//
// INDEXES ARE NOT CHECKED, deliberately. An index file is derived and
// rebuildable; the per-table CHOICE (index=/indextype=) travels in the posture
// and find_index_for_dbf already falls back. Refusing a load over a missing
// .cdx would refuse a workspace that is entirely recoverable. Tables are the
// mandatory member -- the same line writeback draws.
//
// Roots are tracked in line order because that is how the loader resolves:
// DBFROOT re-points resolution for the lines that FOLLOW it. The writer always
// emits roots before AREA lines, so this agrees with reality; if a posture ever
// arrives with them reordered, preflight and load will at least be wrong
// together rather than disagreeing.
static std::vector<std::string> preflight_missing_members(const std::string& payload,
                                                          int& declared_out,
                                                          const fs::path& defaultDbf) {
    std::vector<std::string> missing;
    declared_out = 0;

    fs::path rootDbf = defaultDbf;
    std::istringstream scan(payload);
    std::string line;
    bool first = true;

    while (std::getline(scan, line)) {
        const std::string t = trim_copy(line);
        if (t.empty()) continue;
        if (first) { first = false; continue; }   // the DTSHEMA version header

        const std::string low = to_lower(t);
        if (low.rfind("dbfroot ", 0) == 0) {
            rootDbf = fs::path(trim_copy(t.substr(8)));
        } else if (low.rfind("area ", 0) == 0) {
            const std::string dbf = posture_area_field(t, "dbf=");
            if (dbf.empty()) continue;            // the loader reports this itself
            ++declared_out;
            const fs::path resolved = resolve_member_dbf(rootDbf, fs::path(dbf));
            if (!member_exists(resolved)) missing.push_back(s8(resolved));
        }
    }
    return missing;
}

// DTSCHEMA 4 (owner, 2026-12-13, rulings S-a/S-b): the header is read by the
// shared parser in dottalk/dtschema.hpp. It accepts the old DTSHEMA 1/2/3
// spelling every existing file carries, DTSCHEMA 1-3, and DTSCHEMA 4 with its
// KIND line. Anything else -- DTSHEMA 4, DTSCHEMA 5, a v4 with no or an unknown
// KIND -- is version 0 and refused before anything is closed.
static int workspace_schema_version(const std::string& payload) {
    return dottalk::dtschema::read_header(payload).version;
}

cli::WorkspaceDefinitionCheck cli::check_workspace_definition(const fs::path& file,
                                                             const fs::path& default_dbf) {
    WorkspaceDefinitionCheck result;
    std::ifstream in(file, std::ios::binary);
    if (!in) { result.error = "Cannot read workspace definition: " + s8(file); return result; }
    std::ostringstream bytes; bytes << in.rdbuf();
    if (in.bad()) { result.error = "Cannot read complete workspace definition: " + s8(file); return result; }
    const auto payload = bytes.str();
    result.version = workspace_schema_version(payload);
    if (!result.version) { result.error = "Bad or unsupported workspace definition header."; return result; }
    result.missing = preflight_missing_members(payload, result.declared,
                                              default_dbf.empty() ? dbf_root() : default_dbf);
    return result;
}

// AIF-070 M1: loader split from file I/O. workspace_load_from_stream() is the
// SINGLE parser; the file loader below (and the future memo carrier, M3)
// feed it an open stream plus a source label used for messages and the
// last-loaded-workspace state.
//
// allowPartial: WORKSPACE LOAD <name> PARTIAL. Default false -- a shortfall
// refuses. See preflight_missing_members() for why.
static void workspace_load_from_stream(std::istream& in, const std::string& sourceLabel,
                                    bool allowPartial = false) {

    auto weak_can = [](const fs::path& p) -> fs::path {
        return weak_canonical_or_self(p);
    };

    // Non-const: a v3 posture's DBFROOT/IDXROOT lines re-point these for this
    // load only (self-locating posture); the resolve lambdas capture by
    // reference, so later AREA lines resolve against the payload's roots.
    // Global SETPATH slots are never mutated.
    fs::path rootDbf = dbf_root();
    fs::path rootIdx = idx_root();

    auto resolve_dbf = [&](const fs::path& p) -> fs::path {
        return resolve_member_dbf(rootDbf, p);
    };

    auto resolve_index = [&](const fs::path& p) -> fs::path {
        fs::path q = translate_cross_os_absolute(p);
        if (q.is_absolute() || looks_like_windows_abs(q) || looks_like_posix_abs(q)) {
            return weak_can(q);
        }

        using dottalk::diskcase::on_disk;   // as resolve_member_dbf
        fs::path cand = on_disk(rootIdx / q);
        if (index_file_exists(cand)) return weak_can(cand);

        return weak_can(on_disk(rootDbf / q));
    };

    // Two-phase: the whole payload is read up front so the declared members can
    // be resolved BEFORE anything is closed. Every carrier already holds its
    // payload in memory (memo, MINIDB, RAM); the file carrier is a small text
    // file. See preflight_missing_members() for the rule and the reason.
    // Named payloadIn, not "body": the RELATION and KEY branches below already
    // use a local "body" for the remainder of a line, and MSVC C4456'd the
    // shadowing (GCC is silent without -Wshadow, which is how it reached a
    // Windows build unnoticed).
    std::string payloadText;
    {
        std::ostringstream all;
        all << in.rdbuf();
        payloadText = all.str();
    }
    std::istringstream payloadIn(payloadText);

    std::string header;
    std::getline(payloadIn, header);
    const int schemaVersion = workspace_schema_version(payloadText);
    if (!schemaVersion) {
        std::cout << "WORKSPACE LOAD: bad or unsupported file header.\n";
        return;
    }
    // A v4 posture's line two is its KIND, already validated by the header
    // read above; the line loop below skips it rather than reporting it as
    // an unknown line.

    // ---- the refusal, BEFORE anything is closed -----------------------------
    if (!allowPartial) {
        int declared = 0;
        const std::vector<std::string> missing = preflight_missing_members(payloadText, declared, rootDbf);
        if (!missing.empty()) {
            std::cout << "WORKSPACE LOAD: ABORTED -- the posture declares "
                      << declared << " table(s); " << missing.size()
                      << " cannot be found:\n";
            std::size_t shown = 0;
            for (const auto& m : missing) {
                if (shown++ == 8) {
                    std::cout << "  ... and " << (missing.size() - 8) << " more\n";
                    break;
                }
                std::cout << "  ? " << m << "\n";
            }
            std::cout << "Nothing was closed and nothing was loaded; the current "
                         "workspace is untouched.\n"
                         "Fix the location (a v3 posture carries its own DBFROOT), "
                         "or re-run with PARTIAL to restore only what exists.\n";
            return;
        }
    }

    last_loaded_workspace_file() = sourceLabel;

    // R130 -- A POSTURE RECORDS A KEY, NOT AN ADDRESS (owner, 2026-08-27:
    // "we don't save slots, we allocated them as they are available").
    //
    // THIS IS WHERE workspace_close_all() USED TO BE, AND IT WAS NOT A DEFECT.
    // The loop below used to replay each recorded AREA number as an ENGINE
    // ADDRESS -- open_into_area(n, ...) calls get_area_0based(n) and A.close()
    // on that exact slot -- so it could only be safe if slot n was free, and
    // emptying every workspace in the session was the only way to guarantee
    // that. The close was the PRECONDITION of address replay, not a policy.
    //
    // Closing every workspace at once is still correct AT SHUTDOWN (owner:
    // "everybody has database fun until they shutdown their app and all of the
    // workspaces close at one time") and workspace_close_all() still exists
    // for exactly that. What was wrong was LOAD borrowing shutdown's hammer.
    //
    // DELETING THIS LINE ALONE WOULD HAVE BEEN WORSE THAN THE DEFECT. Without
    // the key->slot map below, the loader would allocate past an occupied
    // range and a bare `CURSOR 8` would still reach engine slot 8 -- now
    // another workspace's table -- and MOVE ITS CURSOR: AIF-137's shape as a
    // WRITE, on user data, driven by a saved file. The close and the map are
    // ONE change. Do not split them.
    //
    // To replace rather than add, compose it the way R128 spells it:
    //   WORKSPACE CLOSE ALL   then   WORKSPACE LOAD <name>
    //
    // Proof: dottalkpp/data/scripts/workspace_load_posture_keys.dts (PK_T1/T2
    // catch the missing close, PK_T3/T4/T5 catch a wrong map).

    std::string line;
    int area_count = 0;
    int relation_count = 0;
    int relation_rejected_count = 0;
    int view_count = 0;         // DQ-0263
    int cursor_count = 0;       // v3 session state
    int pending_current = -1;   // v3 selected area; applied after the loop

    // R130: recorded AREA number -> engine slot the allocator actually gave.
    // -1 means "this posture never declared that key". Sized by MAX_AREA
    // because the AREA branch already refuses anything outside that range, so
    // a key can never index past the end.
    std::vector<int> slot_of_key(static_cast<std::size_t>(xbase::MAX_AREA), -1);
    int  keys_remapped     = 0;   // landed somewhere other than the recorded number
    int  cursor_unmapped   = 0;   // CURSOR named a key this posture never declared
    bool current_unmapped  = false;
    bool broke_contiguity_any = false;
    bool areas_exhausted   = false;

    while (std::getline(payloadIn, line)) {
        std::string t = trim_copy(line);
        if (t.empty()) continue;

        if (to_lower(t).rfind("area ", 0) == 0) {
            int n = -1;
            {
                std::istringstream ss(t.substr(5));
                ss >> n;
            }

            if (n < 0 || n >= xbase::MAX_AREA) {
                std::cout << "  ! Skip AREA out of range: " << n << "\n";
                continue;
            }

            // Shared with the preflight so the two cannot read the same line
            // differently.
            auto get_field = [&](const char* key) -> std::string {
                return posture_area_field(t, key);
            };

            fs::path dbf = get_field("dbf=");
            std::string idx = get_field("index=");
            std::string indexType = get_field("indextype=");
            std::string tag = get_field("tag=");
            std::string alias = get_field("alias=");
            std::string engineField = get_field("engine=");

            if (dbf.empty()) {
                std::cout << "  ! AREA " << n << ": missing dbf path, skipping.\n";
                continue;
            }

            fs::path dbf_resolved = resolve_dbf(dbf);
            std::optional<fs::path> indexPath;
            if (!idx.empty() && to_lower(idx) != "none") {
                indexPath = resolve_index(fs::path(idx));
            }
            if (indexType.empty() && indexPath.has_value()) {
                indexType = infer_index_type_from_path(indexPath->string());
            }
            if (schemaVersion < 2) tag.clear();

            // R130: ASK THE ALLOCATOR. Same workspace-scoped allocator USE
            // has used since AIF-078 (IN FREE) and R128's additive OPEN uses
            // at :1223. LOAD was the only opener in the tree still replaying
            // addresses. Nothing new was built for this ruling.
            bool broke = false;
            const int slot = cli::find_free_area_for_current_workspace(broke);
            if (slot < 0 || slot >= xbase::MAX_AREA) {
                if (!areas_exhausted) {
                    std::cout << "  ! AREA " << n << ": no free work area left ("
                              << xbase::MAX_AREA << " slots); this and any later "
                                 "table in the posture were NOT opened.\n";
                }
                areas_exhausted = true;
                continue;
            }
            if (broke) broke_contiguity_any = true;

            std::string err;
            bool index_attached = false;
            std::string index_error;
            bool ok = open_into_area(slot, dbf_resolved, indexPath, &err,
                                     &index_attached, &index_error);
            // A posture that names an index which did not attach says so: a
            // table opened without its order is not "restored".
            if (ok && indexPath.has_value() && !index_attached) {
                std::cout << "  ! AREA " << n << " (slot " << slot << "): index not attached ("
                          << (index_error.empty() ? std::string("unknown reason") : index_error)
                          << ")\n";
            }
            if (!ok) {
                // Report the KEY the user's file says AND the slot it was
                // tried at. Reporting only one of them makes a load failure
                // unreadable against either the posture or the session.
                std::cout << "  ! AREA " << n << " (slot " << slot
                          << "): open failed (" << err << ")\n";
            } else {
                try {
                    xbase::DbArea& A = get_area_0based(slot);
                    if (!alias.empty() && to_lower(alias) != "none") {
                        setLogicalNameIf(A, alias, 0);
                        setLegacyNameIf(A, alias, 0);
                    }
                    if (!tag.empty() && to_lower(tag) != "none") {
                        if (!setActiveTagSafe(A, tag)) {
                            std::cout << "  ! AREA " << n << " (slot " << slot
                                      << "): tag '" << tag
                                      << "' could not be activated";
                            if (!indexType.empty()) std::cout << " (type=" << indexType << ")";
                            std::cout << ".\n";
                        }
                    }
                    // B-j: pin THIS area's CNX index to the recorded engine
                    // after the tag is activated (it names the order to attach).
                    // ABSENT ON A CNX AREA MEANS SORTED (owner card "CNX areas,
                    // always"): every file written before B-j was maintained
                    // by the sorted permutation, so it loads that way whatever
                    // the session setting says. An unknown word warns and
                    // leaves the area to the session setting.
                    if (to_upper(indexType) == "CNX" || !engineField.empty()) {
                        const std::string eu = engineField.empty()
                            ? std::string("SORTED") : to_upper(engineField);
                        if (eu != "SORTED" && eu != "BPTREE") {
                            std::cout << "  ! AREA " << n << " (slot " << slot
                                      << "): engine='" << engineField
                                      << "' is not SORTED or BPTREE; not pinned.\n";
                        } else if (!pinCnxEngineSafe(A, eu == "BPTREE")) {
                            if (!engineField.empty()) std::cout << "  ! AREA " << n << " (slot " << slot
                                      << "): engine=" << eu
                                      << " ignored (no CNX index open).\n";
                        } else {
                            std::cout << "  ENGINE: AREA " << n << " (slot " << slot
                                      << ") pinned " << eu
                                      << (engineField.empty() ? " (no engine= recorded)" : "")
                                      << "\n";
                        }
                    }
                } catch (...) {}
                // The map is recorded ONLY on a successful open. A key whose
                // table failed to open stays -1, so a later CURSOR naming it
                // is counted as unmapped rather than steering a slot that
                // holds something else entirely.
                slot_of_key[static_cast<std::size_t>(n)] = slot;
                if (slot != n) ++keys_remapped;
                ++area_count;
            }

        } else if (to_lower(t).rfind("relation ", 0) == 0) {
            std::string body = trim_copy(t.substr(9));
#if HAVE_RELATIONS
            if (apply_relation_line(body)) {
                ++relation_count;
            } else {
                ++relation_rejected_count;
            }
#else
            std::cout << "  ~ RELATION ignored (relations module not present): " << body << "\n";
#endif
        } else if (to_lower(t).rfind("view ", 0) == 0) {
            // DQ-0263: VIEW <name> AS SELECT ... Same rules as VIEW ADD. LOAD
            // adds to the workspace (R130), so a view already here is kept.
            const std::uint64_t ws = xbase::workspace::current_handle();
            cli::views::View view;
            std::string why;
            if (!cli::views::parse(t.substr(5), view, why)) {
                std::cout << "  ! VIEW skipped: " << why << "\n";
            } else if (const auto* here = cli::views::find(ws, view.name)) {
                if (here->text == view.text) ++view_count;
                else std::cout << "  ! VIEW skipped: this workspace already has another view named "
                               << here->name << "; it is kept.\n";
            } else {
                cli::views::add(ws, view);
                ++view_count;
            }
        } else if (to_lower(t).rfind("flavor ", 0) == 0) {
            // v3 declarative line: flavor the posture was measured as at save.
            //
            // INFORMATIONAL BY DESIGN, not pending a gate (owner ruling
            // 2026-08-12). An earlier note here read "admission checks may
            // consume later", which invited exactly the wrong change. The
            // engine is deliberately LENIENT: mixed flavors AND mixed index
            // types are allowed to coexist in one workspace. That is the same
            // orthogonality the posture already encodes by storing the index
            // CHOICE per table (index=/indextype=) rather than pinning one
            // container format per workspace -- which is what lets a single
            // workspace mix CNX, CDX and INX. Refusing a load on a FLAVOR
            // mismatch would contradict the property that makes mixed
            // workspaces possible in the first place.
            //
            // Considered and NOT taken: grouping flavors into directories for
            // conformity now that multiple workspaces exist. It would buy
            // tidiness at the cost of flexibility and orthogonality, so it is
            // recorded here as a road not taken rather than a backlog item.
            std::cout << "  FLAVOR: " << trim_copy(t.substr(7)) << "\n";
        } else if (to_lower(t).rfind("dbfroot ", 0) == 0) {
            // v3 self-locating roots (owner suggestion 2026-08-11): the
            // posture carries where its tables live. Applied to THIS load's
            // resolution only -- global SETPATH slots are never mutated.
            rootDbf = fs::path(trim_copy(t.substr(8)));
            std::cout << "  DBFROOT: " << s8(rootDbf) << "\n";
        } else if (to_lower(t).rfind("idxroot ", 0) == 0) {
            rootIdx = fs::path(trim_copy(t.substr(8)));
            std::cout << "  IDXROOT: " << s8(rootIdx) << "\n";
        } else if (to_lower(t).rfind("lmdbroot ", 0) == 0) {
            // Recorded + echoed; application is chartered (disk-only rule).
            std::cout << "  LMDBROOT: " << trim_copy(t.substr(9)) << " (recorded, not applied)\n";
        } else if (to_lower(t).rfind("wsid ", 0) == 0) {
            // Instance identity line (owner rule 2026-08-11): carrier-flavored
            // unique id. Informational on load; the version line above still
            // governs parsing.
            std::cout << "  WSID: " << trim_copy(t.substr(5)) << "\n";
        } else if (to_lower(t).rfind("cursor ", 0) == 0) {
            // v3 session state: restore the physical recno (GPS anchor).
            // Emitted after AREA/REL lines, so the area is already open.
            // R130: the number on this line is the KEY an AREA line above
            // declared, not an engine slot. Translate or refuse -- a CURSOR
            // applied to an untranslated number is a WRITE into whichever
            // workspace happens to hold that slot.
            int key = -1; std::uint64_t rn = 0;
            std::istringstream cs(t.substr(7)); cs >> key >> rn;
            const int n = (key >= 0 && key < xbase::MAX_AREA)
                        ? slot_of_key[static_cast<std::size_t>(key)]
                        : -1;
            if (n >= 0 && rn > 0) {
                try {
                    xbase::DbArea& A = get_area_0based(n);
                    if (area_open(A) && A.gotoRec64(rn)) { A.readCurrent(); ++cursor_count; }
                } catch (...) {}
            } else if (rn > 0) {
                ++cursor_unmapped;
            }
        } else if (to_lower(t).rfind("current ", 0) == 0) {
            // v3 session state: the selected area, applied after the loop.
            // R130: same translation as CURSOR. AND THIS LINE CAN LEGITIMATELY
            // NAME A KEY THIS POSTURE DOES NOT HAVE: workspace_save_to_string()
            // filters every AREA and every CURSOR through sc.contains(area0)
            // and then emits CURRENT from eng->currentArea() with NO scope
            // check, so a scoped save taken while the engine sat in another
            // workspace writes that foreign slot number into the file. An
            // unmappable CURRENT is therefore IGNORED and REPORTED, never
            // guessed at -- guessing would select somebody else's area.
            int key = -1;
            std::istringstream cs(t.substr(8)); cs >> key;
            const int n = (key >= 0 && key < xbase::MAX_AREA)
                        ? slot_of_key[static_cast<std::size_t>(key)]
                        : -1;
            if (n >= 0) pending_current = n;
            else current_unmapped = true;
        } else if (to_lower(t).rfind("key ", 0) == 0) {
            // AIF-074 P1.1: KEY <table> <field> UNIQUE|PRIMARY -> unique_reg.
            std::string body = trim_copy(t.substr(4));
            std::istringstream ks(body);
            std::string tbl, fld, kind;
            ks >> tbl >> fld >> kind;
            if (tbl.empty() || fld.empty()) {
                std::cout << "  ! KEY skipped (bad syntax): " << body << "\n";
            // R130 + AIF-137: scoped. This is a WRITE (set_unique_field /
            // set_primary_field), and the unscoped resolver returns the LOWEST
            // engine slot holding the name across EVERY workspace -- so under
            // an additive LOAD a posture's KEY line would stamp a unique-key
            // declaration onto another workspace's same-named table. Masked
            // until now only because the close above emptied the session.
            } else if (xbase::DbArea* ka = cli::find_open_area_in_workspace_ci(
                           tbl, xbase::workspace::current_handle(),
                           "WORKSPACE LOAD KEY")) {
                const bool is_primary = (to_lower(kind) == "primary");
                // AIF-184 P4 (R-f): where the table's database holds UNIQUE
                // durably, the catalog wins; a KEY line it does not agree with
                // is reported and not applied.
                if (!is_primary && dottalk::constraints::rules::own_database_is_catalog(*ka)) {
                    std::string F = fld;
                    std::transform(F.begin(), F.end(), F.begin(),
                                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
                    const auto held = dottalk::constraints::rules::unique_fields_for_area(*ka);
                    if (std::find(held.begin(), held.end(), F) == held.end()) {
                        std::cout << "  ~ KEY: " << tbl << "." << fld
                                  << " UNIQUE in the posture is not in the database's catalog; "
                                     "the catalog wins (not applied)\n";
                        continue;
                    }
                }
                unique_reg::set_unique_field(*ka, fld, true);
                if (is_primary) unique_reg::set_primary_field(*ka, fld);
                std::cout << "  KEY: " << tbl << "." << fld
                          << (is_primary ? " PRIMARY" : " UNIQUE") << "\n";
            } else {
                std::cout << "  ! KEY skipped (table not open): " << tbl << "\n";
            }
        } else if (schemaVersion >= 4 &&
                   dottalk::dtschema::parse_kind_line(t) != dottalk::dtschema::Kind::None) {
            // DTSCHEMA 4 line two: KIND DEFINITION | KIND SESSION (validated
            // with the header, before anything was closed).
        } else {
            std::cout << "  ~ Unknown line (ignored): " << t << "\n";
        }
    }

    // v3 session state: the saved selection outranks normalization; the
    // final refresh below then slaves children to the RESTORED parents
    // (refresh-driven house semantic), completing "resume exactly here".
    if (pending_current >= 0) (void)select_engine_area(pending_current);
    else normalize_selected_area_after_workspace_change();

    std::cout << "WORKSPACE LOAD: restored " << area_count << " area(s)";
#if HAVE_RELATIONS
    std::cout << " and " << relation_count << " relation(s)";
    if (relation_rejected_count > 0) {
        std::cout << " (" << relation_rejected_count << " rejected)";
    }
#else
    std::cout << " (relations: stubbed)";
#endif
    if (cursor_count > 0) std::cout << " (+ " << cursor_count << " cursor(s))";
    if (view_count > 0) std::cout << " (+ " << view_count << " view(s))";
    std::cout << ".\n";

    // R130: WHAT IT DID THAT THE POSTURE DOES NOT SAY, IT SAYS. A load that
    // silently re-points the numbers a user reads in their own file is a load
    // whose next SELECT surprises them. Same rule R128's OPEN follows for its
    // already-open and contiguity reports.
    if (keys_remapped > 0) {
        std::cout << "WORKSPACE LOAD: " << keys_remapped
                  << " table(s) landed at an engine slot other than the number "
                     "recorded in the posture. The posture's AREA numbers are "
                     "KEYS, not addresses (R130); use WORKSPACE REGISTRY to see "
                     "where they are.\n";
    }
    if (broke_contiguity_any) {
        std::cout << "WORKSPACE LOAD: this workspace's run of areas is no longer "
                     "contiguous; the allocator took the lowest free slot instead.\n";
    }
    if (cursor_unmapped > 0) {
        std::cout << "WORKSPACE LOAD: " << cursor_unmapped
                  << " CURSOR line(s) named an area this posture never restored; "
                     "ignored rather than applied to whatever holds that slot.\n";
    }
    if (current_unmapped) {
        std::cout << "WORKSPACE LOAD: the posture's CURRENT line named an area it "
                     "never restored, so the selection was left alone. A scoped "
                     "SAVE can write a CURRENT from outside its own scope.\n";
    }
    // WORKSPACE LOAD is a structural lifecycle operation: areas and
    // optional relations have now been fully restored. Refresh only after
    // the complete load so relation caches do not see a half-built state.
    relations_boot::retry_pending_autoload();
    refresh_relations_if_enabled_safe();
}

static void workspace_load_from_file(const fs::path& file, bool allowPartial = false) {
    fs::path inPath = resolve_workspace_file_path(file, false);

    std::ifstream in(inPath, std::ios::binary);
    if (!in.good()) {
        std::cout << "WORKSPACE LOAD: cannot read file: " << s8(inPath) << "\n";
        return;
    }

    workspace_load_from_stream(in, s8(inPath), allowPartial);
}

// ===================== AIF-070 M2: the memo carrier =========================
// One format, two carriers: the .dtschema text from workspace_save_to_string()
// is stored byte-exact in a memo field of the WORKSPACES catalog (X64 table
// in the workspaces root, standalone DbArea -- deliberately OUTSIDE the work
// areas so saving never disturbs the state being saved; the bbs_store
// pattern). Oracle gate: every memo save is immediately read back and
// byte-compared against the serialized string -- mismatch is a loud hard
// fail. History is append-only (owner ruling D4): a re-save marks the prior
// live row SUPERSEDED=1 and appends a fresh row. Attribution is mandatory
// (AIF-075): AUTHOR records current_member id/kind. DBF_ROOT/IDX_ROOT record
// the SET PATH env active at save time, because .dtschema payloads are
// root-relative by design -- a snapshot declares its own preconditions
// (lesson measured 2026-08-11: a load under the wrong roots resolves 0/58).

namespace ws_memo {

static fs::path catalog_dir() {
    // The same root WORKSPACE SAVE files land in (owner ruling D2).
    return resolve_workspace_file_path(fs::path("_probe"), true).parent_path();
}
static fs::path catalog_path() { return catalog_dir() / "WORKSPACES.dbf"; }

// RAII whole-table lock; the bbs_store idiom (cross-process FLOCK,
// pid-stamped, stale-owner recovering). Appends grow the header, so
// whole-table granularity is correct.
// OI-043, 2026-09-19: REBUILT ON THE SHARED FENCE, keeping this type's own
// interface so no caller changes.
//
// What stood here was a THIRD hand-written copy of the table-lock protocol --
// cmd_commit.cpp had one, cmd_workspace.cpp had one, this file had one -- which
// is the shape that ends with two of them disagreeing. The shared guard now
// lives in include/cli/append_fence.hpp and this is a thin wrapper over it.
//
// AND THE COPY HAD A LATENT BUG THE SHARED ONE DOES NOT. `held =
// try_lock_table(...)` is TRUE when this process ALREADY held the lock, because
// the lock is re-entrant for its own owner by design -- so the destructor would
// RELEASE A FENCE THIS SCOPE DID NOT TAKE, tearing down an enclosing holder's
// protection. Nothing nests these locks today, so it never fired; it was a
// defect waiting for the first caller that nested them. cli::fence::TableFence
// asks who holds the lock before taking it and releases only what it acquired.
struct WsLock {
    cli::fence::TableFence fence;
    WsLock(xbase::DbArea& area, std::string& err) : fence(area) {
        if (!fence.ready && err.empty())
            err = "WORKSPACE MEMO: catalog busy (locked by another process)" + (fence.error.empty() ? std::string() : ": " + fence.error);
    }
    explicit operator bool() const { return fence.ready; }
    WsLock(const WsLock&) = delete;
    WsLock& operator=(const WsLock&) = delete;
};

static bool set_by_name(xbase::DbArea& a, const char* col, const std::string& v, std::string& err) {
    const int i = fields::findFieldCI(a, col);   // 0-based; -1 = missing
    if (i < 0) { err = std::string("WORKSPACE MEMO: catalog missing column ") + col; return false; }
    if (!a.set(i + 1, v)) { err = std::string("WORKSPACE MEMO: cannot set ") + col; return false; }
    return true;
}
static std::string get_by_name(const xbase::DbArea& a, const char* col) {
    const int i = fields::findFieldCI(a, col);
    return i >= 0 ? a.get(i + 1) : std::string();
}

static std::string now_stamp() {
    std::time_t t = std::time(nullptr);
    char buf[20] = {0};
    std::tm tmv{};
#if defined(_WIN32)
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tmv);
    return buf;
}

static std::string author_stamp() {
    std::uint64_t id = 0; int kind = 0;
    try { dottalk::identity::current_member(id, kind); } catch (...) {}
    return "member#" + std::to_string(id) + "/kind" + std::to_string(kind);
}

static bool ensure_catalog(std::string& err) {
    std::error_code ec;
    if (fs::exists(catalog_path(), ec)) return true;
    fs::create_directories(catalog_dir(), ec);

    // Catalog v2 (owner design session 2026-08-11): single-key identity
    // (WS_NAME is the human handle -- NO composite keys, owner ruling),
    // WS_ID surrogate for machine identity + PREV_ID lineage chains,
    // dimensions as queryable attributes, FMT for future payload kinds
    // (DTSHEMA 2 today, MINIDB later), DEPTH/SELF_REF as the recursion
    // guard's declaration half, budget fields for hydration admission.
    // PAYLOAD_SHA / EST_HYD_B / VERIFIED_AT / dimension fields are created
    // now and populated by later milestones -- an empty column is a
    // chartered claim, same rule as the public status board.
    //
    // TWO OF THOSE CLAIMS HAVE SINCE BEEN PAID, and this comment is corrected
    // in place rather than left to be read as current: EST_HYD_B is written for
    // MINIDB payloads (AIF-120 R103) and PAYLOAD_SHA is written for every
    // payload (owner, 2026-10-13). VERIFIED_AT is still a claim, and the verb
    // it names still does not exist.
    //
    // ROWS WRITTEN BEFORE THOSE DATES ARE NOT BACKFILLED, deliberately. A blank
    // PAYLOAD_SHA means "this row's identity was never recorded", which is
    // true; a value computed today would assert the row was identified when it
    // was not, and would do it by rewriting the lineage the column exists to
    // make trustworthy. Backfill, if it is ever wanted, is a separate verb with
    // its own ruling -- not a side effect of opening the catalog.
    std::vector<xbase::dbf_create::FieldSpec> f;
    auto C = [&](const char* n, std::uint32_t len) {
        xbase::dbf_create::FieldSpec s; s.name = n; s.type = 'C'; s.len = len; s.dec = 0;
        f.push_back(s);
    };
    auto N = [&](const char* n, std::uint32_t len) {
        xbase::dbf_create::FieldSpec s; s.name = n; s.type = 'N'; s.len = len; s.dec = 0;
        f.push_back(s);
    };
    N("WS_ID", 10);        // unique auto-id (see allocation note in save_to_memo)
    C("WS_NAME", 32);      // THE key: the human handle you load by
    C("SCHEMA_NAME", 64);  // dimension: "My Community College" (M2 populates)
    C("FLAVOR", 8);        // dimension: X64/X32/VFP/REF (M2 populates)
    C("OS_COMPAT", 8);     // dimension: ALL/WIN/POSIX/MAC -- a CLAIM, not a partition
    C("FMT", 12);          // payload format tag: "DTSCHEMA 4" (was "DTSHEMA 2/3"), "MINIDB 1", "BIRTH 1"
    C("PAYLOAD_SHA", 64);  // SHA-256 hex of the payload AS WRITTEN -- written
                           // since 2026-10-13. 64 == crypto_hash_sha256 hex.
                           // Integrity today; content identity is what it is
                           // FOR, and cycle detection by identity is the half
                           // still unbuilt (SELF_REF is the declaration half).
    N("SIZE_B", 12);       // payload bytes (populated now)
    N("EST_HYD_B", 12);    // estimated hydrated bytes (chartered; budget input)
    N("MAX_AREAS", 4);     // areas the posture opens (populated now; admission input)
    N("DEPTH", 2);         // MANDATORY recursion declaration: 0 = leaf posture
    C("SELF_REF", 1);      // payload references a workspace catalog (T/F)
    N("PREV_ID", 10);      // lineage: WS_ID of the row this save superseded (0 = first)
    C("SUPERSEDED", 1);
    C("SAVED_AT", 19); C("AUTHOR", 48);
    C("DBF_ROOT", 180); C("IDX_ROOT", 180);
    C("VERIFIED_AT", 19);  // last oracle re-verification (chartered; WORKSPACE VERIFY)
    // Memo token field: the canonical x64/DTX token is 16-char hex
    // (src/memo/memo_ref.cpp). len=10 (classic dBASE convention) TRUNCATED
    // the token and broke fresh-session reads -- measured 2026-08-11.
    { xbase::dbf_create::FieldSpec m; m.name = "SNAPSHOT"; m.type = 'M'; m.len = 16; m.dec = 0; f.push_back(m); }

    // AIF-078 / R135, added 2026-08-31 (owner: "two columns", "cheap to have
    // both"). DEPTH above is a property of the PAYLOAD -- how deeply the saved
    // thing nests BELOW itself. These two are properties of the WORKSPACE --
    // where it sits in the containment tree. One column answering both
    // questions is what depth_of()'s corrected comment describes.
    //
    // PARENT_ID carries the parent's DURABLE id (R135: a composition inherits
    // durability and never confers it), never a session handle, which is
    // monotonic-within-session and would name something else next launch.
    // 0 = a root.
    //
    // TREE_DEPTH is DERIVABLE from PARENT_ID by walking rows, so it is a STAMP
    // and not an authority (R135 rung 3): written from the single source at
    // save time, never by hand. It exists because the catalog is read WITHOUT
    // hydrating, where the runtime tree does not exist to walk.
    //
    // DECLARED LAST, AFTER THE MEMO FIELD, ON PURPOSE. The one existing
    // catalog is converted by FIELDMGR APPEND, which adds at the END of the
    // table. Declaring them anywhere else would give a converted catalog and a
    // freshly created one DIFFERENT FIELD ORDER for the same schema. Nothing
    // reads this table by offset today -- everything goes through
    // findFieldCI -- but something did once, and it "produced nonsense on the
    // first try" because the X64M metadata block shifts every offset after it.
    // Same layout in both catalogs costs one comment and removes the class.
    N("PARENT_ID", 10);    // durable WS_ID of the containing workspace; 0 = root
    N("TREE_DEPTH", 2);    // stamped from the parent chain; derivable from PARENT_ID

    // Two name planes: physical descriptors planned like every x64 create.
    std::vector<std::string> names; names.reserve(f.size());
    for (const auto& s : f) names.push_back(s.name);
    const auto plans = xbase::field_name_policy::plan_x64_unique_fallback(names);
    for (std::size_t k = 0; k < f.size() && k < plans.size(); ++k)
        f[k].descriptor_name = plans[k].descriptor_name;

    return xbase::dbf_create::create_dbf(s8(catalog_path()), f,
                                         xbase::dbf_create::Flavor::X64, err);
}

static bool open_catalog(xbase::DbArea& a, std::string& err) {
    if (!ensure_catalog(err)) return false;
    try { a.open(s8(catalog_path())); }
    catch (const std::exception& e) { err = std::string("WORKSPACE MEMO: cannot open catalog: ") + e.what(); return false; }

    // v1-catalog guard: a WORKSPACES.dbf without WS_ID predates the v2
    // schema (2026-08-11). Refuse LOUDLY rather than mis-populate.
    //
    // ITS ORIGINAL REASON EXPIRED 2026-08-31 AND IS CORRECTED RATHER THAN LEFT
    // TO MISLEAD. This comment used to end "the no-ALTER-add-field gap means we
    // cannot upgrade in place yet." There is no such gap now: FIELDMGR APPEND
    // added PARENT_ID and TREE_DEPTH to this very catalog in place the same
    // day, runtime-proven, with all 20 original column hashes identical and the
    // memo sidecar byte-untouched.
    //
    // THE GUARD STAYS ANYWAY, on a better reason: a pre-v2 catalog is missing
    // WS_ID, which is the DURABLE IDENTITY every other column hangs off (R135
    // rung 2), and an in-place add would give every existing row a blank or
    // invented one. Adding a column is cheap; inventing an identity is not.
    // Recorded because a stale justification talks the next reader out of
    // something they can now do -- and this one would have.
    if (fields::findFieldCI(a, "WS_ID") < 0) {
        err = "WORKSPACE MEMO: catalog at " + s8(catalog_path()) +
              " is pre-v2 (no WS_ID). Remove WORKSPACES.* in the workspaces "
              "root and re-save; the catalog self-creates with the v2 schema.";
        a.close();
        return false;
    }

    // Declaration half of "use unique auto-id" (owner pointer: see
    // cmd_setunique.cpp): register WS_ID as the PRIMARY unique field in the
    // house uniqueness registry. VALIDATE UNIQUE can then police the catalog
    // like any other table, and the workspace serializer emits it as a
    // KEY line automatically. Generation half lives in save_to_memo.
    unique_reg::set_unique_field(a, "WS_ID", true);
    unique_reg::set_primary_field(a, "WS_ID");

    std::string merr;
    if (!cli_memo::memo_auto_on_use(a, s8(catalog_path()), true, merr)) {
        err = "WORKSPACE MEMO: memo sidecar: " + merr;
        a.close();
        return false;
    }
    return true;
}

// ---- MINIDB: the payload IS the database (AIF-070's chartered destination) --
// Until now a memo carried a POSTURE -- which tables, which orders, which
// relations -- and the tables themselves stayed on disk. A MINIDB payload
// carries the posture AND the table bytes, so a whole small database lives
// inside one memo field of another database. Container, length-prefixed so
// binary sections need no escaping (the memo store is payload-agnostic --
// runtime-proven by the zoo harness on embedded NULs and high bytes):
//
//   MINIDB 1\n
//   POSTURE <len>\n<posture text bytes>
//   FILE <len> <relative-path>\n<file bytes>
//   ...
//   END\n
//
// Reads go through a residence-aware reader: a table already living in the
// RAM VFS is read from ramfs, not the OS, so a RAM session can save its whole
// working set into a memo -- the owner's "save the state in the memo when we
// close". Paths are stored RELATIVE (basename, indexes/basename) so a payload
// carries no machine-specific location.
static bool read_all_bytes(const fs::path& p, std::string& out) {
    const std::string sp = s8(p);
    if (xbase::ramfs::is_virtual(sp) && xbase::ramfs::exists(sp)) {
        auto in = xbase::ramfs::open(sp, /*create*/false);
        if (!in) return false;
        std::ostringstream ss; ss << in->rdbuf(); out = ss.str();
        return true;
    }
    std::ifstream in(p, std::ios::binary);
    if (!in.good()) return false;
    std::ostringstream ss; ss << in.rdbuf(); out = ss.str();
    return true;
}

// ---- AIF-184 P3: field rules ride with the tables (R-n) -------------------
// A MINIDB is a database, so it carries its own rules: schemas/SYSRULE.dbf and
// schemas/SYSRULEBIND.dbf, DERIVED at save -- every live binding of an
// in-scope table and every rule those bindings name, flattened (a definition
// inherited from an enclosing database is copied in, ORIGIN naming its folder),
// no history. A RAM table resolves its rules SEALED: only against a schemas
// folder in the VFS (rule_catalog.cpp), so the carried pair is its only source.
// The pair is built in a scratch folder on disk with the ordinary catalog
// writer and read back as bytes, so the container holds exactly what a disk
// catalog holds. No binding in scope -> no members, exactly as before P3.
struct RuleMember { std::string name; std::string bytes; };

static bool derive_rule_members(const std::vector<dottalk::constraints::rules::write::FlatSource>& tables,
                                std::vector<RuleMember>& out, std::string& err) {
    namespace rw = dottalk::constraints::rules::write;
    out.clear();
    std::error_code ec;
    fs::path base = fs::temp_directory_path(ec);
    if (ec) base = fs::current_path();
    const fs::path scratch = base / ("dottalk_rules_" + std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    const fs::path schemas = scratch / "schemas";
    fs::create_directories(schemas, ec);
    if (ec) { err = "cannot create scratch folder " + s8(schemas) + ": " + ec.message(); return false; }
    rw::Report rep;
    const bool ok = rw::derive_flat_catalog(tables, s8(schemas), rep, err);
    for (const auto& n : rep.notes) std::cout << "  ~ RULES: " << n << "\n";
    if (ok && rep.bindings_written > 0) {
        for (const char* name : {"SYSRULE.dbf", "SYSRULEBIND.dbf"}) {
            RuleMember m; m.name = name;
            std::ifstream in(schemas / name, std::ios::binary);
            if (!in.good()) { err = std::string("cannot read derived ") + name; break; }
            std::ostringstream ss; ss << in.rdbuf(); m.bytes = ss.str();
            out.push_back(std::move(m));
        }
        if (err.empty()) {
            std::cout << "  RULES: carrying " << rep.rules_written << " rule(s), "
                      << rep.bindings_written << " binding(s)\n";
        }
    }
    dottalk::constraints::rules::invalidate_cache();
    fs::remove_all(scratch, ec);
    return ok && err.empty();
}

// DQ-0155 (owner ruling 2026-12-19 PT, "build keys when saving"): a MINIDB
// carries every CDX member WITH its keys. A CDX built under the LMDB backend
// keeps its keys in the LMDB env, which an image does not carry (LMDB is for
// disks), so the container alone restores as tags with no keys; and a RAM
// CDX edited since its last build carries a stale order. Build the native
// CDX-V64 keys (RUN8 payloads) from the live table into a scratch copy of the
// container with the existing RAM CDX builder, CdxNativeBackend::rebuild,
// unchanged, and carry that copy. The source container is never written.
// When the builder cannot serve a tag (it keys on a single field), the
// container is carried as it is, and the restored order scans (DQ-0154).
static bool carried_cdx_with_keys(xbase::DbArea& A, const fs::path& cdx, std::string& out) {
    std::string bytes;
    if (!read_all_bytes(cdx, bytes)) return false;
    static std::atomic<unsigned> serial{0};
    std::error_code ec;
    const fs::path scratch = fs::temp_directory_path(ec) /
        ("dottalk-minidb-cdx-" + std::to_string(static_cast<unsigned long long>(
            std::chrono::steady_clock::now().time_since_epoch().count())) + "-" +
         std::to_string(serial++) + ".cdx");
    if (ec) return false;
    {
        std::ofstream o(scratch, std::ios::binary | std::ios::trunc);
        if (!o.good()) return false;
        o.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        if (!o.good()) { o.close(); fs::remove(scratch, ec); return false; }
    }
    bool ok = false;
#if DOTTALK_HAS_XINDEX
    try {
        xindex::CdxNativeBackend builder(A, s8(scratch));
        builder.rebuild();
        builder.close();
        ok = read_all_bytes(scratch, out);
    } catch (...) {
        ok = false;
    }
#else
    (void)A;  // index engine NONE: no CDX builder, images carry no keys
#endif
    fs::remove(scratch, ec);
    return ok;
}

static fs::path rule_dir_for_area(const xbase::DbArea& A) {
    if (!A.dbfDir().empty()) return fs::path(A.dbfDir());
    return fs::path(A.filename()).parent_path();
}

static std::string build_minidb_container(const std::string& posture, const SaveScope& scope,
                                          std::size_t& files_out,
                                          std::uint64_t& bytes_out) {
    // The same scope must govern both AREA declarations and carried bytes.
    // Build before touching catalog lineage: an unreadable member is a failed
    // save, not a successful image with missing data. Keep flat names where
    // possible and give collisions a per-area directory. Posture paths must
    // name those exact members, including tables outside the current DBF root.
    std::string members;
    std::map<std::string, std::string> sources, destinations;
    std::map<int, std::pair<std::string, std::string>> area_paths;
    files_out = 0; bytes_out = 0;
    auto add = [&](const fs::path& src, std::string rel, int area0, const std::string* supplied = nullptr) {
        std::string source = s8(fs::absolute(src).lexically_normal());
#if defined(_WIN32)
        source = to_lower(source);
#endif
        if (auto found = sources.find(source); found != sources.end()) return found->second;
        if (destinations.count(to_lower(rel))) {
            const bool index = rel.rfind("indexes/", 0) == 0;
            rel = (index ? "indexes/" : "") + std::string("area-") + std::to_string(area0) + "/" + s8(src.filename());
        }
        if (destinations.count(to_lower(rel))) throw std::runtime_error("MINIDB member collision: " + rel);
        std::string bytes;
        if (supplied) bytes = *supplied;
        else if (!read_all_bytes(src, bytes)) throw std::runtime_error("MINIDB cannot read " + s8(src));
        members += "FILE " + std::to_string(bytes.size()) + " " + rel + "\n";
        members += bytes;
        sources.emplace(source, rel); destinations.emplace(to_lower(rel), source);
        ++files_out; bytes_out += bytes.size();
        return rel;
    };

    for (int area0 = 0; area0 < xbase::MAX_AREA; ++area0) {
            xbase::DbArea& A = get_area_0based(area0);
            if (!area_open(A) || !scope.contains(area0)) continue;
            const fs::path dbf(A.filename());
            const auto table_path = add(dbf, s8(dbf.filename()), area0);
            std::string index_path = "none";
            const std::string idx = getOrderNameSafe(A);
            if (!idx.empty() && to_lower(idx) != "none") {
                const fs::path ip(idx);
                // Index edits live in the session until a save; write them to
                // the container before its bytes are captured (as memo flush does).
                std::string ierr;
                if (!save_pending_index_edits(A, ierr))
                    throw std::runtime_error("MINIDB cannot save index " + s8(ip) + ": " + ierr);
                std::string keyed;
                const bool is_cdx = to_lower(s8(ip.extension())) == ".cdx";
                const bool built = is_cdx && carried_cdx_with_keys(A, ip, keyed);
                index_path = add(ip, "indexes/" + s8(ip.filename()), area0, built ? &keyed : nullptr).substr(8);
            }
            area_paths.emplace(area0, std::make_pair(table_path, index_path));
            // Memo sidecar carriage, landed 2026-08-12. CITATION CORRECTED
            // 2026-08-30: this named AIF-108, a TEST-DESIGN lane chartered
            // "NO engine change proposed" and asleep until 2026-09-29
            // (OI-021). The owning lane is AIF-120, which is where the
            // hydration findings are recorded; "bypass-ledger member 1" is
            // cited four times with no member 2 and no ledger document.
            // The attached backend names its own file -- no extension
            // guessing. flush() first: DTX I/O buffers and BYPASSES the
            // ramfs, so the bytes live on the real
            // disk under the mount dir and must be made current before
            // capture. read_all_bytes() handles the residence split already:
            // is_virtual(path) is true under the mount but exists() in the
            // VFS is false for a DTX, so it falls through to the OS read.
            if (auto* ms = cli_memo::memo_backend_for(A); ms && ms->is_open()) {
                if (!ms->flush().ok) throw std::runtime_error("MINIDB cannot flush memo " + ms->path());
                const fs::path mp(ms->path());
                if (!mp.empty()) add(mp, s8(fs::path(table_path).parent_path() / mp.filename()), area0);
            }
    }
    {
        // AIF-184 P3: the in-scope tables' rules, as schemas/ members.
        std::vector<dottalk::constraints::rules::write::FlatSource> rsrc;
        for (int area0 = 0; area0 < xbase::MAX_AREA; ++area0) {
            xbase::DbArea& A = get_area_0based(area0);
            if (!area_open(A) || !scope.contains(area0)) continue;
            rsrc.push_back({dottalk::constraints::rules::table_name_for_area(A), s8(rule_dir_for_area(A))});
        }
        std::vector<RuleMember> rm; std::string rerr;
        if (!derive_rule_members(rsrc, rm, rerr))
            throw std::runtime_error("MINIDB cannot carry the field rules: " + rerr);
        for (const auto& m : rm) {
            const std::string rel = "schemas/" + m.name;
            if (destinations.count(to_lower(rel))) throw std::runtime_error("MINIDB member collision: " + rel);
            members += "FILE " + std::to_string(m.bytes.size()) + " " + rel + "\n";
            members += m.bytes;
            destinations.emplace(to_lower(rel), "derived");
            ++files_out; bytes_out += m.bytes.size();
        }
    }
    std::istringstream input(posture); std::string line, portable;
    while (std::getline(input, line)) {
        if (line.rfind("AREA ", 0) == 0) {
            std::istringstream key(line.substr(5)); int area0 = -1; key >> area0;
            const auto& paths = area_paths.at(area0);
            auto replace = [&](const std::string& field, const std::string& value) {
                const auto start = line.find(" | " + field);
                if (start == std::string::npos) throw std::runtime_error("MINIDB missing posture field " + field);
                const auto begin = start + 3 + field.size(), end = line.find(" | ", begin);
                line.replace(begin, end == std::string::npos ? std::string::npos : end - begin, value);
            };
            replace("dbf=", paths.first); replace("index=", paths.second);
        }
        portable += line + "\n";
    }
    return "MINIDB 1\nPOSTURE " + std::to_string(portable.size()) + "\n" + portable + members + "END\n";
}

// ---------------------------------------------------------------------------
// AIF-078 D10.2 -- ONE scan, ONE allocator, shared by every catalog writer.
//
// Until 2026-08-23 this loop lived inline in save_to_memo, and SAVE was the
// only writer, so "where a WS_ID comes from" and "where a save supersedes its
// predecessor" were the same fifteen lines and could not disagree with each
// other. D10.1 adds a SECOND writer -- WORKSPACE NEW's birth row -- and two
// copies of an allocator is precisely how max+1 drifts. So the scan is lifted
// out whole and both writers call it under the same FLOCK. Same discipline as
// the one relation resolver and the one workspace field parser: the way two
// things cannot disagree is that there is only one of them.
//
// The scan is now PURE. It REPORTS the prior live row instead of superseding
// it in passing, because DESTROY (D10.3) must supersede a live row WITHOUT
// writing a replacement, and a scan that supersedes as a side effect cannot
// serve that caller.
struct WsChainLink {
    std::uint64_t id;
    std::uint64_t prev;
    std::uint64_t parent;   // PARENT_ID as stored; 0 = none declared, or a SAVE row
    bool          live;     // SUPERSEDED is not "1"
    std::string   name;     // WS_NAME, trimmed, for messages
};

struct WsCatalogScan {
    std::uint64_t max_id   = 0;    // highest WS_ID present; max_id + 1 is next
    std::uint64_t live_id  = 0;    // WS_ID of this name's live row (0 = none)
    std::int32_t  live_rec = -1;   // its physical recno, for the caller to act on
    std::vector<WsChainLink> links;  // every row's (WS_ID -> PREV_ID), for chain_root

    // AIF-078 (2026-08-24, steward ruling "A -- flag, never pack"). EVERY
    // physical recno carrying this WS_NAME, live or superseded, in physical
    // order. PURGE needs the whole chain, and it must agree with DESTROY about
    // which rows belong to a name -- so it reads that answer off the SAME scan
    // rather than re-deriving the predicate. Two copies of "which rows are
    // this workspace's" is how they come to disagree.
    std::vector<std::int32_t> name_recs;
};

static WsCatalogScan scan_catalog(xbase::DbArea& a, const std::string& name) {
    WsCatalogScan s;
    const std::uint64_t n = a.recCount64();
    for (std::uint64_t r = 1; r <= n; ++r) {
        try {
            a.gotoRec(static_cast<int32_t>(r)); a.readCurrent();
            const std::uint64_t rid =
                std::strtoull(trim_copy(get_by_name(a, "WS_ID")).c_str(), nullptr, 10);
            const std::uint64_t pid =
                std::strtoull(trim_copy(get_by_name(a, "PREV_ID")).c_str(), nullptr, 10);
            if (rid > s.max_id) s.max_id = rid;
            if (rid != 0) {
                s.links.push_back(WsChainLink{
                    rid, pid,
                    std::strtoull(trim_copy(get_by_name(a, "PARENT_ID")).c_str(), nullptr, 10),
                    get_by_name(a, "SUPERSEDED") != "1",
                    trim_copy(get_by_name(a, "WS_NAME"))});
            }
            // Name comparison kept EXACTLY as the pre-D10 loop had it --
            // untrimmed, against the raw field -- because this half is
            // load-bearing for the append-history every save regression
            // depends on, and a refactor is not the place to change it.
            if (get_by_name(a, "WS_NAME") == name) {
                s.name_recs.push_back(static_cast<std::int32_t>(r));
                if (get_by_name(a, "SUPERSEDED") != "1") {
                    s.live_id  = rid;
                    s.live_rec = static_cast<std::int32_t>(r);
                }
            }
        } catch (...) {}
    }
    return s;
}

// D10.2: a workspace's durable identity is the ROOT of its PREV_ID chain --
// walk back until PREV_ID is 0 and that row's WS_ID is the workspace. Git's
// model, and the catalog was already three-quarters of the way there.
//
// The walk is BOUNDED by the number of rows scanned and ANNOUNCES when the
// bound is hit, rather than returning a plausible number in silence. That is
// the direct lesson of the relation depth cap, which was hardcoded twice and
// silent both times.
static std::uint64_t chain_root(const WsCatalogScan& s, std::uint64_t id) {
    std::uint64_t cur = id;
    for (std::size_t guard = 0; guard <= s.links.size(); ++guard) {
        if (cur == 0) return 0;
        std::uint64_t prev = 0;
        bool found = false;
        for (const auto& l : s.links) {
            if (l.id == cur) { prev = l.prev; found = true; break; }
        }
        if (!found) return cur;   // dangling PREV_ID: this is as far back as it goes
        if (prev == 0) return cur;  // PREV_ID 0 = first row of the chain
        cur = prev;
    }
    std::cout << "WORKSPACE: WS_ID lineage walk hit its bound of " << s.links.size()
              << " row(s) starting from WS_ID " << id
              << " -- the PREV_ID chain in the catalog contains a cycle. Reporting "
              << cur << " as the root; the catalog needs a look.\n";
    return cur;
}

// The live workspaces the CATALOG says are nested directly in `parent_root`,
// whether or not this session has declared them.
//
// xbase::workspace::children() answers for this session only. A child declared
// by another session is invisible to it, so DESTROY used to retire a parent
// whose child was still live, and the child came back with parent 0.
//
// A SAVE row leaves PARENT_ID blank on purpose (see save_to_memo), so a child
// that was saved after its birth carries its container on its chain ROOT.
static std::vector<WsChainLink> saved_children(const WsCatalogScan& s,
                                               std::uint64_t parent_root) {
    std::vector<WsChainLink> out;
    if (parent_root == 0) return out;
    for (const auto& l : s.links) {
        if (!l.live) continue;
        std::uint64_t parent = l.parent;
        const std::uint64_t root = chain_root(s, l.id);
        if (parent == 0) {
            for (const auto& b : s.links) {
                if (b.id == root) { parent = b.parent; break; }
            }
        }
        if (parent != 0 && root != parent_root && chain_root(s, parent) == parent_root) {
            out.push_back(l);
        }
    }
    return out;
}

// The refusal DESTROY and DELETE share. Empty = no live child is saved.
static std::string saved_children_refusal(const char* verb, const std::string& name,
                                          const std::vector<WsChainLink>& kids) {
    if (kids.empty()) return std::string();
    std::string m = std::string(verb) + ": refused -- the catalog holds " +
                    std::to_string(kids.size()) + " live workspace(s) nested in " + name +
                    " that this session has not declared:\n";
    for (const auto& k : kids) {
        m += "  name " + k.name + "  WS_ID " + std::to_string(k.id) + "\n";
    }
    m += "  Another session may be using them. Retire each one first with WORKSPACE NEW "
         "<name>, then WORKSPACE DESTROY <name>. Nothing was changed.";
    return m;
}

// D10.1 -- a workspace is born durable.
//
// Called by WORKSPACE NEW BEFORE the runtime handle exists, so a catalog that
// refuses leaves no half-born workspace behind. That ordering is
// WORKSPACE_WRITEBACK's gather-all-before-writing applied to creation, and it
// is why there is no rollback path here to get wrong.
//
// Two outcomes, and the second is not a fallback:
//
//   ADOPT -- the catalog already holds a LIVE chain under this name, so this
//   workspace keeps the identity that name already means. WS_NAME is THE key
//   by the owner's catalog-v2 ruling ("single-key identity -- NO composite
//   keys"), so minting a second id for the same name would manufacture, one
//   level up, exactly the ambiguity NAME_AMBIG exists to prevent.
//
//   BIRTH -- it does not, so write the birth row: WS_ID = max+1, PREV_ID = 0,
//   no payload. FMT reads "BIRTH 1" so the row is self-describing and the
//   catalog census can tell a birth from a save rather than inferring it.
// R137 (2026-08-31): containment is DECLARED, never inferred. The caller passes
// what it was TOLD -- `parent_ws_id` is the DURABLE id of a container named by
// an explicit UNDER, and 0 means "no container was declared". This function
// cannot work it out for itself and must not try: it runs BEFORE
// xbase::workspace::create(), so the runtime handle does not exist yet and
// there is nothing to ask. That ordering is why the parameter exists.
//
// `tree_depth` is the new node's distance from its root, which the caller can
// compute as depth_of(parent) + 1 before the child exists. It is a STAMP of a
// derivable value (R135 rung 3), written from the single source at write time,
// never by hand -- the defect DEPTH carried for 106 rows.
static bool ensure_durable_workspace(const std::string& name,
                                     std::uint64_t& ws_id_out,
                                     bool& adopted,
                                     std::string& err,
                                     std::uint64_t parent_ws_id = 0,
                                     int tree_depth = 0) {
    ws_id_out = 0;
    adopted   = false;

    xbase::DbArea a;
    if (!open_catalog(a, err)) return false;

    bool ok = false;
    {
        WsLock lk(a, err);
        if (!lk) { cli_memo::memo_auto_on_close(a); a.close(); return false; }

        const WsCatalogScan scan = scan_catalog(a, name);

        if (scan.live_id != 0) {
            ws_id_out = chain_root(scan, scan.live_id);
            adopted   = true;
            ok        = true;
        } else if (parent_ws_id != 0 &&
                   std::none_of(scan.links.begin(), scan.links.end(),
                                [&](const WsChainLink& l) {
                                    return l.live && chain_root(scan, l.id) == parent_ws_id;
                                })) {
            // The other half of the same race: another session retired the
            // parent after this one declared it. Asked under the FLOCK that
            // DESTROY also takes, so one of the two always sees the other.
            err = "WORKSPACE NEW: refused -- the parent workspace, WS_ID " +
                  std::to_string(parent_ws_id) +
                  ", is no longer live in the catalog. Another session may have "
                  "destroyed it.";
        } else {
            const std::uint64_t newId = scan.max_id + 1;
            (void)cli::fence::append_fenced(a);
            ok = set_by_name(a, "WS_ID",      std::to_string(newId), err)
              && set_by_name(a, "WS_NAME",    name, err)
              && set_by_name(a, "SCHEMA_NAME", name, err)
              && set_by_name(a, "FMT",        "BIRTH 1", err)
              && set_by_name(a, "OS_COMPAT",  "ALL", err)
              && set_by_name(a, "SIZE_B",     "0", err)
              && set_by_name(a, "MAX_AREAS",  "0", err)
              && set_by_name(a, "DEPTH",      "0", err)
              && set_by_name(a, "SELF_REF",   "F", err)
              && set_by_name(a, "PARENT_ID",  std::to_string(parent_ws_id), err)
              && set_by_name(a, "TREE_DEPTH", std::to_string(tree_depth), err)
              && set_by_name(a, "PREV_ID",    "0", err)
              && set_by_name(a, "SUPERSEDED", "0", err)
              && set_by_name(a, "SAVED_AT",   now_stamp(), err)
              && set_by_name(a, "AUTHOR",     author_stamp(), err)
              && set_by_name(a, "DBF_ROOT",   s8(dbf_root()), err)
              && set_by_name(a, "IDX_ROOT",   s8(idx_root()), err);
            if (ok) {
                a.writeCurrent();
                // DURABILITY COMMIT POINT, inside the FLOCK. writeCurrent()
                // ends in io().flush(), which reaches the OPERATING SYSTEM and
                // no further -- it survives a crash of this process and not a
                // power cut. This is the catalog: a registry other processes
                // read through a cross-process lock, so "the row is there" must
                // mean it is there after the machine comes back. One file, no
                // payload -- a BIRTH row carries no SNAPSHOT -- so there is no
                // ordering constraint here and one sync is the whole story.
                // A failed sync is REPORTED, never fatal: the row is already
                // written and correct, and refusing at this point would leave
                // the caller believing nothing happened when something did.
                {
                    std::string serr;
                    if (!xbase::durable_sync(s8(catalog_path()), &serr)) {
                        std::cout << "WORKSPACE: warning -- catalog written but not"
                                     " synced to durable media (" << serr << ")\n";
                    }
                }
                // Read the id back FROM THE FIELD, not from memory. A field
                // width truncated a memo token past a memory-ref oracle once
                // (2026-08-11) and WS_ID is N(10) carrying a value we intend
                // to persist relations against.
                const std::uint64_t back =
                    std::strtoull(trim_copy(get_by_name(a, "WS_ID")).c_str(), nullptr, 10);
                if (back != newId) {
                    err = "WORKSPACE NEW: birth row read back as WS_ID " +
                          std::to_string(back) + " after writing " +
                          std::to_string(newId) + ". Nothing is durable here.";
                    ok = false;
                } else {
                    ws_id_out = newId;
                }
            }
        }
    } // release FLOCK while the area is still open

    cli_memo::memo_auto_on_close(a);
    a.close();
    return ok;
}

// AIF-078 D10.3 -- the return leg of "born durable" (steward, 2026-08-23:
// "it is the same lane").
//
// A workspace born durable must be able to die durable, or birth rows pile up
// with nothing able to retire them -- WORKSPACE_SCOPE and WSMULTI mint two and
// three per run respectively, so "nothing retires them" is measured in rows per
// regression pass, not in theory.
//
// RETIREMENT IS SUPERSESSION, not deletion. The chain's live row is marked
// SUPERSEDED and no replacement is written, which makes the rule exactly:
//
//     A WORKSPACE EXISTS IFF ITS CHAIN HAS A LIVE ROW.
//
// That costs no schema change and no new flag, and it keeps SUPERSEDED with
// ONE meaning -- "this row is no longer the current state of that name" --
// which is true whether a newer save replaced it or nothing did. The history
// survives: every prior row is still there, still chained, still readable, so
// a destroyed workspace leaves a record of having existed rather than a hole.
//
// It is also what makes the discriminating spec possible. After a destroy the
// name has no live row, so the next WORKSPACE NEW finds nothing to adopt and
// mints a FRESH id -- and "the second WS_ID differs from the first" is a
// field-value comparison that can only pass if retirement actually happened.
static bool retire_durable_workspace(const std::string& name,
                                     std::uint64_t& retired_id,
                                     bool& had_row,
                                     std::string& err) {
    retired_id = 0;
    had_row    = false;

    xbase::DbArea a;
    if (!open_catalog(a, err)) return false;

    bool ok = false;
    {
        WsLock lk(a, err);
        if (!lk) { cli_memo::memo_auto_on_close(a); a.close(); return false; }

        const WsCatalogScan scan = scan_catalog(a, name);
        if (scan.live_rec < 0) {
            // No live row. NOT an error: a workspace can be runtime-only if it
            // predates D10.1, and a caller that has already checked its runtime
            // preconditions should not be blocked by the catalog having nothing
            // to say. Reported through had_row so the verb can say which
            // happened instead of implying a retirement that did not occur.
            ok = true;
        } else {
            retired_id = chain_root(scan, scan.live_id);
            err = saved_children_refusal("WORKSPACE DESTROY", name,
                                         saved_children(scan, retired_id));
            if (err.empty()) try {
                a.gotoRec(scan.live_rec); a.readCurrent();
                if (set_by_name(a, "SUPERSEDED", "1", err)) {
                    a.writeCurrent();
                    // Read the flag back FROM THE FIELD. A retirement that
                    // silently did not stick would leave the name adoptable,
                    // and the next NEW would hand a destroyed workspace's
                    // identity to a new one -- the worst failure this verb has.
                    a.gotoRec(scan.live_rec); a.readCurrent();
                    if (trim_copy(get_by_name(a, "SUPERSEDED")) == "1") {
                        had_row = true;
                        ok      = true;
                    } else {
                        err = "WORKSPACE DESTROY: the live catalog row for '" + name +
                              "' did not take SUPERSEDED. The workspace is NOT retired.";
                    }
                }
            } catch (const std::exception& e) {
                err = std::string("WORKSPACE DESTROY: catalog write failed: ") + e.what();
            }
        }
    } // release FLOCK while the area is still open

    cli_memo::memo_auto_on_close(a);
    a.close();
    return ok;
}

// ---------------------------------------------------------------------------
// A CATALOG-ONLY HEAD IS INVISIBLE TO DESTROY, AND THE REFUSAL SAID IT WRONG.
//
// DESTROY resolves its target through the RUNTIME registry, so a name holding a
// LIVE durable row with NO HANDLE in this session answers `no such workspace`.
// That sentence is true about the session and reads as false about the catalog,
// and the NAME RESOLUTION note at the top of this file has said so since
// 2026-08-30 without the code changing. Documenting it was not enough:
//
//   2026-08-30  WS_ID 269 name `dbf`, SUPERSEDED 0, left by an interactive run
//               -- DESTROY said no such workspace.
//   2026-08-24  the census found THIRTEEN such heads at once.
//   2026-09-06  an interactive paste minted WS_ID 280 name MWXORD; DESTROY
//               denied it existed while the row sat in WORKSPACES.dbf.
//
// Three sightings of one shape is not a documentation problem. This probe lets
// the REFUSAL CARRY THE REMEDY the contract already spells out, so the reader
// who checked the catalog first is told what to run instead of being sent to
// look for a bug that is not there.
//
// IT DECIDES WHAT TO PRINT AND NOTHING ELSE. Read-only, and it takes NO FLOCK,
// matching report_catalog(): the worst a racing writer can cost is one stale
// sentence in an error message, which is not worth serialising a refusal on.
//
// IT WILL NOT CREATE A CATALOG TO ANSWER A TYPO. open_catalog() calls
// ensure_catalog(), which MINTS WORKSPACES.dbf when it is absent -- acceptable
// on a write path that is about to need one, never on a refusal path where the
// user misspelled a name. The fs::exists guard is that whole argument.
//
// It answers only "is there a live row under this name". Adoption stays
// WORKSPACE NEW's job, because NEW is the step that gives the head the runtime
// handle DESTROY needs -- which is why the remedy is two verbs and not one.
// ---------------------------------------------------------------------------
static std::uint64_t catalog_live_head_id(const std::string& name) {
    std::error_code ec;
    if (!fs::exists(catalog_path(), ec)) return 0;

    std::string err;
    xbase::DbArea a;
    if (!open_catalog(a, err)) return 0;

    std::uint64_t id = 0;
    try {
        const WsCatalogScan scan = scan_catalog(a, name);
        if (scan.live_id != 0) id = chain_root(scan, scan.live_id);
    } catch (...) {
        id = 0;
    }

    cli_memo::memo_auto_on_close(a);
    a.close();
    return id;
}

// ---------------------------------------------------------------------------
// AIF-078 -- WORKSPACE DELETE (spelled PURGE until 2026-08-24; that alias is
// still accepted). Steward ruling 2026-08-24: "A -- flag, never
// pack." Design: claude/AIF078_DESIGN_WORKSPACE_PURGE.md.
//
// WHY IT NEVER PACKS, and this is the whole safety argument:
//
// WS_ID allocation is scan.max_id + 1, DERIVED by scanning the surviving rows
// (save_to_memo, below). Nothing persists a high-water mark. Physically remove
// the highest-numbered rows and the next WORKSPACE NEW re-mints a WS_ID a
// purged workspace already used -- and D10.2 makes the chain-root WS_ID the
// workspace's DURABLE IDENTITY, so that is two workspaces sharing one identity
// across time. R5's defect on the time axis.
//
// Flagging without packing is safe precisely BECAUSE scan_catalog does not
// filter deleted rows: a flagged row is still counted toward max_id, so the
// high-water mark survives. That same blindness is what makes the OTHER half
// mandatory -- a flagged row would still be ELECTED LIVE on WS_NAME plus
// SUPERSEDED alone, and adoptable by the next NEW. So SUPERSEDED=1 is not
// decoration here; it is the half that stops the election. Both writes, or the
// row is worse off than before.
//
// AND IT IS THE ONLY HALF THAT PROTECTS ANYTHING, measured 2026-08-24 by this
// verb's own spec on its first run. The delete flag does NOT hide the row: with
// SET DELETED ON, LOCATE still reaches a purged record and moves the cursor onto
// it. WSPURGE's PG_T3 was written to assert the opposite and INVERTED. So do not
// reason about this verb as if flagged rows disappear -- they stay reachable,
// readable and counted. What changed about a purged row is that no WORKSPACE NEW
// can adopt it. Measured for LOCATE; other scan paths are unmeasured and are not
// claimed either way.
//
// The honest cost, stated rather than implied: THE FILE NEVER SHRINKS. This
// verb reclaims nothing. It exists to stop rows being adopted, not to save
// disk -- disk was measured at 703 bytes a row and was never the reason.
//
// DO NOT ADD A PACK OPTION. The x64 header's autoq_next slot -- the only place
// a high-water mark could survive a pack -- is RESERVED AND UNWIRED by steward
// ruling R119 (2026-08-24). The full statement, the measured population, and the
// three-part recipe for making it live are at the LargeHeaderExtension
// declaration in xbase_64.hpp; they are stated there rather than here because
// that is where anyone wiring it would land.
//
// What that means for this verb: max(WS_ID)+1 over a scan that COUNTS DELETED
// ROWS is the only thing standing between a purge and a reissued identity.
// Pack the file and the flagged rows stop counting; the next WORKSPACE NEW
// then hands out a WS_ID that a superseded row already owns, and nothing
// prints. Pack-now-wire-later is that combination, in that order.
struct WsDeleteResult {
    std::vector<std::uint64_t> ids;       // WS_IDs that ACTUALLY TRANSITIONED
    std::vector<std::uint64_t> already;   // WS_IDs already purged before this call
    std::uint64_t              high = 0;  // max WS_ID the scan still counts
    bool                       had_live = false;
};

// A re-purge is a NO-OP in outcome -- setting SUPERSEDED on a superseded row and
// re-flagging a flagged one changes nothing -- but reporting it as work is a
// count that lies. Measured 2026-08-24 on WSPURGE's second run: the verb said
// "Purged 4 row(s), WS_ID 161,162,165,166" when only 165 and 166 had moved; 161
// and 162 were the previous run's rows, already purged. Left alone, every run
// reports a larger number for the same work. This house has the rule already,
// from WORKSPACE WRITEBACK: a count is a fact about a loop until something
// declares what it SHOULD be. So the two are counted apart.

static bool delete_durable_workspace(const std::string& name,
                                    WsDeleteResult& out,
                                    std::string& err)
{
    out = WsDeleteResult{};

    xbase::DbArea a;
    if (!open_catalog(a, err)) return false;

    bool ok = false;
    {
        WsLock lk(a, err);
        if (!lk) { cli_memo::memo_auto_on_close(a); a.close(); return false; }

        // One scan, shared with every other catalog writer. name_recs is this
        // name's whole chain; max_id is the high-water mark we are promising
        // not to move.
        const WsCatalogScan scan = scan_catalog(a, name);
        out.high = scan.max_id;
        out.had_live = (scan.live_rec >= 0);

        // A name with no live row has nobody nested in it that this could orphan.
        if (out.had_live) {
            err = saved_children_refusal("WORKSPACE DELETE", name,
                                         saved_children(scan, chain_root(scan, scan.live_id)));
        }

        ok = err.empty();
        for (const auto rec : scan.name_recs) {
            if (!ok) break;
            try {
                a.gotoRec(rec); a.readCurrent();
                const std::uint64_t rid = std::strtoull(
                    trim_copy(get_by_name(a, "WS_ID")).c_str(), nullptr, 10);

                // Read the CURRENT state before touching it. A row that is
                // already superseded AND already flagged has nothing to
                // transition, and saying so is the difference between a count
                // and a claim.
                const bool already_purged =
                    (trim_copy(get_by_name(a, "SUPERSEDED")) == "1") && a.isDeleted();

                // SUPERSEDED first. If the delete flag landed and this did not,
                // the row would be invisible AND still adoptable -- strictly
                // worse than leaving it alone.
                if (!set_by_name(a, "SUPERSEDED", "1", err)) { ok = false; break; }
                a.writeCurrent();
                a.deleteCurrent();   // sets the flag and writes through

                // Read BOTH back from the record, as DESTROY does. A write that
                // silently did not stick is the worst failure either verb has.
                a.gotoRec(rec); a.readCurrent();
                if (trim_copy(get_by_name(a, "SUPERSEDED")) != "1") {
                    err = "WORKSPACE DELETE: record " + std::to_string(rec) +
                          " did not take SUPERSEDED. Stopped; earlier rows are "
                          "already deleted.";
                    ok = false; break;
                }
                if (!a.isDeleted()) {
                    err = "WORKSPACE DELETE: record " + std::to_string(rec) +
                          " did not take the delete flag. Stopped; earlier rows "
                          "are already deleted.";
                    ok = false; break;
                }
                if (already_purged) out.already.push_back(rid);
                else                out.ids.push_back(rid);
            } catch (const std::exception& e) {
                err = std::string("WORKSPACE DELETE: catalog write failed: ") + e.what();
                ok = false; break;
            }
        }
    } // release FLOCK while the area is still open

    cli_memo::memo_auto_on_close(a);
    a.close();
    return ok;
}

static void save_to_memo(const std::string& name, int version,
                         bool minidb, const SaveScope& sc) {
    const std::string base = workspace_save_to_string(version, sc);

    std::string err;
    xbase::DbArea a;
    if (!open_catalog(a, err)) { std::cout << err << "\n"; return; }

    {
        WsLock lk(a, err);
        if (!lk) { std::cout << err << "\n"; cli_memo::memo_auto_on_close(a); a.close(); return; }

        // Allocation and lineage come from the ONE scan every catalog writer
        // shares (scan_catalog, above). What used to happen inside that loop
        // -- superseding the prior live row -- happens HERE now, explicitly,
        // because the scan must stay pure for DESTROY's sake (D10.3).
        // Behaviour is unchanged: same max+1, same prevId, same supersede.
        //
        // Allocation is max(WS_ID)+1 under this FLOCK, the proven bbs_store
        // next_id pattern. The x64 header slot autoq_next EXISTS but is
        // LOAD-ONLY -- measured 2026-08-11, re-measured 2026-08-24 across all
        // of src and include: no consumer, no increment, no store path back to
        // the header, and autoQNext64() has zero callers. RULED R119, 2026-08-24:
        // the slot stays reserved and unwired, so max+1 is not a placeholder
        // waiting on an engine lane -- it is the answer. It is also the better
        // one here: it self-heals after a hand-edited row, which a header
        // high-water mark cannot. See xbase_64.hpp for the ruling.
        const WsCatalogScan scan = scan_catalog(a, name);
        const std::uint64_t prevId = scan.live_id;
        const std::uint64_t newId  = scan.max_id + 1;

        // Instance identity (owner rule 2026-08-11): memo-carried postures
        // stamp a memo-flavored unique id -- M<ws_id> -- as a WSID line
        // after the header and its KIND line (version line untouched). The catalog
        // row and the payload now name each other.
        const std::string posture = stamp_ws_id(base, "M" + std::to_string(newId));

        // Derived metadata, measured from the POSTURE (not the container --
        // a MINIDB container carries binary table bytes that must not be
        // scanned for keywords).
        std::size_t areaCount = 0;
        for (std::size_t p = posture.find("\nAREA "); p != std::string::npos;
             p = posture.find("\nAREA ", p + 6)) ++areaCount;
        // SELF_REF heuristic: does the posture open the workspace catalog
        // family? Declaration only -- enforcement is the hydration stack.
        const bool selfRef = posture.find("WORKSPACES") != std::string::npos;

        std::size_t mdFiles = 0; std::uint64_t mdBytes = 0;
        std::string payload;
        try { payload = minidb ? build_minidb_container(posture, sc, mdFiles, mdBytes) : posture; }
        catch (const std::exception& e) {
            std::cout << "WORKSPACE SAVE refused: " << e.what() << "\n";
            cli_memo::memo_auto_on_close(a); a.close(); return;
        }

        // PAYLOAD_SHA: THE IDENTITY OF THESE BYTES. Owner instruction
        // 2026-10-13, "proceed with filling payload sha".
        //
        // The column was chartered C(64) on 2026-08-11 and never written. 64 is
        // exactly SHA-256 hex, so the width has encoded the intended algorithm
        // since the day the catalog was designed.
        //
        // WHAT IS HASHED IS THE PAYLOAD AS WRITTEN -- the posture text for a
        // DTSHEMA save, the container bytes for a MINIDB one -- so the column
        // means the same thing for every FMT. Hashing the posture inside a
        // MINIDB instead would make two rows with the same SHA hold different
        // bytes, which is the one thing a content identity may never do.
        //
        // A FAILURE HERE DOES NOT REFUSE THE SAVE. sha256_hex throws only if
        // libsodium cannot initialise, which is a whole-product condition and
        // not this row's fault. A workspace that saves with no identity is
        // worse than one that saves with one and better than one that does not
        // save; blank means UNKNOWN, which is the same thing it means on every
        // row written before today.
        std::string payloadSha;
        try { payloadSha = dottalk::security::sha256_hex(payload); }
        catch (const std::exception& e) {
            std::cout << "WORKSPACE SAVE: warning -- payload identity could not be"
                      << " computed (" << e.what() << "); PAYLOAD_SHA left blank"
                      << " for this row.\n";
        }

        // Fresh row + memo payload.
        auto* store = cli_memo::memo_store_for(a);
        if (!store || !store->is_open()) {
            std::cout << "WORKSPACE MEMO: memo backend not attached.\n";
            cli_memo::memo_auto_on_close(a); a.close(); return;
        }
        dottalk::memo::MemoPutResult mr = store->put_text(payload);
        if (!mr.ok) {
            std::cout << "WORKSPACE MEMO: memo write failed"
                      << (mr.error.empty() ? "" : (": " + mr.error)) << "\n";
            cli_memo::memo_auto_on_close(a); a.close(); return;
        }

        if (scan.live_rec >= 0) {
            a.gotoRec(scan.live_rec); a.readCurrent();
            if (!set_by_name(a, "SUPERSEDED", "1", err) || !a.writeCurrent()) {
                std::cout << "WORKSPACE SAVE refused: cannot supersede previous snapshot " << err << "\n";
                cli_memo::memo_auto_on_close(a); a.close(); return;
            }
        }

        (void)cli::fence::append_fenced(a);
        bool ok = set_by_name(a, "WS_ID", std::to_string(newId), err)
               && set_by_name(a, "WS_NAME", name, err)
               && set_by_name(a, "SCHEMA_NAME", name, err)   // display name; defaults to handle until owner supplies one
               && set_by_name(a, "FLAVOR", measure_open_flavor(sc), err)
               && set_by_name(a, "OS_COMPAT", "ALL", err)    // a CLAIM column, not a measurement
               // DTSCHEMA 4: one FMT for both kinds; the kind is line two of the
               // payload. Rows written before 2026-12-13 keep "DTSHEMA 2/3"
               // (the catalog is append-only, ruling S-f).
               && set_by_name(a, "FMT", minidb ? "MINIDB 1" : "DTSCHEMA 4", err)
               && set_by_name(a, "SIZE_B", std::to_string(payload.size()), err)
               // AIF-120: EST_HYD_B's first writer. mdBytes is the sum of the
               // container's FILE lengths -- exactly what hydration will put in
               // RAM -- and the scanner re-derives the same number at load time,
               // so the two can be checked against each other. Left blank for a
               // posture-only payload, which has no RAM hydration path at all
               // (LOAD ... MEMO RAM refuses non-MINIDB by design).
               && (!minidb || set_by_name(a, "EST_HYD_B", std::to_string(mdBytes), err))
               && set_by_name(a, "MAX_AREAS", std::to_string(areaCount), err)
               // PARENT_ID / TREE_DEPTH ARE DELIBERATELY NOT STAMPED HERE, and
               // this is a decision rather than an omission (R137).
               //
               // A BIRTH row records a workspace being DECLARED, so its
               // container is known at that moment and ensure_durable_workspace
               // stamps it. A SAVE row records a POSTURE, and a posture's
               // container belongs to the posture -- not to whoever happened to
               // be saving. Two reasons it cannot be stamped from here:
               //
               //   1. SaveScope carries slots and counts, no workspace handle,
               //      so there is no unambiguous subject to ask about; and
               //   2. no posture carries a PARENT line yet. DTSHEMA 2 and 3
               //      have no place to put one, and the version that will is
               //      AIF-070's to design, not this lane's.
               //
               // So BLANK here is the TRUE answer, not a missing one: nothing
               // has been recorded because nothing has been declared. When a
               // posture can carry a declaration, this writer reads it and
               // stamps what the payload says -- never the saver's position.
               && set_by_name(a, "DEPTH", "0", err)          // leaf until hydration says otherwise
               && set_by_name(a, "SELF_REF", selfRef ? "T" : "F", err)
               && set_by_name(a, "PREV_ID", std::to_string(prevId), err)
               && set_by_name(a, "SAVED_AT", now_stamp(), err)
               && set_by_name(a, "AUTHOR", author_stamp(), err)
               && set_by_name(a, "SUPERSEDED", "0", err)
               && set_by_name(a, "DBF_ROOT", s8(dbf_root()), err)
               && set_by_name(a, "IDX_ROOT", s8(idx_root()), err)
               && set_by_name(a, "PAYLOAD_SHA", payloadSha, err)
               && set_by_name(a, "SNAPSHOT", mr.ref.token, err);
        // VERIFIED_AT remains a chartered column -- it records WORKSPACE
        // VERIFY, which does not exist (AIPR-20261012-COWORK-213). EST_HYD_B is
        // populated above for MINIDB payloads as of AIF-120 R103, and
        // PAYLOAD_SHA as of the owner instruction of 2026-10-13.
        if (!ok) { std::cout << err << "\n"; cli_memo::memo_auto_on_close(a); a.close(); return; }
        a.writeCurrent();

        // ORACLE GATE: read the memo back and byte-compare. Loudly. The ref
        // comes FROM THE FIELD, not from memory -- the field is what a fresh
        // session will read, and a field-width truncation already slipped
        // past a memory-ref oracle once (2026-08-11).
        dottalk::memo::MemoRef ref{}; ref.token = trim_copy(get_by_name(a, "SNAPSHOT"));
        dottalk::memo::MemoGetResult back = store->get_text(ref);
        if (!back.ok || back.text != payload) {
            std::cout << "WORKSPACE MEMO: ORACLE FAIL -- readback "
                      << (back.ok ? "differs from serialized payload" : ("failed: " + back.error))
                      << " (" << payload.size() << " B written, "
                      << (back.ok ? std::to_string(back.text.size()) : std::string("?"))
                      << " B read). Row appended but NOT trustworthy.\n";
        } else {
            std::cout << "WORKSPACE SAVE: wrote memo '" << name << "' ("
                      << payload.size() << " B, oracle byte-compare OK) to "
                      << s8(catalog_path()) << "\n";
            // THE READBACK IS NOT RE-HASHED, and that is a decision rather than
            // an omission. `back.text != payload` above is an EXACT comparison,
            // so a hash of the readback could not disagree with it -- adding one
            // would be an instrument incapable of failing, which this tree has
            // a folder about. The identity is printed so the operator can see
            // and cite it; the byte-compare is what proves it describes what a
            // fresh session will read.
            if (!payloadSha.empty())
                std::cout << "  PAYLOAD_SHA: " << payloadSha << "\n";
            if (minidb) {
                std::cout << "  MINIDB 1: " << mdFiles << " file(s), " << mdBytes
                          << " B of table+index bytes carried IN the memo"
                          << " (posture " << posture.size() << " B)\n";
            }
        }
        // DURABILITY COMMIT POINT, inside the FLOCK -- AND THE ORDER IS THE
        // GUARANTEE, NOT AN IMPLEMENTATION DETAIL.
        //
        // A memo save writes TWO files. The payload goes into the sidecar
        // FIRST and the row into the table SECOND, deliberately, so that a
        // crash between them leaves an ORPHAN PAYLOAD -- wasted bytes, and the
        // benign failure -- rather than a row whose SNAPSHOT token names
        // nothing. That is the only safe direction and it is already chosen.
        //
        // SYNCING MUST MIRROR IT. Sidecar first, then table. Reversed, the row
        // can reach the platter before the payload it references and the
        // crash-safe direction is undone by the call meant to secure it. This
        // is the single reason these two lines are ordered rather than looped.
        //
        // This does NOT make the pair atomic -- R136 puts a two-file operation
        // in the class that needs write-ahead intent, and no journal exists.
        // It makes each file durable in an order under which the only
        // reachable inconsistency is the harmless one.
        {
            std::string serr;
            const std::string mp = a.memoPath();
            if (!mp.empty() && !xbase::durable_sync(mp, &serr)) {
                std::cout << "WORKSPACE SAVE: warning -- memo payload written but"
                             " not synced to durable media (" << serr << ")\n";
            }
            serr.clear();
            if (!xbase::durable_sync(s8(catalog_path()), &serr)) {
                std::cout << "WORKSPACE SAVE: warning -- catalog row written but"
                             " not synced to durable media (" << serr << ")\n";
            }
        }
    } // release FLOCK while area still open

    cli_memo::memo_auto_on_close(a);
    a.close();
}

// Shared payload fetch: last live row wins (append-history). Returns the
// payload text plus the row's recorded roots -- the v2 source-location
// fallback when the payload carries no DBFROOT/IDXROOT lines of its own.
struct MemoFetch {
    bool ok = false;
    std::string text, saved_at, dbf_root, idx_root, error;
};
// ---- WORKSPACE CATALOG -- name the distinction where an operator meets it --
//
// Owner ruling 2026-08-12, arrived at by rejecting a worse idea. The proposal
// was to call a v2 posture carried in a memo "DTSHEMA 2.5". It is not a format:
// a v2 posture is BYTE-IDENTICAL in a file and in a memo apart from its WSID
// line, and the code deliberately keeps those axes orthogonal -- "the FORMAT is
// identical across carriers; the INSTANCE is identified". Putting a carrier fact
// in the format namespace would have said "different bytes" when there are none,
// in a namespace that has already cost one reconciliation (the DTSHEMA-name
// collision, AIF-078 D5/Q5 -> DTWSSNAP 1).
//
// The real gap was VISIBILITY, not naming. FMT was already stored and never
// surfaced: to find out whether a saved row was a posture or a whole database
// you had to USE WORKSPACES and read the fields yourself. This report is the
// answer to the question the version number was reaching for: which of these
// rows carries its tables?
//
// CORRECTION 2026-08-13, from the first live run. This report originally
// printed a CARRIER column derived from a WSID prefix, and it rendered "-" for
// all 106 rows. Two mistakes, and the second is the instructive one:
//
//   1. It read the catalog's WS_ID, which is N("WS_ID", 10) -- a NUMERIC
//      surrogate that has never held a letter. The M/F prefix lives in the
//      WSID LINE INSIDE the payload text (stamp_ws_id), a different thing
//      that happens to share a name.
//   2. Even corrected it would have been a constant. No code path in the tree
//      targets WORKSPACES.dbf by name except this file, and within it only
//      save_to_memo appends, so every row the SYSTEM writes here is a memo
//      row. A column that can only take one value is not a column; it is a
//      fact about the table.
//
// Refined 2026-08-13 after checking claim 2 tree-wide instead of in one file,
// which is how it was first "verified". 17 files call appendBlank(); the other
// 16 are GENERIC (APPEND, COPY, IMPORT, SQL INSERT, ...) and append to whatever
// area is open. The catalog is an ordinary x64 table -- that is the whole point
// of it, the map drawn in the same ink as the territory -- so `USE WORKSPACES`
// followed by `APPEND BLANK` puts a row here like anywhere else. The invariant
// is therefore "nothing the system writes puts a non-memo row in this table",
// NOT "nothing can". Read this report as a record of saves, not as a proof
// about arbitrary rows.
//
// CORRECTION 2026-08-23, the third revision of this comment, and the first one
// that was PREDICTED rather than discovered. AIF-078 D10.1 makes WORKSPACE NEW
// a catalog writer: a BIRTH ROW carries WS_ID, WS_NAME and FMT "BIRTH 1", and
// NO memo payload. So the invariant above is now false as written -- the
// system itself writes a non-memo row, by design.
//
// Restated: EVERY SYSTEM ROW IS EITHER A SAVE (a memo row, FMT "DTSHEMA n" or
// "MINIDB n") OR A BIRTH (no payload, FMT "BIRTH 1"), and FMT is what tells
// them apart. It was recorded as owed in D10 sec 6 before the code landed,
// which is the only reason it is being corrected in the same commit instead of
// being found later by someone counting rows.
//
// So carrier is stated once in the footer, and the file carrier is counted
// where it actually lives -- the .dtschema files in this same directory, which
// the catalog does not track at all. That absence was invisible before and is
// the more useful half of what the column was groping for.
//
// Read-only: opens the catalog, walks it, closes it. No writes, no session
// change, no cursor left behind in a user area.
static void report_catalog() {
    std::string err;
    xbase::DbArea a;
    if (!open_catalog(a, err)) { std::cout << err << "\n"; return; }

    const std::uint64_t n = a.recCount64();
    std::cout << "WORKSPACE CATALOG: " << s8(catalog_path()) << "\n";
    if (n == 0) {
        std::cout << "  (empty -- nothing has been saved to the memo carrier yet)\n";
        cli_memo::memo_auto_on_close(a); a.close(); return;
    }

    // AUTHOR is 15 wide because author_stamp() mints "member#<id>/kind<n>",
    // which is 14 characters at one-digit id and kind. The first release cut
    // it at 12 and published "member#4/kin" for all 106 rows -- an identity
    // truncated mid-token is worse than one omitted, because it reads as data.
    std::cout << "  NAME                 FMT         BYTES      AREAS  SAVED_AT             AUTHOR         SUP\n"
                 "  -------------------- ----------- ---------- ------ -------------------- -------------- ---\n";

    std::size_t live = 0, superseded = 0, minidb = 0;
    for (std::uint64_t r = 1; r <= n; ++r) {
        try {
            a.gotoRec(static_cast<int32_t>(r)); a.readCurrent();

            const std::string name = trim_copy(get_by_name(a, "WS_NAME"));
            if (name.empty()) continue;

            const std::string fmt  = trim_copy(get_by_name(a, "FMT"));
            const bool is_super    = (trim_copy(get_by_name(a, "SUPERSEDED")) == "1");

            if (is_super) ++superseded; else ++live;
            if (fmt.rfind("MINIDB", 0) == 0) ++minidb;

            std::cout << "  " << std::left
                      << std::setw(21) << name.substr(0, 20)
                      << std::setw(12) << fmt.substr(0, 11)
                      << std::setw(11) << trim_copy(get_by_name(a, "SIZE_B")).substr(0, 10)
                      << std::setw(7)  << trim_copy(get_by_name(a, "MAX_AREAS")).substr(0, 6)
                      << std::setw(21) << trim_copy(get_by_name(a, "SAVED_AT")).substr(0, 20)
                      << std::setw(15) << trim_copy(get_by_name(a, "AUTHOR")).substr(0, 14)
                      << (is_super ? "yes" : "")
                      << "\n";
        } catch (...) {}
    }

    // The file carrier is NOT in this table (see footer). Count it where it
    // actually lives so the report does not imply the catalog is the whole
    // inventory. Extensions are the two the loader accepts (resolve path).
    std::size_t fileCarrier = 0;
    {
        std::error_code ec;
        for (fs::directory_iterator it(catalog_dir(), ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code fec;
            if (!it->is_regular_file(fec) || fec) continue;
            const std::string ext = s8(it->path().extension());
            if (ext == ".dtschema" || ext == ".dtschemas") ++fileCarrier;
        }
    }

    std::cout << "  " << n << " row(s): " << live << " live, " << superseded
              << " superseded.\n";
    std::cout << "  FMT is the PAYLOAD: DTSCHEMA 4 (older rows: DTSHEMA 2/3) carries a posture and the tables stay\n"
                 "  where they are; MINIDB 1 carries the table bytes themselves ("
              << minidb << " here).\n"
                 "  Every row the SYSTEM writes here is the MEMO carrier: appending to this\n"
                 "  table IS what saving to a memo does, and no other code path targets it.\n"
                 "  (It is an ordinary table, so USE + APPEND BLANK can still add a row.)\n"
                 "  The FILE carrier is therefore NOT listed above: those are the "
              << fileCarrier << "\n"
                 "  .dtschema/.dtschemas files in this same directory. Same postures,\n"
                 "  byte-identical apart from the WSID line; only the placement differs.\n"
                 "  Saving a name again SUPERSEDES rather than overwrites, so this table\n"
                 "  keeps its own history; superseded rows retain their bytes.\n";

    cli_memo::memo_auto_on_close(a);
    a.close();
}

static MemoFetch fetch_memo_payload(const std::string& name) {
    MemoFetch out;
    std::string err;
    xbase::DbArea a;
    if (!open_catalog(a, err)) { out.error = err; return out; }

    std::string token;
    const std::uint64_t n = a.recCount64();
    for (std::uint64_t r = 1; r <= n; ++r) {
        try {
            a.gotoRec(static_cast<int32_t>(r)); a.readCurrent();
            if (get_by_name(a, "WS_NAME") == name && get_by_name(a, "SUPERSEDED") != "1") {
                token        = trim_copy(get_by_name(a, "SNAPSHOT"));
                out.saved_at = get_by_name(a, "SAVED_AT");
                out.dbf_root = trim_copy(get_by_name(a, "DBF_ROOT"));
                out.idx_root = trim_copy(get_by_name(a, "IDX_ROOT"));
            }
        } catch (...) {}
    }

    if (token.empty()) {
        out.error = "WORKSPACE LOAD: no live memo workspace named '" + name + "'.";
        cli_memo::memo_auto_on_close(a); a.close(); return out;
    }

    auto* store = cli_memo::memo_store_for(a);
    if (!store || !store->is_open()) {
        out.error = "WORKSPACE MEMO: memo backend not attached.";
        cli_memo::memo_auto_on_close(a); a.close(); return out;
    }
    dottalk::memo::MemoRef ref{}; ref.token = token;
    dottalk::memo::MemoGetResult got = store->get_text(ref);
    cli_memo::memo_auto_on_close(a);
    a.close();

    if (!got.ok) {
        out.error = "WORKSPACE MEMO: memo read failed" +
                    (got.error.empty() ? std::string() : (": " + got.error));
        return out;
    }
    out.ok = true;
    out.text = std::move(got.text);
    return out;
}

static void load_from_memo(const std::string& name, bool allowPartial = false) {
    MemoFetch f = fetch_memo_payload(name);
    if (!f.ok) { std::cout << f.error << "\n"; return; }

    // A MINIDB payload has no disk home to open -- its tables live in the
    // memo. Refuse with the instruction rather than half-loading.
    if (f.text.rfind("MINIDB 1\n", 0) == 0) {
        std::cout << "WORKSPACE LOAD: '" << name << "' is a MINIDB payload "
                     "(tables carried in the memo). Hydrate it: VDISK MOUNT "
                     "(or DO mem), then WORKSPACE LOAD " << name << " MEMO RAM.\n";
        return;
    }

    std::cout << "WORKSPACE LOAD: memo '" << name << "' (saved " << f.saved_at
              << ", " << f.text.size() << " B)\n";
    std::istringstream in(f.text);
    workspace_load_from_stream(in, "memo:" + name, allowPartial);
}

// ---- memo -> RAM hydration (owner lane, step 2, 2026-08-11) ----------------
// Copy the posture's tables (and native index files) from their DISK homes
// into the mounted RAM VFS, then load the posture with its roots re-pointed
// at RAM -- the self-location mechanism from DTSHEMA 3 step 1, reused as the
// hydration vehicle. The copy goes through xbase::ramfs streams, NEVER
// std::filesystem: the VFS is in-process, and an OS-level copy would land on
// real disk while claiming RAM (a false hydration). LMDB is not hydrated --
// owner rule "lmdb only for disks", grounded in ramfs.hpp's own contract
// (LMDB must mmap a real OS file). Memo sidecars: no MCC table carries a
// memo field until the Part B regeneration lands; sidecar hydration is
// chartered WITH that lane. The hydration is TIMED and reports a number,
// not an adjective.
// MINIDB hydration: the payload is the source. No disk read at all -- the
// table bytes come OUT of the memo and INTO the RAM VFS, then the posture
// (carried in the same container) stands the areas up with roots re-pointed
// at RAM. This is the direction the lane was chartered for: a whole small
// database living inside a memo field, hydrated on demand.
static bool hydrate_minidb(const std::string& name, const std::string& payload,
                           const fs::path& ramRoot, const fs::path& ramIdx) {
    const auto t0 = std::chrono::steady_clock::now();

    // AIF-120. Scan the whole container BEFORE writing any of it. This used to
    // be one pass that parsed and wrote together, which meant the file count
    // and byte total existed only after every byte had already landed in the
    // VFS -- there was no instant at which the cost was known and not yet paid,
    // so hydration admission could not be implemented at all. The scanner is
    // pure (include/dottalk/minidb.hpp) and is the same one the GUI uses to
    // browse a container without hydrating it.
    const auto sc = dottalk::minidb::scan(payload);
    if (!sc.ok) {
        std::cout << "WORKSPACE MINIDB: " << sc.error << ".\n";
        return false;
    }
    for (const auto& sect : sc.ignored_sections) {
        std::cout << "  ~ MINIDB: unknown section (ignored): " << sect << "\n";
    }

    // AIF-120. Hydration admission -- the decision the old single-pass hydrator
    // could not make, because it learned the cost only after paying it. Here the
    // cost is known and not one byte has been written.
    //
    // The policy is NOT invented here. vdisk_config.hpp declares it:
    // OnFull { Warn, Spill, Fail } against a warn_pct high-water, applied to
    // xbase::ramfs used bytes. An absent [vdisk] block means no opinion, exactly
    // as it does everywhere else that config is optional.
    {
        const auto cfg = dottalk::vdisk::load_vdisk_config(
            dottalk::vdisk::default_ini_path());
        const std::uint64_t budget = (cfg.present && cfg.enabled)
            ? dottalk::vdisk::recommended_budget_bytes(cfg) : 0;
        if (budget) {
            // BOTH SIDES OF THIS COMPARISON MUST COUNT THE SAME POPULATION.
            // used_bytes() sums the VFS only; `want` used to be
            // sc.total_file_bytes, which includes memo sidecars that
            // materialize() writes to the REAL filesystem and that therefore
            // never occupy one byte of this budget. Measured 2026-08-30 on a
            // two-level container: 28,480 B claimed against 3,376 B actually
            // resident -- an 8.4x over-statement, and it errs TOWARDS refusal,
            // so on_full=Fail could decline a hydration that would have fit.
            // The more memo content a workspace carries the more conservative
            // the guard became, which is backwards.
            const std::uint64_t used      = xbase::ramfs::used_bytes();
            const std::uint64_t want      = sc.ram_file_bytes;
            const std::uint64_t projected = used + want;
            if (projected > budget) {
                std::cout << "WORKSPACE MINIDB: hydrating '" << name << "' needs "
                          << want << " B of RAM"
                          << (sc.sidecar_file_bytes
                                ? (" (plus " + std::to_string(sc.sidecar_file_bytes)
                                   + " B of memo sidecars, which go to disk and are"
                                     " not budgeted here)")
                                : std::string())
                          << " on top of " << used
                          << " B already resident, which exceeds the " << budget
                          << " B budget (mode=" << dottalk::vdisk::mode_name(cfg.mode)
                          << ", on_full=" << dottalk::vdisk::on_full_name(cfg.on_full)
                          << ").\n";
                if (cfg.on_full == dottalk::vdisk::OnFull::Fail) {
                    std::cout << "  Refused before writing anything. Raise the budget in "
                              << dottalk::vdisk::default_ini_path()
                              << ", DISMISS a resident workspace, or set on_full=warn.\n";
                    return false;
                }
                if (cfg.on_full == dottalk::vdisk::OnFull::Spill) {
                    std::cout << "  on_full=spill has no implementation on the hydration "
                                 "path; proceeding as warn. Said out loud rather than "
                                 "treating spill as silent permission.\n";
                }
            } else if (cfg.warn_pct && projected * 100 / budget >= cfg.warn_pct) {
                std::cout << "  ~ MINIDB: after hydration the RAM disk is "
                          << (projected * 100 / budget) << "% of budget ("
                          << projected << " / " << budget << " B).\n";
            }
        }
    }

    // AIF-120. Materialising and re-pointing now live in
    // include/dottalk/minidb_hydrate.hpp so the GUI can hydrate in its OWN
    // process. That is not a tidiness preference: xbase::ramfs is "an
    // in-process RAM filesystem" with "a process-global registry" (its own
    // header), and the Workbench reaches the CLI through a CHILD PROCESS, so a
    // container hydrated across that bridge lands where the GUI can never open
    // it. Same code, both callers, no process boundary.
    // AIF-184 P3. The container's rules are the RAM database's rules (sealed,
    // R-n). Drop an earlier pair first: a container with no rules must not
    // inherit one left by a previous hydration, and ramfs::open(create) does
    // not truncate, so a shorter pair written over a longer one would keep
    // the old tail.
    for (const char* old : {"SYSRULE.dbf", "SYSRULEBIND.dbf"}) {
        if (xbase::ramfs::erase(s8(ramRoot / "schemas" / old)))
            std::cout << "  ~ MINIDB: replaced the RAM disk's earlier schemas/" << old << "\n";
    }
    dottalk::constraints::rules::invalidate_cache();

    const auto mat = dottalk::minidb::materialize(payload, sc, ramRoot, ramIdx);
    if (!mat.ok) {
        std::cout << "WORKSPACE MINIDB: " << mat.error << ".\n";
        return false;
    }
    for (const auto& note : mat.notes) {
        std::cout << "  ~ MINIDB: " << note << "\n";
    }
    const std::size_t files = mat.files;
    const std::uint64_t bytes = mat.bytes;
    const std::uint64_t ram_bytes     = mat.ram_bytes;
    const std::uint64_t sidecar_bytes = mat.sidecar_bytes;

    const std::string hydrated =
        dottalk::minidb::repoint_posture_to_ram(sc.posture, ramRoot, ramIdx);
    std::istringstream in(hydrated);
    workspace_load_from_stream(in, "minidb:" + name);

    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    // "ZERO DISK READS" WAS TRUE OF THE READ AND FALSE OF THE WRITE, and it
    // counted disk bytes as RAM bytes one line after materialize() wrote them
    // to a disk. The payload does come entirely from the memo -- that part was
    // always right -- but memo sidecars bypass the VFS by design, so a workspace
    // carrying one is not RAM-resident in the way this sentence promised.
    // Corrected 2026-08-30; the claim is now made only when it is true.
    std::cout << "WORKSPACE MINIDB: hydrated '" << name << "' FROM THE MEMO: "
              << files << " file(s), " << bytes << " B in " << ms << " ms";
    if (sidecar_bytes == 0) {
        std::cout << " (read from the memo, nothing touched a disk)\n";
    } else {
        std::cout << "\n  " << ram_bytes << " B into the RAM disk, "
                  << sidecar_bytes << " B of memo sidecar(s) onto REAL DISK"
                     " under the mount dir -- the DTX layer bypasses the VFS,"
                     " so those bytes are not RAM-resident and VDISK does not"
                     " count them.\n";
    }
    return true;
}

// ---- WRITEBACK: the return leg of disk -> memo -> RAM -> disk -------------
// Owner rulings 2026-08-12: the verb is WRITEBACK (pairs with the settled
// DISMISS; COMMIT stays rejected for colliding with the table-buffer
// transaction verb, FLUSH for reading as drain-to-existing-home).
//
// What it does: every OPEN area's table bytes -- plus its attached native
// index and its memo sidecar -- are read through the residence-aware reader
// (so a RAM-resident working set is read from ramfs) and written to a REAL
// disk root. This is the exact inverse of hydrate_minidb's landing loop,
// which is why it is testable: hydrate, writeback, and the bytes must agree.
//
// Target selection, in order:
//   1. an explicit TO <root>
//   2. the catalog row's DBF_ROOT / IDX_ROOT -- where the workspace CAME
//      from, which is what "write it back" means by default
// A born-in-RAM workspace with no catalog row has no source to return to and
// must say TO explicitly; that refusal is deliberate, not a limitation to
// route around.
//
// Safety posture (this lane spent 2026-08-12 learning what silent and
// plausible costs): every file is reported by name and byte count as it
// lands, the target is refused if it resolves inside the mounted RAM root
// (writing RAM to RAM is a mistake, not a no-op), and nothing is deleted --
// writeback overwrites its own targets and touches nothing else.
static bool writeback_to_disk(const std::string& name,
                              const fs::path& explicitRoot,
                              bool confirmed,
                              bool withIndexes) {
    const auto t0 = std::chrono::steady_clock::now();

    // Resolve the TO target the way every other path token in the engine is
    // resolved (paths::resolve_in_slot): absolute stays absolute, a token
    // containing separators is DATA-root-relative, a bare name sits in the
    // DBF slot.
    //
    // Measured 2026-08-12: this used to take the token RAW, so std::filesystem
    // resolved it against the PROCESS CWD while SET PATH DBF resolved the same
    // spelling against DATA. "TO DBF/wbregress" and "SET PATH DBF DBF/wbregress"
    // therefore named DIFFERENT directories, and only coincided because
    // datarun.ps1 happens to run with cwd = DATA. A destructive verb was
    // silently following the shell, and the regression that guards it read a
    // directory its own writeback had not written -- a false green.
    fs::path rootDbf = explicitRoot;
    if (!rootDbf.empty()) {
        rootDbf = paths::resolve_in_slot(paths::get_slot(paths::Slot::DBF),
                                         s8(explicitRoot));
    }
    fs::path rootIdx;

    // The POSTURE is the manifest. Not a naming convention, not the session's
    // current attach state -- the record the workspace was saved as. Its AREA
    // lines carry dbf= (the mandatory data member) plus index=/indextype=/tag=
    // (this workspace's PER-TABLE index choice, which is what lets one
    // workspace mix CNX, CDX and INX tables; the x64-prefers-CDX autoload is
    // only the fallback when nothing was chosen). Writeback reads that record
    // instead of asking the session, because the session's active order is
    // exactly the variable that made the first run write 15 of 27 files.
    std::vector<std::string> wantTables;   // basenames the posture declares
    std::vector<std::string> wantIndexes;  // index= selections the posture declares
    std::size_t postureIdxCount = 0;

    MemoFetch f = fetch_memo_payload(name);
    if (!f.ok) {
        std::cout << "WORKSPACE WRITEBACK: " << f.error
                  << " (no catalog row, so no manifest and no source to return "
                     "to -- a born-in-RAM workspace must say TO <root>, and "
                     "cannot be completeness-checked)\n";
        return false;
    }
    if (rootDbf.empty()) {
        if (f.dbf_root.empty()) {
            std::cout << "WORKSPACE WRITEBACK: catalog row '" << name
                      << "' records no DBF_ROOT -- use TO <root>.\n";
            return false;
        }
        rootDbf = fs::path(f.dbf_root);
        if (!f.idx_root.empty()) rootIdx = fs::path(f.idx_root);
    }
    if (rootIdx.empty()) rootIdx = rootDbf / "indexes";

    // A MINIDB payload wraps its posture in a POSTURE <len> section; a plain
    // payload IS the posture. Take the AREA lines either way.
    {
        std::string posture = f.text;
        if (posture.rfind("MINIDB 1\n", 0) == 0) {
            const auto p = posture.find("\nPOSTURE ");
            if (p != std::string::npos) {
                const auto nl = posture.find('\n', p + 1);
                if (nl != std::string::npos) {
                    const std::size_t len =
                        std::strtoull(posture.substr(p + 9, nl - p - 9).c_str(), nullptr, 10);
                    posture = posture.substr(nl + 1, len);
                }
            }
        }
        std::istringstream scan(posture);
        std::string line;
        while (std::getline(scan, line)) {
            if (to_lower(line).rfind("area ", 0) != 0) continue;
            const auto dp = line.find("dbf=");
            if (dp == std::string::npos) continue;
            std::string v = line.substr(dp + 4);
            const auto bar = v.find('|');
            if (bar != std::string::npos) v = v.substr(0, bar);
            v = trim_copy(v);
            if (!v.empty()) wantTables.push_back(to_lower(s8(fs::path(v).filename())));
            const auto ip = line.find("index=");
            if (ip != std::string::npos) {
                std::string iv = line.substr(ip + 6);
                const auto ib = iv.find('|');
                if (ib != std::string::npos) iv = iv.substr(0, ib);
                iv = trim_copy(iv);
                // Keep the NAME, not just a tally. Counting and discarding is
                // what made WITH INDEXES inert: the gather then had nothing to
                // enumerate from and fell back on session attach state.
                if (!iv.empty() && to_lower(iv) != "none") {
                    const std::string key = to_lower(s8(fs::path(iv).filename()));
                    bool seen = false;
                    for (const auto& w : wantIndexes)
                        if (to_lower(s8(fs::path(w).filename())) == key) { seen = true; break; }
                    if (!seen) wantIndexes.push_back(iv);   // one container may serve many tables
                    ++postureIdxCount;
                }
            }
        }
    }

    if (wantTables.empty()) {
        std::cout << "WORKSPACE WRITEBACK: '" << name
                  << "' has no AREA lines in its posture -- nothing declared "
                     "to write back.\n";
        return false;
    }

    // Refuse a RAM target: the point of writeback is leaving the VFS.
    const fs::path ramRoot = paths::get_slot(paths::Slot::RAM);
    if (!ramRoot.empty() && xbase::ramfs::mounted(s8(ramRoot))) {
        const std::string t = to_lower(s8(fs::weakly_canonical(rootDbf)));
        const std::string r = to_lower(s8(fs::weakly_canonical(ramRoot)));
        if (t.rfind(r, 0) == 0) {
            std::cout << "WORKSPACE WRITEBACK: refusing -- target resolves "
                         "inside the mounted RAM root (" << s8(ramRoot)
                      << "). Writeback exists to leave the VFS.\n";
            return false;
        }
    }

    // NOTE: target directories are NOT created here. An abort must leave the
    // filesystem untouched -- "nothing was written" has to be literally true,
    // including empty directories. (Measured 2026-08-12: the first cut created
    // them before the manifest check, so a refused writeback still left a
    // wbtest2/ and wbtest2/indexes/ behind while claiming it had not.)

    // ---- PHASE 1: GATHER EVERYTHING FIRST, WRITE NOTHING ------------------
    // The worst case for this verb is COMPLETE REPLACEMENT of good canonical
    // data by a bad working set -- exactly what AIF-110 would have done
    // permanently if writeback had existed the day the rewrite blanked 200
    // rows. So nothing lands until every source has been read successfully:
    // a partial writeback (half new, half stale) is a worse outcome than a
    // refused one, because it is inconsistent AND looks finished.
    struct Pending { fs::path dst; std::string bytes; };
    std::vector<Pending> pending;
    std::size_t emptySources = 0;

    auto gather = [&](const fs::path& src, const fs::path& dst) -> bool {
        std::string payload;
        if (!read_all_bytes(src, payload)) {
            std::cout << "WORKSPACE WRITEBACK: ABORTED -- cannot read "
                      << s8(src) << " (nothing was written)\n";
            return false;
        }
        if (payload.empty()) ++emptySources;
        pending.push_back(Pending{dst, std::move(payload)});
        return true;
    };

    for (int area0 = 0; area0 < xbase::MAX_AREA; ++area0) {
        try {
            xbase::DbArea& A = get_area_0based(area0);
            if (!area_open(A)) continue;

            const fs::path dbf(A.filename());
            if (!gather(dbf, rootDbf / dbf.filename())) return false;

            // Index files ride only when explicitly asked (WITH INDEXES), and
            // they are gathered FROM THE POSTURE after this loop -- not here.
            // See the posture-driven index gather below for why.

            // Memo sidecar: the backend names its own file (AIF-108 carriage
            // rule); flush first because DTX buffers and bypasses the ramfs.
            if (auto* ms = cli_memo::memo_backend_for(A); ms && ms->is_open()) {
                (void)ms->flush();
                const fs::path mp(ms->path());
                if (!mp.empty() && !gather(mp, rootDbf / mp.filename())) return false;
            }
        } catch (...) {}
    }

    // ---- WITH INDEXES: enumerate from the POSTURE, never the session -------
    // Measured 2026-08-12: this branch used to ask each open area for its
    // ATTACHED order (getOrderNameSafe). After a MEMO RAM hydration nothing is
    // attached, so it gathered zero containers, created an empty indexes/
    // directory, and reported success -- the silent-success shape, inside the
    // very function whose v2 fix exists to kill order-dependent enumeration.
    // The posture declares the index CHOICE per table; that declaration is the
    // manifest here exactly as AREA/dbf= is for tables. A declared container
    // that cannot be read ABORTS, consistent with the shortfall rule: a
    // half-mirrored workspace looks finished and is not.
    if (withIndexes) {
        // Pending index edits are written first, as the memo sidecar's are.
        for (int area0 = 0; area0 < xbase::MAX_AREA; ++area0) {
            xbase::DbArea& A = get_area_0based(area0);
            if (!area_open(A)) continue;
            std::string ierr;
            if (!save_pending_index_edits(A, ierr)) {
                std::cout << "WORKSPACE WRITEBACK: ABORTED -- cannot save the index of "
                          << s8(fs::path(A.filename()).filename()) << ": " << ierr
                          << " (nothing was written)\n";
                return false;
            }
        }
        const fs::path idxSrcRoot = paths::get_slot(paths::Slot::INDEXES);
        for (const auto& iv : wantIndexes) {
            const fs::path ip(iv);
            const fs::path src = ip.is_absolute() ? ip : (idxSrcRoot / ip.filename());
            if (!gather(src, rootIdx / ip.filename())) return false;
        }
    }

    if (pending.empty()) {
        std::cout << "WORKSPACE WRITEBACK: no open areas -- nothing to write "
                     "back. (Load or hydrate a workspace first.)\n";
        return false;
    }

    // ---- COMPLETENESS: the manifest decides, not the loop's arithmetic ----
    // Every table the posture declares must be present among the open areas.
    // A shortfall REFUSES: a workspace on disk that is missing tables looks
    // finished, and "15 file(s) written" is a fact about a loop, not a claim
    // the code has defended.
    {
        std::vector<std::string> missing;
        for (const auto& want : wantTables) {
            bool found = false;
            for (const auto& p : pending) {
                if (to_lower(s8(p.dst.filename())) == want) { found = true; break; }
            }
            if (!found) missing.push_back(want);
        }
        if (!missing.empty()) {
            std::cout << "WORKSPACE WRITEBACK: ABORTED -- the posture declares "
                      << wantTables.size() << " table(s); " << missing.size()
                      << " are not open:\n";
            for (const auto& m : missing) std::cout << "  ? " << m << "\n";
            std::cout << "Nothing was written. Load the whole workspace, or "
                         "write back the one that is actually open.\n";
            return false;
        }
    }
    if (emptySources) {
        std::cout << "WORKSPACE WRITEBACK: ABORTED -- " << emptySources
                  << " source file(s) read as ZERO BYTES. That is the shape of "
                     "a broken working set, and writing it over disk data "
                     "would make the loss permanent. Nothing was written.\n";
        return false;
    }

    // ---- PHASE 2: what would be REPLACED, and does the caller mean it? ----
    std::vector<const Pending*> collisions;
    for (const auto& p : pending) {
        std::error_code ec2;
        if (fs::exists(p.dst, ec2)) collisions.push_back(&p);
    }

    if (!collisions.empty() && !confirmed) {
        std::cout << "WORKSPACE WRITEBACK: " << collisions.size()
                  << " existing file(s) would be REPLACED at " << s8(rootDbf)
                  << ":\n";
        std::size_t shown = 0;
        for (const auto* p : collisions) {
            if (shown++ == 8) { std::cout << "  ... and "
                                          << (collisions.size() - 8)
                                          << " more\n"; break; }
            std::error_code ec3;
            const auto oldSize = fs::file_size(p->dst, ec3);
            std::cout << "  ~ " << s8(p->dst.filename()) << "  "
                      << (ec3 ? 0u : oldSize) << " B -> " << p->bytes.size()
                      << " B\n";
        }
        std::cout << "Nothing written. Re-run with CONFIRM to replace them.\n";
        return false;
    }

    // Every gate has passed; only now may the filesystem change.
    {
        std::error_code ecMk;
        fs::create_directories(rootDbf, ecMk);
        if (withIndexes) fs::create_directories(rootIdx, ecMk);
    }

    // ---- PHASE 3: back up every target being replaced ---------------------
    // Undo of last resort. The MCC chain saved this lane twice on 2026-08-12
    // precisely because a rewrite left a backup behind.
    std::size_t backedUp = 0;
    for (const auto* p : collisions) {
        std::error_code ec4;
        const fs::path bak = p->dst.parent_path() /
            (p->dst.stem().string() + ".__wbak" + p->dst.extension().string());
        fs::remove(bak, ec4);
        fs::copy_file(p->dst, bak, fs::copy_options::overwrite_existing, ec4);
        if (!ec4) ++backedUp;
    }

    // ---- PHASE 4: write, then PHASE 5: oracle every landing ---------------
    std::size_t files = 0;
    std::uint64_t bytes = 0;
    bool anyFail = false;

    for (auto& p : pending) {
        // Columnar C1a: a written-back x64 table reads as changed, so a column
        // copy beside it goes stale (xbase_64.hpp). Done on the bytes before
        // they land, so the read-back oracle below still compares like for like.
        {
            std::string ext = p.dst.extension().string();
            for (auto& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (ext == ".dbf") {
                xbase::bump_write_generation_in_header(
                    reinterpret_cast<unsigned char*>(p.bytes.data()), p.bytes.size());
            }
        }
        {
            std::ofstream out(p.dst, std::ios::binary | std::ios::trunc);
            if (!out) {
                std::cout << "  ! writeback: cannot write " << s8(p.dst) << "\n";
                anyFail = true;
                continue;
            }
            out.write(p.bytes.data(), static_cast<std::streamsize>(p.bytes.size()));
            out.flush();
            if (!out) {
                std::cout << "  ! writeback: short write " << s8(p.dst) << "\n";
                anyFail = true;
                continue;
            }
        }

        // Oracle: read the landed file back and byte-compare. Same discipline
        // the memo save uses -- a write that reports success without being
        // re-read is a claim, not a proof.
        std::string verify;
        if (!read_all_bytes(p.dst, verify) || verify != p.bytes) {
            std::cout << "  ! writeback: ORACLE MISMATCH on " << s8(p.dst)
                      << " (wrote " << p.bytes.size() << " B, read back "
                      << verify.size() << " B) -- the .__wbak copy is the "
                         "previous content\n";
            anyFail = true;
            continue;
        }

        ++files;
        bytes += p.bytes.size();
        std::cout << "  -> " << s8(p.dst.filename()) << "  "
                  << p.bytes.size() << " B  [oracle OK]\n";
    }

    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    std::cout << "WORKSPACE WRITEBACK: " << files << " file(s), " << bytes
              << " B to " << s8(rootDbf) << " in " << ms << " ms";
    if (backedUp) std::cout << "  (" << backedUp << " replaced, .__wbak kept)";
    if (anyFail)  std::cout << "  [WITH FAILURES -- see above]";
    std::cout << "\n";
    std::cout << "  manifest: " << wantTables.size()
              << " table(s) declared by the posture, all present.\n";
    if (!withIndexes && postureIdxCount) {
        std::cout << "  indexes: NOT written -- " << postureIdxCount
                  << " index selection(s) travel in the posture "
                     "(index=/indextype= per table, mixed types preserved); "
                     "rebuild at the destination, or re-run WITH INDEXES to "
                     "copy the container bytes too.\n";
    }
    return !anyFail && files > 0;
}

static void hydrate_to_ram(const std::string& name) {
    const fs::path ramRoot = paths::get_slot(paths::Slot::RAM);
    if (ramRoot.empty() || !xbase::ramfs::mounted(s8(ramRoot))) {
        std::cout << "WORKSPACE LOAD RAM: VDISK is not mounted -- run VDISK MOUNT "
                     "(or DO mem) first.\n";
        return;
    }

    MemoFetch f = fetch_memo_payload(name);
    if (!f.ok) { std::cout << f.error << "\n"; return; }

    // Carrier detection: a MINIDB container carries its own table bytes, so
    // hydration reads the PAYLOAD, not the disk. Same verb, different source.
    if (f.text.rfind("MINIDB 1\n", 0) == 0) {
        std::vector<std::uint64_t> before;
        const auto owner = xbase::workspace::current_handle();
        if (cli::workspace_image_observer)
            for (const auto slot : xbase::workspace::members(owner)) {
                auto& area = get_area_0based(slot);
                if (area.isOpen()) before.push_back(area.areaHandle());
            }
        const bool materialized = hydrate_minidb(name, f.text, ramRoot, ramRoot / "indexes");
        if (materialized && cli::workspace_image_observer) {
            cli::WorkspaceImageEvent event{name, f.text, catalog_path(), ramRoot, owner, {}};
            for (const auto slot : xbase::workspace::members(owner)) {
                auto& area = get_area_0based(slot);
                if (area.isOpen() && std::find(before.begin(), before.end(), area.areaHandle()) == before.end())
                    event.opened_areas.push_back(area.areaHandle());
            }
            // Observation must not convert a completed engine mutation into a
            // reported loader failure. The host can retry inspection separately.
            try { cli::workspace_image_observer(event); }
            catch (const std::exception& e) { std::cout << "Image observer: " << e.what() << '\n'; }
        }
        return;
    }

    // Source roots: payload DBFROOT/IDXROOT (v3) outrank the catalog row's
    // recorded roots (the v2 fallback).
    fs::path srcDbf = f.dbf_root.empty() ? dbf_root() : fs::path(f.dbf_root);
    fs::path srcIdx = f.idx_root.empty() ? idx_root() : fs::path(f.idx_root);
    struct Entry { std::string dbf, idx; };
    std::vector<Entry> entries;
    {
        std::istringstream scan(f.text);
        std::string line;
        while (std::getline(scan, line)) {
            const std::string t = trim_copy(line);
            const std::string low = to_lower(t);
            if (low.rfind("dbfroot ", 0) == 0)      srcDbf = fs::path(trim_copy(t.substr(8)));
            else if (low.rfind("idxroot ", 0) == 0) srcIdx = fs::path(trim_copy(t.substr(8)));
            else if (low.rfind("area ", 0) == 0) {
                // Whole-key lookup (DTSCHEMA 4 S-d), the loader's own.
                auto field = [&](const char* key) -> std::string {
                    return posture_area_field(t, key);
                };
                Entry e; e.dbf = field("dbf="); e.idx = field("index=");
                if (!e.dbf.empty()) entries.push_back(e);
            }
        }
    }
    if (entries.empty()) {
        std::cout << "WORKSPACE LOAD RAM: payload has no AREA entries.\n";
        return;
    }

    const fs::path ramIdx = ramRoot / "indexes";   // the VDISK mount convention
    auto copy_into_ram = [&](const fs::path& src, const fs::path& dst,
                             std::uint64_t& bytes) -> bool {
        std::ifstream in(src, std::ios::binary);
        if (!in.good()) return false;
        auto out = xbase::ramfs::open(s8(dst), /*create*/true);
        if (!out) return false;
        char buf[1 << 16];
        while (in.read(buf, sizeof(buf)) || in.gcount() > 0) {
            out->write(buf, in.gcount());
            bytes += static_cast<std::uint64_t>(in.gcount());
        }
        out->flush();
        return true;
    };

    const auto t0 = std::chrono::steady_clock::now();
    std::uint64_t bytes = 0;
    int copied = 0, missing = 0;
    for (const auto& e : entries) {
        const fs::path srcTable = fs::path(e.dbf).is_absolute() ? fs::path(e.dbf)
                                                                : srcDbf / e.dbf;
        if (copy_into_ram(srcTable, ramRoot / fs::path(e.dbf).filename(), bytes)) ++copied;
        else { ++missing; std::cout << "  ! hydrate: missing source " << s8(srcTable) << "\n"; }

        if (!e.idx.empty() && to_lower(e.idx) != "none") {
            const fs::path srcIndex = fs::path(e.idx).is_absolute() ? fs::path(e.idx)
                                                                    : srcIdx / e.idx;
            if (copy_into_ram(srcIndex, ramIdx / fs::path(e.idx).filename(), bytes)) ++copied;
            // A missing index is not fatal: the loader already degrades loudly.
        }
    }

    // AIF-184 P3. A RAM table resolves its rules sealed, inside the VFS, so a
    // disk-sourced hydration carries the same derived pair a MINIDB would --
    // before P3 a RAM table climbed out of the mount onto the data root's
    // schemas and got whichever rules lived there.
    {
        std::vector<dottalk::constraints::rules::write::FlatSource> rsrc;
        for (const auto& e : entries) {
            const fs::path srcTable = fs::path(e.dbf).is_absolute() ? fs::path(e.dbf) : srcDbf / e.dbf;
            std::string t = s8(srcTable.stem());
            std::transform(t.begin(), t.end(), t.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
            rsrc.push_back({t, s8(srcTable.parent_path())});
        }
        std::vector<RuleMember> rm; std::string rerr;
        if (!derive_rule_members(rsrc, rm, rerr)) {
            std::cout << "  ! hydrate: field rules not carried: " << rerr << "\n";
        }
        // The RAM database's rules are the latest hydration's: an earlier pair
        // is dropped first (ramfs::open does not truncate), so a table never
        // meets a stale binding left by a workspace hydrated before it.
        for (const char* old : {"SYSRULE.dbf", "SYSRULEBIND.dbf"}) {
            if (xbase::ramfs::erase(s8(ramRoot / "schemas" / old)))
                std::cout << "  ~ hydrate: replaced the RAM disk's earlier schemas/" << old << "\n";
        }
        dottalk::constraints::rules::invalidate_cache();
        for (const auto& m : rm) {
            auto out = xbase::ramfs::open(s8(ramRoot / "schemas" / m.name), /*create*/true);
            if (!out) { std::cout << "  ! hydrate: cannot write schemas/" << m.name << "\n"; continue; }
            out->write(m.bytes.data(), static_cast<std::streamsize>(m.bytes.size()));
            out->flush();
            bytes += m.bytes.size(); ++copied;
        }
    }

    // Re-point the payload at RAM and load through the standard v3 mechanism:
    // strip any root lines, inject RAM roots after the header (and after a
    // DTSCHEMA 4 KIND line, which must stay line two).
    std::string hydrated;
    {
        std::istringstream scan(f.text);
        std::string line;
        while (std::getline(scan, line)) {
            const std::string low = to_lower(trim_copy(line));
            if (low.rfind("dbfroot ", 0) == 0 || low.rfind("idxroot ", 0) == 0 ||
                low.rfind("lmdbroot ", 0) == 0) continue;
            hydrated += line; hydrated += "\n";
        }
        if (!hydrated.empty()) hydrated.insert(dottalk::dtschema::header_block_end(hydrated),
                        "DBFROOT " + s8(ramRoot) + "\nIDXROOT " + s8(ramIdx) + "\n");
    }
    std::istringstream in(hydrated);
    workspace_load_from_stream(in, "ram-memo:" + name);

    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    std::cout << "WORKSPACE HYDRATE: memo '" << name << "' -> RAM: " << copied
              << " file(s), " << bytes << " B in " << ms << " ms"
              << (missing ? (" (" + std::to_string(missing) + " source(s) missing)") : "")
              << "\n";
}

} // namespace ws_memo


// --------- Tuple / Ordered Row View -----------------------------------------

struct WorkspaceTupleOptions {
    int area = -1;          // -1 = current area
    int limit = 25;
    int offset = 0;         // zero-based logical offset
};

static WorkspaceTupleOptions parse_tuple_options(const std::string& args) {
    WorkspaceTupleOptions opt{};
    auto toks = split_tokens(args);

    for (size_t i = 0; i < toks.size(); ++i) {
        const std::string tok = to_lower(toks[i]);

        if ((tok == "limit" || tok == "top" || tok == "first") && i + 1 < toks.size()) {
            int n = 0;
            if (try_parse_int(toks[++i], n) && n > 0) opt.limit = n;
            continue;
        }

        if ((tok == "offset" || tok == "skip") && i + 1 < toks.size()) {
            int n = 0;
            if (try_parse_int(toks[++i], n) && n >= 0) opt.offset = n;
            continue;
        }

        if (tok == "area" && i + 1 < toks.size()) {
            int n = -1;
            if (try_parse_int(toks[++i], n)) opt.area = n;
            continue;
        }

        // Convenience: WORKSPACE TUPLES 20
        int n = 0;
        if (i == 0 && try_parse_int(toks[i], n) && n > 0) {
            opt.limit = n;
            continue;
        }
    }

    if (opt.limit < 1) opt.limit = 1;
    if (opt.limit > 1000) opt.limit = 1000;
    if (opt.offset < 0) opt.offset = 0;
    return opt;
}

static std::string tuple_safe_value(std::string s) {
    for (char& c : s) {
        if (c == '\r' || c == '\n' || c == '\t') c = ' ';
        else if (c == '|') c = '/';
    }
    return trim_copy(s);
}

static bool collect_workspace_recnos_asc(xbase::DbArea& A,
                                         std::vector<uint64_t>& recnos,
                                         std::string& err) {
    recnos.clear();
    err.clear();

#if HAVE_ORDER_ITERATOR
    try {
        if (cli::order_collect_recnos_asc(A, recnos, nullptr, &err)) {
            return true;
        }
    } catch (const std::exception& ex) {
        err = ex.what();
    } catch (...) {
        err = "unknown order iterator failure";
    }
#else
    err = "cli/order_iterator.hpp not available; using physical order";
#endif

    // Safe fallback: physical order. This keeps WORKSPACE useful even if the
    // optional order iterator has not been linked into this build yet.
    const uint64_t n = A.recCount64();
    recnos.reserve(static_cast<size_t>(std::min<uint64_t>(n, 1000000ull)));
    for (uint64_t rn = 1; rn <= n; ++rn) recnos.push_back(rn);
    return !recnos.empty() || n == 0;
}

static std::string workspace_area_label(xbase::DbArea& A) {
    try {
        if (!A.logicalName().empty()) return A.logicalName();
    } catch (...) {}
    try {
        if (!A.dbfBasename().empty()) return A.dbfBasename();
    } catch (...) {}
    try {
        if (!A.name().empty()) return A.name();
    } catch (...) {}
    return "(unknown)";
}

static void print_workspace_tuple_row(xbase::DbArea& A,
                                      int areaIndex,
                                      uint64_t logicalRow,
                                      uint64_t recno) {
    if (recno == 0 || recno > static_cast<uint64_t>(std::numeric_limits<int32_t>::max())) {
        std::cout << "; TUPLE " << logicalRow << " | RECNO=" << recno
                  << " | (recno out of 32-bit navigation range)\n";
        return;
    }

    if (!A.gotoRec(static_cast<int32_t>(recno))) {
        std::cout << "; TUPLE " << logicalRow << " | RECNO=" << recno
                  << " | (goto failed)\n";
        return;
    }

    try { (void)A.readCurrent(); } catch (...) {}

    // Tuple bridge: use the shared tuple builder instead of hand-reading
    // DbArea fields here. The explicit #<area>.* form avoids depending on
    // whichever workarea the shell currently marks as selected. This keeps
    // WORKSPACE as a consumer of tuple rows rather than a second tuple
    // implementation.
    dottalk::TupleBuildOptions buildOpt;
    buildOpt.refresh_relations  = true;
    buildOpt.header_area_prefix = false;
    buildOpt.strict_fields      = false;

    std::string spec = "*";
    if (areaIndex >= 0) spec = "#" + std::to_string(areaIndex) + ".*";

    const auto built = dottalk::build_tuple_from_spec(spec, buildOpt);
    if (!built.ok) {
        std::cout << "; TUPLE " << logicalRow << " | RECNO=" << recno
                  << " | (tuple build failed: " << built.error << ")\n";
        return;
    }

    std::cout << "; TUPLE " << logicalRow << " | RECNO=" << recno;
    const dottalk::TupleRow& row = built.row;
    const std::size_t n = std::min(row.columns.size(), row.values.size());
    for (std::size_t i = 0; i < n; ++i) {
        std::string name = row.columns[i].name.empty() ? row.columns[i].field : row.columns[i].name;
        if (name.empty()) name = "COL" + std::to_string(i + 1);
        std::cout << " | " << name << "=" << tuple_safe_value(row.values[i]);
    }
    std::cout << "\n";
}

static void workspace_print_tuples(xbase::DbArea& current,
                                   const std::string& args) {
    const WorkspaceTupleOptions opt = parse_tuple_options(args);

    xbase::DbArea* area = &current;
    int areaIndex = get_area_index(current);

    if (opt.area >= 0) {
        if (opt.area >= xbase::MAX_AREA) {
            std::cout << "WORKSPACE TUPLES: Area out of range: " << opt.area
                      << " (0.." << (xbase::MAX_AREA - 1) << ")\n";
            return;
        }
        try {
            area = &get_area_0based(opt.area);
            areaIndex = opt.area;
        } catch (const std::exception& ex) {
            std::cout << "WORKSPACE TUPLES: " << ex.what() << "\n";
            return;
        }
    }

    if (!area || !area_open(*area)) {
        std::cout << "WORKSPACE TUPLES: no table open";
        if (areaIndex >= 0) std::cout << " in area " << areaIndex;
        std::cout << ".\n";
        return;
    }

    const int32_t savedRecno = area->recno();

    // AIF-148 RESIDUE, 2026-08-29. TWO PREDICATES BECAUSE THERE ARE TWO
    // QUESTIONS. hasOrder answers "is a container attached", which is what the
    // TAG= and INDEX= fields below are reporting and is correct for them.
    // naturalOrder answers "which order does the cursor follow", which is what
    // ORDER= is claiming -- and an attached .cdx with no tag selected made the
    // old single predicate print ORDER=ASC over rows that came back in
    // physical order.
    bool hasOrder = false;
    bool naturalOrder = true;
    bool descending = false;
    std::string orderName;
    std::string tag;
    try {
        hasOrder = orderstate::hasOrder(*area);
        naturalOrder = orderstate::isNaturalOrder(*area);
        descending = !naturalOrder && !orderstate::isAscending(*area);
        orderName = orderstate::orderName(*area);
        tag = orderstate::activeTag(*area);
    } catch (...) {}

    std::vector<uint64_t> recnos;
    std::string err;
    if (!collect_workspace_recnos_asc(*area, recnos, err)) {
        std::cout << "WORKSPACE TUPLES: could not collect record order";
        if (!err.empty()) std::cout << " (" << err << ")";
        std::cout << ".\n";
        if (savedRecno > 0) {
            try { area->gotoRec(savedRecno); (void)area->readCurrent(); } catch (...) {}
        }
        return;
    }

    const uint64_t total = static_cast<uint64_t>(recnos.size());
    uint64_t start = static_cast<uint64_t>(opt.offset);
    if (start > total) start = total;

    uint64_t available = total - start;
    uint64_t take = static_cast<uint64_t>(opt.limit);
    if (take > available) take = available;

    std::cout << "; WORKSPACE TUPLES";
    if (areaIndex >= 0) std::cout << " AREA=" << areaIndex;
    std::cout << " TABLE=" << workspace_area_label(*area)
              << " RECS=" << area->recCount64()
              << " ORDER=" << (naturalOrder ? "PHYSICAL" : (descending ? "DESC" : "ASC"))
              << " LIMIT=" << opt.limit
              << " OFFSET=" << opt.offset;
    if (hasOrder) {
        if (!tag.empty()) std::cout << " TAG=" << tag;
        if (!orderName.empty()) std::cout << " INDEX=" << orderName;
    }
    if (!err.empty() && !hasOrder) std::cout << " NOTE=" << err;
    std::cout << "\n";

    for (uint64_t i = 0; i < take; ++i) {
        const uint64_t logicalRow = start + i + 1;
        uint64_t rn = 0;
        if (descending) {
            const uint64_t ascIndex = total - 1 - (start + i);
            rn = recnos[static_cast<size_t>(ascIndex)];
        } else {
            rn = recnos[static_cast<size_t>(start + i)];
        }
        print_workspace_tuple_row(*area, areaIndex, logicalRow, rn);
    }

    if (take == 0) {
        std::cout << "; WORKSPACE TUPLES: no rows in requested range.\n";
    }

    if (savedRecno > 0) {
        try { area->gotoRec(savedRecno); (void)area->readCurrent(); } catch (...) {}
    }

    uint64_t logicalSaved = 0;
    if (savedRecno > 0) {
        for (uint64_t i = 0; i < total; ++i) {
            const uint64_t idx = descending ? (total - 1 - i) : i;
            if (recnos[static_cast<size_t>(idx)] == static_cast<uint64_t>(savedRecno)) {
                logicalSaved = i + 1;
                break;
            }
        }
    }

    std::cout << "; CURSOR: Physical Recno " << savedRecno;
    if (logicalSaved > 0) std::cout << ", Logical Row " << logicalSaved;
    std::cout << "\n";
}

// --------- Command Entry ----------------------------------------------------

// Resolve a user token to a workspace handle: a decimal handle, or a name,
// case-insensitively. Returns 0 for "no such workspace" -- kDefaultHandle is 1
// so that 0 can carry the failure without a second return channel.
static std::uint64_t resolve_workspace_token(const string& tok) {
    const string t = trim_copy(tok);
    if (t.empty()) return 0;

    bool all_digits = true;
    for (const char c : t) {
        if (c < '0' || c > '9') { all_digits = false; break; }
    }
    if (all_digits) {
        try {
            const std::uint64_t h = static_cast<std::uint64_t>(std::stoull(t));
            return xbase::workspace::exists(h) ? h : 0u;
        } catch (...) { return 0; }
    }
    return xbase::workspace::find_by_name_ci(t);
}

static void workspace_print_usage() {
    std::cout << "Usage:\n";
    std::cout << "  WORKSPACE                                   (List open areas)\n";
    std::cout << "  WORKSPACE USAGE                            (Show this usage)\n";
    std::cout << "  WORKSPACE ALL                              (List all areas, including closed slots)\n";
    std::cout << "  WORKSPACE OPEN DBF                         (Open tables from configured DBF slot)\n";
    std::cout << "  WORKSPACE OPEN [<dir>]                     (Open all tables in dir INTO THE CURRENT workspace)\n";
    std::cout << "  WORKSPACE OPEN <dir> AS <name>             (Open into a workspace called <name>; makes or re-enters it)\n";
    std::cout << "  WORKSPACE OPEN <dir> recursive             (STUB: accepts flag; non-recursive for now)\n";
    std::cout << "  WORKSPACE OPEN <file.dbf>                  (Open single table in current area)\n";
    std::cout << "  WORKSPACE ADD <file.dbf>                   (Add single table to first free area)\n";
    std::cout << "  WORKSPACE ADD <target> AUTO|CNX|INX|IDX|CDX|NOINDEX [FALLBACK] [TABLE]\n";
    std::cout << "  WORKSPACE OPEN <target> CNX [FALLBACK] [recursive] [TABLE]\n";
    std::cout << "  WORKSPACE OPEN <target> INX|IDX [FALLBACK] [recursive] [TABLE]\n";
    std::cout << "  WORKSPACE OPEN <target> CDX [FALLBACK] [recursive] [TABLE]   (LMDB)\n";
    std::cout << "  WORKSPACE OPEN <target> NOINDEX [recursive] [TABLE]\n";
    std::cout << "  WORKSPACE NEW <name> [UNDER <parent>]      (Create and enter a workspace; allocates its WS_ID)\n";
    std::cout << "  WORKSPACE DESTROY <name-or-handle>         (Retire an empty, childless workspace)\n";
    std::cout << "  WORKSPACE DELETE <name>                    (Catalog hygiene: flag a retired name's rows; there is no PACK)\n"
              "  WORKSPACE PURGE <name>                     (accepted alias for DELETE)\n";
    std::cout << "  WORKSPACE SWITCH <name-or-handle>          (Enter workspace and select its first open area)\n";
    std::cout << "  WORKSPACE REGISTRY                         (Report runtime membership and nesting)\n";
    std::cout << "  WORKSPACE CLOSE                            (Close the CURRENT workspace)\n";
    std::cout << "  WORKSPACE CLOSE ALL                        (Close every workspace, everywhere)\n";
    std::cout << "  WORKSPACE CLOSE <n> [m ...]                (Close by area index)\n";
    std::cout << "  WORKSPACE CLOSE <name|file|stem|alias>[,...] (Close by name/alias; case-insensitive)\n";
    std::cout << "  WORKSPACE SAVE <file> [V2|V3]              (Save areas [+relations if available])\n";
    std::cout << "  WORKSPACE SAVE <name> MEMO [V2|V3]         (Save POSTURE into the memo catalog)\n";
    std::cout << "  WORKSPACE SAVE <name> MEMO MINIDB          (Save CONTAINER: posture + table bytes)\n";
    std::cout << "  WORKSPACE LOAD <file>                      (Load areas [+relations]; relative/cross-OS paths supported)\n";
    std::cout << "  WORKSPACE LOAD <name> MEMO                 (Load a POSTURE from the catalog)\n";
    std::cout << "  WORKSPACE LOAD <name> MEMO RAM             (Hydrate a MINIDB container into the mounted VDISK)\n";
    std::cout << "  WORKSPACE LOAD <target> [MEMO] PARTIAL     (Restore only what exists; default REFUSES a shortfall)\n";
    std::cout << "  WORKSPACE CATALOG                          (Report the memo catalog: FMT, size, areas, lineage)\n";
    std::cout << "  WORKSPACE WRITEBACK <name> [TO <root>] [WITH INDEXES] [CONFIRM]\n";
    std::cout << "                                             (Return leg: RAM/memo -> real disk)\n";
    std::cout << "  WORKSPACE TUPLES [LIMIT <n>] [OFFSET <n>] [AREA <n>]\n";
    std::cout << "Notes:\n";
    std::cout << "  - WORKSPACE with no arguments is a read-only report of open areas.\n";
    std::cout << "  - For OPEN: <target> is always the first argument after OPEN.\n";
    std::cout << "  - WORKSPACE OPEN and WORKSPACE LOAD are both ADDITIVE (R128, R130);\n";
    std::cout << "    they differ from ADD in GRANULARITY (directory or posture vs one\n";
    std::cout << "    table), not in whether they destroy your session. To replace, compose\n";
    std::cout << "    it: WORKSPACE CLOSE ALL then WORKSPACE OPEN <dir>. This line claimed\n";
    std::cout << "    OPEN replaces until 2026-08-27; that stopped being true on 08-26.\n";
    std::cout << "  - Relative targets resolve from SETPATH/INIT slots, primarily DBF.\n";
    std::cout << "  - WORKSPACE OPEN dbf uses the configured DBF slot directly.\n";
    std::cout << "  - Bare stems like WORKSPACE OPEN students try <DBF>/students.dbf.\n";
    std::cout << "  - CATALOG reports FMT, the PAYLOAD axis: posture (DTSCHEMA 4; older rows DTSHEMA 2/3) vs table\n";
    std::cout << "    bytes (MINIDB 1). Every catalogued row is the MEMO carrier by construction;\n";
    std::cout << "    the FILE carrier is the .dtschema files beside it, counted in the footer.\n";
    std::cout << "  - MEMO stores a POSTURE (tables stay on disk); MINIDB stores the TABLE BYTES,\n";
    std::cout << "    so the payload IS the database. MINIDB implies V3 and requires MEMO.\n";
    std::cout << "  - Plain LOAD <name> MEMO REFUSES a MINIDB payload: its tables have no disk\n";
    std::cout << "    home, and empty areas over missing files is a silent failure. Use MEMO RAM.\n";
    std::cout << "  - LOAD enumerates from the POSTURE too, and REFUSES a shortfall BEFORE\n";
    std::cout << "    it opens anything. Indexes are not checked (derived, rebuildable).\n";
    std::cout << "    PARTIAL restores only what exists.\n";
    std::cout << "  - LOAD does not close anything at all any more (R130). A posture's AREA\n";
    std::cout << "    numbers are KEYS, not engine addresses: its tables are allocated into\n";
    std::cout << "    the CURRENT workspace wherever there is room, and the saved cursors\n";
    std::cout << "    follow them there. LOAD says so when a table lands somewhere other\n";
    std::cout << "    than its recorded number.\n";
    std::cout << "  - WRITEBACK enumerates from the POSTURE, never the session's attach order.\n";
    std::cout << "    A shortfall ABORTS having written nothing. CONFIRM is required to replace;\n";
    std::cout << "    replaced files are kept as <name>.__wbak. WITH INDEXES copies container\n";
    std::cout << "    BYTES only -- LMDB is not carried, so the destination needs BUILDLMDB.\n";
    std::cout << "  - Without CNX/INX/CDX, index files are chosen by DBF flavor: true x64/v128 CDX, classic VFP/v32 CNX.\n";
    std::cout << "  - REGISTRY reports the RUNTIME workspace membership (which areas belong to\n";
    std::cout << "    which workspace right now), which is not the catalog: WORKSPACES.dbf is the\n";
    std::cout << "    persistence authority and answers what has been SAVED.\n";
    std::cout << "  - NEW <name> [UNDER <parent>] creates and enters a workspace, BORN DURABLE:\n";
    std::cout << "    it adopts the durable identity its name already means in the catalog, or\n";
    std::cout << "    writes a birth row to mint one (D10.1). This line said NEW was runtime-only\n";
    std::cout << "    until 2026-08-24; that stopped being true when D10.1 landed on 08-23.\n";
    std::cout << "  - SWITCH <name-or-handle> sets which workspace the NEXT opened area joins.\n";
    std::cout << "    It selects the destination's first open area. Empty NEW/SWITCH selects an\n"
                 "    unused area (no table open); entry is refused when all areas are occupied.\n";
    std::cout << "    The model is SWITCH-then-open. Names must be unique, and a name cannot be\n";
    std::cout << "    reclaimed in a session -- there is no DROP verb.\n";
    std::cout << "  - Bare CLOSE is SCOPED to the current workspace and costs one walk of ITS\n";
    std::cout << "    members, not a sweep of every area slot. CLOSE ALL is the old everywhere\n";
    std::cout << "    behaviour and is the only form that also reconciles unregistered areas.\n";
    std::cout << "  - SET RECURSION ON|OFF decides whether a CLOSE descends into nested\n";
    std::cout << "    workspaces. OFF still permits multiple workspaces -- they are parallel\n";
    std::cout << "    rather than nested -- and a skipped child is reported, never silent.\n";
}

std::string workspace_last_loaded_file() {
    return last_loaded_workspace_file();
}

// ---------------------------------------------------------------------------
// R128, AS AMENDED BY R131. OPEN ... AS <name> ENTERS A WORKSPACE.
//
// Owner, 2026-08-26: "we can also open two dir into two workspaces too", and
// the name was the directory LEAF with `AS <name>` to override. Two
// directories opened are two workspaces; the areas of each join their own.
//
// R131 (2026-08-29) WITHDREW THE LEAF HALF AND KEPT THE REST. The capability
// -- two directories, two workspaces -- is unchanged; it is now spelled with
// AS. What went is the IMPLICIT name, because a name derived from the resolved
// path made the ENVIRONMENT name the workspace, and R131 rules the dependency
// the other way. Everything below this line is therefore reached only from an
// `AS <name>` open, and the origin table it guards has exactly that many
// writers. A bare OPEN reaches none of it: it joins the current workspace,
// records no origin, and mints no catalog row.
//
// RE-ENTRY RATHER THAN REFUSAL OR A SUFFIX. WORKSPACE NEW refuses a duplicate
// name outright, and rightly -- two live workspaces on one name is an
// ambiguity. But a second OPEN of the same directory is not an attempt to make
// a second workspace, it is a NAVIGATION back to the one that directory
// already has. Refusing would make a harmless act an error; uniquifying
// (SALES, SALES_2) would put two workspaces on one directory, which is the
// ambiguity the refusal exists to prevent. So it SWITCHes.
//
// A COLLISION ACROSS ROOTS IS STILL REFUSED, and that is the honest case: two
// different directories whose leaf is the same name really are two workspaces
// wanting one handle. AS <name> is the way out, and the refusal says so.
// ---------------------------------------------------------------------------
// WHICH DIRECTORY A WORKSPACE WAS OPENED FROM, and why this table has to exist.
//
// FOUND BY RUNNING IT, 2026-08-26. The first cut decided re-entry on the NAME
// alone, and that answers the SAME for two different questions: "the same
// directory again, so re-enter" and "a DIFFERENT directory whose leaf happens
// to match, so collide". Measured: with SALES open from dbf/SALES, a
// `WORKSPACE OPEN other/SALES` walked straight into the first workspace and
// opened a foreign table into it. The AIF-118 shape -- one answer for two
// states -- in the guard written to prevent an ambiguity.
//
// THE MEMBERS CANNOT ANSWER IT. Deriving the origin from where member 0's file
// lives works until the workspace is empty, and an empty workspace would then
// answer the same as a mismatched one -- R6, the same defect one layer down.
// So the origin is RECORDED, at the moment it is known.
//
// SESSION-LOCAL AND STATED AS SUCH: this is a process map, not a catalog
// field. A workspace re-created in a later process has no recorded origin and
// the first OPEN ... AS claims it (below). WORKSPACES.dbf carries DBF_ROOT and
// is the place a durable answer belongs; wiring that is R131 Q3 and is still
// unruled -- and note WORKSPACES.dbf declares DBF_ROOT and IDX_ROOT only, so
// the LMDB slot has no durable column to be written to at all.
static std::map<std::uint64_t, std::string>& workspace_origin_table() {
    static std::map<std::uint64_t, std::string> t;
    return t;
}

static std::string canonical_dir_key(const fs::path& dir) {
    std::error_code ec;
    fs::path c = fs::weakly_canonical(dir, ec);
    return s8(ec ? dir : c);
}

static bool same_dir_key(const std::string& a, const std::string& b) {
#if defined(_WIN32)
    return ci_equal(a, b);
#else
    return a == b;
#endif
}

static bool workspace_enter_for_open(const std::string& nm, const fs::path& dir) {
    const std::string want = canonical_dir_key(dir);
    const std::uint64_t existing = xbase::workspace::find_by_name_ci(nm);
    if (existing != 0) {
        auto& origins = workspace_origin_table();
        const auto it = origins.find(existing);
        if (it == origins.end()) {
            // No origin recorded -- the workspace came from WORKSPACE NEW, or
            // from a previous process. The first OPEN claims it rather than
            // refusing, because there is no evidence of a conflict and making
            // a person rename around a workspace they created by hand would be
            // ceremony, not safety.
            origins[existing] = want;
        } else if (!same_dir_key(it->second, want)) {
            std::cout << "WORKSPACE OPEN: refused. The name " << nm
                      << " is already the workspace for a DIFFERENT directory.\n"
                      << "  open  : " << it->second << "\n"
                      << "  asked : " << want << "\n"
                      << "  Two directories cannot share one workspace name -- the name is the\n"
                      << "  handle a person uses. Use WORKSPACE OPEN <dir> AS <name>.\n";
            return false;
        }
        if (!xbase::workspace::set_current_handle(existing)) {
            std::cout << "WORKSPACE OPEN: could not enter workspace " << nm << ".\n";
            return false;
        }
        std::cout << "WORKSPACE OPEN: re-entering workspace " << existing
                  << " (" << nm << "); adding only what is not already open.\n";
        return true;
    }

    // Born durable, exactly as WORKSPACE NEW does it -- same helper, same
    // order. A catalog that cannot be written is a refusal and not a warning,
    // and it must fire BEFORE anything opens, so a refusal leaves the session
    // exactly as it found it.
    std::uint64_t wsId = 0;
    bool adopted = false;
    std::string derr;
    if (!ws_memo::ensure_durable_workspace(nm, wsId, adopted, derr)) {
        std::cout << (derr.empty()
                        ? std::string("WORKSPACE OPEN: could not allocate a durable WS_ID.")
                        : derr) << "\n";
        std::cout << "  Nothing was opened.\n";
        return false;
    }
    const std::uint64_t h = xbase::workspace::create(nm, 0);
    if (h == 0) {
        std::cout << "WORKSPACE OPEN: could not create workspace " << nm << ".\n";
        return false;
    }
    // R131 Q2 -- INHERIT. A workspace is stamped with the environment that was
    // current when it was born, so "what are this workspace's roots" never has
    // to answer "nothing". OPEN ... AS is a creating form and stamps like NEW.
    cli::workspace_roots_ensure_stamped(xbase::workspace::current_handle());
    cli::workspace_roots_bind_from_slots(h);
    if (!xbase::workspace::set_ws_id(h, wsId)) {
        std::cout << "WORKSPACE OPEN: handle " << h << " would not take WS_ID " << wsId
                  << ". The catalog row stands; the runtime handle does not know about it.\n";
    }
    if (!xbase::workspace::set_current_handle(h)) {
        std::cout << "WORKSPACE OPEN: created workspace " << nm
                  << " but could not enter it.\n";
        return false;
    }
    workspace_origin_table()[h] = want;
    std::cout << "WORKSPACE OPEN: workspace " << h << "  name " << nm
              << "  WS_ID " << wsId << "  <- " << s8(dir) << "\n";
    if (adopted) {
        std::cout << "  ADOPTED the durable identity this name already holds in the "
                     "catalog.\n";
    }
    return true;
}

// R131, 2026-08-29. THE LEAF-NAMING WRAPPER STOOD HERE and is gone with the
// ruling: no OPEN derives a workspace name from a directory any more, so this
// file has no caller for it. xbase::workspace::name_for_directory() is NOT
// removed -- it lives in include/xbase/workspace_naming.hpp for the GUI (R122:
// src/gui does not link src/cli), and removing a shared rule because one of
// its two callers stopped asking would be the R5 shape in reverse.

void cmd_WORKSPACE(xbase::DbArea& current, std::istringstream& in) {
    string arg_line;
    std::getline(in, arg_line);
    string args = trim_copy(arg_line);

    string sub_command, rest_of_args;
    if (args.empty()) {
        sub_command.clear();
        rest_of_args.clear();
    } else {
        auto first_space = args.find_first_of(" \t");
        if (first_space == string::npos) {
            sub_command = trim_copy(args);
            rest_of_args.clear();
        } else {
            sub_command  = trim_copy(args.substr(0, first_space));
            rest_of_args = trim_copy(args.substr(first_space + 1));
        }
    }

    sub_command = to_lower(trim_copy(sub_command));
    rest_of_args = trim_copy(rest_of_args);

    try {
        if (sub_command == "usage" || sub_command == "help" || sub_command == "?") {
            workspace_print_usage();

        } else if (sub_command == "registry") {
            // AIF-078 stage 2. An observer, deliberately: a registry nothing
            // can read is a registry no spec can assert, and this house has
            // just spent a day on columns that never varied and mechanisms
            // that never fired. Every line here is a FIELD of the membership,
            // not a summary of it, so a spec can go red on contents.
            const auto hs = xbase::workspace::handles();
            std::cout << "WORKSPACE REGISTRY (runtime membership)\n";
            std::cout << "  current handle : " << xbase::workspace::current_handle() << "\n";
            std::cout << "  recursion      : "
                      << (xbase::workspace::recursion_enabled() ? "ON" : "OFF") << "\n";
            std::cout << "  workspaces     : " << hs.size() << "\n";
            for (const auto h : hs) {
                const auto mem = xbase::workspace::members(h);
                // AIF-078 stage 3 added parent and depth. They are printed as
                // FIELDS, per line, for the same reason the member list is: a
                // spec has to be able to go red on the SHAPE of the tree, not
                // just on a count that happens to match.
                // D10: the durable rung, printed beside the session one so a
                // reader can see BOTH and a spec can assert on either. A 0
                // reads as "(none yet)" rather than as the number zero,
                // because 0 is not a legal WS_ID and printing it bare would
                // invite someone to compare against it.
                const std::uint64_t wsid = xbase::workspace::ws_id_of(h);
                std::cout << "  handle " << h
                          << "  name " << xbase::workspace::name_of(h)
                          << "  parent " << xbase::workspace::parent_of(h)
                          << "  depth " << xbase::workspace::depth_of(h)
                          << "  members " << mem.size()
                          << "  WS_ID " << (wsid ? std::to_string(wsid)
                                                 : std::string("(none yet)")) << "\n";
                for (std::size_t i = 0; i < mem.size(); ++i) {
                    if (mem[i] < 0) continue;   // vacated local slot, awaiting reuse
                    // 0-based, matching the engine slot beside it (owner ruling
                    // 2026-08-22). The two columns now agree on where counting
                    // starts, which is the whole point of the rebase.
                    // AIF-078 2026-08-23: the AREA's session handle printed
                    // beside its two POSITIONS, which is the identity ladder
                    // made visible in one line -- local slot and engine slot
                    // are addresses and are REUSED; the handle is a name and is
                    // never reused. This is also what gives DbArea::areaHandle()
                    // a reader: a field with a writer and no readers is the
                    // AIF-079 shape, and minting one while closing another
                    // would have been a poor trade.
                    auto* eng_for_handle = shell_engine();
                    const std::uint64_t ah =
                        (eng_for_handle && mem[i] >= 0 && mem[i] < xbase::MAX_AREA)
                            ? eng_for_handle->area(mem[i]).areaHandle()
                            : 0;
                    std::cout << "    local " << i
                              << "  engine slot " << mem[i]
                              << "  area handle " << ah << "\n";
                }
            }

            // AIF-120 I1.3a -- the R112 migration instrument, read here.
            //
            // R112 sec 6a ruled first-wins-plus-warning admissible ONLY as an
            // instrumented phase whose counter has to reach a measured zero
            // before the hard refusal lands. A printed warning nobody counts is
            // the thing that ruling rejected, so the count is a FIELD of the
            // registry, assertable by a spec, and it is printed even when it is
            // zero: "absent" and "not instrumented" must not look alike.
            {
                const std::size_t amb = cli::ambiguity_count();
                std::cout << "  name ambiguity : " << amb << " resolution(s)\n";
                for (const auto& h2 : cli::ambiguity_ledger()) {
                    std::cout << "    name " << h2.name
                              << "  site " << h2.site
                              << "  chose area " << h2.chosen_slot
                              << "  hits " << h2.hits
                              << "  candidates";
                    for (std::size_t k = 0; k < h2.engine_slots.size(); ++k) {
                        std::cout << " ws" << h2.ws_handles[k]
                                  << ":a" << h2.engine_slots[k];
                    }
                    std::cout << "\n";
                }
            }

        } else if (sub_command == "new") {
            // AIF-078 stage 3. The runtime creator.
            //
            // WHY IT IS IN THIS STAGE AND NOT STAGE 4. close_workspace()'s
            // recursive branch has exactly one way to be exercised: a
            // workspace with a child. Without a way to make one, stage 3 would
            // ship a recursion guard, a depth cap and a post-order walk that
            // NOTHING can reach -- which is the AIF-079 shape this lane has
            // now catalogued four times (wasStale, cursor_hook::notify, the
            // relation depth cap, the whole src/workspace namespace). A
            // mechanism with zero call sites is not "ready for stage 4", it is
            // unproven code wearing a plan as an alibi.
            //
            // WAS "Runtime only: no catalog row is written." NO LONGER, and
            // the change is the whole of AIF-078 D10.1 (steward, 2026-08-23:
            // "i want a ws_id"). A workspace is BORN DURABLE: NEW either
            // adopts the durable identity its name already means in the
            // catalog, or writes a birth row to mint one. WORKSPACES.dbf is
            // still the persistence authority -- that has not changed. What
            // changed is that a workspace no longer has to be SAVED before it
            // can be referred to from outside this process, which is what a
            // workspace-scoped relation edge will need (D10.4).
            //
            // ORDER MATTERS: the durable identity is allocated BEFORE the
            // runtime handle exists, so a catalog that refuses leaves nothing
            // half-born to roll back.
            auto toks = split_tokens(rest_of_args);
            if (toks.empty()) {
                std::cout << "WORKSPACE NEW: missing name.\n";
                std::cout << "  Use: WORKSPACE NEW <name> [UNDER <parent-name-or-handle>]\n";
                return;
            }

            const string nm = toks[0];
            std::uint64_t parent = 0;

            if (toks.size() >= 2) {
                if (!ci_equal(toks[1], "under") || toks.size() < 3) {
                    std::cout << "WORKSPACE NEW: unexpected '" << toks[1] << "'.\n";
                    std::cout << "  Use: WORKSPACE NEW <name> [UNDER <parent-name-or-handle>]\n";
                    return;
                }
                parent = resolve_workspace_token(toks[2]);
                if (parent == 0) {
                    std::cout << "WORKSPACE NEW: no such parent workspace: " << toks[2] << "\n";
                    return;
                }
            }

            if (xbase::workspace::find_by_name_ci(nm) != 0) {
                std::cout << "WORKSPACE NEW: a workspace named " << nm
                          << " already exists; names are the handle a person uses "
                             "and two of them is an ambiguity, not a convenience.\n";
                return;
            }

            const int entry_area = workspace_entry_area(0);
            if (entry_area < 0) {
                std::cout << "WORKSPACE NEW: no unused area available; close a table first. Nothing was created.\n";
                return;
            }

            // D10.1: durable first. A refusal here opens nothing.
            std::uint64_t wsId = 0;
            bool adopted = false;
            std::string derr;
            // ws_memo:: qualified for the same reason save_to_memo is at the
            // SAVE site -- the catalog helpers all live in that namespace.
            // R137: a container is stamped by its DURABLE id, never by the
            // session handle, and a parent that EXISTS but has no durable id
            // is REFUSED HERE rather than downgraded to 0 -- because 0 already
            // means "no container declared", and one value must not carry two
            // meanings. This refusal sits beside create()'s absent-parent
            // refusal and would_cycle: declaration time, before anything is
            // built on the edge.
            std::uint64_t parentWsId = 0;
            int           newDepth   = 0;
            if (parent != 0) {
                parentWsId = xbase::workspace::ws_id_of(parent);
                if (parentWsId == 0) {
                    std::cout << "WORKSPACE NEW: refused -- the parent workspace has no"
                                 " durable identity yet, so its containment cannot be"
                                 " recorded.\n";
                    std::cout << "  A parent must be durable before a child can name it"
                                 " (R137). Nothing was created.\n";
                    return;
                }
                newDepth = xbase::workspace::depth_of(parent) + 1;
            }
            if (!ws_memo::ensure_durable_workspace(nm, wsId, adopted, derr,
                                                   parentWsId, newDepth)) {
                std::cout << (derr.empty()
                                ? std::string("WORKSPACE NEW: could not allocate a durable "
                                              "WS_ID.")
                                : derr)
                          << "\n";
                std::cout << "  Nothing was created. A workspace is born durable "
                             "(AIF-078 D10.1), so a catalog that cannot be written "
                             "is a refusal, not a warning.\n";
                return;
            }

            const std::uint64_t h = xbase::workspace::create(nm, parent);
            if (h == 0) {
                std::cout << "WORKSPACE NEW: refused.\n";
                return;
            }
            // R131 Q2 -- INHERIT, ruled 2026-08-29. The new workspace is
            // stamped with the environment that is current RIGHT NOW, so the
            // owner's sequence (NEW / SWITCH / SET PATH / OPEN) has something
            // to resolve against at every step and the third line is
            // CUSTOMARY rather than mandatory.
            //
            // The alternative -- start empty -- was rejected on measurement,
            // not taste: dottalk::paths::get_slot has 102 call sites, many in
            // code that never opted into workspaces (bbs_store, cmd_smtp,
            // cmd_drawio), so a SWITCH into an unstamped workspace would blank
            // a global all of them read. "Start empty" is not the stricter
            // reading; it is a session-wide outage fired by a navigation verb.
            cli::workspace_roots_ensure_stamped(xbase::workspace::current_handle());
            cli::workspace_roots_bind_from_slots(h);
            // Checked, not assumed. set_ws_id refuses an unknown handle, a
            // zero id, and a RE-stamp with a different id -- and the house
            // rule is to count successes rather than attempts.
            if (!xbase::workspace::set_ws_id(h, wsId)) {
                std::cout << "WORKSPACE NEW: handle " << h << " would not take WS_ID "
                          << wsId << ". The catalog row stands; the runtime handle "
                             "does not know about it.\n";
            }

            std::cout << "WORKSPACE NEW: handle " << h << "  name " << nm
                      << "  parent " << parent
                      << "  depth " << xbase::workspace::depth_of(h)
                      << "  WS_ID " << wsId << "\n";
            if (adopted) {
                // Announced, never silent: adopting is a different act from
                // minting, and a person who expected a fresh id needs to be
                // told their name already meant something.
                std::cout << "  ADOPTED the durable identity this name already holds "
                             "in the catalog. WS_NAME is the key, so a live chain "
                             "under this name keeps its WS_ID rather than gaining "
                             "a second one.\n";
            }
            xbase::workspace::set_current_handle(h);
            (void)select_engine_area(entry_area);
            std::cout << "  Current workspace: " << nm << "; area " << entry_area
                      << " (no table open). New tables join this workspace.\n";

        } else if (sub_command == "destroy") {
            // AIF-078 D10.3 (steward, 2026-08-23: "it is the same lane").
            //
            // The return leg of D10.1. This is also where
            // xbase::workspace::destroy() finally gets a call site: it has
            // been defined, correct, and CALLED BY NOTHING since stage 3 --
            // the fifth AIF-079 instance this lane has catalogued, and the
            // first one this lane has closed.
            //
            // ORDER IS THE WHOLE SAFETY ARGUMENT. Every RUNTIME precondition
            // is checked BEFORE the catalog is touched. Retiring the durable
            // row first and only then discovering the workspace still holds
            // areas would leave a LIVE workspace with NO identity -- and its
            // name freshly adoptable, so the next WORKSPACE NEW would hand a
            // living workspace's identity to a different one. Validate
            // everything, then mutate: writeback's gather-all-before-writing,
            // pointed at deletion.
            //
            // destroy() enforces the same three refusals itself and returns a
            // bare bool. They are re-checked here, individually, so the verb
            // can say WHICH one fired. A refusal that does not name its reason
            // is the exact shape this lane keeps finding.
            auto toks = split_tokens(rest_of_args);
            if (toks.empty()) {
                std::cout << "WORKSPACE DESTROY: missing target.\n";
                std::cout << "  Use: WORKSPACE DESTROY <name-or-handle>\n";
                return;
            }

            const std::uint64_t h = resolve_workspace_token(toks[0]);
            if (h == 0) {
                // THE OLD ANSWER IS STILL THE ANSWER WHEN IT IS THE WHOLE TRUTH.
                // Specs depend on this exact line for a clean start: MWXSHAKE's
                // section 1 header and l3_catalog_isolation_arm's teardown both
                // say "on a clean start every line here prints 'no such
                // workspace' and changes nothing". No live row, no change.
                // ws_memo:: qualified for the same reason retire_durable_workspace
                // is at the DESTROY write below: the catalog helpers live in that
                // namespace and the dispatch does not.
                const std::uint64_t head = ws_memo::catalog_live_head_id(toks[0]);
                if (head == 0) {
                    std::cout << "WORKSPACE DESTROY: no such workspace: " << toks[0] << "\n";
                    return;
                }
                std::cout << "WORKSPACE DESTROY: no handle for '" << toks[0]
                          << "' in this session -- but the CATALOG HOLDS A LIVE ROW"
                             " for that name, WS_ID " << head << ".\n";
                std::cout << "  This is a CATALOG-ONLY HEAD. DESTROY resolves names through the\n"
                             "  RUNTIME registry, so it cannot reach the row, and the bare\n"
                             "  'no such workspace' it used to answer read as though the name\n"
                             "  were free. It is not: the next WORKSPACE NEW would ADOPT it.\n";
                std::cout << "  Retire it with adopt-then-DESTROY, which is the two lines that\n"
                             "  give the head a handle and then supersede it:\n";
                std::cout << "      WORKSPACE NEW " << toks[0] << "\n";
                std::cout << "      WORKSPACE DESTROY " << toks[0] << "\n";
                std::cout << "  NEW reports ADOPTED and keeps WS_ID " << head << "; DESTROY then\n"
                             "  supersedes it. No new row is written and no delete flag is set,\n"
                             "  so the history stays readable. WORKSPACE DELETE reaches the same\n"
                             "  head without adoption -- heavier, and it flags the row.\n";
                return;
            }
            if (h == xbase::workspace::kDefaultHandle) {
                std::cout << "WORKSPACE DESTROY: DEFAULT cannot be destroyed.\n";
                std::cout << "  Invariant I1: an area belongs to exactly ONE workspace and "
                             "there is no null one, which needs DEFAULT to outlive every "
                             "other workspace.\n";
                return;
            }

            const std::size_t mem = xbase::workspace::member_count(h);
            if (mem != 0) {
                std::cout << "WORKSPACE DESTROY: refused -- workspace " << h << " ("
                          << xbase::workspace::name_of(h) << ") still holds "
                          << mem << " open area(s).\n";
                std::cout << "  Close them first (WORKSPACE SWITCH " << xbase::workspace::name_of(h)
                          << ", then WORKSPACE CLOSE). Destroy does not cascade, so it can never be the thing "
                             "that silently orphaned an open area. Nothing was changed.\n";
                return;
            }

            const auto kids = xbase::workspace::children(h);
            if (!kids.empty()) {
                std::cout << "WORKSPACE DESTROY: refused -- workspace " << h << " ("
                          << xbase::workspace::name_of(h) << ") has "
                          << kids.size() << " nested workspace(s):\n";
                for (const auto k : kids) {
                    std::cout << "  handle " << k << "  name "
                              << xbase::workspace::name_of(k) << "\n";
                }
                std::cout << "  Destroy them first. A parent removed out from under its "
                             "children would leave their parent pointer naming a handle "
                             "that resolves to nothing. Nothing was changed.\n";
                return;
            }

            // Name is captured BEFORE the runtime entry goes away: WS_NAME is
            // the catalog key, and after destroy() there is nothing left to
            // ask.
            const std::string  dnm   = xbase::workspace::name_of(h);
            const std::uint64_t known = xbase::workspace::ws_id_of(h);

            std::uint64_t retired = 0;
            bool hadRow = false;
            std::string derr;
            if (!ws_memo::retire_durable_workspace(dnm, retired, hadRow, derr)) {
                std::cout << (derr.empty()
                                ? std::string("WORKSPACE DESTROY: could not retire the "
                                              "durable row.")
                                : derr)
                          << "\n";
                std::cout << "  Nothing was destroyed. The runtime workspace is untouched, "
                             "which is the safe half to be left holding.\n";
                return;
            }

            // R128: the origin map is keyed by handle, so a retired handle's
            // entry must go with it. A stale origin would make a later
            // workspace of the same name refuse a directory it never saw.
            workspace_origin_table().erase(h);
            cli::views::clear(h);   // DQ-0263
            if (!xbase::workspace::destroy(h)) {
                // Every precondition destroy() checks was checked above, so
                // reaching here means the two disagree. Say so loudly rather
                // than reporting a success that did not happen -- and note the
                // catalog row IS already retired at this point.
                std::cout << "WORKSPACE DESTROY: the runtime registry refused handle " << h
                          << " AFTER its durable row was retired.\n";
                std::cout << "  This should be unreachable -- the verb re-checks every "
                             "refusal destroy() makes. The catalog now has no live row for '"
                          << dnm << "' while the handle still exists. Report this.\n";
                return;
            }

            std::cout << "WORKSPACE DESTROY: handle " << h << "  name " << dnm << "\n";
            if (hadRow) {
                std::cout << "  Durable identity RETIRED: WS_ID " << retired
                          << " -- its live catalog row is now SUPERSEDED, so the name has "
                             "no live row and a future WORKSPACE NEW " << dnm
                          << " will mint a FRESH WS_ID rather than adopt this one.\n";
                std::cout << "  History kept: every row in the chain is still there and "
                             "still readable. A destroyed workspace leaves a record, not a "
                             "hole.\n";
            } else {
                std::cout << "  No live catalog row to retire"
                          << (known ? " (the runtime handle carried WS_ID " +
                                      std::to_string(known) + ", which the catalog does not "
                                      "list as live)"
                                    : " (this workspace never had a durable identity)")
                          << ". The runtime workspace is gone.\n";
            }
            std::cout << "  Handle " << h << " is NOT reused: a stale handle held by an area "
                         "must resolve to 'gone' and never to somebody else.\n";

        } else if (sub_command == "delete" || sub_command == "purge") {
            // AIF-078. Steward ruling 2026-08-24: shape "A -- flag, never
            // pack". Implementation notes and the no-pack argument live on
            // delete_durable_workspace above.
            //
            // THE VERB WAS CALLED "PURGE" UNTIL THE OWNER READ ITS OUTPUT.
            // "how could you ever locate a purged row, it is gone forever,
            // delete is a flag and that means the row still exists just
            // ignored." Exactly right, and it indicted the name: this verb
            // sets the delete flag and SUPERSEDED and the row stays on disk
            // PERMANENTLY -- which is the whole design, since max(WS_ID)+1
            // needs those rows COUNTED to hold the high-water mark. The name
            // promised removal and the implementation guarantees the opposite.
            //
            // In xBase the pair is exact: DELETE flags and the row is ignored,
            // PACK removes it. "Purge" belongs on the PACK side, so every
            // sentence of the form "LOCATE reaches a purged row" was nonsense
            // on its face -- and it misled the OWNER, reading output written
            // by its own author. The name reached further than any definition
            // could have.
            //
            // So the verb is WORKSPACE DELETE, and THE DELIBERATE ABSENCE OF A
            // WORKSPACE PACK now says what a paragraph used to. PURGE stays
            // accepted -- scripts and habits spell it, the same reasoning that
            // kept -WithGui working when the GUI became the default.
            //
            // THE REFUSAL RULE CHANGED BETWEEN DESIGN AND CODE, and the reason
            // is worth keeping. The design said "PURGE refuses while the name
            // has a LIVE catalog row -- DESTROY it first", on the tidy theory
            // that DESTROY retires and PURGE erases. Then DESTROY's own
            // dispatch was read: it resolves its target through
            // resolve_workspace_token(), i.e. the RUNTIME registry, and
            // answers "no such workspace" for anything not currently declared.
            //
            // So a CATALOG-ONLY live head -- goneprobe, ls_probe, wm_regress
            // and the ten others the 2026-08-24 census found -- is reachable
            // by NEITHER verb under that rule. The clause would have fenced
            // off the exact rows the verb was ruled in to deal with. It was
            // asserted without checking the adjacent verb, which is the same
            // mistake as calling workarea_util "a shared home" before checking
            // the second consumer could link it.
            //
            // What is refused instead is what actually needs protecting: a
            // workspace that is DECLARED RIGHT NOW. Yanking the identity out
            // from under a live runtime workspace would leave it running with
            // no durable row and its name freshly adoptable -- the failure
            // DESTROY's own ordering comment is built to avoid.
            auto toks = split_tokens(rest_of_args);
            if (toks.empty()) {
                std::cout << "WORKSPACE DELETE: missing target.\n";
                std::cout << "  Use: WORKSPACE DELETE <name>   (WORKSPACE PURGE is an accepted alias)\n";
                std::cout << "  Flags CATALOG ROWS by WS_NAME -- sets the delete flag and SUPERSEDED. Nothing is removed and there is deliberately no WORKSPACE PACK. This is catalog "
                             "hygiene, not a session verb.\n";
                return;
            }
            const std::string pnm = trim_copy(toks[0]);

            if (xbase::workspace::find_by_name_ci(pnm) != 0) {
                std::cout << "WORKSPACE DELETE: refused -- '" << pnm
                          << "' is a workspace DECLARED IN THIS SESSION.\n";
                std::cout << "  Retire it first (WORKSPACE DESTROY " << pnm
                          << "), which supersedes its live row and releases the "
                             "name. Deleting a declared workspace's rows would leave it "
                             "running with no durable identity. Nothing was "
                             "changed.\n";
                return;
            }
            if (ci_equal(pnm, "DEFAULT")) {
                std::cout << "WORKSPACE DELETE: DEFAULT cannot be deleted.\n";
                std::cout << "  Invariant I1 needs DEFAULT to outlive every other "
                             "workspace, and that applies to its history too.\n";
                return;
            }

            ws_memo::WsDeleteResult pr;
            std::string perr;
            if (!ws_memo::delete_durable_workspace(pnm, pr, perr)) {
                std::cout << (perr.empty()
                                ? std::string("WORKSPACE DELETE: the catalog write failed.")
                                : perr)
                          << "\n";
                if (!pr.ids.empty()) {
                    std::cout << "  PARTIAL: " << pr.ids.size()
                              << " row(s) were already purged before the stop. The "
                                 "catalog is consistent -- every purged row carries "
                                 "BOTH the delete flag and SUPERSEDED -- but the "
                                 "chain is not fully done. Re-run to finish.\n";
                }
                return;
            }

            if (pr.ids.empty() && pr.already.empty()) {
                std::cout << "WORKSPACE DELETE: no catalog rows carry the name '"
                          << pnm << "'. Nothing was changed.\n";
                return;
            }

            const auto say_ids = [](const std::vector<std::uint64_t>& v) {
                for (std::size_t i = 0; i < v.size(); ++i) {
                    std::cout << (i ? "," : " ") << v[i];
                }
            };

            std::cout << "WORKSPACE DELETE: name " << pnm << "\n";
            // WHAT THE RENAME BOUGHT, VISIBLE HERE. Under the old name this
            // block needed four paragraphs explaining that nothing was removed,
            // because the verb was called PURGE and the behaviour was the
            // opposite. Called DELETE, most of that is carried by the word: an
            // xBase reader already knows DELETE flags and PACK removes. What is
            // left is the one thing the vocabulary does NOT say -- that there is
            // deliberately no WORKSPACE PACK, and why.
            if (pr.ids.empty()) {
                std::cout << "  Nothing to do: all " << pr.already.size()
                          << " row(s) for this name were ALREADY deleted, WS_ID";
                say_ids(pr.already);
                std::cout << "\n";
            } else {
                std::cout << "  Deleted " << pr.ids.size() << " row(s), WS_ID";
                say_ids(pr.ids);
                std::cout << "\n";
                if (!pr.already.empty()) {
                    std::cout << "  " << pr.already.size()
                              << " further row(s) were ALREADY deleted and did not change, WS_ID";
                    say_ids(pr.already);
                    std::cout << "\n";
                }
            }
            if (pr.had_live) {
                std::cout << "  One of them was a LIVE HEAD: a WORKSPACE NEW " << pnm
                          << " would have ADOPTED it and inherited whatever the last "
                             "run left in that row. It will now mint fresh.\n";
            }
            std::cout << "  HIGH-WATER MARK PRESERVED: the next WS_ID is still "
                      << (pr.high + 1) << ".\n";
            std::cout << "  THERE IS DELIBERATELY NO WORKSPACE PACK. Allocation is "
                         "max(WS_ID)+1 derived from the surviving rows, so the "
                         "deleted rows must keep being COUNTED. Pack this catalog "
                         "and the next WORKSPACE NEW would inherit a deleted "
                         "workspace's durable identity.\n";
            // CORRECTED 2026-08-24, same day, by AIF-123. This line used to say
            // "LOCATE reaches them even with SET DELETED ON", which was true of
            // the engine when it was written and stopped being true a few hours
            // later when the delete rung was restored in filter::visible().
            // A verb that describes engine behaviour has to be corrected when
            // the engine changes, or it becomes the most authoritative wrong
            // answer in the system -- the user reads it at the moment of doing
            // the thing.
            std::cout << "  The rows are hidden under SET DELETED ON and visible under "
                         "SET DELETED OFF (AIF-123). What stops a WORKSPACE NEW "
                         "adopting them is SUPERSEDED, not the delete flag.\n";

        } else if (sub_command == "switch") {
            auto toks = split_tokens(rest_of_args);
            if (toks.empty()) {
                std::cout << "WORKSPACE SWITCH: missing target.\n";
                std::cout << "  Use: WORKSPACE SWITCH <name-or-handle>\n";
                return;
            }
            const std::uint64_t h = resolve_workspace_token(toks[0]);
            if (h == 0) {
                std::cout << "WORKSPACE SWITCH: no such workspace: " << toks[0] << "\n";
                return;
            }
            const int entry_area = workspace_entry_area(h);
            if (entry_area < 0) {
                std::cout << "WORKSPACE SWITCH: destination is empty and no unused area is available; close a table first.\n";
                return;
            }
            // R131. STAMP THE ONE WE ARE LEAVING FIRST, and the order is
            // load-bearing rather than tidy. Under Q2 every workspace the CLI
            // creates is stamped at birth, which leaves exactly one that is
            // not: DEFAULT, built inside xbase before any command has run. If
            // DEFAULT were stamped lazily when it becomes a TARGET, it would
            // be stamped from whatever the workspace we are leaving had set --
            // so DEFAULT would inherit a foreign environment the first time
            // anyone switched back to it. Stamping the OUTGOING handle means
            // DEFAULT is captured while its own slots are still in force.
            cli::workspace_roots_ensure_stamped(xbase::workspace::current_handle());

            xbase::workspace::set_current_handle(h);
            std::cout << "WORKSPACE SWITCH: current handle " << h
                      << " (" << xbase::workspace::name_of(h) << ")"
                      << ", depth " << xbase::workspace::depth_of(h)
                      << ", members " << xbase::workspace::member_count(h) << "\n";

            // R131 sec 1 and 11.2: the environment follows the workspace. This
            // is the line that closes sec 3's founding defect -- MCC's
            // STUDENTS resolving its LMDB env under the Cascade bundle because
            // Cascade was opened last. It ANNOUNCES what it moves; see
            // workarea_util.hpp for why that is not decoration.
            cli::workspace_roots_ensure_stamped(h);
            (void)cli::workspace_roots_apply_to_slots(h);
            (void)select_engine_area(entry_area);
            std::cout << "  Current area: " << entry_area
                      << (get_area_0based(entry_area).isOpen() ? "\n" : " (no table open)\n");

        } else if (sub_command == "add") {
            auto toks = split_tokens(rest_of_args);

            if (toks.empty()) {
                std::cout << "WORKSPACE ADD: missing DBF target.\n";
                std::cout << "  Use: WORKSPACE ADD <file.dbf> [AUTO|CNX|INX|IDX|CDX|NOINDEX] [FALLBACK] [TABLE]\n";
                return;
            }

            if (ci_equal(toks[0], "cnx") || ci_equal(toks[0], "inx") ||
                ci_equal(toks[0], "idx") || ci_equal(toks[0], "cdx") ||
                ci_equal(toks[0], "auto") || parse_noindex_ci(toks[0])) {
                std::cout << "WORKSPACE ADD: target must come first.\n";
                std::cout << "  Use: WORKSPACE ADD <target> [AUTO|CNX|INX|IDX|CDX|NOINDEX] [FALLBACK] [TABLE]\n";
                return;
            }

            fs::path spec = fs::path(toks[0]);
            bool want_fallback = false;
            bool want_table = false;
            IndexMode indexMode = IndexMode::Auto;

            for (size_t i = 1; i < toks.size(); ++i) {
                const std::string& tok = toks[i];

                if (parse_recursive_ci(tok)) {
                    std::cout << "WORKSPACE ADD: recursive is not supported for single-table add.\n";
                    return;
                }
                if (parse_fallback_ci(tok)) { want_fallback = true; continue; }
                if (parse_table_ci(tok)) { want_table = true; continue; }
                if (parse_noindex_ci(tok)) { indexMode = IndexMode::None; continue; }

                if (auto m = parse_index_mode_ci(tok)) {
                    indexMode = *m;
                    continue;
                }

                std::cout << "WORKSPACE ADD: unknown option '" << tok << "' (ignored).\n";
            }

            if (want_fallback && indexMode == IndexMode::None) {
                std::cout << "WORKSPACE ADD: FALLBACK ignored (CNX/INX/CDX not specified).\n";
                want_fallback = false;
            }

            spec = resolve_open_target(spec);
            if (!fs::exists(spec) || !fs::is_regular_file(spec) || !ieq_ext(spec, ".dbf")) {
                std::cout << "WORKSPACE ADD: Path not found or unsupported: " << s8(spec) << "\n";
                std::cout << "  Use: WORKSPACE ADD <file.dbf> [AUTO|CNX|INX|IDX|CDX|NOINDEX] [FALLBACK] [TABLE]\n";
                return;
            }

            const int dup_area = find_open_area_for_path(spec);
            if (dup_area >= 0) {
                std::cout << "WORKSPACE ADD: table already open in area " << dup_area
                          << ": " << s8(spec) << "\n";
                (void)select_engine_area(dup_area);
                return;
            }

            const int area0 = first_closed_area_index();
            if (area0 < 0) {
                std::cout << "WORKSPACE ADD: no free work area is available"
                          << " (MAX_AREA=" << xbase::MAX_AREA << ").\n";
                return;
            }

            OpenResult r;
            r.area = area0;
            r.dbf = spec;

            std::string err;
            bool attached = false;
            r.opened = open_into_area(area0, spec, std::nullopt, &err, &attached, &r.indexError, "WORKSPACE ADD");
            r.indexAttached = attached;
            r.error = err;
            if (r.opened) {
                try {
                    xbase::DbArea& A = get_area_0based(area0);
                    r.indexFile = find_index_for_open_area(A, spec, indexMode, want_fallback);
                    if (r.indexFile.has_value()) {
                        r.indexAttached = attach_workspace_index(A, *r.indexFile, r.indexError);
                    }
                } catch (const std::exception& ex) {
                    r.indexError = ex.what();
                } catch (...) {
                    r.indexError = "unknown index attach error";
                }
            }

            std::cout << "WORKSPACE ADD: opening single table into area " << area0
                      << ": " << s8(spec)
                      << (want_table ? " [TABLE]" : "")
                      << "\n";
            print_open_results(std::vector<OpenResult>{r});

            if (r.opened) {
                (void)select_engine_area(area0);
#if HAVE_TABLE
                if (want_table) {
                    table_enable_for_area_if_open(area0);
                    std::cout << "WORKSPACE ADD: TABLE enabled for area " << area0 << ".\n";
                }
#else
                if (want_table) {
                    std::cout << "WORKSPACE ADD: TABLE requested but table_state module not present.\n";
                }
#endif
                refresh_relations_if_enabled_safe();
            }

        } else if (sub_command == "open") {
            auto toks = split_tokens(rest_of_args);

            if (!toks.empty() && (ci_equal(toks[0], "cnx") || ci_equal(toks[0], "inx") ||
                                  ci_equal(toks[0], "idx") || ci_equal(toks[0], "cdx") ||
                                  ci_equal(toks[0], "auto") || parse_noindex_ci(toks[0]))) {
                std::cout << "WORKSPACE OPEN: target must come first.\n";
                std::cout << "  Use: WORKSPACE OPEN <target> [AUTO|CNX|INX|IDX|CDX|NOINDEX] [FALLBACK] [recursive] [TABLE]\n";
                return;
            }

            fs::path spec = toks.empty() ? dbf_root() : fs::path(toks[0]);
            bool want_recursive = false;
            bool want_fallback  = false;
            bool want_table     = false;
            std::string as_name;                 // R128: AS <name> overrides the leaf
            IndexMode indexMode = IndexMode::Auto;

            for (size_t i = 1; i < toks.size(); ++i) {
                const std::string& tok = toks[i];

                if (ci_equal(tok, "as")) {
                    if (i + 1 >= toks.size()) {
                        std::cout << "WORKSPACE OPEN: AS needs a workspace name.\n";
                        return;
                    }
                    as_name = toks[++i];
                    continue;
                }
                if (parse_recursive_ci(tok)) { want_recursive = true; continue; }
                if (parse_fallback_ci(tok))  { want_fallback  = true; continue; }
                if (parse_table_ci(tok))     { want_table     = true; continue; }
                if (parse_noindex_ci(tok))   { indexMode = IndexMode::None; continue; }

                if (auto m = parse_index_mode_ci(tok)) {
                    indexMode = *m;
                    continue;
                }

                std::cout << "WORKSPACE OPEN: unknown option '" << tok << "' (ignored).\n";
            }

            if (want_fallback && indexMode == IndexMode::None) {
                std::cout << "WORKSPACE OPEN: FALLBACK ignored (CNX/INX/CDX not specified).\n";
                want_fallback = false;
            }

            try {
                auto* eng = shell_engine();
                if (eng && !dottalk::dirty::maybe_prompt_all(*eng, "WORKSPACE OPEN")) {
                    std::cout << "WORKSPACE OPEN canceled.\n";
                    return;
                }
            } catch (...) {}

            // R128. workspace_close_all() STOOD HERE. Removing it is the ruling:
            // "open should be additive or it will kill the other workspaces".
            // Note what else it cost -- the close ran BEFORE the path was even
            // resolved, so a mistyped directory closed the whole session and
            // then reported Path not found. That is gone with it.
            spec = resolve_open_target(spec);

            auto mode_tag = [&]() -> const char* {
                if (indexMode == IndexMode::Auto) return "AUTO INDEX";
                if (indexMode == IndexMode::ForceCnx) return "CNX";
                if (indexMode == IndexMode::ForceInx) return "INX/IDX";
                if (indexMode == IndexMode::ForceCdx) return "CDX(LMDB)";
                if (indexMode == IndexMode::None) return "NOINDEX";
                return nullptr;
            };

            if (fs::exists(spec) && fs::is_directory(spec)) {
                // A DIRECTORY IS A WORKSPACE (R128). Entered BEFORE anything
                // opens, because an area joins whichever workspace is current
                // when it is OPENED -- the model is SWITCH-then-open, never
                // open-then-assign, and this is that model obeyed rather than
                // a second placement policy.
                // R131 (owner ruling, 2026-08-29). A BARE `OPEN <dir>`
                // LANDS IN THE CURRENT WORKSPACE. It used to derive a name
                // from the resolved directory LEAF and enter a workspace of
                // that name, which let THE ENVIRONMENT NAME THE WORKSPACE.
                // MEASURED 2026-08-29: the one typed command `workspace open
                // dbf` produced workspace `dbf` under the default slots and
                // workspace `x64` after `SET PATH DBF ...\DBF\x64` -- same
                // command, different name, because the name was a function of
                // the path slots. R131 says a workspace OWNS its environment;
                // leaf naming ran that dependency backwards, and it is why the
                // sanctioned sequence NEW / SWITCH / SET PATH / OPEN never
                // worked: OPEN walked out of the workspace just created.
                //
                // R128 IS NOT REPEALED. "We can also open two dir into two
                // workspaces too" (owner, 2026-08-26) survives verbatim as the
                // AS form on the next line, together with its re-entry rule
                // and its cross-root refusal. What is withdrawn is only the
                // IMPLICIT name -- the one nobody typed.
                //
                // WHAT THIS COSTS, STATED: a bare OPEN no longer mints a
                // durable catalog row, so "this workspace came from here" is
                // no longer recorded for it. That record now requires AS.
                // DEFAULT still carries no WS_ID; whether it should is R131 Q3
                // and is deliberately NOT decided here.
                if (!as_name.empty()) {
                    if (!workspace_enter_for_open(as_name, spec)) return;
                } else {
                    const std::uint64_t cur_h = xbase::workspace::current_handle();
                    std::string cur_nm = xbase::workspace::name_of(cur_h);
                    if (cur_nm.empty()) cur_nm = "DEFAULT";
                    std::cout << "WORKSPACE OPEN: opening into the CURRENT workspace "
                              << cur_h << " (" << cur_nm << ").\n"
                              << "  Use WORKSPACE OPEN <dir> AS <name> for a workspace of its own.\n";
                }

                std::cout << "WORKSPACE OPEN: scanning directory: " << s8(spec)
                          << (want_recursive ? " (recursive=stub)" : "")
                          << (mode_tag() ? (string(" [") + mode_tag() + "]") : "")
                          << (want_fallback && mode_tag() ? " [FALLBACK]" : "")
                          << (want_table ? " [TABLE]" : "")
                          << "\n";

                auto results = want_recursive
                    ? workspace_open_directory_recursive(spec, indexMode, want_fallback)
                    : workspace_open_directory(spec, indexMode, want_fallback);

                print_open_results(results);

#if HAVE_TABLE
                if (want_table) {
                    const int n = table_enable_for_results(results);
                    std::cout << "WORKSPACE OPEN: TABLE enabled for " << n << " opened area(s).\n";
                }
#else
                if (want_table) {
                    std::cout << "WORKSPACE OPEN: TABLE requested but table_state module not present.\n";
                }
#endif

            } else if (fs::exists(spec) && fs::is_regular_file(spec) && ieq_ext(spec, ".dbf")) {
                std::cout << "WORKSPACE OPEN: opening single table into current area"
                          << (get_area_index(current) >= 0 ? (" " + std::to_string(get_area_index(current))) : "")
                          << ": " << s8(spec)
                          << (mode_tag() ? (string(" [") + mode_tag() + "]") : "")
                          << (want_fallback && mode_tag() ? " [FALLBACK]" : "")
                          << (want_table ? " [TABLE]" : "")
                          << "\n";

                OpenResult r = workspace_open_single_into_current(current, spec, indexMode, want_fallback);
                print_open_results(std::vector<OpenResult>{r});

#if HAVE_TABLE
                if (want_table && r.opened && r.area >= 0) {
                    table_enable_for_area_if_open(r.area);
                    std::cout << "WORKSPACE OPEN: TABLE enabled for area " << r.area << ".\n";
                }
#else
                if (want_table) {
                    std::cout << "WORKSPACE OPEN: TABLE requested but table_state module not present.\n";
                }
#endif

            } else {
                std::cout << "WORKSPACE OPEN: Path not found or unsupported: " << s8(spec) << "\n";
                std::cout << "Usage:\n";
                std::cout << "  WORKSPACE OPEN [<dir>]                      (Open all tables in dir)\n";
                std::cout << "  WORKSPACE OPEN <dir> recursive             (STUB)\n";
                std::cout << "  WORKSPACE OPEN <file.dbf>                  (Open single table in current area)\n";
                std::cout << "  WORKSPACE OPEN <target> CNX [FALLBACK] [recursive] [TABLE]\n";
                std::cout << "  WORKSPACE OPEN <target> INX|IDX [FALLBACK] [recursive] [TABLE]\n";
                std::cout << "  WORKSPACE OPEN <target> CDX [FALLBACK] [recursive] [TABLE]   (LMDB)\n";
                std::cout << "  WORKSPACE OPEN <target> NOINDEX [recursive] [TABLE]\n";
                std::cout << "Notes:\n";
                std::cout << "  - <target> is always the first argument after OPEN.\n";
                std::cout << "  - Relative targets resolve from SETPATH/INIT slots, primarily DBF.\n";
                std::cout << "  - WORKSPACE OPEN dbf uses the DBF slot directly.\n";
                std::cout << "  - Bare stems like WORKSPACE OPEN students try <DBF>/students.dbf.\n";
                std::cout << "  - Without CNX/INX/CDX, indexes are chosen by DBF flavor: true x64/v128 CDX, classic VFP/v32 CNX.\n";
            }
            // WORKSPACE OPEN is ADDITIVE since R128: it enters a workspace and
            // then may open zero, one, or many tables into it, closing nothing.
            // Refresh after the complete operation, not during partial opens.
            relations_boot::retry_pending_autoload();
            refresh_relations_if_enabled_safe();

        } else if (sub_command == "close") {
            try {
                auto* eng = shell_engine();
                if (eng && !dottalk::dirty::maybe_prompt_all(*eng, "WORKSPACE CLOSE")) {
                    std::cout << "WORKSPACE CLOSE canceled.\n";
                    return;
                }
            } catch (...) {}

            string tokline = trim_copy(rest_of_args);
            if (tokline.empty()) {
                // AIF-078 stage 3. Bare CLOSE is now SCOPED to the current
                // workspace. With one workspace open this is byte-identical to
                // the old full sweep, which is why the default suite does not
                // move; with two it is the difference between closing your
                // workspace and closing someone else's.
                workspace_close_current();
            } else if (ci_equal(tokline, "all")) {
                // CLOSE ALL keeps the old meaning of bare CLOSE -- every
                // workspace, everywhere -- so nothing that relied on
                // "close everything" has lost the ability to say it.
                workspace_close_all();
            } else {
                auto tokens = split_tokens(tokline);
                std::unordered_set<int> closed_by_index;
                int total_closed = 0;

                for (const auto& tok : tokens) {
                    int n;
                    if (try_parse_int(tok, n)) {
                        if (n >= 0 && n < xbase::MAX_AREA) {
                            if (!closed_by_index.count(n)) {
                                if (close_area_if_open(n)) {
                                    total_closed++;
                                    closed_by_index.insert(n);
                                }
                            }
                        } else {
                            std::cout << "WORKSPACE CLOSE: Area out of range: " << n
                                      << " (0.." << (xbase::MAX_AREA - 1) << ")\n";
                        }
                    } else {
                        total_closed += workspace_close_matching_token(tok);
                    }
                }

#if HAVE_RELATIONS
                if (total_closed > 0) clear_relations_all_safe();
#endif

                if (total_closed == 0) std::cout << "WORKSPACE: No matching open areas to close.\n";
                else std::cout << "WORKSPACE: " << total_closed << " area(s) closed.\n";
            }

            // WORKSPACE CLOSE invalidates area membership and relation anchors.
            // Refresh after all requested closes have completed.
            refresh_relations_if_enabled_safe();
        } else if (sub_command == "save") {
            // AIF-070 M2 (owner ruling D1): a trailing MEMO keyword selects the
            // memo carrier -- WORKSPACE SAVE <name> MEMO. File remains default.
            // DTSHEMA 3 (owner-chartered 2026-08-11): a trailing V3 keyword
            // opts this save into version 3; v2 stays the default so every
            // proven path is untouched. Keywords combine in either order.
            std::string wsargs = trim_copy(rest_of_args);
            bool to_memo = false;
            bool as_minidb = false;
            bool save_all = false;
            // V2 IS SPELLABLE, AND UNTIL 2026-09-01 IT WAS NOT. `ver` started at
            // 2 and only V3 and MINIDB had keywords, so "I want the simple
            // deskspace" was expressed as an ABSENCE -- a bare SAVE could not be
            // told apart from a script whose author never considered the
            // version. That is the shape this house has ruled against
            // repeatedly: R137's PARENT_ID = 0 meaning exactly one thing rather
            // than doubling as "unknown", and the backfilled `status: supported`
            // banners that assert nothing because a default and a claim look
            // identical. A default is not information; a declaration is.
            //
            // BEHAVIOUR IS UNCHANGED FOR EVERY COMMAND THAT ALREADY WORKED.
            // Bare SAVE still writes the DEFINITION (DTSHEMA 2 then; DTSCHEMA 4 /
            // KIND DEFINITION since 2026-12-13). What is new is that the author
            // can now SAY so, and that two contradictions became EXPRESSIBLE
            // for the first time and are refused rather than silently resolved.
            int  ver          = 2;
            bool ver_declared = false;   // V2 or V3 was typed
            bool ver_twice    = false;   // ... more than once
            for (;;) {
                const auto sp = wsargs.find_last_of(" \t");
                if (sp == std::string::npos) break;
                const std::string last = to_lower(trim_copy(wsargs.substr(sp + 1)));
                if (last == "memo" && !to_memo)      { to_memo = true; wsargs = trim_copy(wsargs.substr(0, sp)); }
                // R128. ALL is spelled exactly as CLOSE spells it -- bare is
                // scoped, ALL is everywhere -- so nobody has to remember which
                // way round each verb goes. It rides the same trailing-keyword
                // loop, so it composes with MEMO / V2 / V3 / MINIDB in any order.
                else if (last == "all" && !save_all) { save_all = true;  wsargs = trim_copy(wsargs.substr(0, sp)); }
                else if (last == "v2" || last == "v3") {
                    // CONSUMED EVEN WHEN IT IS A REPEAT, deliberately: breaking
                    // out here would leave the token on the front of wsargs and
                    // it would be read as part of the NAME, so a doubled version
                    // would save to a file called "mydesk v3" instead of being
                    // refused. Record the conflict and decide after the loop.
                    if (ver_declared) ver_twice = true;
                    ver          = (last == "v3") ? 3 : 2;
                    ver_declared = true;
                    wsargs       = trim_copy(wsargs.substr(0, sp));
                }
                else if (last == "minidb" && !as_minidb) {
                    // MINIDB no longer sets `ver` here. It IMPLIES v3 and that
                    // is applied after the loop, so an explicit V2 is still
                    // visible when the contradiction is judged -- the parse is
                    // right-to-left, so deciding inside the loop would make the
                    // answer depend on which order they were typed.
                    as_minidb = true; wsargs = trim_copy(wsargs.substr(0, sp));
                }
                else break;
            }

            // ---- version contradictions, judged once and order-independently -
            if (ver_twice) {
                std::cout << "WORKSPACE SAVE: refused -- the format version is named"
                             " more than once.\n";
                std::cout << "  Say V2 or V3 exactly once, or neither. Nothing was"
                             " saved.\n";
                return;
            }
            if (as_minidb && ver_declared && ver == 2) {
                // REFUSED RATHER THAN UPGRADED. Before V2 was spellable, MINIDB
                // set ver = 3 unconditionally and that was harmless because
                // nobody could have said otherwise. Now they can, and silently
                // promoting a DECLARED V2 to V3 would be the engine overruling a
                // stated intent without saying so -- the same reason NEW ...
                // UNDER a parent with no durable identity refuses instead of
                // recording 0.
                std::cout << "WORKSPACE SAVE: refused -- MINIDB cannot be saved as"
                             " V2.\n";
                std::cout << "  A MINIDB container carries table BYTES and its"
                             " embedded posture must be self-locating to survive"
                             " being re-pointed at RAM, which is what V3 adds.\n";
                std::cout << "  Drop the V2, or say V3. Nothing was saved.\n";
                return;
            }
            if (as_minidb) ver = 3;   // implied, and now stated in one place
            // R128: the scope is decided ONCE, announced, and then handed to
            // whichever carrier runs. Announcing BEFORE the write is deliberate
            // -- the count a reader most needs is what is about to be written,
            // not what was.
            const SaveScope scope = compute_save_scope(save_all);

            if (to_memo) {
                if (wsargs.empty()) std::cout << "WORKSPACE SAVE: missing workspace name before MEMO.\n";
                else { report_save_scope(scope); ws_memo::save_to_memo(wsargs, ver, as_minidb, scope); }
            } else if (as_minidb) {
                std::cout << "WORKSPACE SAVE: MINIDB is a memo carrier "
                             "(WORKSPACE SAVE <name> MEMO MINIDB).\n";
            } else {
                fs::path out = wsargs.empty() ? fs::path("session") : fs::path(wsargs);
                report_save_scope(scope);
                workspace_save_to_file(out, ver, scope);
            }

        } else if (sub_command == "writeback") {
            // AIF-070 return leg (owner ruling 2026-08-12):
            //   WORKSPACE WRITEBACK [<name>] [TO <root>] [CONFIRM]
            // Default target is the catalog row's DBF_ROOT -- where the
            // workspace came from. CONFIRM is required to replace existing
            // files; the refusal lists what would be replaced first. Prior
            // art for the keyword is ERASE ... CONFIRM.
            std::string wsargs = trim_copy(rest_of_args);
            bool confirmed = false;
            bool withIndexes = false;
            fs::path toRoot;

            for (;;) {
                const auto sp = wsargs.find_last_of(" \t");
                if (sp == std::string::npos) break;
                const std::string last = to_lower(trim_copy(wsargs.substr(sp + 1)));
                if (last == "confirm" && !confirmed) {
                    confirmed = true;
                    wsargs = trim_copy(wsargs.substr(0, sp));
                } else if (last == "indexes" && !withIndexes) {
                    withIndexes = true;
                    wsargs = trim_copy(wsargs.substr(0, sp));
                    // absorb the WITH of "WITH INDEXES"
                    const auto sp2 = wsargs.find_last_of(" \t");
                    if (sp2 != std::string::npos &&
                        to_lower(trim_copy(wsargs.substr(sp2 + 1))) == "with") {
                        wsargs = trim_copy(wsargs.substr(0, sp2));
                    }
                } else break;
            }
            {
                const std::string low = to_lower(wsargs);
                const auto tp = low.rfind(" to ");
                if (tp != std::string::npos) {
                    toRoot = fs::path(trim_copy(wsargs.substr(tp + 4)));
                    wsargs = trim_copy(wsargs.substr(0, tp));
                }
            }

            if (wsargs.empty() && toRoot.empty()) {
                std::cout << "WORKSPACE WRITEBACK <name> [TO <root>] [WITH INDEXES] [CONFIRM]\n"
                             "  Writes every table the POSTURE declares, plus each area's memo\n"
                             "  sidecar, to disk -- the return leg of disk -> memo -> RAM -> disk.\n"
                             "  The posture is the manifest: a table it declares that is not open\n"
                             "  ABORTS the writeback rather than reporting a partial success.\n"
                             "  Default target is the catalog row's DBF_ROOT (where it came from).\n"
                             "  Reads are residence-aware, so a RAM working set writes out fine.\n"
                             "  Index FILES are not written by default -- each table's index\n"
                             "  choice (index=/indextype=) travels in the posture and is\n"
                             "  rebuildable at the destination, mixed types preserved. WITH\n"
                             "  INDEXES copies the attached container bytes as well.\n"
                             "  Zero-byte sources abort; existing targets need CONFIRM and are\n"
                             "  kept as .__wbak; every landed file is re-read and byte-compared.\n";
            } else {
                (void)ws_memo::writeback_to_disk(wsargs, toRoot, confirmed, withIndexes);
            }

        } else if (sub_command == "load") {
            try {
                auto* eng = shell_engine();
                if (eng && !dottalk::dirty::maybe_prompt_all(*eng, "WORKSPACE LOAD")) {
                    std::cout << "WORKSPACE LOAD canceled.\n";
                    return;
                }
            } catch (...) {}

            // AIF-070 M2: WORKSPACE LOAD <name> MEMO loads from the catalog.
            // Step 2 (2026-08-11): trailing RAM hydrates the posture's files
            // into the mounted VDISK first (memo carrier only today) --
            // WORKSPACE LOAD <name> MEMO RAM, keywords in either order.
            // Trailing PARTIAL (owner ruling 2026-08-12) opts INTO the old
            // permissive behaviour: restore whatever exists and report the
            // rest. Without it a shortfall now ABORTS before anything closes.
            std::string wsargs = trim_copy(rest_of_args);
            bool from_memo = false;
            bool to_ram = false;
            bool allow_partial = false;
            for (;;) {
                const auto sp = wsargs.find_last_of(" \t");
                if (sp == std::string::npos) break;
                const std::string last = to_lower(trim_copy(wsargs.substr(sp + 1)));
                if (last == "memo" && !from_memo) {
                    from_memo = true;
                    wsargs = trim_copy(wsargs.substr(0, sp));
                } else if (last == "ram" && !to_ram) {
                    to_ram = true;
                    wsargs = trim_copy(wsargs.substr(0, sp));
                } else if (last == "partial" && !allow_partial) {
                    allow_partial = true;
                    wsargs = trim_copy(wsargs.substr(0, sp));
                } else break;
            }
            if (to_ram && !from_memo) {
                std::cout << "WORKSPACE LOAD: RAM hydration is memo-carrier only today "
                             "(WORKSPACE LOAD <name> MEMO RAM).\n";
            } else if (from_memo) {
                if (wsargs.empty()) std::cout << "WORKSPACE LOAD: missing workspace name before MEMO.\n";
                else if (to_ram)   ws_memo::hydrate_to_ram(wsargs);
                else               ws_memo::load_from_memo(wsargs, allow_partial);
            } else if (wsargs.empty()) {
                std::cout << "WORKSPACE LOAD: missing file path.\n";
            } else {
                workspace_load_from_file(fs::path(wsargs), allow_partial);
            }

        } else if (sub_command == "catalog") {
            ws_memo::report_catalog();

        } else if (sub_command == "tuples" || sub_command == "tuple" ||
                   sub_command == "view" || sub_command == "rows") {
            workspace_print_tuples(current, rest_of_args);

        } else if (sub_command == "all") {
            workspace_list_open(true);

        } else if (sub_command.empty()) {
            workspace_list_open(false);

        } else {
            std::cout << "WORKSPACE: Unknown subcommand '" << sub_command << "'.\n";
            workspace_print_usage();
        }
    } catch (const std::exception& ex) {
        std::cout << "WORKSPACE: Error: " << ex.what() << "\n";
    } catch (...) {
        std::cout << "WORKSPACE: Unknown error.\n";
    }
}
