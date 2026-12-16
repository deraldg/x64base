// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_regression.cpp
// @dottalk.usage v1
// owner: DOT|REGRESSION
// command: REGRESSION
// category: test
// status: supported
// noargs: usage
// effect: execute
// mutates: delegates regression scripts session data filesystem log transcript
// usage-access: REGRESSION USAGE
// summary:
//   Launch curated DotTalk++ regression and smoke DotScript files through the
//   normal DOTSCRIPT runner so regression entrypoints stay discoverable and
//   consistent.
//   The five WORKSPACE persistence proofs grade exact ordered value assertions
//   and routed save/load/writeback evidence; they remain explicit-only.
//
// usage:
//   REGRESSION USAGE
//   REGRESSION LIST
//   REGRESSION GROUPS
//   REGRESSION SHOW GROUP <name>
//   REGRESSION GROUP <name> [QUIET] [LOG [<path>]]
//   REGRESSION FIND <words...>
//   REGRESSION SEARCH <words...>
//   REGRESSION SHOW <name>
//   REGRESSION RUN <name> [QUIET] [LOG [<path>]]
//   REGRESSION <name> [QUIET] [LOG [<path>]]
//   REGRESSION CURATED SUITE [QUIET] [LOG [<path>]]
//   REGRESSION SQLCONTEXT [QUIET] [LOG [<path>]]
//   REGRESSION TRIGGERVETO [NORMAL|SELFTEST|MULTIREP|AFTER|RECOVERY] [QUIET] [LOG [<path>]]
//   REGRESSION GRPNATIVE [QUIET] [LOG [<path>]]
//   REGRESSION GRPFAIL [QUIET] [LOG [<path>]]
//   REGRESSION GRPMINT [QUIET] [LOG [<path>]]
//   REGRESSION FIXTURECHECK [QUIET] [LOG [<path>]]
//
// examples:
//   REGRESSION LIST
//   REGRESSION SHOW NONDESTRUCTIVE
//   REGRESSION RUN INDEX_X32
//   REGRESSION RUN X64_METRICS
//   REGRESSION RUN HARVEST
//   REGRESSION CURSOR
//   REGRESSION CURATED SUITE
//   REGRESSION CURATED SUITE QUIET LOG
//   REGRESSION GROUP SQL_DML QUIET LOG "tmp/sql-dml.log"
//   REGRESSION CURATED SUITE LOG tmp\suite_20260913.log
//   REGRESSION RUN NULLASSERT LOG
//   REGRESSION RUN ODBC_DRIVER
//   REGRESSION GRPMINT
//   REGRESSION FIXTURECHECK
//
// notes:
//   REGRESSION delegates script execution to DOTSCRIPT. Selected specs also
//   attach executable transcript validators that turn marked evidence into a
//   final PASS/FAIL and canonical error status.
//   Regression scripts are expected to bootstrap their own environment.
//   LIST shows only curated stable entrypoints, not every historical script on disk.
//   CURATED SUITE runs the curated default suite in declared order and ends on a SUMMARY:
//   counts, the names of anything that FAILED or went UNMEASURED, and the names
//   of every spec that is NOT GRADED -- one that ran, printed a transcript, and
//   was checked by nothing. The command's exit status is set from that tally.
//   Before 2026-09-13 it was set from the isolation arms alone, and a passing
//   spec CLEARED the recorded failure of the spec before it.
//   NOT GRADED is reported separately and is not a pass.
//   ALL is retired and refuses execution, bare or as RUN ALL / SHOW ALL, and
//   sets an error status; use CURATED SUITE. An unknown name also sets one.
//   GROUPS lists related process chains; SHOW GROUP lists membership/setup.
//   GROUP runs its selected tests once in registry order, with fixture detection
//   and before/after isolation checks. Groups may share tests.
//   QUIET and LOG apply to named tests, groups, the suite, and standalone arms.
//   Options may appear in either order; duplicate options or extra tokens refuse.
//   Quote log paths containing spaces. Bare LOG overwrites the stable TMP file.
//   Log write failure sets a non-success error; a partial log is not complete.
//   LOG captures ordinary, routed, stderr and regression-launched child output.
//   Bare LOG writes under TMP; specify a path to retain a separate run.
//   QUIET is optional: hide bulk output, retain progress and final summary.
//   Without QUIET the full screen dump remains available, with or without LOG.
//   Capture is independent of SET ALTERNATE and never replaces grader evidence.
//   Unopenable logs and malformed options refuse execution.
//   GRPMINT runs inside CURATED SUITE and also stands alone. It redirects the SYS path
//   slot at a directory that DOES NOT EXIST, asserts the group catalog is
//   ABSENT, commits a two-table group, and then asserts the directory,
//   GROUPS.dbf and GROUPMEM.dbf were all created by that commit. The reading is
//   ABSENT-THEN-PRESENT: a presence check alone is green on every machine that
//   already has a catalog, which is every machine this has ever run on.
//   AN UNGRADED SPEC IS NOW READ EVEN THOUGH IT IS NOT GRADED. Its transcript
//   is checked for the engine's file-not-found line, and a spec that could not
//   open its fixture reports UNMEASURED rather than "not graded" -- because a
//   spec that RAN and asserted nothing, and a spec that never started, are two
//   different facts that used to print the same word. FIXTURECHECK proves that
//   detector CAN FIRE: its positive case is LIVE -- it opens a table that
//   cannot exist and requires the detector to match what this build actually
//   printed -- and two canned cases guard the other direction, against
//   matching a spec that only QUOTES the words. It runs in the default suite,
//   before the specs it guards.
//   THE FIXTURE READ TAKES BOTH CHANNELS. The engine prints its open failure
//   with cli::cmdout, and OutputRouter writes to the console streambuf it
//   captured at singleton construction, so NO std::cout rdbuf swap can see it:
//   measured 2026-09-13, when a tee-only read made FIXTURECHECK itself report
//   UNMEASURED and would have let a missing fixture pass as "not graded". The
//   ungraded read and FIXTURECHECK both tee std::cout AND take an ALTERNATE
//   capture, and search the pair. FIXTURECHECK prints
//   FD_C0_channel_that_carried_it as an OBSERVATION, not an arm -- either
//   answer is acceptable and the line can never be the red one. If an operator
//   SET ALTERNATE is already active the read is DEGRADED to the tee, each
//   ungraded spec says so on one line, and FIXTURECHECK reports UNMEASURED
//   rather than grading nothing.
//   HOST-SHELL SPECS (PKDURABLE, ODBC_DRIVER) shell out to a child process and run
//   as member.ai.regression. They need DOTTALK_ALLOW_HOST_COMMANDS=1 AND a live
//   USER GRANT host.shell TO member.ai.regression; grants lapse after their HOURS
//   window. Without both, BANG refuses the shell-out and the spec cannot pass. Each
//   grades a file its child writes, and clears that file before the run, so
//   stale evidence cannot pass. ODBC_DRIVER (AIF-177) builds and probes both
//   driver flavors (nolmdb, lmdb), takes minutes, and is explicit-run.
//   Dev-only warning/repro canaries should remain outside this surface unless
//   they are intentionally promoted.
//
// risk:
//   reads_files: yes
//   executes_commands: yes
//   mutates_data: depends on selected script contents
//   mutates_session: yes
//   writes_files: yes -- LOG writes its own transcript; so may the script
//   no_transaction_or_rollback: yes
//
// related:
//   DOTSCRIPT
//   TEST
//   WORKSPACE
//   ERSATZ
//   CMDHELP
//

#include "shell_commands.hpp"
#include "cli/workspace_persistence_grader.hpp"
#include "cli/agents.hpp"          // AIF-204: AGENT_MERMAID reads the agent home

#include <algorithm>
#include <array>
#include <chrono>
#include <map>
#include <optional>
#include <cstddef>
#include <ctime>
#include <filesystem>
#include <fstream>
#include "xbase_locks.hpp"   // AIF-160: the GRPFAIL arm forges a live foreign owner
#include <iostream>
#include <memory>
#include <sstream>

#include "identity/identity_admin.hpp"
#include <streambuf>
#include <string>
#include <system_error>   // std::error_code for the PKDURABLE pre-clear
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "common/path_state.hpp"
#include "dottalk/dtschema.hpp"      // DTSCHEMA 4: DTSCHEMA_WRITE reads saved headers
#include "cli/path_resolver.hpp"
#include "shell_api.hpp"
#include "textio.hpp"
#include "xbase_error_context.hpp"
#include "xbase/trigger_hooks.hpp"   // AIF-087 M2c: the veto arm registers a BEFORE callback
#include "cli/output_router.hpp"     // AIF-087 M2c: catalog messages bypass std::cout
#include "cli/group_log.hpp"         // AIF-160: GRPMINT reads the SYS group catalog
#include "cli/idx_regression_grader.hpp"  // 2026-12-08: IDXORACLE / IDXALGO_* / IDXRUNLOG
#include "cli/external_process_policy.hpp" // AIF-197: MOODLERO network-switch pre-check
#if DOTTALK_COMPONENT_EXTERNAL
#include "cli/moodle_site.hpp"            // AIF-197: MOODLERO table directory
#include "cli/canvas_site.hpp"            // AIF-198: CANVASRO table directory
#endif

using xbase::DbArea;

extern "C" xbase::XBaseEngine* shell_engine();

bool run_sqlsel_context_regression();

namespace {

enum class RegressionValidator {
    None,
    IdentityPersistV1,   // OI-051: graded only under an owner session
    IdentityAcceptV1,    // OI-051: graded only under an owner session
    SqlselSelectOracleV1,
    SqlselJoinOracleV1,
    SqlselJoinEdgesV1,
    SqlselLeftJoinOracleV1,
    SqlselJoinFamilyV1,
    SqlselSetOperationsV1,
    SqlselAggregatesV1,
    SqlselSubqueriesV1,
    SqlselAdvancedJoinV1,
    SqlselDmlTransactionV1,
    SqlselWorkspaceScopeV1,
    SqlselParallelV1,
    SqlmodeSmokeV1,
    SqlselBufferVisibilityV1,
    SqlselCascadeOracleV1,
    SqlselNullCaseV1,
    SqlselStoredNullV1,
    SqlselOrderByV1,
    SqlselWhereSeekV1,
    SqlselRangeSeekV1,
    SqlselTextSeekV1,
    SqlselSemiAntiV1,
    SqlselJoinKeyreadV1,
    SqlselPredicatesV1,
    SqlselStandardSqlV1,
    SqlselJoinStreamV1,   // 2026-12-15 round 3: joined rows filtered as built; plain COUNT by block
    SqlselJoinSubqueryV1,
    SqlselDerivedV1,
    SqlselCommaJoinV1,
    SqlselSubqueryFilterV1,
    SqlselSubqueryBoolV1,
    SqlselDsRound2V1,
    SqlselWindowV1,
    SqlselSetHashV1,
    SqlselQualifierV1,
    ExprUnknownNameV1,
    SqlselDmlNullV1,
    NullConvertV1,
    NullIndexV1,
    FormulaMarkersV1,
    NullInxV1,
    SqlselDateArithV1,
    EvaldiffV1,
    CountListVerboseV1,
    DefFamilyV1,
    PkPolicyV1,
    PkDurabilityV1,
    OdbcDriverV1,        // AIF-177 2026-12-07: REGRESSION RUN ODBC_DRIVER
    MoodleReadOnlyV1,    // AIF-197 2026-12-12: REGRESSION RUN MOODLERO
    CanvasReadOnlyV1,    // AIF-198 2026-12-13: REGRESSION RUN CANVASRO
    VarcharAreaResetV1,
    WorkdeskV1,
    MetadataReportV1,
    IndexX64SmokeV1,
    WorkspaceMarkersV1,
    WorkspacePersistenceV1,
    RemainingDefaultV1,
    ScopeNavV1,          // 2026-12-06 user-manual proof fixes
    DotscriptOutV1,      // 2026-12-06 DOTSCRIPT OUT full transcript
    TuptalkV1,           // 2026-12-08 health check: TUPTALK had no spec
    RelSaveLoadV1,       // 2026-12-08 health check: REL SAVE/LOAD had no spec
    DescribeV1,          // 2026-12-14 self-describing objects D1: DESCRIBE
    DescribeStoredV1,    // 2026-12-14 self-describing objects D2: stored display properties
    DescribeFitV1,       // 2026-12-15 self-describing objects D3a: DESCRIBE FIT
    TransformPictureV1,  // 2026-12-14 self-describing objects U2: TRANSFORM pictures
    FieldReportsV1,      // 2026-12-14 self-describing objects U1: field-list report goldens
    AgentMermaidV1,      // 2026-12-15 AIF-204 agent objects A1: AGENT, DESCRIBE AGENT, MERMAID
    BulkNumericV1,       // 2026-12-08 IMPORT/COPY/SORT numeric gate
    TblNameLenV1,        // 2026-12-15 table names must fit the file system (cap 192)
    ExportMemoTextV1,    // 2026-12-15 EXPORT ... MEMO TEXT (opt-in memo text, default unchanged)
    ImportsqlCsvQuotedV1, // 2026-12-15 IMPORTSQL DELIM COMMA quoted CSV + memo text stored
    DdlSeedCsvV1,         // 2026-12-16 DDL SEED CSV memo attach, honest failure, source_name, source sha256
    JsonRowsV1,           // 2026-12-16 IMPORTSQL/DDL SEED/EXPORT JSON and NDJSON rows (AIF-206 M2)
    SqliteSchemaV1,       // 2026-12-16 DDL SCHEMA FROM SQLITE (AIF-206 M3 S2)
    SqliteImportV1,       // 2026-12-16 IMPORTSQL FORMAT SQLITE + DDL SEED SQLITE (AIF-206 M3 S3)
    CnxVdiskV1,          // 2026-12-08 DEV-43 F7: CNX on the vdisk
    CnxAddtagV1,         // 2026-12-08 DEV-43 F8: ADDTAG on a built container
    CnxSeekV1,           // 2026-12-08 DEV-43 s9: keyed SEEK/INDEXSEEK under CNX
    CnxEngineV1,         // 2026-12-13 SET INDEXENGINE: SORTED vs BPTREE give one order
    IndexBenchV1,        // 2026-12-13 INDEXBENCH rows land in IDXBENCH (B-k)
    BuildLmdbBulkV1,     // 2026-12-15 BUILDLMDB bulk builder writes the row-by-row bytes
    LmdbMapGrowthV1,     // 2026-12-15 OI-076 a full index map grows on the write path
    RelSeekV1,           // 2026-12-15 the keyed relation hop answers as the scan does
    IdxOracleV1,         // 2026-12-08 IDX sort lab: CNX as the ordering oracle
    IdxAlgoV1,           // 2026-12-08 IDX sort lab: one graded spec per algorithm
    IdxRunLogV1,         // 2026-12-08 IDX sort lab: the IDXRUNS run table
    RulesDbV1,           // 2026-12-08 AIF-184: field rules per database
    ImportIndexV1,       // 2026-12-08 Chinook: bulk imports keep indexes; OVERWRITE retires them
    ImportsqlIsoV1,      // 2026-12-08 Chinook: IMPORTSQL ISO D/T, all-or-nothing
    TableFileSetV1,      // 2026-12-08 ERASE family ownership; memo store travels
    SetVerboseSqlselV1,  // 2026-12-09 SET VERBOSE; SQLSEL 01S07 note quiet by default
    ScriptLookupV1,      // 2026-12-09 AIF-145: one script search order, SCRIPTS per workspace
    DtschemaWriteV1,     // 2026-12-13 DTSCHEMA 4 PR 2: the writer emits DTSCHEMA 4 + KIND
    DtschemaEngineV1,    // 2026-12-14 B-j: engine= on CNX AREA lines, pinned on LOAD
    CnxSeekTreeV1,       // 2026-12-14 tree-direct SEEK: SORTED and BPTREE answer alike
    CnxRamLoadV1,        // 2026-12-14 a RAM posture LOAD reattaches its CNX
    CdxSeekV1,           // 2026-12-14 SEEK/INDEXSEEK under CDX through IIndexBackend::walkValue
    CnxSkipOrderV1,      // 2026-12-14 SKIP / ERSATZ under CNX follow the index's own order
    CnxTreeWalkV1,       // 2026-12-14 SKIP / GO TOP under a BPTREE CNX order walk the tree
    IndexContractV1,     // 2026-12-14 one answer table across every index container/engine pair
    ForDollarListV1,     // 2026-12-15 $ operator, unknown characters refuse, LIST FIELDS/clauses
    CountEvalRefuseV1,   // 2026-12-15 COUNT refuses a predicate it cannot evaluate
    WriteForRefuseV1     // 2026-12-15 DELETE/RECALL/REPLACE refuse a FOR they cannot use
};

struct RegressionSpec {
    const char* name;
    const char* script;
    const char* summary;
    bool in_default_suite;

    // AIF-078 L2. TRUE means this spec MINTS ROWS INTO THE WORKSPACE CATALOG,
    // so it runs with the WORKSPACES slot redirected at a per-run scratch root
    // and leaves production untouched.
    //
    // It is the FIFTH member, and it CARRIES A DEFAULT, on purpose. Both
    // matter and the second was learned the hard way: aggregate initialisation
    // does value-initialise a member no initialiser reaches, so the other 55
    // entries did not have to be edited -- but WITHOUT the '= false' that is
    // 55 hits of -Wmissing-field-initializers under -Wextra, measured. A
    // member with a default initialiser is exempt, the struct stays an
    // aggregate, and the array stays constexpr.
    //
    // The point of not spelling it 59 times is not typing: it is that an entry
    // which says nothing says FALSE, which is the safe answer, and 55 hand-
    // written falses would have been 55 chances to write the wrong one.
    //
    // CORRECTED 2026-08-28, MEASURED. "Silence says FALSE, which is the safe
    // answer" was true of the DEFAULT SUITE and false of this flag. FALSE here
    // means "run this spec against the PRODUCTION catalog, unbracketed", so
    // silence is the UNSAFE answer for any spec that mints -- and ten did.
    // The flag was set on the four default-suite minters, because that is what
    // plan condition 2 needed, and the other ten were never read: the flag is
    // a property of the SPEC (this comment says so above), applied only to the
    // suite. An explicit REGRESSION RUN goes through run_regression_script too
    // and would have been bracketed had the flag been right.
    //
    // AUDIT: all 59 scripts scanned for the THREE minting verbs. The third is
    // the one a reader misses -- a first pass counting only NEW and SAVE
    // reported eight, and RELWSNAME came back zero while its own summary says
    // it leaves two rows per run:
    //
    //     WORKSPACE NEW <name>                 births a row
    //     WORKSPACE SAVE <name> [MEMO ...]     appends to the name's chain
    //     WORKSPACE OPEN <dbf> AS <name>       births a row (R128 + D10.1)
    //
    // Fourteen specs minted when this was written; all fourteen carried the
    // flag. XWSREL made it FIFTEEN on 2026-08-30 -- it declares two workspaces
    // and every WORKSPACE NEW writes a birth row. No spec outside the workspace
    // family mints, so the family filter was not hiding any.
    // NOT AUDITED, stated rather than implied: a script that mints through a
    // script it CALLS. The scan reads each registered file directly.
    bool mints_catalog = false;

    // Optional executable transcript contract. Most historical specs remain
    // DotScript-only; selected oracle specs name the validator that turns
    // their marked output into a verdict instead of relying on visual review.
    RegressionValidator validator = RegressionValidator::None;

    // TRUE means THIS SPEC'S EVIDENCE IS ON THE ROUTED CHANNEL, so its validator
    // is handed a SET ALTERNATE capture instead of the std::cout tee. See the
    // AlternateCapture comment above run_regression_script for why the two are
    // different instruments and why the alternate file is the superset.
    //
    // SILENCE SAYS FALSE AND THAT IS THE SAFE ANSWER HERE, unlike mints_catalog
    // above: a spec that does not need the routed channel is not harmed by the
    // tee, and the failure mode of a WRONGLY FALSE flag is loud -- an empty
    // block or a missing fragment -- not silent. The failure mode of a wrongly
    // TRUE one is also loud: the FORMULA markers would still be there, so the
    // block still resolves. Neither direction can go quietly green.
    //
    // Set it on any spec that asserts on a MESSAGE rather than on DATA ROWS --
    // an error, a refusal, a warning, a diagnostic, or the output of a command
    // that prints through cli::cmdout / OutputRouter::out() rather than through
    // `?` and FORMULA.
    bool capture_routed_channel = false;

    // ORDER IS LOAD-BEARING AND THIS MEMBER IS LAST ON PURPOSE. mints_catalog
    // could be added in the middle because it carries a default AND every entry
    // that stopped short of it was unaffected -- but entries DO initialise
    // `validator` and `capture_routed_channel` positionally, so a new member
    // placed above either of those silently shifts an enum into a bool for
    // every one of them. Caught at compile time here; it would not have been
    // caught by reading.
    // AIF-156, OWNER RULING 2026-09-07 ("3 -- my authority for the test").
    // TRUE means this spec runs as kShellIdentity instead of the boot identity,
    // so it can reach a `!` shell-out. IT IS THE SIXTH MEMBER AND IT CARRIES A
    // DEFAULT for the same reason mints_catalog does: aggregate initialisation
    // value-initialises a member no initialiser reaches, but WITHOUT the
    // '= false' every other entry becomes a -Wmissing-field-initializers hit.
    //
    // WHY A PER-SPEC OPT-IN AND NOT A SUITE-WIDE ONE. `!` is std::system() --
    // arbitrary shell. Eighty specs run in this suite and any of them could
    // later grow a `!` line; a blanket assumption would hand shell access to
    // all eighty on every run. This flag is set on exactly one spec, and the
    // identity is assumed for the DURATION OF THAT SPEC and restored after.
    //
    // IT DOES NOT BYPASS THE SECOND GATE. cmd_bang.cpp asks identity FIRST and
    // cli::security::authorize_external_process SECOND, and the second reads
    // the off-by-default host-command policy that only the operator sets. So a
    // flagged spec still cannot run a shell unless the owner has separately
    // enabled host commands for that session. Both gates survive; this flag
    // moves only the first, and only for one spec.
    bool requires_host_shell = false;

    // OI-051 (owner OK 2026-12-04). TRUE means the spec's correct output DEPENDS
    // ON WHO IS LOGGED IN: it exercises owner-only verbs, so without an owner
    // session every one of them correctly refuses. A validator returns only a
    // bool, and neither answer is honest there -- FAILED says the gate broke when
    // it worked, PASSED claims a round-trip nobody ran.
    //
    // So the harness asks BEFORE running: is the session authenticated, and is
    // the principal owner-class (the exact test identity_admin's require_owner
    // applies). If not, the spec is UNMEASURED and its script is not run.
    //
    // IT IS NOT requires_host_shell AND MUST NOT BECOME IT. That flag ASSUMES an
    // identity for one spec; this one never assumes, borrows or logs in as
    // anyone, and a suite must never carry a secret. The session-free proof of
    // the same gate lives in the identity_catalog_gate_smoke ctest.
    bool requires_owner_session = false;
};

// SIZE IS HAND-MAINTAINED. Adding a row without bumping this count is a hard
// compile error ("too many initializers"), which is the safe failure -- but it
// is a recurring papercut: it happened when CNXLIVE was added on 2026-07-31.
// Bump it when you add a regression.
constexpr std::array<RegressionSpec, 170> kRegressionSpecs{{
    {
        "COUNT_LIST_VERBOSE",
        "count_list_verbose_regression.dts",
        "COUNT LIST and COUNT VERBOSE (owner ruling 2026-09-04): the two behaviours "
        "the retired `SQL` scanner had and COUNT did not, refitted onto "
        "cli::scan::collect_selected_recnos. THE POINT IS NOT THE OUTPUT, IT IS THE "
        "ROWSET. `SQL` carried a private DelMode and a raw skip-walk that never "
        "consulted SET FILTER, so `SQL COUNT FOR <x>` and `COUNT FOR <x>` could "
        "return different numbers over the same table and neither said so. Five-row "
        "self-bootstrapping SANDBOX fixture, erased at both ends. CLV_T3 IS THE "
        "DISCRIMINATOR and the rest support it: with SET FILTER TO MAJOR = \"CSCI\" "
        "the logical rowset is three rows and two match, so `scanned 3, matched 2` is "
        "a reading only a filter-honouring implementation produces -- the retired "
        "scanner would have reported the unfiltered five. The unfiltered arm above it "
        "reads the same either way and is there to localize a failure to the filter "
        "rather than the fixture. CLV_T0 is a NON-REGRESSION arm: the fold must not "
        "change what a bare COUNT prints, so the block is required to be EXACTLY one "
        "line, which no fragment check could see. CLV_T4 asserts the reserved verb "
        "answers with direction instead of `unknown command` AND does not scan -- "
        "enforced by counting scanned/matched summaries in the whole transcript, "
        "because a reserved verb that still counted would otherwise pass every "
        "fragment above. NOT PROMOTED: explicit-run until it has soaked.",
        false,
        false,
        RegressionValidator::CountListVerboseV1,
        true                       // evidence is COUNT's own output: routed channel
    },
    {
        "WORKDESK",
        "workdesk_arm_regression.dts",
        "WORKDESK reports the desk -- every open workspace with its areas, identity, "
        "lineage and roots (AIF-078 membership table joined to the engine's areas). "
        "THE FIRST SPEC TO ASSERT A BYTE OF THIS SURFACE: WSREPORT is `status: "
        "supported` and appeared ZERO times in this file before 2026-09-10, and its "
        "old `Workspace` block could not have been asserted anyway -- it showed AREA "
        "slots under a workspace heading, never called the workspace table, and named "
        "no workspace at all. WORKDESK is assertable because the desk is ordered on "
        "purpose: handles ascending, DEFAULT always handle 1 and therefore first. Two "
        "phases of the SAME command: once standing in DEFAULT with nothing of ours "
        "open, once with TWO WORKSPACES EACH HOLDING A DIFFERENT FILE NAMED WDARM, "
        "opened from DBF/SANDBOX/R131A and .../R131B. THE TOPOLOGY IS THE POINT AND "
        "THE FIRST TWO CUTS HAD IT WRONG: they used `USE <t> AGAIN`, which is the one "
        "route that CANNOT double a name -- cmd_use.cpp uniquifies the alias to "
        "WDARM2 and says so, and the fanout pass keys on DbArea::name(). The "
        "condition that occurs in production is two DIFFERENT files sharing a "
        "basename, opened by a route that skips that arm (WORKSPACE OPEN dedupes on "
        "PATH only), first seen as x64\\BUILDING.dbf and x32\\BUILDING.dbf in one "
        "live session. WD_FANOUT IS THE DISCRIMINATOR -- the 'Names open in more than "
        "one area' section must appear EXACTLY ONCE across both phases, so a fanout "
        "block emitted unconditionally fails as loudly as one never emitted. "
        "WD_G0/WD_G1 read each fixture alone before any workspace exists and "
        "WD_W0/WD_W1 read them through the two workspaces, so a doubled NAME cannot "
        "be confused with one file counted twice. Handles and WS_IDs are never "
        "asserted by value except DEFAULT's handle 1, which is an invariant. "
        "RE-RUNNABLE: the preamble DESTROYS both workspace names before opening "
        "them. Self-bootstrapping SANDBOX fixture, erased at both ends. Explicit-run "
        "until soaked.",
        false,                     // explicit-run until soaked
        true,                      // AIF-078 L2: WORKSPACE OPEN ... AS mints a catalog row
        RegressionValidator::WorkdeskV1,
        true                       // evidence is WORKDESK's own routed output
    },
    {
        "NONDESTRUCTIVE",
        "dottalkpp_non_destructive_smoke.dts",
        "Broad non-destructive shell smoke over stable command surface",
        true,
        false,
        RegressionValidator::RemainingDefaultV1,
        true
    },
    {
        "INDEX_X32",
        "index_x32_inx_cnx_smoke.dts",
        "x32 INX/CNX order and attachment smoke",
        true,
        false,
        RegressionValidator::RemainingDefaultV1
    },
    {
        "INDEX_X64",
        "index_v64_cdx_lmdb_smoke.dts",
        "THE v64 INDEX RULE, ON A FIXTURE THE SPEC BUILDS ITSELF (v3, 2026-09-13). "
        "v64 tables take their active order from CDX/LMDB, and until v3 nothing "
        "asserted it: the spec was in the default suite with NO validator and it "
        "opened DBF/SANDBOX/students.dbf, which does not exist on the PUBLISHED tree "
        "because dbf/sandbox is a declared non-publish lane. MEASURED 2026-09-13 on "
        "staging: 'Open failed: file does not exist: ...students.dbf' and every line "
        "after it a refusal, counted as 'not graded', suite VERDICT PASS. Staging's "
        "SANDBOX holds NINE entries against dev's ~120. THE SPEC DID NOT RUN HOLLOW, "
        "IT DID NOT RUN AT ALL, and nothing could say so. v3 builds IDXSMOKE in "
        "SANDBOX and erases it at both ends, so it reads identically on a fresh clone "
        "of github/main. THE FIXTURE'S TAG ORDER IS THE EXACT REVERSE OF ITS PHYSICAL "
        "ORDER -- NAV_NATURAL's trick and the only thing that makes the arms "
        "discriminating, because a build ignoring the tag walks physical and reads "
        "ROW1 where ROW6 is demanded. TEN MARKERS: three guards, seven arms, counted "
        "as well as read (an errored marker PRINTS NOTHING rather than going red). "
        "IX_G2 IS THE CONTROL and is the interesting guard: container attached, NO "
        "tag, and the walk must still be PHYSICAL -- that is the v64 rule's other "
        "half and it is what AIF-148 got wrong in the reporting layer. IX_T4 AND "
        "IX_T5 ARE DELIBERATELY TWO CLAIMS over one REPLACE: T4 says the write "
        "reached the record and cannot fail for index reasons, T5 says the index "
        "learned the new key. A RED T5 WITH A GREEN T4 IS A MEASUREMENT, NOT A BROKEN "
        "FIXTURE -- DELETE's own contract hedges direct-write index maintenance as "
        "best-effort, so that reading is a finding about live CDX maintenance and "
        "must be reported rather than tuned away. DROPPED FROM v2 AND NOT REPLACED, "
        "stated rather than left implied: COPY TO / WITH SIDECARS (copying a table is "
        "COPY's subject and it was the half that needed a shipped fixture), and FIND "
        "and LOCATE under an active order (NAV_NATURAL owns cursor movement; this "
        "spec owns the container). NOT CLAIMED: anything about the LMDB "
        "environment's CONTENTS -- BUILDLMDB reporting OK is the only reading taken "
        "and no marker in this language can open an env. Mints no catalog rows. NOT "
        "YET RUN AT THE TIME OF WRITING: authored against the measurement in the same "
        "session and no green is claimed for it.",
        true,
        false,
        RegressionValidator::IndexX64SmokeV1
    },
    {
        "INDEX_X64_CNX",
        "index_x64_cnx_smoke.dts",
        "CNX-on-x64 policy proof (owner ruling 2026-08-09): explicit .cnx attaches on a v64 table with an advisory instead of the old hard refusal; SET ORDER honors the .cnx both as an explicit container and via the bare-tag fallback when no .cdx exists; bare REINDEX routes to the CNX engine when the active order is CNX; and the CDX/LMDB default is proven UNCHANGED when no .cnx is requested. Self-bootstrapping disposable copy in SANDBOX (students_cnx64_smoke), self-erasing. This is the lane's final test promoted to a regression per the promote-final-tests rule. Explicit-run until soaked, then promote to the default suite.",
        false
    },
    {
        "CASCADE_ENV",
        "cascade_env_regression.dts",
        "Cascade system-bundle environment proof (AIF-105, promoted final test per the promote-final-tests rule, runtime-proven 2026-08-10): bundle slots stand up, USE auto-attaches the built CDX orders, SET ORDER TAG + ordered traversal follow the tag, SEEK reaches PDU-100 through the SKU unique tag, and ERP CASCADE opens the SQLite carrier at the bundle path (ERP CHECK scorecard as transcript evidence). C_T1/T2 deliberately encode the MEASURED lexicographic ordering of the N-type ITEM_ID key (1,10,11..) -- a recorded behavioral-parity difference vs SQLite's numeric order for the lane's parity oracle; if numeric key encoding lands, repoint them (IDXSTALE precedent). Section 2 (proven 2026-08-10): WORKSPACE LOAD cascade_all restores 43 areas + 58 relations (logical-name plane -- REL resolves x64 LONG names, CDX resolves descriptors), then SET RELATION traversal is asserted BY FIELD VALUE: parent TOP/BOTTOM + REL REFRESH drives the child to SO 1 / SO 6 (child recno measured 1 -> 11). House semantic recorded: slaving is REFRESH-driven, not implicit per movement. Requires workspaces/cascade_all.dtschema. Read-only; no fixture mutation. Explicit-run until soaked, then promote to default.",
        false
    },
    {
        "MEMO_RAM_HELLO",
        "memo_ram_hello.dts",
        "x64 memo field lifecycle in RAM (promoted final test, runtime-proven 2026-08-11): CREATE X64 with NOTES M in the RAM VFS, write a memo string, close/reopen, read it back as TEXT, and update after reopen -- H_T1/H_T2/H_T3 all field-value markers. H_T2/H_T3 are exactly the two KNOWN-RED cases MEMO_X64_REOPEN_CANARY_20260513 recorded (memo reading back as its reference token after reopen; REPLACE reporting 'memo backend not attached') -- both measured GREEN on the RAM path 2026-08-11, so that canary's expectations are stale and it is due a disk-path rerun and repoint (IDXSTALE precedent). Born as an owner tiny-favor ('append a memo field to students, copy to RAM, say hello') that re-measured a three-month-old defect by accident. Students-shaped structure built fresh because no ALTER-add-field verb exists yet (named gap: sql_ref ALTER-TABLE-ADD). CORRECTED 2026-08-11 (measured by the hydration leak check): the original 'zero disk writes' claim was FALSE -- the DBF lives in ramfs but the DTX memo sidecar does its own file I/O, bypasses the VFS, and lands as a REAL file (data/ram/STUDMEMO.dtx, 4624 B, survived unmount). This solved the named VDISK census gap: 'RAM files = 1 despite (+ memo)' was the census telling the truth. Lifecycle markers stand; the memo RESIDENCY claim does not. Ramfs coverage for the memo store layer is the chartered prerequisite for true RAM memos. Explicit-run until soaked.",
        false
    },
    {
        "WORKSPACE_MEMO",
        "workspace_memo_regression.dts",
        "Workspace-in-memo proof (AIF-070 M2/M3, promoted final test per the promote-final-tests rule, runtime-proven 2026-08-11): a whole database posture (43 areas + 58 relations) is saved INTO a memo field of the self-creating WORKSPACES catalog (WORKSPACE SAVE <name> MEMO -- x64 table, FLOCK per append, attributed via current_member, append-history with SUPERSEDED per owner ruling D4, SET PATH roots recorded because .dtschema payloads are root-relative) and restored FROM INSIDE THE TABLE (WORKSPACE LOAD <name> MEMO), then proven live: refresh-driven SET RELATION traversal drives the child to SO 1 / SO 6 / record 11, and SQLSEL agrees cursor-neutrally (WM_T1..WM_T4). The save's oracle byte-compares the payload against the token read back FROM THE FIELD -- a len=10 truncation of the canonical 16-hex x64 memo token slipped past a memory-ref oracle once (2026-08-11) and cannot again. One format, two carriers; the .dtschema text is byte-identical in file or memo. Writes catalog rows by design (append-history, reruns supersede). Requires workspaces/cascade_all.dtschema + the cascade_erp bundle. Explicit-run until soaked, then promote to default.",
        false,
        true,
        RegressionValidator::WorkspacePersistenceV1,
        true // Capture routed operation evidence as well as value markers.
    },
    {
        "DTSCHEMA_WRITE",
        "dtschema_write_regression.dts",
        "DTSCHEMA 4 WRITE SIDE (owner ruling 2026-12-13, DTSCHEMA 4 plan rulings S-a/S-c/S-d; PR 2 of 3). Every WORKSPACE SAVE writes the right spelling and names its kind: line one DTSCHEMA 4, line two KIND DEFINITION (bare SAVE or V2) or KIND SESSION (V3); the catalog FMT of a posture row is DTSCHEMA 4 (older rows keep DTSHEMA 2/3: the catalog is append-only, S-f). Every path that inserts lines under the header must put them AFTER the KIND line, because a v4 reader refuses a file whose line two is not KIND: the WSID stamp (file and memo), the memo->RAM re-point and the MINIDB->RAM re-point (dottalk/dtschema.hpp header_block_end). GRADED: the validator reads DATA/tmp/dtw4_def, dtw4_v2 and dtw4_ses .dtschema from disk -- each must be written by THIS run (modified within the last 15 minutes, so a stale file cannot pass), start DTSCHEMA 4 / KIND DEFINITION|SESSION / WSID F..., and parse as v4 with the right kind through the shared reader. Then ten markers BY VALUE: the three files, a definition memo, a session memo, the session memo hydrated to RAM, and a MINIDB container hydrated to RAM each LOAD back with STUDENTS open and rows (RECCOUNT() > 0, not a field test -- with no table open a bare field name evaluates as its own text, measured 2026-12-13), and the catalog rows read FMT DTSCHEMA 4, DTSCHEMA 4 and MINIDB 1. Leaves DATA/tmp/dtw4_*.dtschema (overwritten each run); the four memo saves mint catalog rows, bracketed into the scratch catalog. Explicit-run until soaked.",
        false,
        true,   // mints: four memo saves -- bracket it
        RegressionValidator::DtschemaWriteV1
    },
    {
        "DTSCHEMA_ENGINE",
        "dtschema_engine_regression.dts",
        "A CNX AREA LINE RECORDS ITS ENGINE AND LOAD PINS IT (ruling B-j, owner 2026-12-13: 'yes but only where more than one engine is possible'; card 'CNX areas, always'). CNX is the one index type with a choice of in-memory engine (SET INDEXENGINE TO SORTED|BPTREE), so every CNX AREA line a WORKSPACE SAVE writes ends '| engine=SORTED' or '| engine=BPTREE' -- the engine THAT AREA runs, not the session setting; no other index type gets the field. WORKSPACE LOAD pins that area to it; the pin lives on the area's IndexManager, so SET ORDER, which reopens the CNX backend, keeps it, and it dies with the table. A CNX AREA line with no engine= (every file written before B-j) loads SORTED whatever the session says; an unknown word warns and leaves the area to the session setting. DtschemaEngineV1 reads DATA/tmp/dte_tree, dte_pinned and dte_sorted .dtschema from disk (written by THIS run: within 15 minutes) for engine=BPTREE, BPTREE and SORTED -- dte_pinned is saved from the pinned area while the SESSION is SORTED, so it proves the save asks the area; then after six fences the bare SET INDEXENGINE must print the session state and 'INDEXENGINE AREA: ...' exactly: P1 BPTREE pinned under a SORTED session, P1 again after SET ORDER TAG RID, P3 SORTED pinned under a BPTREE session, P4 unpinned BPTREE after the table is closed and reopened, P5 SORTED pinned from the fixture with no engine=, P6 unpinned BPTREE from the fixture with engine=QUICKSORT plus its warning line; and two value markers (DTE_T1/T2) show the pinned tree still maintains both tags across an APPEND. Fixtures workspaces/fixtures/dtschema/dte_absent and dte_badword. Disk table DTEA erased at both ends; leaves DATA/tmp/dte_*.dtschema (overwritten each run); mints no catalog row; leaves SET INDEXENGINE at SORTED. KNOWN AND NOT COVERED: a RAM posture (VDISK) does not re-attach its CNX on LOAD at all, because attach_workspace_index tests the path with std::filesystem; that predates B-j and is why this spec runs on disk. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::DtschemaEngineV1,
        true    // INDEXENGINE lines are routed (print_message / print_line)
    },
    {
        "CNXSEEKTREE",
        "cnx_seek_tree_regression.dts",
        "TREE-DIRECT SEEK (2026-12-14; the owner approved it 2026-12-13 as the first step before INDEXENGINE AUTO). Under SET INDEXENGINE TO BPTREE, SEEK, SET NEAR and INDEXSEEK used to refresh the flat permutation from the session tree after any edit (O(n)) and then binary-search it with about log2(n) record reads, because CNX stores no keys; that is why the tree lost SEEK (48.9 vs 9.3 us at 1M rows on Grimwood) and why its MIXED 90/10 cost about 3 ms per op. They now go through CnxBackend::walkFrom, which takes the bound from the session tree, whose keys are in memory: no refresh and no record reads to find it. Under SORTED, and under BPTREE before the first edit builds a tree, walkFrom is lowerBoundLive plus the permutation, exactly as before. One literal block runs twice in RAM, STS under SORTED and STT under BPTREE, editing before it seeks (a REPLACE, an APPEND, a DELETE, no REBUILD) and after every SET ORDER (which reopens the backend), so every BPTREE seek uses the tree. CnxSeekTreeV1 grades the SEEK or INDEXSEEK line after each of eleven fences on both tables, exactly: a duplicate lands on the lowest recno, a deleted duplicate is skipped, an edited and an appended value are found with no rebuild, the replaced value misses, SET NEAR ascending and descending, a numeric tag, INDEXSEEK exact, SOFT and miss; then both INDEXENGINE states. NOT CLAIMED: SKIP, SCAN and GO TOP still refresh the permutation once after edits; making those walk the tree is a later step. RAM only, VDISK UNMOUNT at both ends; mints no catalog row; leaves SET INDEXENGINE at SORTED. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::CnxSeekTreeV1,
        true    // INDEXSEEK and INDEXENGINE lines are routed
    },
    {
        "CNX_RAMLOAD",
        "cnx_ramload_regression.dts",
        "A RAM POSTURE COMES BACK WITH ITS CNX ORDER (2026-12-14, owner 'yes' to the fix found while building B-j). WORKSPACE LOAD tested each AREA line's index with std::filesystem, which cannot see the in-process ramfs, so a workspace saved from VDISK tables reopened them with NO order and said nothing: the order returned only at the next SET ORDER, edits in between were not indexed, and B-j's engine pin had no backend to land on. The index lookup, attach_workspace_index and open_into_area now ask ramfs for RAM paths (index_file_exists), and an AREA line whose index still does not attach prints '! AREA n (slot s): index not attached (...)'. CnxRamLoadV1 grades five exact true markers read straight after LOAD with no SET ORDER in between -- rows loaded (RL_G0), GO TOP and GO BOTTOM follow LNAME (RL_T1/T2), an APPEND is placed by the live index (RL_T3), and after CLOSE and reopen in RAM the appended row is still first (RL_T4) -- and, from the transcript, that the area loaded pinned BPTREE under a SORTED session and that no 'index not attached' warning appeared. MEASURED BEFORE THE FIX (2026-12-14, Linux): RL_T1, T2, T3 and T4 false and the pin missing; RL_G0 true. RAM only, VDISK UNMOUNT at both ends; leaves DATA/tmp/rl_ram.dtschema; mints no catalog row; leaves SET INDEXENGINE at SORTED. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::CnxRamLoadV1,
        true    // INDEXENGINE lines are routed
    },
    {
        "CDXSEEK",
        "cdx_seek_regression.dts",
        "SEEK UNDER A CDX ORDER, THROUGH THE BACKEND INTERFACE (2026-12-14 PT, owner: gold standard, option b). SEEK and INDEXSEEK used to cast to CdxBackend (seekRecnoUserKey) and CnxBackend (walkFrom); they now ask any index through IIndexBackend::walkValue -- walked from the value's place, known absent, or unsupported -- and fall back to the same linear walk of the order as before. There was no CDX SEEK spec, so this one was written first and its seventeen answers recorded on the binary before the change (Linux, 2026-12-14). CdxSeekV1 grades the SEEK or INDEXSEEK line after each fence, exactly: text duplicates land on the lowest recno, exact hits, a miss with SET NEAR OFF, SET NEAR ON ascending and descending, a numeric tag (30 and 30.00 alike, a negative value, a near numeric), a deleted exact hit falling through to the next live duplicate, INDEXSEEK exact, SOFT, miss and past a deleted duplicate. CNX SEEK keeps its own specs (CNX_SEEK, CNXSEEKTREE). Disk sandbox (dbf/sandbox, indexes/sandbox, lmdb/sandbox), table CDXSK erased at both ends (the harness restores the path slots); needs an LMDB build; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::CdxSeekV1,
        true    // INDEXSEEK lines are routed
    },
    {
        "CNX_SKIPORDER",
        "cnx_skip_order_regression.dts",
        "SKIP FOLLOWS THE INDEX'S OWN ORDER (2026-12-14 PT, owner: gold standard, option c). With SET DELETED OFF, SKIP / GO TOP / GO BOTTOM under a CNX order step through order_nav's record cache, and ERSATZ TOP / BOTTOM and relations through DbTupleStream. Both rebuilt the order themselves by rescanning the table and sorting the keys AS TEXT (so -100 < -10 < -1 < 20 < 5), DbTupleStream ignored DESC, and the cache was keyed only on RECCOUNT() so a REPLACE left it stale. Both now take the order LIST walks (order_collect_recnos_asc, through the backend; reversed for DESC in the stream), and the cache is also keyed on IndexManager::orderGeneration(), which every index insert/replace/delete and backend close moves. One literal block on disk, KSS under SORTED and KST under BPTREE, AMT 5, -10, -1, 5, -100, 20. CnxSkipOrderV1 grades the RID lines after six fences per table exactly: GO TOP + SKIP (5 2 3 1 4 6, then EOF), GO BOTTOM + SKIP -1, DESC GO TOP + SKIP, the walk after a REPLACE moves record 6 to the front, ERSATZ TOP/BOTTOM ascending and DESC, then SET ORDER ... DESCENDING and ASCENDING (accepted as DESC/ASC by the owner's card the same day; they were silently ignored). MEASURED BEFORE THE FIX (Linux, same day): every fence wrong on both engines (K1 5 6 1 4 then at end). Disk sandbox, tables erased at both ends; leaves SET INDEXENGINE at SORTED and SET DELETED ON; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::CnxSkipOrderV1,
        true    // ERSATZ lines are routed
    },
    {
        "CNX_TREEWALK",
        "cnx_tree_walk_regression.dts",
        "SKIP WALKS THE TREE (2026-12-14 PT, owner: \"go\" then \"do it\"). Under a BPTREE CNX order, SKIP steps through the session tree through IIndexBackend::walkAfter (one O(log n) position, then neighbours) instead of streaming the order from the top to find the current record (O(position) per step), and GO TOP / GO BOTTOM / LIST walk it through IIndexBackend::walkAll; SORTED keeps its payload walk; CDX, INX and LMDB walks unchanged; no CNX casts in order_iterator / order_nav. One literal block on disk, TWS under SORTED and TWT under BPTREE, AMT 5, -10, -1, 5, -100, 20. CnxTreeWalkV1 grades the RID lines after nine fences per table exactly: GO TOP + SKIP to EOF, GO BOTTOM + SKIP -1, SKIP 3 / SKIP -2, then after a REPLACE, an APPEND and a DELETE with no rebuild the same walks under SET DELETED ON and OFF, ascending and DESC. The expected answers were RECORDED ON THE BINARY BEFORE THE CHANGE (development 07b15809, Linux) and are identical on both engines: the walk must not change a step. Disk sandbox, tables erased at both ends; leaves SET INDEXENGINE at SORTED and SET DELETED ON; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::CnxTreeWalkV1,
        false
    },
    {
        "INDEX_CONTRACT",
        "index_contract_regression.dts",
        "ONE ANSWER TABLE FOR EVERY INDEX CONTAINER/ENGINE PAIR (2026-12-14 PT, owner card 'Suite first, own PR'; index object rulings I-a..I-h). The index object (IndexManager + IIndexBackend) allows CNX under SORTED and BPTREE, CDX on disk (LMDB) and CDX in RAM (native CDX-V64). One fixture and one literal command block run on each (ICS, ICB, ICD, ICR) and IndexContractV1 grades every row against one table: walks GO TOP / GO BOTTOM / SKIP n / SKIP -n ascending and DESC, SEEK hit / duplicate / miss with NEAR OFF and ON / past end on a character tag and a numeric tag with negatives, a date-tag walk, the walks and a SEEK after a REPLACE, an APPEND and a DELETE with no rebuild, under SET DELETED OFF, after CLOSE and reopen, after each pair's own builder (CNX REBUILD, BUILDLMDB, REINDEX CDX), and after an ADDTAG on the built index (the first tag must survive). The owner ruled the same day that the CNX and CDX builders and maintainers are curriculum: this spec is where their correctness on every pair is graded. A new backend or engine is one block and one column, not a new spec. Answers recorded on development 07b15809 before any index-object change. MARKED CELLS, graded as they are today and listed by the validator: RAM CDX ignores SET NEAR ON, and RAM CDX does not maintain itself on edits (its order is the pre-edit one). Measured: a deleted record is absent from the order on every pair under SET DELETED OFF. Not yet covered: the engine/pin report and NULL keys. Disk tables erased at both ends, VDISK unmounted; leaves SET INDEXENGINE SORTED, SET NEAR OFF, SET DELETED ON; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::IndexContractV1,
        true    // SEEK near/not-found lines are routed
    },
    {
        "DTSCHEMA_READ",
        "dtschema_read_regression.dts",
        "DTSCHEMA 4 READ SIDE (owner ruling 2026-12-13, DTSCHEMA 4 plan rulings S-a/S-b/S-d; PR 1 of 3). The posture header was spelled DTSHEMA (missing C) in every file and catalog row from 2026-07 to 2026-12; version 4 fixes it as DTSCHEMA 4 with a KIND DEFINITION|SESSION line two, read by one shared parser (include/dottalk/dtschema.hpp) that the CLI loader, the GUI workbench and the SQLSEL container sniff all call. This spec proves only the READ side -- nothing in PR 1 writes v4. T1-T6: every header a file on disk can carry still LOADS -- DTSHEMA 1, 2 and 3 (the old spelling, kept frozen on purpose in dottalkpp/data/workspaces/fixtures/dtschema), DTSCHEMA 2, DTSCHEMA 4 / KIND DEFINITION, and DTSCHEMA 4 / KIND SESSION carrying an AREA field this reader does not know (engine=), which is ignored (S-d). T7-T10: refused before anything opens -- DTSHEMA 4 (never existed), DTSCHEMA 5 (newer than the reader), DTSCHEMA 4 with no KIND, DTSCHEMA 4 with an unknown KIND. Graded BY VALUE: after a good LOAD the selected alias is STUDENTS (T6 also reads a SID); after a refused LOAD the selected area is still empty. The parser's edge cases are graded separately by the dottalkpp_dtschema_header_test ctest. Reads dbf/x64 STUDENTS only; writes nothing; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::WorkspaceMarkersV1
    },
    {
        "WORKSPACE_V3",
        "workspace_v3_selflocate.dts",
        "DTSHEMA 3 step 1 (owner-chartered 2026-08-11, promoted final test, runtime-proven same day, build 14:47:06): version 3 is v2 plus declarative lines -- FLAVOR (measured from the open areas at save time, never declared: versionByte 0x64/V128=X64, 0x30-32=VFP, V32=X32, disagreement=MIXED) and DBFROOT/IDXROOT/LMDBROOT (owner suggestion: the posture stores its own dbf/index/lmdb locations; LMDBROOT is recorded-not-applied, disk-only application chartered). v3 is opt-in per save (trailing V3 keyword, combinable with MEMO in either order); v2 remains the default so every proven producer and consumer is untouched -- the owner's no-blowing-up-2 rule, enforced by pairing this with WORKSPACE_MEMO green on the same build. The proof deliberately BREAKS the environment (SETPATH to the default roots) before the v3 load; restoration of all 13 MCC areas plus a readable STUDENTS row (V3_T1) proves the payload's roots -- not the environment -- resolved the tables, because the loader re-points its resolution roots at the payload's DBFROOT/IDXROOT lines for that load only (global SETPATH never mutated). Self-locating postures end the env-first fragility that made every workspace script SETPATH before LOAD. Writes catalog rows by design (append-history; reruns supersede). Requires workspaces/mcc_x64.dtschema + the x64 MCC tables. Explicit-run until soaked.",
        false,
        true,
        RegressionValidator::WorkspacePersistenceV1,
        true // Capture routed operation evidence as well as value markers.
    },
    {
        "WORKSPACE_RAM",
        "workspace_ram_hydrate.dts",
        "Memo -> RAM hydration (owner lane step 2, promoted final test, runtime-proven 2026-08-11 build 14:59:07): WORKSPACE LOAD <name> MEMO RAM copies the posture's tables + native CDX files from their DISK homes into the mounted RAM VFS and loads with roots re-pointed at RAM (the DTSHEMA 3 self-location mechanism reused as the hydration vehicle). The copy goes through xbase::ramfs streams, NEVER std::filesystem -- the VFS is in-process and an OS copy would land on real disk while claiming RAM (a false hydration). LMDB is not hydrated: owner rule 'lmdb only for disks', grounded in ramfs.hpp's own contract (LMDB must mmap a real OS file). First measure: 24 file(s), 92139 B in 94.2 ms for the 13-table MCC posture, VDISK census agreeing byte-for-byte (92139 B / 24 files) -- an independent cross-check of the hydration counter. HYD_T1 asserts a STUDENTS row reads from the RAM-resident copy. Index attach in RAM, measured 2026-08-11 (ENROLL, hydrated .cdx): the LMDB-backed route fails ('SET ORDER: failed.' -- no LMDB in RAM, by design) and the native-CDX fallback then attaches (SET ORDER: CDX TAG 'SID'); attach is proven, ordered-traversal-by-value assertion is a chartered follow-up. Environment note: the source-authoring leg MUST run under DO x64 -- without the LMDB slot, LOAD attaches zero CDX orders and the posture records index=none (measured: the 13-vs-24 hydrated-file variance). VDISK UNMOUNT at the end IS the dismiss exit of the chartered two-exit close (save-state or dismiss); the save-state exit is the lane's next step. Memo-sidecar hydration chartered with the Part B MCC regeneration (no MCC table carries a memo field yet). Self-contained: authors its own v3 source posture (ram_hydrate_src) from mcc_x64. Writes catalog rows + mutates only the RAM VFS (self-erasing on unmount). Requires workspaces/mcc_x64.dtschema + the x64 MCC tables. Explicit-run until soaked.",
        false,
        true,
        RegressionValidator::WorkspacePersistenceV1,
        true // Capture routed operation evidence as well as value markers.
    },
    {
        "WORKSPACE_SESSION",
        "workspace_session_state.dts",
        "v3 session-state capture (owner requirement 2026-08-11 'we need the cursor states and refresh relations'; promoted final test, runtime-proven same day, build 15:22:32, FIRST TRY): a v3 save emits CURSOR <area> <physical-recno> per open area plus CURRENT <area>; the v3 loader applies them after AREA/REL restoration, the saved selection outranks normalization, and the final refresh slaves children to the RESTORED parents -- so a workspace save is now a complete session snapshot: shape, index attachments, keys, cursors, selection, and refresh state. PHYSICAL recno is the recorded anchor per the GPS prior art (owner pointer: see cmd_gps.cpp -- logical row is derived from physical under the active order, so physical is what restores exactly); GPS is the post-restore verifier. Old loaders skip the lines (tolerate-unknown, the KEY precedent) -- v2 coexistence preserved. Proof: Sales_Orders driven to BOTTOM (SO 6) with child slaved, session saved (9792 B = posture + 43 CURSOR lines + CURRENT), full teardown, reload -- '(+ 43 cursor(s))', GPS Area 21 Physical Recno 6 / Logical Row 6, SS_T1 parent at SO 6 not row 1, SS_T2 child re-slaved to Recno 11 through the load's own refresh. Writes catalog rows (append-history; reruns supersede). Requires workspaces/cascade_all.dtschema + the cascade_erp bundle. Explicit-run until soaked.",
        false,
        true,
        RegressionValidator::WorkspacePersistenceV1,
        true // Capture routed operation evidence as well as value markers.
    },
    {
        "WORKSPACE_MINIDB",
        "workspace_minidb.dts",
        "Memo-resident mini-database (AIF-070's chartered destination LANDED, owner 'do it' 2026-08-11; promoted final test, runtime-proven same day build 18:35:35 FIRST TRY): WORKSPACE SAVE <name> MEMO MINIDB writes a MINIDB 1 container -- the self-locating v3 posture PLUS every open table's bytes and every attached native index's bytes, length-prefixed and binary-safe (the memo store's payload-agnosticism, zoo-proven on embedded NULs, is what makes DBF/CDX bytes legal cargo). WORKSPACE LOAD <name> MEMO RAM detects the container and hydrates FROM THE PAYLOAD: memo -> RAM VFS, ZERO disk reads; the carried posture then stands areas up re-pointed at RAM. Reads are residence-aware (RAM-resident sources come from ramfs), so a RAM session can save its whole working set into a memo -- the owner's save-the-state vision. Plain MEMO load refuses a MINIDB payload with the hydration instruction rather than half-loading. First measure: mcc_db = 94200 B container (92139 B tables+indexes, 1443 B posture), oracle byte-compare OK on the WHOLE container; hydration onto a clean RAM disk 65.5 ms -- FASTER than disk-sourced hydration (71-94 ms) because it is memory to memory; STUDENTS row read and ENROLL CDX attached from memo-carried bytes (DB_T1/DB_T2). The catalog row records FMT='MINIDB 1'. What this makes true: a whole small database -- data, indexes, posture, session state -- lives inside one memo field of another database, versioned by the supersede chain, attributed, oracle-verified. Memo-sidecar carriage LANDED 2026-08-12 (AIF-108 [SIDECAR] unblock): the container now also carries each open area's attached memo sidecar -- the backend names its own file (IMemoBackend::path(), flushed before capture), no extension guessing -- and hydration lands sidecars on the REAL filesystem under the mount dir, because the DTX layer bypasses the ramfs (bypass-ledger member 1) and would never see a VFS-resident sidecar; the disk landing is the measured status quo made deliberate. Act-2 proof (DB_T3/DB_T4) is residue-hardened: the live sidecar is POISONED after the container is saved, so a green can only come from container bytes (hydration truncate-overwrites residue); DB_T4 proves post-hydration writability. Still chartered: the writeback cycle (RAM -> disk commit), LMDB carriage (out of ramfs scope by contract), ramfs memo-store coverage (which would collapse the sidecar disk landing into the VFS). Writes catalog rows; mutates the RAM VFS plus one real-disk sidecar residue (MDMEMO.dtx under data/ram, truncated by the next run). Requires workspaces/mcc_x64.dtschema + the x64 MCC tables. Explicit-run until soaked.",
        false,
        true  // AIF-078 L2: mints catalog rows -- bracket it (SAVE <name> MEMO MINIDB x2)
    },
    {
        "USE_AGAIN",
        "use_again_regression.dts",
        "USE ... AGAIN: a second work area on an already-open DBF (workspace design I5 v1 arm, "
        "owner 'add use again' then 'fix the use command' 2026-08-12). Every marker is a "
        "field-value comparison, and the count is deliberately not stated here -- it changed "
        "three times on the day of writing, and a literal that drifts is worse than no literal: "
        "UA_G0 fixture by value; UA_T1a/UA_T1 duplicate USE WITHOUT AGAIN stays a no-op, proven "
        "at BOTH ends -- the target area keeps its sentinel table AND area 1 is undisturbed, "
        "which took a correction, because asserting only the second is green even if the guard "
        "is deleted outright (a second instance opening in area 2 does not touch area 1); "
        "UA_T2 the AGAIN instance reads row 1 by value from a second area; "
        "UA_T3 is the COHERENCE MEASUREMENT -- a write through area 1 re-read through area 2 -- "
        "which measures v1 rather than assuming it (a red here is a finding about two fstreams "
        "on one file, not a broken spec); UA_T5 memo-carrying tables REFUSE AGAIN -- two sidecar "
        "appenders would interleave offsets, the AIF-110 shape landing where it would be "
        "permanent -- and the FIRST instance survived the refusal, by value. "
        "UA_T4 TOOK THREE CUTS AND THE HISTORY IS THE LESSON: .NOT. (ID = 7) and then "
        "RECCOUNT() = 0 were both asserted in the EMPTY target area, and neither COULD work, "
        "because the marker evaluator binds a null area unless the area is OPEN "
        "(rhs_eval.cpp:969) -- being closed was the very thing under assertion. So cut 1 passed "
        "because its symbol was unresolvable rather than because the refusal fired, reproducing "
        "one layer down the defect that splitting T4 from T5 was meant to remove. Generalised and "
        "worth carrying: NO MARKER IN THIS LANGUAGE CAN ASSERT THAT AN AREA IS EMPTY, and an "
        "errored marker PRINTS NOTHING rather than going red, so a green count still reads full "
        "while a claim has silently left the suite. Cut 3 asks an answerable question instead -- "
        "did a KNOWN OCCUPANT SURVIVE -- and forced the source fix it needed: the memo guard ran "
        "AFTER reset_area_runtime_best_effort() and a.open(), so it destroyed the target area's "
        "occupant and then printed 'Nothing was opened'. Hoisted into the duplicate-open guard, "
        "where AGAIN's own precondition makes the probe free (the file is already open elsewhere, "
        "so its field list is in memory and no filesystem is touched). "
        "UA_T6/T7/T8 are the ALIAS arm, and it is not a convenience clause: without it USE AGAIN "
        "produced a second cursor that was open and UNREACHABLE BY NAME, since both instances "
        "took the file stem and find_open_area_by_name_ci (workarea_util.cpp:29, 18 call sites) "
        "returns the FIRST match with no diagnostic -- so SET RELATION silently bound the "
        "lower-numbered area, and naming is how a join is declared. T6 proves the alias RESOLVES "
        "(asserted by value THROUGH SELECT <alias>, not by reading the name back, which would "
        "only prove a string was stored); T7 a duplicate explicit alias is refused with the "
        "target area's DIFFERENT table intact -- distinct on purpose, because the first draft "
        "used the same table and would have gone green even if SELECT had failed; T8 the refusal "
        "did not evict the name's real holder. Aliases are refused rather than renamed when "
        "explicit, auto-derived and ANNOUNCED (<table>2) when implicit, and all-digit aliases are "
        "refused because SELECT would read them as area numbers. Owner-found stubs confirmed "
        "while doing it: DbArea::_db_name has three writers and ZERO readers, and the "
        "_setLegacyName SFINAE wrapper has always selected its empty fallback because DbArea has "
        "no setName() -- a silent no-op under a comment reading 'legacy alias', which is why "
        "AREA prints Logical name and Legacy name() identically. The table-name-vs-alias split "
        "those fields were shaped for needs a DbArea accessor and is priced separately. Related: "
        "RECCOUNT was surfaced beside DELETED in glue_xbase.cpp and is real, but it serves "
        "compile_predicate -- scan and FOR clauses over an OPEN area -- not the '?' marker path. "
        "v1 boundaries stated in "
        "the arm itself: AGAIN forces PHYSICAL ORDER (a second in-process attach would "
        "double-open one LMDB environment, undefined by LMDB's contract, cdx_backend.cpp:224) "
        "and writes are arbitrated by record locks per the owner's multi-user model -- "
        "intra-process lock isolation arrives with the (pid,workspace) owner (design I5). "
        "Index-attach-on-AGAIN and memo-share-on-AGAIN are later separately-gated arms. "
        "Self-bootstrapping throwaway UAREGR/UAMEMO in SANDBOX, self-erasing; explicit-run "
        "until soaked.",
        false
    },
    {
        "WORKSPACE_WRITEBACK",
        "workspace_writeback.dts",
        "The return leg of disk -> memo -> RAM -> disk (AIF-070's last arm; verb owner-ruled 2026-08-12 over PERSIST and FLUSH, pairing with the settled DISMISS). WORKSPACE WRITEBACK writes every table the POSTURE declares plus each area's memo sidecar out of wherever they currently live -- residence-aware, so a RAM working set writes out fine -- and onto a real disk root, defaulting to the catalog row's DBF_ROOT because that is what 'write it back' means. Hydration is the proven inverse, so the round trip IS the test: WB_T1/WB_T2/WB_T3 read Taylor Quinn, 200 records, and a null-virgin memo out of files that made the full circuit; WB_T4 proves it was not a one-table accident. WHAT THIS SPEC REALLY GUARDS is the enumeration authority: the manifest comes from the posture's AREA lines -- the record of what the workspace IS -- not from the session's attached order, because the first cut asked the session and silently wrote 15 of 27 files while reporting cheerful success, and that same order-dependent enumeration is why a canonical posture once omitted students.cdx. A count is a fact about a loop until something declares what it SHOULD be. Owner correction that shaped the fix: enumerating by naming convention would have been assumption wearing a respectable coat, and pinning the container into the posture would have killed indexing orthogonality -- a workspace stores its index CHOICE per table (index=/indextype=), which is what lets one workspace mix CNX, CDX and INX, with the x64-prefers-CDX autoload only a fallback. So index FILES are not written by default (derived, rebuildable at the destination, WITH INDEXES for a byte-mirror) while the choice travels in the posture. WB_T5/WB_T6 are the refusal arms and matter as much as the green ones: a shortfall ABORTS rather than writing a partial workspace that looks finished, and an abort leaves the filesystem untouched INCLUDING empty directories -- measured, because the first cut created target dirs before the manifest check while printing 'Nothing was written'. Safety stack proven by construction: gather-all-before-writing (a read failure aborts having written nothing), zero-byte-source abort (that is the AIF-110 corruption shape, and writeback is where it would become permanent), CONFIRM required to replace existing files with the replacement list printed first, .__wbak copies of everything replaced, and an oracle re-read plus byte-compare on every landed file. Writes to dbf/wbregress and erases it; requires the mcc_minidb_memo catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::WorkspacePersistenceV1,
        true // Capture routed operation evidence as well as value markers.
    },
    {
        "WORKSPACE_LOADSHORT",
        "workspace_load_shortfall.dts",
        "WORKSPACE LOAD refuses a partial restore, and refuses it BEFORE anything is closed (owner-directed 2026-08-12). "
        "THE ASYMMETRY CLOSED: both ends of this lane read the same manifest -- the posture's AREA lines -- and reached "
        "opposite verdicts on the same shortfall. WRITEBACK: 'ABORTED -- the posture declares 13 table(s); 12 are not open "
        "... Nothing was written.' LOAD: 'restored 0 area(s)'. The second was MEASURED, not supposed: a v3 posture whose "
        "declared DBFROOT had been deleted closed every area, failed all 13 opens, and ended on a sentence containing the "
        "word 'restored' -- honest line by line, a lie in summary, and a script reading the last line saw success. "
        "THE FIX IS THE ORDERING, not the wording: the old loader called workspace_close_all() BEFORE discovering it could not "
        "refill those areas, so even a corrected message would have reported damage already done. Now RESOLVE-ALL-BEFORE-"
        "CLOSING, the mirror of writeback's proven gather-all-before-writing, sharing ONE resolver and ONE field parser with "
        "the loader so a preflight cannot drift from the load it guards. Probes are RESIDENCE-AWARE (ramfs::is_virtual then "
        "ramfs::exists, never std::filesystem) or a hydrated RAM workspace would be reported missing. L_T1 is the arm that "
        "matters and it does not assert that the load failed -- it asserts the ORIGINAL session SURVIVED it, by reading a "
        "field out of an area left deliberately open. INDEXES ARE NOT CHECKED, by design: derived, rebuildable, the choice "
        "travels in the posture, and refusing over a missing .cdx would refuse a recoverable workspace; L_T5 asserts that "
        "non-check so a future tightening fails here instead of surprising someone mid-restore. PARTIAL keeps the old "
        "permissive behaviour as an explicit choice (house idiom: ERASE ... CONFIRM, WRITEBACK ... CONFIRM). Mutation-killed "
        "before promotion: un-remove the member -> only L_T2 reds; force PARTIAL on the refusal arm -> only L_T1 reds; "
        "delete a table in the index arm -> only L_T5 reds. Areas are selected BY NAME, never ordinal -- the x64 root carries "
        "FMGRTST.__fldbak and the scratch root does not, which produced two false reds in the first draft. "
        "Writes dbf/lsfall and erases it; leaves catalog rows ls_probe / ls_idxprobe. Requires mcc_minidb_memo. Explicit-run until soaked.",
        false,
        true  // AIF-078 L2: mints catalog rows -- bracket it (SAVE <name> MEMO V3 x2)
    },
    {
        "FIELDMGR_APPEND",
        "fieldmgr_append.dts",
        "In-place schema mutation, values-not-shape (the regression AIF-110 proved nobody ever wrote; authored 2026-08-12 the morning after the defect landed). FIELDMGR APPEND rewrites a table through a temp create / record copy / backup swap / reopen. On 2026-08-12 that rewrite was found to BLANK-CORRUPT every x64 table it touched -- record count, schema, field descriptors, and deleted flags all read CORRECT while every field value became 0x20 -- because the loop never called writeCurrent(): set() only fills an in-memory vector that the next appendBlank() discards. THE DOCTRINE THIS SPEC CARRIES: a test that asserts SHAPE passes green on a blanked table, so every marker here asserts a FIELD VALUE. Seven arms: FA_T1 values survive the rewrite; FA_T2 the appended memo reads empty rather than garbage; FA_T3/FA_T4 a long field name (> 10 chars) resolves after the rewrite and round-trips a value written THROUGH it -- the x64 two-tier naming scheme, X64M carrying the authoritative long name while the descriptor carries the field_name_policy 10-byte token (long names were REFUSED before this lane, not merely untested); FA_T5 the DELETED-ROW arm, which is the arm that would have caught the original defect on day one -- deleteCurrent() ends in its own writeCurrent(), so deleted rows survived correct while live rows blanked, and the MCC fixtures have no deleted records, which is exactly why the corruption read 200/200 and looked total; FA_T6 the BINARY-CODEC arm (I/B/Y/T round-trip), which doubles as a live probe of a flagged latent -- those codecs have 16 encode() failure sites and storeFieldsToBuffer SWALLOWS the result, leaving the space-padded region, the same silent-blank shape one layer down, so a red here converts a suspicion into a numbered defect; FA_T7 a third row intact across TWO successive rewrites. Not covered, stated rather than implied: the deleted FLAG itself (only the deleted row's data is asserted), legacy-flavor appends, MODIFY/DELETE field ops (not implemented), concurrent append. Creates and erases its own disposable x64 table; cannot run in the RAM VFS because the rewrite swaps files with std::filesystem::rename, which the ramfs does not serve. Explicit-run until soaked.",
        false
    },
    {
        "X64_METRICS",
        "canaries\\x64_matrix_metrics_boundary_canary.dts",
        "x64 structural boundary proof above legacy 16-bit record/header limits",
        true,
        false,
        RegressionValidator::RemainingDefaultV1
    },
    {
        "LANGUAGE",
        "canaries\\language_shakedown_canary.dts",
        "Messaging-normalization locale proof: es/fr/de/it USAGE render across the localized command surface",
        true,
        false,
        RegressionValidator::RemainingDefaultV1,
        true
    },
    {
        "HARVEST",
        "main\\harvest_top_shakedown.dts",
        "Top-layer harvest proof across regression launcher, security roles, holiday demos, and curated runtime shakedowns",
        false
    },
    {
        "CURSOR",
        "CURSOR_FAMILY_REGRESSION_001.DTS",
        "Navigation/cursor family regression on classic ordered traversal",
        false
    },
    {
        "RELJOIN",
        "main\\rel_join_enum_regression.dts",
        "Relation join/enum projection regression",
        true,
        false,
        RegressionValidator::RemainingDefaultV1,
        true
    },
    {
        "LIMITS",
        "limits\\limits_all_shakedown.dts",
        "Engine limit guardrails: MAX_AREA=512, x64 name ceilings 256, record-size advisory, CLOSE ALL over every open area",
        false
    },
    {
        "DOTSCRIPT_EXPR",
        "dotscript\\dotscript_expr_regression.dts",
        "DotScript memvars (VAR/$name) + arrays ({}/$a[n], nested/chained) via the house expression path, with an IF literal baseline (AIF-041 M1)",
        true,
        false,
        RegressionValidator::RemainingDefaultV1
    },
    {
        "DOTSCRIPT_PARITY",
        "dotscript\\predicate_memvar_parity_regression.dts",
        "Predicate parity target: $name/$a[n] in IF/WHILE/WHERE -- now GREEN via the shared house-evaluator bridge (AIF-041, landed 2026-07-21). Fixture-free, self-asserting; safe for the default suite",
        true,
        false,
        RegressionValidator::RemainingDefaultV1
    },
    {
        "LEXING",
        "lexing\\comment_handling_regression.dts",
        "Canonical comment vocabulary on the script path after the AIF-037 lexer consolidation (full-line * REM # //, inline && #, single & macro survives); read-only, fixture-free",
        true,
        false,
        RegressionValidator::RemainingDefaultV1
    },
    {
        "CALC",
        "calc\\calc_output_regression.dts",
        "CALC output-routing regression: every ValueKind path (Bool/Number/String/Date/empty/Error) via cli::cmdout::print_line (AIF-031); read-only, but leaves ECHO ON so it stays out of the default suite (explicit run)",
        false
    },
    {
        "ERRORSTOP",
        "errorstop\\stop_on_error_regression.dts",
        "stop_on_error threshold: OFF continues past a recorded error, ERROR aborts at the failing line; self-contained, but Phase-2 aborts leaving STOP_ON_ERROR ON so it stays out of the default suite (explicit run) (AIF-036)",
        false
    },
    {
        "WAL_COMMIT_ROLLBACK",
        "pinocchio\\wal_commit_rollback_regression.dts",
        "WAL durability: COMMIT applies a buffered+logged REPLACE, ROLLBACK discards one; self-bootstrapping (creates+erases a throwaway WALREGR table, never touches the students fixture), self-asserting W0/W1/W2 markers. Mutates the filesystem so it stays out of the default suite (explicit run) (AIF-017/023)",
        false
    },
    // NOTE: this WAL_COMMIT_ROLLBACK entry replaces the legacy commit_rollback_test.dts,
    // which assumed an already-open `students` table, did not self-bootstrap (regression
    // doctrine violation), and silently no-op'd when run standalone. The self-contained
    // basis is pinocchio\wal_phaseA_proof.dts (throwaway table, ERASEd at end) -- and
    // THAT file is TRACKED as of 2026-09-07, because a provenance claim a reader cannot
    // open is not a provenance claim.
    //
    // BOTH COPIES OF commit_rollback_test.dts WERE RETIRED 2026-09-07 under OI-019:
    // dottalkpp/data/scripts/ and .../suites/, moved to scripts/_to_delete/. Neither was
    // ever tracked, so nothing left the repository. Read the sentence above as an
    // EPITAPH and NOT as a pointer -- it records what this entry replaced, and a reader
    // should not expect to find the file. Verified before retiring: both opened with
    // `select students` against a table they did not create, and both had the terminal
    // verb commented out, so run standalone they measured nothing at all.
    {
        "INDEX_TXN",
        "migrated\\index_txn_lmdb_maintenance.dts",
        "SET INDEXTXN transactional in-COMMIT index maintenance: buffered REPLACE/DELETE + COMMIT maintains the live CDX/LMDB index with NO BUILDLMDB. Self-asserting and fixture-free (builds + erases its own throwaway x64 IDXTXN table; never touches students). Scored on ORDERED position = index-truth (T1 commit-maintains, T2 dup-survivor): OFF => .F. (RED), ON => .T. (GREEN). Default ON since 2026-12-11; DOTTALK_INDEX_TXN=0 or runtime SET INDEXTXN OFF opts out; the script does not force the flag. Out of the default suite (mutates the filesystem; explicit run) (AIF-027/023; feeds AIF-041 M1)",
        false
    },
    {
        "SCAN_PARITY",
        "dotscript\\scan_memvar_parity_regression.dts",
        "Scan-path parity: $name resolves in a FOR/scan predicate (eval_bool: LOCATE/COUNT/SCAN/LIST FOR + SET FILTER) via the shared bridge. GREEN since the AIF-041 scan convergence landed (2026-07-21). Self-bootstrapping throwaway SCANREGR in SANDBOX; stays out of the default suite because it mutates the filesystem (explicit run) (AIF-041)",
        false
    },
    {
        "DEF_FAMILY",
        "dotscript\\def_family_regression.dts",
        "Runtime DEF-family testbed: DEFCMD/DEFFN/EXAMPLE define-invoke-arg-compose-list-remove, session-only, no rebuild (RUNTIME_DEF_FAMILY lane). Self-bootstrapping; opens/mutates no table or file (only the session command/function registries, which it cleans up). Permanent worked example of the AI-friendly dev-tools. IT HAD NO VALIDATOR UNTIL 2026-09-05, AND THAT IS WHY IT WAS NOT PROMOTED THAT DAY EITHER. It carried DEF-FAMILY-REGRESSION-BEGIN/-END -- the exact affordance require_exact_transcript_block consumes -- and NOTHING IN THIS FILE CONSUMED THEM, so REGRESSION RUN DEF_FAMILY printed a transcript and returned NO VERDICT: measured 2026-09-05, both L3 arms read 6/6 and this spec reported neither PASS nor FAIL nor a count. A spec that cannot go red is a permanently green line, so promoting it would have made REGRESSION CURATED SUITE say something it had not checked. DefFamilyV1 is that missing instrument: a 22-line EXACT block, asserted in ORDER, on the ROUTED CHANNEL -- capture_routed_channel is true because the arm `Unknown command: PINGCMD` is cli::cmdout::print_line and a std::cout rdbuf swap cannot see it (the CLV lesson of 2026-09-04, one day old here). WHAT A GREEN DEF_FAMILY DOES NOT MEAN: that a DEFFN body can use its arguments. It cannot -- the MVP body returns stored text and ignores argv -- so the one argument arm is DEFCMD_args, about a COMMAND. PROMOTED TO THE DEFAULT SUITE 2026-09-05, IMMEDIATELY AFTER THE VALIDATOR'S FIRST GREEN AND NOT BEFORE IT. That ordering is the whole point of this entry: promoting on the strength of the runs taken while NOTHING WAS GRADING is exactly the mistake the paragraph above records, and the owner's promote instruction arrived while the spec was still in that state. THE SOAK ARGUMENT IS DELIBERATELY NOT MADE. NULLASSERT took three greens before its flag moved; this one has ONE run of its instrument, and the reason to promote anyway is the RELSCOPE2 precedent -- a MEASURED COVERAGE HOLE rather than a soak. What the default suite could not reach: not DEFCMD, not UNDEFCMD, not DEFFN, not UNDEFFN, not fn_custom, not the runtime command registry's remove path, not a custom function resolving inside `?`, and not one of the five evaluator insertion points. A whole shipped facility, four source files, behind a suite that would have stayed green through any of it breaking. THE COST IS NEAR ZERO: no catalog rows (none of the three minting verbs, and mints_catalog is false), no LMDB, no index containers, NO TABLE AND NO FILE AT ALL -- it touches only the session command and function registries and cleans both up with UNDEFCMD and UNDEFFN. It sets ECHO OFF and STOP_ON_ERROR OFF, which are session settings it does NOT restore; harmless where it sits and worth knowing if it ever moves. It takes the ROUTED CHANNEL for the length of its run, so it cannot run under an operator's own SET ALTERNATE -- AlternateCapture declines rather than clobbering, and says so. VERIFIED IN-SUITE 2026-09-05 ON THE PROMOTING BUILD (e4c3f78ea plus this flag flip; the build stamp is NOT quoted here because the run transcript began below the banner and a stamp nobody read is not a measurement). THE LISTING WAS NOT THE PROOF THIS TIME -- THE RUN WAS: the transcript begins mid-listing, so the [curated suite] tag was not read, and what establishes the promotion took is that `REGRESSION: running DEF_FAMILY` appears in the suite sequence at all. That is a STRONGER reading than the tag, not a weaker one, and it is recorded this way rather than claiming a check that was not performed. RUN TENTH OF TWENTY-EIGHT, AND THAT POSITION IS THE POINT: every other spec promoted in this lane runs LAST, where it can only inherit. This one INHERITS FROM LEXING AND HANDS OFF TO SQLSEL_BUFFER_VIS, so it is the first here whose order-independence is tested in BOTH directions by the suite itself. The suite went 27 specs to 28. IT RETURNED THE ROUTED CHANNEL, which is the one interaction a single-spec run cannot expose: AlternateCapture took the channel mid-suite without meeting an operator's own SET ALTERNATE, and the six SQLSEL specs that follow all printed their own transcript-derived validator verdicts, so the channel was released rather than held. THE UNRESTORED SESSION SETTINGS COST NOTHING, measured rather than assumed: this spec leaves ECHO OFF and STOP_ON_ERROR OFF, and SQLSEL_BUFFER_VIS opens by setting both itself. IT MINTED NOTHING: seven specs took scratch brackets, wscat_run_305 through 311, and DEF_FAMILY was not among them; the L3 arm read six of six at both ends and the production catalog at 279 rows before and after. THE LINE-N DIFF PATH WENT RED 2026-09-19 AND THE DEBT IS HALF PAID -- read which half. This entry used to end 'THE 22-LINE BLOCK HAS NEVER GONE RED ... both UNMEASURED', which was true for fourteen days and is the condition OI-032 existed to nag about. NO REBUILD WAS NEEDED, because one of the two declared brittlenesses IS a falsification: MessageId::UnknownCommand is carried in it/es/fr/de as well as en-US, so SET LANGUAGE TO it changes expected line 12 and nothing else. Build fd0bcd93 (Sep 19 2026 12:44:16), dottalkpp/data/scripts/def_family_falsify_probe.dts, PASS then FAIL then PASS in ONE process on the SAME fixtures: 'DEF FAMILY: FAIL -- DEF-FAMILY-REGRESSION line 12 mismatch / expected: Unknown command: PINGCMD / actual: Comando sconosciuto: PINGCMD', and DEF_FAMILY: FAIL rolled up. THE CONTROLS AT BOTH ENDS ARE WHAT MAKE IT EVIDENCE rather than an anecdote -- a red that does not come back green is a broken harness, not a working validator, which is the METADATA_REPORTS shape. THE BRITTLENESS IS THEREFORE CONFIRMED AND NOT MERELY DECLARED: a locale change reds this spec for something that is not a defect, so an operator who runs the suite under a non-en-US locale gets a false red here. STILL UNMEASURED, AND SAID RATHER THAN FOLDED INTO THE WIN: the LINE-COUNT mismatch path, and the second brittleness (an added echo line in cmd_defcmd or cmd_deffn). SET TALK ON was tried as the only no-rebuild lever that might add a line inside the bracket and it does NOT reach in -- it adds 'Recno: N' to the L3 isolation arm and nothing between BEGIN and END, because this spec sets its own ECHO OFF. Reaching the count path needs a rebuild that injects a line, which is exactly the brittleness's own description. One of two FAIL paths and one of two brittlenesses: half, recorded as half.",
        true,    // PROMOTED 2026-09-05 -- one green run of DefFamilyV1; the argument is the coverage hole, not a soak
        false,
        RegressionValidator::DefFamilyV1,
        true                       // "Unknown command:" is cmdout, not cout
    },
    {
        "MEM",
        "mem_proof.dts",
        "AIF-043 in-memory indexed table end-to-end proof: DO mem mounts the in-process RAM VFS (xbase::ramfs), then an x64 table AND its native CDX-V64 index are built, indexed, and traversed entirely in RAM (RUN8, no LMDB, zero files on disk). Self-contained (leads with DO mem, clean-slate remount) and self-asserting: ordered read-back must yield ADAMS/MILLER/ZEBRA (MEM_T1/T2/T3 = .T.); teardown unmounts and restores the x64 disk env. Mutates the RAM VFS only (no disk table), but kept out of the default suite (explicit run) until soaked. (AIF-043)",
        false
    },
    {
        "BUILD_VECTORS",
        "dotscript\\build_vectors_regression.dts",
        "Build-vector runtime report (AIF-044 M4): BUILDVECTORS prints the compiled capacity authority; GATE #1 proof (areas=512, fields=256, rows=int64max). Read-only, no fixture/mutation. Explicit-run until proven, then promote.",
        false
    },
    {
        "IDENTITY_PERSIST",
        "dotscript\\identity_persistence_regression.dts",
        "Identity/RBAC DBF persistence round-trip + catalog write gate (AIF-045 2b-ii APH-5; AIF-179 OI-049): as the logged-in owner, USER SAVE writes the nine SYS* identity tables to their one home and USER VERIFY round-trips them through a private temp dir, confirming counts, user id/key/profile, and every member x permission authorize() verdict. In any session SAVE/VERIFY refuse a path argument. OI-051: owner-session spec -- with no owner logged in it reports UNMEASURED and does not run (the session-free proof is the identity_catalog_gate_smoke ctest); with one, the transcript is graded (SAVE wrote, both path refusals, VERIFY PASS N/N). Inherits the operator session, never logs in. Explicit-run until proven, then promote.",
        false,
        false,
        RegressionValidator::IdentityPersistV1,
        false,
        false,
        true   // OI-051: requires_owner_session
    },
    {
        "PHASE0_DECODE_COST",
        "pinocchio\\ticketb_phase0_decode_cost.dts",
        "Scan-evaluator baseline benchmark (scan-evaluator optimization lane M0): self-times SUM GPA / COUNT FOR (1 term) / COUNT FOR (3 terms) over the 1,000,000-row pinocchio STUDENTS fixture via SET TIMER (now script-aware) cross-checked by fractional SECONDS(). Read-only, no mutation. Baseline floor (Alienware m16 R2 / Core Ultra 9 185H): SUM ~19.5s, DEC1 ~38.5s, DEC3 ~70.5s. NOT a pass/fail regression and long-running (~2+ min); requires the 1M-row pinocchio fixture. EXEMPT from REGRESSION CURATED SUITE by design -- explicit run only, as the M1-M4 speedup floor. (scan-evaluator lane, origin AIF-043 Ticket B Phase-0 KILL)",
        false
    },
    {
        "IDENTITY_ACCEPT",
        "dotscript\\identity_accept_regression.dts",
        "AI-agent local-security accept cycle (AIF-045 2c): admits a throwaway AI member, proves the resolver DENIES git.commit, owner USER GRANT flips it to ALLOW, USER UNGRANT flips it back to DENY, then USER DELETE removes it. Repeatable + self-cleaning (deletes any leftover up front and at the end). Mutates only data/metadata/identity (adds+removes a throwaway member); seeded rows intact. OI-051: owner-session spec -- UNMEASURED without an owner logged in; with one, graded on DENY, ALLOW, DENY in order and the removal. Explicit-run until proven, then promote.",
        false,
        false,
        RegressionValidator::IdentityAcceptV1,
        false,
        false,
        true   // OI-051: requires_owner_session
    },
    {
        "HELP_DIDYOUMEAN",
        "dotscript\\help_didyoumean_regression.dts",
        "HELP unknown-topic feedback + did-you-mean (AIF-047 M1-M3): HELP GAINT -> 'No help found for: GAINT' + 'Did you mean: GIANT, ...' (soundex phonetic), HELP SELCT -> SELECT, HELP GIANT <unknown> shares the not-found terminal, and SOUNDEX(\"GIANT\") still returns G530 after sharing its implementation with the suggester. Read-only, no mutation. Explicit-run until proven, then promote.",
        false
    },
    {
        "BBS_LANE",
        "bbs\\bbs_lane_regression.dts",
        "AI-BBS command-surface smoke (AIF-052/054/055): BBS BOARDS tops up + lists the seeded rooms (governance/afb.chat/notice/lounge/guestbook), BBS READ board.governance renders the SYSGRANT projection, and a POST/READ round-trip on board.afb.chat self-asserts. Read-mostly (first BBS BOARDS tops up the board store, idempotent after; no fixture touched). The guest-scoping SECURITY regression lives in the socket smoke D:\\code\\bbs_smoke.ps1 (server-side permission denial needs the listener). Out of the default suite (explicit run).",
        false
    },
    {
        "DDL_SCHEMA",
        "ddl\\ddl_schema_flavor_regression.dts",
        "DDL schema flavor smoke (AIF-063): creates classic MSDOS/DBASE and X64 throwaway tables from JSON schema fixtures, writes seed blanks through the DBF backend, reopens them from TMP, and self-asserts classic fields plus X64 long logical names. Emits sidecars and documents index declarations as metadata-only in this milestone. Mutates TMP only, so it stays out of the default suite (explicit run).",
        false
    },
    {
        "SQLMODE_SMOKE",
        "sqlmode_smoke_regression.dts",
        "SQLsel G2 (AIF-074): the sqlsel library target owns statement execution and session mode state; SQL mode routes SELECT to SQLSEL, blocks REL/SET RELATION and relation auto-refresh, intercepts native expression fallback, and marks the prompt. NATIVE/OTHER retain work-area SELECT, canonical SQLSEL is mode-invariant, and mode is process-local. Two SELECT/SQLSEL row sets are compared with SQLite; four behavioral mode/cursor markers and three exact refusals are required. Self-erasing SANDBOX fixtures. Explicit-run pending mutation proof, independent review, and soak. PROMOTED TO THE DEFAULT SUITE 2026-09-23, and the explicit-run sentence above is LEFT STANDING because it was the condition at the time; all three preconditions are now discharged. MUTATION PROOF 2026-09-23, one targeted single-defect script mutation per grading class, no rebuilds (the .dts is data): oracle divergence (the SELECT-alias arm queried ID=1 while SQLite O1 kept ID=2 -> FAIL naming the pair, rows 1|ALPHA vs 2|BETA); exact-block shortfall (SET RELATION line removed -> FAIL 'SQLMODE-REFUSALS expected 2 line(s), got 1'); forced-false cursor marker (C1 asserting the wrong row -> FAIL naming the missing fragment, the .F. visible in transcript). Baseline green FIRST, tracked-bytes restore via git checkout after each -- and the baseline is itself a finding: the spec, authored in the AIF-074 era, survived the 2026-09-04 scanner retirement and the 2026-09-10 predicate retirement without rot. SOAK: two PASS runs on ONE build, both banners 'dottalk++ beta 1.b, 648a7a3e  (Sep 23 2026 04:38:55)' transcribed directly from the operator's console, back-to-back with nothing changed between them; rows in coordination/SOAK_EVIDENCE.md. THE REASON IS A MEASURED COVERAGE HOLE: no default spec asserts ANY SQL-mode ROUTING behavior. The suite's only other SQL-mode exercise is the GRPMINT arm, which covers BEGIN/COMMIT transactions and nothing else; the SELECT alias, the REL/SET RELATION block, the expression-fallback interception and the mode-restoration cursors live ONLY in this spec -- a regression quietly returning SQL-mode SELECT to native work-area SELECT (the pre-AIF-074 behavior) would leave REGRESSION CURATED SUITE green. The cost supports it: self-bootstrapping self-erasing SANDBOX fixtures, no catalog rows. INDEPENDENT REVIEW is the flip commit itself: the operator reads this package before committing it, and the review that matters is the one attached to the act. The flip needs a REBUILD (the registry is compiled in); read REGRESSION LIST for the [curated suite] tag BEFORE believing any run; the ALL headline moves 33 -> 34. VERIFIED IN-SUITE 2026-09-23 -- the first post-flip REGRESSION CURATED SUITE: specs run 34, passed 34, FAILED 0, exactly as predicted. The position bought a measurement standalone never could: this entry declares mid-registry, so in-suite it ran after DEF_FAMILY and BEFORE the entire SQLSEL family, inheriting RELJOIN's still-open x64 schema -- its USE into area 1 landed on an OPEN CLASSES table and replaced it -- and graded 8/8 identically to standalone anyway, while every SQLSEL spec downstream of its SET MODE SQL/OTHER/NATIVE round-trip and its REL clear stayed green. That is an ORDER claim for THIS registry, not an isolation proof (the 8fba98c5c ruling); a re-ordering re-opens it and the next post-reorder ALL is its measurement.",
        true,   // PROMOTED 2026-09-23 -- soak rows in coordination/SOAK_EVIDENCE.md
        false,
        RegressionValidator::SqlmodeSmokeV1
    },
    {
        "SQLSEL_BUFFER_VIS",
        "sqlsel_buffer_visibility_regression.dts",
        "SQLSEL/TUPLE TABLE BUFFER visibility split (AIF-074): TUPLE previews the dirty current-row buffer while SQLSEL reads committed table truth. Five marked SQLSEL result sets are compared with an in-run SQLite oracle across dirty preview, rollback, and commit; the dirty TUPLE row and three cursor guards are exact transcript requirements. Self-bootstrapping throwaway SQLBUFVIS table in SANDBOX; self-erasing. Promoted 2026-09-03 because no other default spec asserts the committed-truth boundary while a native TableBuffer is dirty.",
        true,
        false,
        RegressionValidator::SqlselBufferVisibilityV1
    },
    {
        "SQLSEL_SELECT_V1",
        "sqlsel_select_v1_regression.dts",
        "SQLSEL statement surface, gate G3 (AIF-074 P3): SELECT <cols|*> FROM <table> with typed expression projection, WHERE, ORDER BY [ASC|DESC], LIMIT and COUNT(*), each row set compared against an in-process SQLite oracle over identical data in the same run. Asserts cursor neutrality by data, corrective errors for an unopened table / bad LIMIT / unknown ORDER BY field / ORDER BY on COUNT(*), and that ORDER BY sorts the full match set BEFORE LIMIT applies. LEGACY PREDICATE FORM RETIRED 2026-09-09 by owner ruling (a) on AIF-074 (1a96dac9b: cmd_sql_select.cpp 618 lines to 225, the private DelMode and the raw walk deleted, a corrective error naming COUNT left in their place). THIS ENTRY SAID THE FORM WAS PRESERVED FOR THREE DAYS AFTER THE DELETION AND NOTHING WENT RED, because this spec never exercised that form: a spec summary is PROSE, and prose is not graded by the spec it describes. It was found by a person reading the catalog, which is the same way the four stale site sentences were found. Self-bootstrapping throwaway SQLSTU table in SANDBOX; self-erasing. Promoted 2026-09-03 because the prior default suite invoked SQLSEL HELP but executed no SQLSEL statement, leaving the complete statement path unasserted.",
        true,
        false,
        RegressionValidator::SqlselSelectOracleV1
    },
    {
        "SQLSEL_INNER_JOIN",
        "sqlsel_inner_join_regression.dts",
        "SQLsel G4a/G4b (AIF-074 P4.1/P4.2): two-table INNER JOIN with aliases, qualified fields, numeric equi-key matching, row multiplication, joined TupleRow WHERE, ORDER BY/LIMIT, COUNT(*), two-cursor restoration, corrective errors, and reported CDX-seek or nested-loop access. Four marked SQLsel row sets are automatically compared with an in-run SQLite oracle over identical data; two run through the indexed inner side and two through scan fallback. A mismatch, a missing path, a hybrid path, or surviving CDX metadata records an error and prints FAIL. Self-bootstrapping throwaway SQLJSTU/SQLJENR tables and index sidecars in SANDBOX; cleanup asserted 1/1. Promoted 2026-09-03 because no other default spec executes SQL-syntax JOIN or asserts its access-path report.",
        true,
        false,
        RegressionValidator::SqlselJoinOracleV1
    },
    {
        "SQLSEL_JOIN_EDGES",
        "sqlsel_join_edges_regression.dts",
        "Adversarial SQLsel INNER JOIN proof (AIF-074 P4.2): numeric duplicates, deleted outer/inner rows, unmatched keys, CDX character-key case collisions that require typed row revalidation, active-tag mismatch scan fallback, cursor restoration, caller-owned FLOCK preservation, canonical two-table read fences with reversed statement order, and two corrective refusals. Four marked SQLsel row sets are compared with an in-run SQLite oracle. The validator pins the access-path composition at exactly two CDX seeks, two nested-loop scans, zero hybrid, pins the probe/candidate counts that make the duplicate and case-collision arms discriminating, and asserts CDX metadata cleanup 2/2. Self-bootstrapping four-table SANDBOX fixture. Promoted 2026-09-03 because the basic INNER JOIN oracle does not cover collision revalidation, wrong-tag fallback, reversed lock order, or caller-owned FLOCK preservation.",
        true,
        false,
        RegressionValidator::SqlselJoinEdgesV1
    },
    {
        "SQLSEL_LEFT_JOIN",
        "sqlsel_left_join_regression.dts",
        "SQLsel G4c (AIF-074 P4.3): LEFT JOIN preserves duplicate matches, emits one produced-absent row for each unmatched non-deleted outer row, distinguishes genuine DBF blanks from absence through the one TupleRow marker plus an exact left-extended count, and returns identical rows through CDX-seek and scan paths. Seven marked SQLsel row sets are compared with SQLite after explicit NULL-to-marker mapping. The validator also pins 3 seek/4 scan paths, seven read fences, cursor restoration, caller-owned FLOCK preservation, ON -> extension -> WHERE ordering, SQL UNKNOWN behavior, and CDX metadata cleanup 1/1. Self-bootstrapping SANDBOX fixtures. Promoted 2026-09-03 because this is the default suite's only assertion of produced absence, blank/absence distinction, LEFT extension counts, and outer-WHERE three-valued logic.",
        true,
        false,
        RegressionValidator::SqlselLeftJoinOracleV1
    },
    {
        "SQLSEL_JOIN_FAMILY",
        "sqlsel_join_family_regression.dts",
        "SQLsel G4d (AIF-074 P4.4): RIGHT, FULL, and CROSS JOIN over two open tables. Fourteen marked SQLsel row sets are compared as SQL multisets with SQLite after explicit NULL-to-<UNMATCHED> mapping. The validator pins duplicate multiplication, unmatched rows from either side, genuine blank and stored-marker values, deleted-row exclusion, RIGHT/FULL CDX-seek versus scan parity, SQL three-valued outer WHERE, CROSS Cartesian count, exact extension reports, fourteen canonical read fences, both cursors, caller-owned FLOCK preservation, three corrective malformed-ON refusals, and CDX metadata cleanup 1/1. Self-bootstrapping SANDBOX fixtures. Promoted 2026-09-03 because no other default spec executes or oracle-checks RIGHT, FULL, or CROSS JOIN.",
        true,
        false,
        RegressionValidator::SqlselJoinFamilyV1
    },
    {
        "SQLSEL_SET_OPS",
        "sqlsel_set_operations_regression.dts",
        "SQLsel P4.5 (AIF-074): SELECT DISTINCT plus typed UNION, UNION ALL, INTERSECT, and EXCEPT over TupleRow results. Seven marked SQLsel row multisets are compared with an in-run SQLite oracle. The validator pins duplicate preservation/removal, SQL INTERSECT precedence, date-family set compatibility, deleted-row exclusion, exact operation cardinality reports, three cursor restorations, and six corrective refusals including column-count, numeric/text and date/text type mismatches, unsupported INTERSECT ALL, dangling UNION, and set-level ORDER BY/LIMIT. Self-erasing SANDBOX fixtures. Explicit-run pending mutation proof, independent review, and soak.",
        false,
        false,
        RegressionValidator::SqlselSetOperationsV1
    },
    {
        "SQLSEL_AGGREGATES",
        "sqlsel_group_aggregate_regression.dts",
        "SQLsel P4.6 (AIF-074): typed GROUP BY and HAVING plus COUNT(*), COUNT(column), SUM, AVG, MIN, and MAX over single-table and joined TupleRow sources. Seven marked SQLsel row sets are compared with an in-run SQLite oracle whose blank numeric inputs are mapped to NULL. The validator pins R28 skip-and-report counts, SQL clause order, date MIN/MAX typing, join-source aggregation, two cursor restorations, one join fence/path, and five corrective aggregate/grouping refusals. Self-erasing SANDBOX fixtures. Explicit-run pending mutation proof, independent review, and soak.",
        false,
        false,
        RegressionValidator::SqlselAggregatesV1
    },
    {
        "SQLSEL_CASCADE",
        "sqlsel_cascade_oracle_regression.dts",
        "AIF-169 M1, Cascade ERP differential battery v1.4 (18 pairs; Q14 grades the F1 character + fix; Q15 v_Three_Way_Match and Q16 v_Trial_Balance run the full views after item 4; Q17 v_AR_Aging and Q18 v_AP_Aging run in full as of 2026-04-30 after Q-D1 date arithmetic) (owner 2026-11-28: \"add them as regression tests\"). Thirteen realistic ERP queries -- inventory availability and reorder, BOM explosion (Items self-join, 4-table chain), work-order status (LEFT JOIN on a NULL FK), open sales orders, late shipments (ISO-text dates with a NULL Ship_Date), trial balance (LEFT JOIN + GROUP BY + SUM over accounts with no lines), AR aging pinned to 2026-04-30, purchasing receipts, payroll NULL aggregates, correlated EXISTS, quality limits, customer pricing (NULL customer FK) -- run in SQLSEL over the shipped systems/cascade_erp x64 DBFs and in SQLite over the sealed carrier those DBFs were imported from, and compared as row multisets. THE DATASET IS THE SAME, NOT A SYNTHETIC TWIN: M0 (2026-11-28) measured all 3,012 base-table cells equal, the 71 SQLite NULL cells stored as typed blanks, zero stored as 0.0. The oracle side carries every normalization (IFNULL to blank or <UNMATCHED>, printf %.6f for computed values, CASE for a nullable aggregate); SQLSEL is never bent. Calibrated against run 1 (build 21dc600e, Nov 27 2026). Q14 (string concatenation in a projected expression, the F1 defect) is graded since the 2026-11-28 fix. READ-ONLY: opens bundle tables and the carrier, writes nothing. Explicit-run pending soak.",
        false,
        false,
        RegressionValidator::SqlselCascadeOracleV1
    },
    {
        "SQLSEL_NULL_CASE",
        "sqlsel_null_case_regression.dts",
        "AIF-169 M2 (owner 2026-11-28, item 4): SQL NULL, CASE, COALESCE and expression aggregates in SQLSEL. Owner ruling: blank is a value, not NULL -- IS NULL is true only for computed NULL (CASE with no ELSE match, COALESCE/NVL/IFNULL over all-NULL arguments, the NULL literal), LEFT JOIN produced-absent cells, and empty SUM/AVG/MIN/MAX; since AIF-169 P3a a stored NULL is NULL too, graded by SQLSEL_STORED_NULL. Twelve marked SQLsel row multisets are compared with an in-run SQLite oracle: searched and simple CASE, CASE with no ELSE, COALESCE over a LEFT JOIN, IS NULL / IS NOT NULL on produced-absent cells, blank IS NULL = false, SUM/AVG of expressions, CASE inside SUM, COALESCE(SUM(...),0) and ROUND over aggregates, empty aggregates as NULL. Two corrective refusals: CASE ... WHEN without THEN, two-argument SUM (the VFP-nullable IS NULL refusal retired with P3a). Computed NULL displays .NULL. (owner card 2026-11-29). Self-erasing SANDBOX x64 fixtures. Explicit-run pending soak.",
        false,
        false,
        RegressionValidator::SqlselNullCaseV1
    },
    {
        "SQLSEL_STORED_NULL",
        "sqlsel_stored_null_regression.dts",
        "AIF-169 P3a (owner 2026-11-29, \"go\" on P3; rulings R1-R5; cards: NULL displays .NULL., NULL sorts lowest): SQLSEL reads STORED NULL -- the x64 native null bitmap (P1) and VFP _NullFlags -- as SQL NULL, the same TupleCellKind::Null that CASE/COALESCE/empty aggregates produce. Twenty-four marked SQLsel row sets are compared with an in-run SQLite oracle over three SANDBOX tables (two x64, one VFP): display (.NULL. vs a blank that is NOT NULL), IS [NOT] NULL, three-valued WHERE including NOT, COALESCE and CASE, COUNT(*) vs COUNT(col), SUM/MIN/MAX skipping NULL, the NULL group of GROUP BY, an all-NULL SUM, DISTINCT, ORDER BY ASC/DESC/NULLS FIRST/NULLS LAST on the scan, expression-projection and aggregate sorts, an equi-join that never matches NULL to NULL, LEFT JOIN with a stored NULL key beside the absence it causes, outer-join absence sorting as NULL, and a three-table join mixing x64 NULL, VFP NULL and an absence. Two corrective refusals: a bad NULLS keyword and a second direction keyword. Generated by tools/cascade_erp/aif169/gen_stored_null.py. Not claimed: SQLSEL INSERT/UPDATE writing NULL (P3b), conversions (P2), index keys over NULL (P4). Explicit-run pending soak.",
        false,
        false,
        RegressionValidator::SqlselStoredNullV1
    },
    {
        "SQLSEL_ORDERBY",
        "sqlsel_orderby_regression.dts",
        "Multi-key ORDER BY, typed comparison, Top-N and the single-table index ride (2026-12-10 round; owner card \"Go, typed comparison\"). Fifteen SQLsel row sets are compared IN ORDER with an in-run SQLite oracle over one SANDBOX x64 table and a lookup table: the aggregate path with two keys (alias then name), 1-based ordinals, and a key written as a select item's own text with different spacing; a C field holding digits sorting as TEXT ('10' < '10a' < '9') and case-sensitive ('A' < 'Z' < 'a'); N with negatives; D by its stamp; NULL lowest (first under ASC, last under DESC); Top-N under LIMIT equal to the full stable sort, ties in record order; expression projection with three keys in mixed directions; a two-table join sorted by keys from both sides. With SET ORDER TO TAG AMT active, ORDER BY AMT [DESC] LIMIT n rides the CDX/LMDB tag: backward under DESC with the tie at the cut kept in record order, forward with a WHERE, and unaffected by the area's DESCEND state; a C tag is never ridden (its keys are upper-cased) and neither is a NULLS override. The validator pins three ride lines, two materialized-sort lines for the declined rides, and two refusals (an out-of-range ordinal, a bad direction on the aggregate path). Needs an LMDB build. Self-erasing SANDBOX fixtures; mints no catalog rows. Explicit-run pending soak.",
        false,
        false,
        RegressionValidator::SqlselOrderByV1
    },
    {
        "SQLSEL_WHERE_SEEK",
        "sqlsel_where_seek_regression.dts",
        "Index-driven WHERE for single-table SELECT, UPDATE and DELETE (2026-12-11 round; owner card \"Go, as planned\"). A top-level AND term `field = number` on an N/F/I/B/Y field with an attached, self-maintaining CDX/LMDB tag named after the field reads only the tag's candidates, in record order; the full WHERE still decides every row. Fourteen SQLsel row sets are compared in order with an in-run SQLite oracle over one SANDBOX x64 table with tags ID, GRP, AMT and NAME: a plain equality, an extra AND term narrowing the candidates, the number on the left, a decimal literal (12.5) finding a value stored at scale (12.50), a qualified name, no candidates (COUNT(*) 0), an aggregate over the seek; a C field (seeked since the 2026-12-12 text round); not seeked: an OR, a SET INDEXTXN OFF session; UPDATE and DELETE through the seek, after which the AMT tag finds the new value (the COMMIT maintained it under SET INDEXTXN ON); and inside a SQL transaction a staged update moving a row INTO the key, a staged insert and a staged delete, all seen, then gone after ROLLBACK, then kept after COMMIT with the tag agreeing. The validator pins the access-path lines (seventeen seeks, each key and candidate count). Needs an LMDB build. Self-erasing SANDBOX fixture; mints no catalog rows. Explicit-run pending soak.",
        false,
        false,
        RegressionValidator::SqlselWhereSeekV1
    },
    {
        "SQLSEL_RANGE_SEEK",
        "sqlsel_range_seek_regression.dts",
        "Multi-field and range WHERE seeks (2026-12-11 round; owner card \"Combine single-field tags\"). Every top-level AND term on an N/F/I/B/Y field with its own self-maintaining CDX/LMDB tag contributes a candidate list: `field = number` by seek, `field > / >= / < / <= number` (one or two bounds on one field, number on either side) by an inclusive tag scan; the lists are intersected and read in record order, and the full WHERE still decides every row. A range whose candidates exceed max(1000, records/4) is left to the table scan, as is a range containing 0 (blank keys). Fifteen SQLsel row sets are compared in order with an in-run SQLite oracle over one SANDBOX x64 table with tags ID, GRP, QTY and AMT and one blank QTY: two equalities intersected, equality plus range, a two-bound range, an empty range, the number on the left, two lower bounds on one field, a closed point range, an aggregate over equality plus a decimal range, a negative-only range; not seeked: a range containing 0, an OR; UPDATE and DELETE through a range and an intersection, after which the AMT tag finds the new values; inside a SQL transaction a staged update and insert moving rows INTO the range are seen, then gone after ROLLBACK. The validator pins every access-path line (sixteen seeks). Needs an LMDB build. Self-erasing SANDBOX fixture; mints no catalog rows. Explicit-run pending soak.",
        false,
        false,
        RegressionValidator::SqlselRangeSeekV1
    },
    {
        "SQLSEL_TEXT_SEEK",
        "sqlsel_text_seek_regression.dts",
        "Text, date and IN-list WHERE seeks (2026-12-12 round; owner card \"Go, as planned\"). A top-level AND term `c_field = 'text'` or `c_field IN ('a', ...)` seeks the upper-cased trimmed literal in the field's self-maintaining CDX/LMDB tag, unless the literal parses as a number (SQLSEL compares two number-looking texts numerically) or the tag holds a value key starting with whitespace or a control character (a stored '  ABC' equals 'ABC' but sits under another key; two range reads check this first). `d_field op DATE '...'` (= < <= > >=) and `d_field IN (DATE ...)` seek or scan the YYYYMMDD keys; a range with no lower bound starts at the first key so blank dates stay candidates. `n_field IN (n, ...)` seeks each number by the numeric rules. NOT IN, an ISO text literal on a D field, and an IN holding 0 are not seeked. Seventeen SQLsel row sets are compared in order with an in-run SQLite oracle over two SANDBOX x64 tables: case-folded and trimmed C equality, text IN, numeric IN, D equality, both bounds, D IN, text AND date intersected, SET CASE ON narrowed by the recheck, UPDATE through a C seek, a staged update and insert seen inside a transaction then gone after ROLLBACK; not seeked: a number-looking text, an IN holding 0, an ISO text literal, a tag with a leading-space value. The validator pins every access-path line (fifteen seeks). Needs an LMDB build. Self-erasing SANDBOX fixture; mints no catalog rows. Explicit-run pending soak.",
        false,
        false,
        RegressionValidator::SqlselTextSeekV1
    },
    {
        "SQLSEL_SEMI_ANTI",
        "sqlsel_semi_anti_regression.dts",
        "Correlated EXISTS / NOT EXISTS / IN planning (2026-12-13 semi/anti-join round; owner card \"Go, as planned\"). A correlated subquery is read ONCE per statement, only the inner columns it names when every name is alias-qualified, and its rows are bucketed on EVERY top-level AND term `inner = outer` (up to four), each part keyed by its trimmed upper-cased text and, when it parses, its number; an outer row is offered only its bucket and the full WHERE still decides each candidate, so a bucket may be a superset but never misses a match. EXISTS and NOT EXISTS stop at the first match; a correlated IN still reads every match. A NULL in either side's key never matches. Eleven SQLsel row sets are compared in order with an in-run SQLite oracle over two SANDBOX x64 tables with NULL-able key fields: a two-column key either way round, the FK-check shape with IS NOT NULL guards, an extra inner-only term, two numeric keys, an OR (not hashed), a correlated IN, a one-column key over duplicate parents, SET CASE ON, SELECT * inside EXISTS, an equality beside a cross-table inequality; text keys fold case and trim and number-looking text compares as a number. The validator pins every plan line. Self-erasing SANDBOX fixture; mints no catalog rows. Explicit-run pending soak.",
        false,
        false,
        RegressionValidator::SqlselSemiAntiV1
    },
    {
        "SQLSEL_JOIN_KEYREAD",
        "sqlsel_join_keyread_regression.dts",
        "Multi-join sources read by key (2026-12-13 TPC-E round 4; owner card \"Go, as planned\"). In a join of three or more sources, a stored table of 2,000 or more rows is read through its own single-field self-maintaining CDX/LMDB tag instead of in full when a top-level WHERE AND equality (or the ON of an INNER stage) ties that field to a source read before it and the fewest distinct non-NULL keys over such ties is at most 1,000 (and at most a quarter of the rows): each key is sought, the record numbers are read in ascending order, and the full ON and WHERE still decide every joined row. A source's own pushed-down WHERE terms use the WHERE seek first. Read in full instead: the optional side of a LEFT/RIGHT/FULL join, more than 1,000 keys, a number-looking character key (SQLSEL compares '12' and '0012' as numbers), a character tag holding a leading-space key, a table with a change staged in the open transaction, SET INDEXTXN OFF. Eleven SQLsel row sets are compared in order with an in-run SQLite oracle over three SANDBOX x64 tables (2,400 trades, 2,400 history rows with a NULL key, 5 symbols): a derived driver of 5 ids, a chain of two key reads, duplicate keys, a NULL key skipped, a character key case-folded, the LEFT JOIN optional side, more than 1,000 keys, a number-looking key, SET CASE ON narrowed by the WHERE, a staged change then ROLLBACK. The validator pins every read-by-key and read-by-WHERE-seek line. Needs an LMDB build. Self-erasing SANDBOX fixture; mints no catalog rows. Explicit-run pending soak.",
        false,
        false,
        RegressionValidator::SqlselJoinKeyreadV1
    },
    {
        "SQLSEL_PREDICATES",
        "sqlsel_predicates_regression.dts",
        "TPC-H gaps round A (2026-12-11; owner card \"Go A, OI-080 compares as date\"): the SQL predicate words and aggregate forms SQLSEL lacked. Twenty SQLsel row sets are compared in order with an in-run SQLite oracle over one SANDBOX x64 table: LIKE and NOT LIKE with % and _ (letter case as '='), IN and NOT IN lists including a NULL item (NOT IN (1, NULL) is UNKNOWN for every row), BETWEEN and NOT BETWEEN, a decimal sum in a BETWEEN bound (0.06 + 0.01 keeps a stored 0.07, the TPC-H Q06 lesson), DATE 'YYYY-MM-DD' literals, DATE + INTERVAL n MONTH / DAY, ISO date text against a D field compared as a date (OI-080), EXTRACT(YEAR FROM d) grouped by its alias, COUNT(DISTINCT x) with 12.5 and 12.50 one value, GROUP BY an expression, HAVING against an uncorrelated scalar subquery (Q11), and alias.field in an aggregate whose WHERE has EXISTS (Q04). The parser additions are shared with native FOR clauses. Self-erasing SANDBOX fixture; mints no catalog rows. Explicit-run pending soak.",
        false,
        false,
        RegressionValidator::SqlselPredicatesV1
    },
    {
        "SQLSEL_STANDARD_SQL",
        "sqlsel_standard_sql_regression.dts",
        "Comparison readiness round 1 (2026-12-15; owner card \"Rounds 1-4, then freeze\"): the SQL the TPC-derived bundles had to work around. Eighteen SQLsel row sets are compared in order with an in-run SQLite oracle that keeps T as ISO text. OI-085: a T field against ISO date-time text, ISO date text, DATE '...', TIMESTAMP '...' (with a zone offset), CAST(... AS TIMESTAMP), the house YYYYMMDDhhmmss form, a D field, IN and BETWEEN compares as a point in time (a date is midnight, no zone is UTC, an offset converts, a fraction is kept); before, ISO text and DATE literals matched every row, silently. Text that is not a date-time refuses (two refusal lines). OI-086: EXISTS / NOT EXISTS (SELECT 1 ...) and (SELECT NULL ...) are accepted, since EXISTS ignores its select list. OI-069: LIKE ... ESCAPE 'c' makes % and _ literal. OI-087: the table is built by DDL CREATE DBF ... SEED CSV, which loads through IMPORTSQL FILE; REJECTS refuses before anything is written. Fixtures DATA/sqlsel_datetime_rows.csv and DATA/schemas/sqlsel_datetime_ddl.schema.json; self-erasing SANDBOX tables; mints no catalog rows. Explicit-run pending soak.",
        false,
        false,
        RegressionValidator::SqlselStandardSqlV1
    },
    {
        "SQLSEL_JOIN_STREAM",
        "sqlsel_join_stream_regression.dts",
        "Comparison readiness round 3 (2026-12-15 PT; owner card \"Rounds 1-4, then freeze\"): memory and speed on the SF1 comparison path. TPC-H Q12 at SF1 peaked at 21 GB on Grimwood because the two-table join built a joined row for every pair the index offered (about 6 million) and filtered afterwards; measured at SF 0.1 in the cloud: 2,061 MB, 5.6 s. Now an INNER or CROSS joined row the WHERE rejects is dropped as it is built, the inner side's pushed WHERE terms also drop index-probe candidates, and an inner side of at least 2,000 rows with pushed filters is read once (filtered, bucketed) when the outer side has no filter of its own and holds at least an eighth of its rows (Q12 at SF 0.1: 48 MB, 1.8 s; smaller tables keep the probe plan the join specs pin). Plain COUNT under SET DELETED ON in natural order reads delete flags through the shared block reader (SF 0.1 lineitem 1.66 s -> 0.03 s). SqlselJoinStreamV1: five SQLsel row sets over JSO (400 rows) and JSL (2,400 rows, CDX tag K) equal the in-run SQLite oracle in order (INNER with a GROUP BY, INNER via CDX seek with both filters, LEFT with WHERE after the extension, CROSS, no WHERE); JS-S01 reads JSL once and JS-S02 probes the K tag; COUNT prints 997 of 1,000 with three deleted and leaves the record pointer, 1000 with SET DELETED OFF, and 2400 through an active order. Self-erasing SANDBOX fixtures; mints no catalog rows. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::SqlselJoinStreamV1,
        true    // COUNT prints through the routed channel (print_line)
    },
    {
        "SQLSEL_JOIN_SUBQUERY",
        "sqlsel_join_subquery_regression.dts",
        "TPC-H gaps round B (2026-12-11; owner card \"Fix the slowdown first\", then B): subquery predicates over a JOINED outer query. The WHERE is split at top-level AND; plain conditions run in the join as before, and the subquery conditions are decided per joined row by the single-table evaluator. An uncorrelated col [NOT] IN (SELECT ...) whose answer is numeric, NULL-free and at most 256 values runs once and becomes a literal list filtered before the join. A correlated scalar aggregate (AVG, MIN, SUM, COUNT, also inside an expression such as 10 * SUM(...)) correlated only by <inner column> = <outer column> runs once, grouped by the inner columns, and each outer row looks its value up (a missing group is NULL, or 0 for COUNT). Fourteen SQLsel row sets over three SANDBOX x64 tables are compared in order with an in-run SQLite oracle: IN and NOT IN (numeric, character, and an answer holding NULL, where NOT IN is UNKNOWN), correlated EXISTS and NOT EXISTS (Q21 shape), correlated AVG (Q17), MIN over a joined subquery (Q02), COUNT with an empty group, SUM with a factor (Q20 inner), an aggregate over a three-table join with IN ... GROUP BY ... HAVING (Q18), a nested IN with a correlated SUM inside (Q20), a top-level OR, and DISTINCT. The validator pins seven IN lists run once (four before the re-profile round of 2026-12-11, which runs character answers, answers holding NULL and nested single-table IN subqueries once too; see SQLSEL_SUBQUERY_FILTER) and five grouped plans. Self-erasing SANDBOX fixtures; mints no catalog rows. Explicit-run pending soak.",
        false,
        false,
        RegressionValidator::SqlselJoinSubqueryV1
    },
    {
        "SQLSEL_DERIVED",
        "sqlsel_derived_regression.dts",
        "TPC-H gaps round C (2026-12-11; owner card \"Go C as planned\"): derived tables and non-recursive WITH names. A FROM (SELECT ...) [AS] alias [(columns)] and each WITH name [(columns)] AS (SELECT ...) run ONCE per statement and are kept in memory with their typed columns (no temporary file); the statement then reads them by name, alone (WHERE, COUNT(*), DISTINCT, ORDER BY, LIMIT, GROUP BY over them) or as join inputs (hash buckets and pushdown apply; index seeks do not). A WITH name is visible to the whole statement, subqueries included, and a later WITH name may read an earlier one. A computed numeric column keeps the decimals its values show, so SUM over it is exact (TPC-H Q07/Q09). Also pinned: alias.field inside an expression over one table (TPC-H Q22) and a two-table LEFT JOIN whose ON is an equality AND another condition, now bucketed on the equality (TPC-H Q13: 40 s to 0.1 s at SF 0.01). Fourteen SQLsel row sets over three SANDBOX x64 tables are compared in order with an in-run SQLite oracle (the SQLite side only formats: arm 2 names columns with AS, money prints with printf %.2f and a computed sum with %.6f, and arm 7 maps NULL to <UNMATCHED>). Three refusals: WITH RECURSIVE, LATERAL, and a derived table without an alias. Self-erasing SANDBOX fixtures; mints no catalog rows. Explicit-run pending soak.",
        false,
        false,
        RegressionValidator::SqlselDerivedV1
    },
    {
        "SQLSEL_COMMA_JOIN",
        "sqlsel_comma_join_regression.dts",
        "TPC-DS gaps round 1 (2026-12-11; owner card \"Structural check, 2-round tag\"): comma joins and the early structural check. FROM a, b, c WHERE ... is rewritten to INNER JOINs: a WHERE term of the form column = column between two FROM items becomes their join condition (qualified, so the join buckets on it); every other term, single-table filters included, stays where it was, and the full WHERE still decides every row. Items are taken plain tables first in FROM order, each next item being the first one an equality reaches; an item with no equality at all joins ON 1 = 1, a true cross product as SQL defines it, and prints one line with the row combinations. A comma item may be a WITH name, a derived table or a JOIN chain of its own. Before any WITH body or derived table runs, a WHERE the expression compiler cannot parse and GROUP BY ROLLUP / CUBE / GROUPING SETS are refused with nothing evaluated (TPC-DS refusals fell from a mean of seconds to milliseconds). LEFT / RIGHT / FULL OUTER JOIN is read as LEFT / RIGHT / FULL JOIN (OUTER is a noise word). Twelve SQLsel row sets over four SANDBOX x64 tables are compared in order with an in-run SQLite oracle: aliases, unqualified unique names, three and four items listed out of join order, an intentional cross product (no WHERE), a cross product narrowed by a non-equality, a reversed parenthesized equality with an OR, a LEFT JOIN chain as an item (also spelled LEFT OUTER JOIN with a parenthesized ON, no aliases), a WITH name and a derived table as items, and COUNT(*). Three refusals: a WHERE that does not compile (its WITH body never runs), GROUP BY CUBE (GROUP BY ROLLUP until TPC-DS round 2, which runs it), and RIGHT JOIN inside a comma item. Self-erasing SANDBOX fixtures; mints no catalog rows. Explicit-run pending soak.",
        false,
        false,
        RegressionValidator::SqlselCommaJoinV1
    },
    {
        "SQLSEL_SUBQUERY_FILTER",
        "sqlsel_subquery_filter_regression.dts",
        "Re-profile round (2026-12-11; owner card \"Go, as planned\"): an UNCORRELATED subquery in a top-level AND term of the WHERE runs once before the statement and its answer is written into the WHERE as literals: col [NOT] IN (SELECT ...) becomes an IN list (number, text or date answer, at most 1,024 values, same kind as the column), col <op> (SELECT ...) and a numeric answer inside arithmetic become the value. The plain compiled predicate, WHERE pushdown below the joins, folding and index seeks then all see it (TPC-DS Q58: a date subquery tested on 27,608 joined rows now filters date_dim to 7 rows first). SQL's NULL rules are kept: NOT IN over an answer holding NULL keeps no row, IN skips the NULL, a NULL left value is UNKNOWN, an empty IN keeps no row and an empty NOT IN every row, a NULL scalar answer keeps no row. Correlated subqueries, WHERE clauses with a top-level OR, scalar answers of more than one row and mixed kinds keep the per-row path and its refusals. Also pinned: an IN list whose items are all numbers or dates is looked up in a set, not walked, and a two-table join whose WHERE filters the smaller inner side reads it once instead of seeking per outer row (TPC-H Q17). Sixteen SQLsel row sets over five SANDBOX x64 tables are compared in order with an in-run SQLite oracle; two refusals. Self-erasing SANDBOX fixtures; mints no catalog rows. Explicit-run pending soak.",
        false,
        false,
        RegressionValidator::SqlselSubqueryFilterV1
    },
    {
        "SQLSEL_SUBQUERY_BOOL",
        "sqlsel_subquery_bool_regression.dts",
        "OI-078 (2026-12-11, owner go): a subquery predicate combined with other conditions by AND, OR, NOT and parentheses in a single-table WHERE. The WHERE is split at top-level OR, then AND (outside quotes and parentheses; the AND of BETWEEN is not a split point), each leaf being one subquery predicate or a plain condition, combined with SQL three-valued logic, plain leaves first. Ten SQLsel row sets over correlated EXISTS / NOT EXISTS / IN subqueries are compared in order with an in-run SQLite oracle: EXISTS AND NOT EXISTS (the pseudo-SAP Q06 shape, also as COUNT(*)), plain AND subquery in both orders, IN OR plain, NOT ( ... ) over a group, a three-way AND led by NOT EXISTS, 'A AND B' inside quotes, a parenthesized OR inside AND, two NOT EXISTS joined by OR, and (hash semi-join, 2026-12-11) a correlated EXISTS keyed on a C field where '=' folds case. Self-erasing SANDBOX fixtures; mints no catalog rows. Explicit-run pending soak.",
        false,
        false,
        RegressionValidator::SqlselSubqueryBoolV1
    },
    {
        "SQLSEL_DS_ROUND2",
        "sqlsel_ds_round2_regression.dts",
        "TPC-DS gaps round 2 (2026-12-11; owner card \"Go, as planned\"): CAST(x AS DATE / DECIMAL(p,s) / INT and the other integer names / DOUBLE / VARCHAR ...) in any expression (DATE over an ISO literal is a date; DECIMAL rounds to its scale and INT to a whole number, half away from zero; the text types pass the value through; any other type is refused), SUBSTRING as SUBSTR, quoted select aliases (AS \"two words\"), * and alias.* beside other select items, GROUP BY ROLLUP (a, b) with fixed columns before it (each level runs as its own GROUP BY, rolled-up columns are NULL, GROUPING(col) is 1 where col is rolled up, also in ORDER BY), ORDER BY a column under its select alias or a column the select list does not carry, NULL AS col in a grouped list, uncorrelated scalar subqueries in the select list run once, a correlated EXISTS over a comma join, STDDEV_SAMP / STDDEV / VAR_SAMP / VARIANCE, and a LEFT JOIN on two unqualified ON conditions in parentheses (now hashed). Sixteen SQLsel row sets over three SANDBOX x64 tables are compared in order with an in-run SQLite oracle (SQLite has no ROLLUP or STDDEV, so the oracle text writes them out; computed numeric columns print six decimals, so the oracle uses printf). The validator pins three ROLLUP runs and one select-list scalar run. Three refusals: GROUP BY CUBE, GROUP BY GROUPING SETS, CAST to an unknown type. Self-erasing SANDBOX fixtures; mints no catalog rows. Explicit-run pending soak.",
        false,
        false,
        RegressionValidator::SqlselDsRound2V1
    },
    {
        "SQLSEL_WINDOW",
        "sqlsel_window_regression.dts",
        "TPC-DS gaps round 3 (2026-12-12; owner card \"Go, as planned\"): window functions. RANK, DENSE_RANK, ROW_NUMBER, and SUM / AVG / MIN / MAX / COUNT with OVER ([PARTITION BY ...] [ORDER BY ...]) and the default frame (with ORDER BY, the partition start through the current row and its peers) or ROWS BETWEEN UNBOUNDED PRECEDING AND CURRENT ROW. A window runs after WHERE, GROUP BY / ROLLUP and HAVING: its argument, partition and order expressions are hidden columns of an inner statement (so SUM(SUM(x)) OVER reads the grouped sum and GROUPING() works under ROLLUP), the inner result is kept in memory, one pass per window writes its column, and the outer statement applies ORDER BY and LIMIT. Also pinned: a single RIGHT / FULL JOIN with a WITH name or derived table (unmatched rows of both sides kept), parenthesized set-operation operands as a derived table, a numeric factor outside a correlated scalar subquery, ORDER BY a position over a join, and 'alias. column' with a space. Sixteen SQLsel row sets over two SANDBOX x64 tables are compared in order with an in-run SQLite oracle. The validator pins twelve window runs and one ROLLUP run. Three refusals: LAG, a sliding ROWS frame, a window in WHERE. Self-erasing SANDBOX fixtures; mints no catalog rows. Explicit-run pending soak.",
        false,
        false,
        RegressionValidator::SqlselWindowV1
    },
    {
        "SQLSEL_SET_HASH",
        "sqlsel_set_hash_regression.dts",
        "TPC-DS-derived speed round (2026-12-12; owner card \"Go, as planned\"): UNION, INTERSECT, EXCEPT and SELECT DISTINCT keep one hashed key per row instead of comparing every row with every row, and GROUP BY ROLLUP runs its FROM / WHERE / joins once into an in-memory relation that every grouping level reads. The key must agree with the old row equality: numbers written with different decimals (1.50 and 1.5) are one value, text of different field widths is one value, NULLs from an outer join are one value. Also pinned: a UNION inside WITH then INTERSECT over it, ROLLUP over a join, over a self-join whose two sides share column names, with HAVING and GROUPING() in ORDER BY, with an uncorrelated subquery item, and the per-level fallback when an unlabeled aggregate names a qualified column. Fourteen SQLsel row sets over two SANDBOX x64 tables are compared in order with an in-run SQLite oracle (SQLite has no ROLLUP, so the oracle writes its levels as UNION ALL). The validator pins four run-once ROLLUP sources and one per-level fallback. Self-erasing SANDBOX fixtures; mints no catalog rows. Explicit-run pending soak.",
        false,
        false,
        RegressionValidator::SqlselSetHashV1
    },
    {
        "SQLSEL_QUALIFIER",
        "sqlsel_qualifier_regression.dts",
        "A column qualifier must name the FROM table (2026-12-12; owner \"yes\" on the fix for ODBC probe select.alias-qualified-wrong-table). Over one table a qualifier is that table's alias (given with or without AS) or its own name, and nothing else. TPC-H gaps round A (Q04) let alias.field resolve in a single-table source whose columns carry no qualifier but never looked at the qualifier, so SELECT zzz.CUST_ID Col1005 FROM customers Tbl1002 ran and returned the column, and zzz.CUST_ID + 1 printed 1 on every row. Six SQLsel row sets over one SANDBOX x64 table are compared in order with an in-run SQLite oracle: the alias without AS (SQL Server's linked-server shape), the table name beside an alias, the alias in an expression and a function, in GROUP BY / ORDER BY / an aggregate argument, the TPC-H Q04 shape (aggregate with a correlated EXISTS), and the table name in an aggregate with no alias. Ten refusals, one per path a wrong qualifier can take, each graded inside its own marker block (refused, and no row printed): plain select, alias without AS, with AS, inside an expression, inside a function, as an aggregate argument, a GROUP BY item, an ORDER BY key over an aggregate, the Q04 shape, and a join. Self-erasing SANDBOX fixture; mints no catalog rows. Explicit-run pending soak.",
        false,
        false,
        RegressionValidator::SqlselQualifierV1
    },
    {
        "EXPR_UNKNOWN_NAME",
        "expr_unknown_name_regression.dts",
        "A name that is not a field refuses before any row is read (2026-12-12; owner card \"A + B + C\": the shared evaluator, SQLSEL and native FOR/SUM). The shared evaluator got \"no number\" both for a blank field and for a name the row does not have, and arithmetic read both as 0: SQLSEL SELECT NOSUCH + 1 printed 1 on every row, WHERE NOSUCH + 1 > 0 kept every row, COUNT FOR NOSUCH + 1 > 0 counted every row, SUM NOSUCH + 1 summed 1 per row, and DELETE FOR NOSUCH + 1 > 0 deleted every row. A plain comparison failed per row, but native FOR read that as no match, so COUNT FOR NOSUCH > 0 printed 0 with no message. VFP refuses these when it resolves the name (error 12; SQL error 1806), on an empty table too. Two SQLsel row sets are compared in order with an in-run SQLite oracle (a blank N field still reads as 0 in arithmetic; CASE, a function and IN over real fields). Fifteen refusals, each graded inside its own marker block (the refusal printed, no row printed): SQLSEL projection, WHERE, an aggregate argument, unary minus, CASE, an empty table (projection and WHERE), a join (refused per row), and native COUNT FOR (arithmetic and plain comparison), LOCATE, LIST, SUM, SUM ... FOR and DELETE FOR. Five counterweights pin exact native answers over real names: COUNT FOR on a blank N plus 1, RECNO() + 1, SUM of an expression, LOCATE, and no row deleted by the refused DELETE. Self-erasing SANDBOX fixtures; mints no catalog rows. Explicit-run pending soak.",
        false,
        false,
        RegressionValidator::ExprUnknownNameV1,
        true    // "Command error:", COUNT and LOCATE print on the routed channel
    },
    {
        "SQLSEL_DML_NULL",
        "sqlsel_dml_null_regression.dts",
        "AIF-169 P3b (owner 2026-11-29, \"approved\"): SQLSEL INSERT and UPDATE write SQL NULL through the house table buffer and the TBJ write-ahead journal. INSERT ... NULL and a COMPUTED NULL store NULL in a field declared NULL; R2: a nullable column an INSERT does not name is NULL, a NOT NULL one stays blank; a blank stays a blank (R3). UPDATE of a NULL cell to a value reads back as the value -- before P3b, COMMIT applied a buffered value with DbArea::set(), which never cleared the null bit, so it read back NULL. Inside one transaction a NULL then a value ends as the value, an UPDATE of a row INSERTed in the same transaction lands on it, ROLLBACK discards staged NULLs and COMMIT closes the WAL. Six marked SQLsel row sets are compared with an in-run SQLite oracle, four of them read again after CLOSE ALL and a fresh USE, over one x64 and one VFP SANDBOX table; three native LOCATE FOR ISNULL() markers check the bits on disk. Two corrective refusals: NULL into a field not declared NULL, by INSERT and by UPDATE. Crash recovery of a NULL (TBJ3) is graded by the ctest dottalkpp_journal_version_gate_test, arms N0-N6. Explicit-run pending soak.",
        false,
        false,
        RegressionValidator::SqlselDmlNullV1
    },
    {
        "SQLSEL_DATE_ARITH",
        "sqlsel_date_arith_regression.dts",
        "AIF-169 Q-D1 (owner 2026-11-28, \"clean up date arithmetic\"): typed date arithmetic in the shared expression evaluator, exercised through SQLSEL. date - date is whole days; date + N, N + date and date - N are dates; a date operand is a D field or a CTOD/DATE/TODAY/DATEADD/GOMONTH result, and ISO text needs CTOD(). Eight marked SQLsel row multisets are compared with an in-run SQLite oracle: D - D, D + N column, a date comparison in WHERE (leap day), CTOD(text) - D, month/year/leap boundaries, DATEDIFF, SUM/MAX over a day count, and an as-of age. Five corrective refusals, per the owner card \"refuse with a clear error\": a blank date, a fractional day count, a date minus character text, date + date, and DATEDIFF over a blank date. Before Q-D1, D - D subtracted the stored YYYYMMDD numbers. Self-erasing SANDBOX fixtures. Explicit-run pending soak.",
        false,
        false,
        RegressionValidator::SqlselDateArithV1
    },
    {
        "SQLSEL_SUBQUERIES",
        "sqlsel_subquery_regression.dts",
        "SQLsel P4.7 (AIF-074): typed uncorrelated and correlated scalar, IN, NOT IN, EXISTS, and NOT EXISTS subqueries over single-table outer scopes, including double-NOT-EXISTS relational division. Seven marked SQLsel row sets are compared with an in-run SQLite oracle. The validator pins one-evaluation caching for uncorrelated subqueries, per-outer-row correlated evaluation counts, three cursor restorations, typed IN mismatch and scalar cardinality refusals, and the correlated-aggregate boundary (only <inner column> = <outer column> may correlate an aggregate; until 2026-12-11 this arm was the joined-outer refusal, which TPC-H gaps round B lifted and SQLSEL_JOIN_SUBQUERY now covers). Self-erasing SANDBOX fixtures. Explicit-run pending mutation proof, independent review, and soak.",
        false,
        false,
        RegressionValidator::SqlselSubqueriesV1
    },
    {
        "SQLSEL_ADVANCED_JOIN",
        "sqlsel_advanced_join_regression.dts",
        "SQLsel generalized JOIN proof (AIF-074): self-join aliases over one physical table, composite boolean ON, three-table INNER/LEFT chains, shared-AST expression projection, independent multi-column ORDER BY directions, chain COUNT(*), empty-right typed schema preservation, and canonical read fencing across distinct physical tables. Eight marked SQLsel row sets are compared with an in-run SQLite oracle; three nonempty source cursors and exact access-path/report composition are pinned. The empty source has no readable row on which this language can assert cursor position. Self-erasing SANDBOX fixtures. Explicit-run pending mutation proof, independent review, and soak.",
        false,
        false,
        RegressionValidator::SqlselAdvancedJoinV1
    },
    {
        "SQLSEL_DML",
        "sqlsel_dml_transaction_regression.dts",
        "SQLsel P5 (AIF-074): typed INSERT, UPDATE, and DELETE over the house table buffer, TBJ2 WAL, owner-aware table fence, and workspace-wide cursor guard. Six committed row sets are compared with SQLite. The validator pins autocommit, explicit rollback/commit, read-your-writes across buffered INSERT/arithmetic UPDATE, committed-view SELECT during a transaction, WAL cleanup, caller-owned FLOCK preservation, and fail-closed type/NULL/width/unknown-column/unsafe-delete controls. TRANSACTIONS SPAN SEVERAL TABLES ATOMICALLY (AIF-160, 2026-09-11): D5 rolls back a two-table transaction and D5b commits one, and the arm pins the group-commit line because the per-statement line cannot tell one enlisted table from two. THIS ENTRY SAID transactions 'intentionally refuse a second target table because x64base has no cross-table atomic commit protocol' -- the refusal was a BOUNDARY and never a ruling, corrected by the owner 2026-09-10, and this was one of four published surfaces that had turned it into an assertion. Self-erasing SANDBOX fixtures. Explicit-run pending mutation proof, second-compiler proof, independent review, and soak.",
        false,
        false,
        RegressionValidator::SqlselDmlTransactionV1
    },
    {
        "SQLSEL_WORKSPACE",
        "sqlsel_workspace_scope_regression.dts",
        "SQLsel workspace-scope proof (AIF-074): two simultaneously open workspaces carry the same two table names with different typed values. Four SQLsel SELECT/JOIN/DML row sets are compared with SQLite. Every block discriminates against engine-global lowest-slot resolution; cursor markers prove both workspaces remain parked, and UPDATE must modify only the current workspace's table. Self-erasing SANDBOX fixtures. Explicit-run pending mutation proof, second-compiler proof, independent review, and soak.",
        false,
        true,
        RegressionValidator::SqlselWorkspaceScopeV1
    },
    {
        "SQLSEL_PARALLEL",
        "sqlsel_parallel_regression.dts",
        "SET PARALLEL differential (AIF-168 PERF-2, the registered G-P2 gate): a 2400-row self-bootstrapping SANDBOX fixture (ID == RECNO by construction) shaped so DELETED rows sit in BOTH 2-worker partitions and in a band that STRADDLES the partition seam (recno 1200/1201). Five OFF/ON pairs are pinned as EXACT blocks -- the OFF leg IS the oracle -- covering bare COUNT, char WHERE, function WHERE, a seam-straddling numeric band, and ORDER BY+LIMIT row order. The validator also pins the clamp (SET PARALLEL 6 over 2400 rows must RUN and REPORT workers=2), both declines with their exact serial answers (5-row table too small; subquery predicate, whose 5-row inner select declines again), exact occurrence counts for the workers=2 path line (6) and each decline, the fixture shape (one 100-row UPDATE, three 10-row DELETEs), two cursor restorations, and that the spec leaves PARALLEL OFF for whatever runs next. R21 is exercised structurally: every ON leg runs workers that opened PRIVATE DbAreas. The deleted-rows-per-partition probe this spec carries is the one the pinocchio diff script could not (read-only fixtures carry no deleted rows). PROMOTED TO THE DEFAULT SUITE 2026-09-22 on the NULLASSERT precedent: first red graded a real fixture defect (2370 vs 2400, RECNO-through-REPLACE), mutation proof green-red-green on build e88408bb with the arm doubling as an OFF=191/ON=190 divergence witness (0b458adab), then TWO PASS runs on ONE build -- banner 'dottalk++ beta 1.b, c559013d  (Sep 22 2026 17:46:44)' both times, rows in coordination/SOAK_EVIDENCE.md. The REASON is a measured coverage hole, not the soak alone: before this spec, REGRESSION CURATED SUITE never ran a single SET PARALLEL statement, so a partitioning defect that lost or double-counted rows at the seam would have shipped green. The flag flip needs a REBUILD (the registry is compiled in); read REGRESSION LIST for the [curated suite] tag BEFORE believing the run -- NAV_NATURAL's entry records the wasted REGRESSION CURATED SUITE that rule exists to prevent.",
        true,
        false,
        RegressionValidator::SqlselParallelV1,
        true                       // SET PARALLEL prints via cmdout::print_line: routed channel
    },
    {
        "EVALDIFF",
        "evaldiff_regression.dts",
        "SQLSEL evaluator differential harness (AIF-074 P4.0a/P4.0b): self-bootstraps a mixed-type X64 fixture in SANDBOX, compares classic DbArea and TupleRow-bound predicate outcomes over the same physical records, restores the cursor, and self-erases. Its validator checks the exact ordered 22-case truth/error vector, not parity alone. The 2026-09-03 repair makes valid function/logical/deleted cases verdict-parity and missing-field/type/malformed controls parity-on-failure. Promoted 2026-09-03 because no other default spec compares both evaluator paths or pins the repaired function/fail-closed truth vectors.",
        true,
        false,
        RegressionValidator::EvaldiffV1
    },
    {
        "EXPORT_SDF",
        "export\\export_sdf_regression.dts",
        "EXPORT SDF smoke: creates a throwaway table in SANDBOX and exports fixed-width, space-padded records with TUPTALK PUSH ROW-compatible alignment. Explicit-run because it writes an output text file.",
        false
    },
    {
        "IDXDIFF",
        "index_replace_diff_bench.dts",
        "Index replace-diff benchmark (item A, session 2026-07-30): apply_replace_snapshot now emits only the tags whose (tag,key) actually moved instead of deleting and re-inserting every tag, turning a single-field REPLACE on an N-tag table from 2N committed LMDB write transactions into 2. Builds a throwaway 4-tag x64 table, replaces one indexed field then one non-indexed field, and carries two correctness markers (moved key reachable, skipped tag intact). MEASUREMENT is external: run with DOTTALK_INDEX_TRACE=1 and read the '[INDEX TRACE] apply_replace ... emitted_del/emitted_ins/skipped' lines; a .dts cannot count engine trace output. Expect 1/1 skipped=3 for the indexed edit and 0/0 skipped=4 for the unindexed one. Explicit-run: benchmark, not a pass/fail gate.",
        false
    },
    {
        "VUREPAIR",
        "validate_unique_repair_index_proof.dts",
        "VALIDATE UNIQUE ... REPAIR maintains the active index (item C1, session 2026-07-30): builds a throwaway x64 table with a duplicated key, indexes the uniqueness-candidate field via CDX, repairs the duplicate, then asserts the repaired record is reachable at its NEW key with NO REINDEX between (VUR_T2) and that the surviving legitimate duplicate is still correct (VUR_T3). Runtime-proven 2026-07-30 on the wsl-lean build. REPAIR previously used set()+writeCurrent(), which carry no index hook, and left the tag pointing at the old value with nothing marked stale. Proven on x64/CDX. It was ALSO restricted to x64/CDX because CnxBackend upsert/erase were stubs, so x32/CNX would have failed for an unrelated reason -- that restriction LAPSED 2026-07-31 when XIDX-TXN-02 M1 gave CNX realtime maintenance (see CNXLIVE). Whether VUREPAIR now passes on x32/CNX is UNMEASURED; the blocker is gone, the run has not been done. Self-bootstrapping and self-erasing; explicit-run until proven green.",
        false
    },
    {
        "IDXSTALE",
        "index_maintenance_failure_proof.dts",
        "Index-staleness REPORTING on a backend that cannot maintain incrementally (item E, session 2026-07-31): apply_replace_snapshot compares wasStale() across the apply and reports a false->true transition, so such a backend is no longer silent; wasStale() had seven overrides and ZERO call sites (AIF-079 instance 1). SUBJECT REPOINTED 2026-07-31: this ran against CNX/v32 until XIDX-TXN-02 M1 gave CNX realtime maintenance, at which point CNX stopped qualifying and E_T2 correctly inverted to .F. The test was not wrong -- its subject moved -- so it now targets native CDX-V64, whose upsert/erase are STILL no-op stubs that set stale_ and return normally (cdx_native_backend.cpp:507-519). That is the RAM/vdisk x64 path, so this now covers the in-memory lane; the realtime CNX behaviour that replaced it is proven separately by CNXLIVE. Scored on ORDER, not key lookup -- a native SEEK compares LIVE field values through a stale recno ordering, so a key probe proves nothing either way (measured on CNX: after moving MILLER->AAAAA, SEEK MILLER misses and SEEK AAAAA still hits). E_G0/E_G1 guard the fixture, E_T2 shows the stale order still starting at ANDERSON, E_T4 shows REINDEX fixing it. If E_T2 ever reads .F. the backend has GAINED realtime maintenance and this proof needs repointing again. Every marker is a FIELD comparison: RECNO() and FOUND() render EMPTY in a '?' marker and STR() does not rescue them. Builds a throwaway x64 table entirely in the RAM VFS and unmounts on teardown, so it writes nothing to disk; explicit-run until re-proven against the new subject.",
        false
    },
    {
        "CNXLIVE",
        "cnx_realtime_index_proof.dts",
        "Realtime CNX index maintenance (XIDX-TXN-02 M1, session 2026-07-31): a REPLACE that moves an indexed value re-places that record in the CNX ordering IMMEDIATELY, with no REBUILD between the edit and the ordered read, and the staleness warning is correctly ABSENT (trace 'staleBefore=no leftStale=no'). The positive counterpart to IDXSTALE, which asserts the opposite contract for a backend that cannot maintain; the two are kept separate so the inversion that happened when M1 landed reads as a deliberate split rather than a silently retuned regression. A CNX RUN1 payload stores 4 bytes per recno and NO keys (cnx_document.cpp:81 -> InxEntry{\"\", rn}), so upsert cannot binary-search stored keys: it searches the PERMUTATION, comparing the edited record's live field value against the live value at each probe (~log2 n record reads). The table is the ordering authority, the same authority REBUILD uses, and both share derive_sort_entry_/sort_entry_less_ so they cannot drift -- L_T6 asserts exactly that by re-checking the order after a REBUILD that must be a no-op. L_G0/L_G1 guard the fixture, L_T2 is the marker that inverted (top is AAAAA with no rebuild), L_T3/L_T4 catch an insert that appends instead of placing, L_T5 confirms lookup and order agree. Markers are FIELD comparisons for the same reason as IDXSTALE. Self-bootstrapping v32 table, self-erasing; explicit-run until soaked.",
        false
    },
    {
        "WORKSPACE_SCOPE",
        "workspace_scope_regression.dts",
        "WORKSPACE CLOSE is SCOPED to a workspace (AIF-078 stage 3, owner-directed 2026-08-22: 'close_all needs to be SCOPED to a specific workspace instead of 0-max_areas. workspaces have to know the group of areas that belong to them'). Until stage 3 the close ran for (area0 = 0; area0 < MAX_AREA; ++area0) and was correct only because exactly one workspace had ever existed; stage 2 built the membership group (14 tables opened -> 14 members -> 0 after close, measured 2026-08-22) and this is the first spec that can tell the two implementations apart. WS_T1 IS THAT DISCRIMINATOR: closing a nested workspace must leave DEFAULT's sentinel readable, which the old sweep could not do -- delete the scoping and exactly one line reds. The cost argument rides along and is not secondary: MAX_AREA is 512 for testing and the owner has stated the real ceiling is not 512 ('can you imagine how long it would take to give you a dotscript results of a 10 trillion max_area pass'), so an O(MAX_AREA) close does not survive that sentence while an O(members) close does not care. SET RECURSION ON|OFF is proven by WS_T2 and nowhere else -- owner ruling 'even with OFF we still allow multiple workspaces, just parallel', so the flag gates whether an operation DESCENDS, not whether nesting may exist; same script, same shape, one flag flipped, and the nested workspace's table is still readable afterward. WS_T4 proves CLOSE ALL reached the FILESYSTEM and not just the bookkeeping, by reopening and reading. WHAT IT DELIBERATELY DOES NOT ASSERT, stated rather than implied: that a recursively-closed workspace is EMPTY. USE_AGAIN established over three cuts that NO MARKER IN THIS LANGUAGE CAN ASSERT AN AREA IS EMPTY -- the marker evaluator binds a null area unless the area is OPEN (rhs_eval.cpp:969), which is the very thing under assertion, and an errored marker PRINTS NOTHING rather than going red, so a green count still reads full while a claim has silently left the suite. The recursive close is therefore proven by CONTRAST (WS_T2 under OFF against its absence under ON) plus the member counts in the two WORKSPACE REGISTRY blocks, read from the transcript -- external measurement, the IDXDIFF precedent. Every marker is a FIELD-VALUE comparison per the FIELDMGR_APPEND doctrine that a spec asserting SHAPE passes green on a blanked table. Two guards ride the close path in the engine and both ANNOUNCE rather than returning silently, which is the direct lesson of the relation depth cap (set_relations.cpp, hardcoded 24, twice, silent): a cycle in the workspace tree prints, and the depth cap prints what it did not close. Self-bootstrapping WSDEF/WSPAR/WSCHI in SANDBOX, self-erasing; leaves two workspaces declared and restores SET RECURSION ON. CORRECTED 2026-08-23 (AIF-078 D10.1, predicted in D10 sec 6 before the code landed): this line used to read 'two RUNTIME-ONLY workspaces declared (they hold no areas and do not survive a restart)', and the second half is now false -- WORKSPACE NEW writes a BIRTH ROW to the workspace catalog, because a workspace is born durable, so these two DO survive a restart as catalog rows. They still hold no areas. Its teardown now retires them: WORKSPACE DESTROY WSCHILD then WSPARENT -- child first, because DESTROY refuses a workspace that still has nested workspaces rather than cascading. Same principle as restoring SET RECURSION ON at the end, and for the same reason ERRORSTOP is the cautionary precedent: a spec that leaves residue poisons everything downstream of it, and rows accumulate more quietly than a flag does. Explicit-run until soaked, then promote to default. PROMOTED to the default suite 2026-08-23, WITH ITS COST STATED. Since D10.1 every WORKSPACE NEW writes a BIRTH ROW, and D10.3 retirement supersedes rather than deletes, so this spec adds catalog rows to WORKSPACES.dbf on EVERY run and a default-suite spec runs every time. Measured 2026-08-23: the catalog holds 143 rows, none deleted-flagged, 28 of them workspace-spec residue. Its teardown still retires what it declared, which is what keeps the NAMES free for the next run -- the rows are history by design (D10.3) and the growth is the price of keeping it. Named here so a future reader finds a decision rather than a surprise. SUPERSEDED 2026-08-29 BY THE L2 CATALOG BRACKET, and the clause above is LEFT STANDING because it was true when it was written. These rows no longer land in WORKSPACES.dbf at all. A spec flagged mints_catalog runs inside CatalogBracket, which re-points the WORKSPACES slot at a per-run scratch root and restores it from a destructor; it sits in run_regression_script, the ONE place any spec is run, so an EXPLICIT single-spec run is bracketed exactly as REGRESSION CURATED SUITE is. MEASURED ON THE 2026-08-29 PROMOTING RUN: this spec's rows went to data/tmp/wscat_run_79, 2 of them, and the L3 isolation arm read the PRODUCTION catalog at 264 rows BOTH BEFORE AND AFTER the whole suite. THE MINT COUNT DID NOT CHANGE AND WAS NEVER WRONG -- what changed is WHERE IT LANDS, and that is the whole correction. The four bracketed default-suite specs still mint exactly TEN rows between them (WORKSPACE_SCOPE 2, WSMULTI 3, WSLADDER 3, RELSCOPE2 2), the same ten the L2 comment in this file measured as 252 -> 262 on 2026-08-28 -- so the per-spec numbers corroborate rather than contradict. What is void is every projection built on top of them: a row count per run cannot be multiplied into megabytes of a durable catalog that is not being written. The cost is a throwaway directory under the gitignored TMP slot. MWXSHAKE joined the suite the same day at 16 rows, so the suite now mints 26 per run and the production total still did not move. So 'the growth is the price of keeping it' names a price this suite has STOPPED PAYING.",
        true,
        true,  // AIF-078 L2: mints catalog rows -- bracket it
        RegressionValidator::WorkspaceMarkersV1
    },
    {
        "USE_ARGS",
        "use_argument_validation.dts",
        "USE refuses arguments it does not understand, and IN <n> places (AIF-121, 2026-08-22). USE parsed its tail with THREE independent NON-CONSUMING scans -- contains_noindex, contains_again, parse_alias_clause -- each saving the stream position, sweeping for its own keyword, and rewinding. Nothing ever enumerated the tail, so NO TOKEN WAS EVER UNACCOUNTED FOR: unknown arguments were not ignored by oversight, nothing was in a position to notice them. MEASURED at baada444: `USE dbf\\x64\\students` then `USE dbf\\x32\\students IN 1` printed two 'Opened' lines, WORKSPACE REGISTRY reported members 1, and AREA showed slot 0 holding the x32 table -- the second open replaced the first and said NOTHING. `IN <n>` is FoxPro-standard and documented in this tree twice (command_argchk.cpp:47-48, printed in EVERY REGRESSION CURATED SUITE run, and fox_standard_catalog.cpp:78); it was swallowed, so the house's own CMDREL recipe died on 'No table is currently open.' Implementing the clause makes both doc sites TRUE rather than correcting them down to a limitation. U_T1 IS THE DISCRIMINATOR and asserts two things in one read: after `USE utgt IN 3` it reads MARK WITHOUT selecting, so a green proves the current area is still 0 (IN does not move you -- the FoxPro contract) AND still holds its occupant; under the old parser IN 3 was dropped and utgt opened over it, reding both at once. U_T4 IS THE CONTIGUITY ARM and it MOVED when the allocator was scoped on owner ruling: DEFAULT holds areas 0 and 3, a global lowest-free sweep answers 1, and the workspace-scoped allocator answers 4 -- the slot after this workspace's highest member -- because a workspace's areas stay contiguous and a global sweep can drop an area inside a NEIGHBOUR'S run once two workspaces exist. If U_T4 ever reads 1 again, IN FREE has gone back to workspace-blind. U_T5 is the gate arm and asks the answerable question (did the KNOWN OCCUPANT SURVIVE) rather than asserting a refusal, per USE_AGAIN's finding that no marker in this language can assert an area is empty and an errored marker prints nothing rather than going red. U_T7 covers the digits-only parse: std::stoll would read '3junk' as 3, the same longest-valid-prefix trap that let AIF-116 read pid=16,984 as 16. Owner rulings carried: IN FREE not IN NEXT (NEXT implies forward adjacency the allocator does not keep); AGAIN and IN compose with NO interaction rule because AGAIN carries no placement opinion (cmd_use.cpp:743, it lands in the current area -- so IN is the half AGAIN shipped without, and AGAIN is destructive today unless the caller SELECTs a free area first, which USE_AGAIN's spec does every time, which is why the property was exercised around rather than tested); IN 0 is area 0 literally, no magic zero. NOT ASSERTED, stated rather than implied: refusal WORDING (markers are field-value comparisons only, FIELDMGR_APPEND doctrine) and AGAIN+IN together (needs a memo-free duplicate-open fixture; separate arm). The message catalog's USAGE text does not yet list IN -- the help DBFs belong to the concurrent full-stack document push -- so the refusal path prints the correct syntax inline meanwhile. Self-bootstrapping UDEF/UTGT/UFRE/UBAD in SANDBOX, self-erasing. VERIFIED IN-SUITE 2026-08-23: promoted, then run inside REGRESSION CURATED SUITE. This spec inherited 14 open areas from the spec before it, closed them in its own opening WORKSPACE CLOSE, and built its fixture from a clean slate -- order-independence demonstrated rather than assumed, which is what promotion actually requires. Explicit-run until soaked, then promote to default. PROMOTED to the default suite 2026-08-23. The soak was the AIF-078 slot-lane step 1 lift, which MOVED the code this spec covers -- find_free_area_for_workspace left cmd_use.cpp for workarea_util and took its engine and membership table as arguments -- and both arms read green afterward. THE REASON FOR PROMOTION IS A MEASURED COVERAGE HOLE, not the soak alone: REGRESSION CURATED SUITE CANNOT REACH IN FREE. A grep of the whole .dts corpus finds the phrase in exactly two files, this one and the other of this pair, and both were explicit-run -- so a change to the free-slot allocator could pass the entire default suite and say nothing about the policy. That is what happened on 2026-08-23: ALL ran ten specs green over a commit that rewrote the allocator, and the allocator was not exercised once. U_T4 read engine area 4 after the lift -- DEFAULT holding areas 0 and 3, lowest free 1 -- so the workspace-scoped placement survived the move. If it ever reads 1 again, IN FREE has gone back to workspace-blind.",
        true,
        false,
        RegressionValidator::RemainingDefaultV1
    },
    {
        "NAME_AMBIG",
        "rel_name_ambiguity_regression.dts",
        "NAME AMBIGUITY: the collision is already PREVENTED, and the ledger that measures it reads zero for a good reason (AIF-120 I1.3a, 2026-08-22). Two resolvers answered 'which open area is called X' and disagreed -- find_open_area_by_name_ci (workarea_util.cpp, 21 call sites) returned the FIRST match, the lowest engine slot, while build_area_by_up_name (set_relations.cpp, the recursive REL LIST tree builder) assigned unconditionally and so returned the LAST. That divergence is closed: the local map is deleted and both are built on one primitive (find_open_areas_by_name_ci, every match ascending by slot), agreeing BY CONSTRUCTION. THE SPEC'S FIRST CUT COULD NOT BUILD ITS OWN FIXTURE, and that is the finding it now carries. Two `USE ... ALIAS NAMDUP` calls were expected to put one name on two areas; the second was REFUSED. cmd_use.cpp:944-972 resolves the name BEFORE touching the target area -- an explicit alias already held is refused, a name derived from the file stem that is already held is auto-renamed to <stem>2 and ANNOUNCED -- and its own comment names this case: 'the ordinary AGAIN case, and also two same-named files from different directories.' So R112 sec 3's measurement (USE ... ALIAS assigns the logical name with NO uniqueness check) is STALE: true at 8aca9ef1b, false since USE_AGAIN's alias arm landed 2026-08-12, and R112 sec 6a scheduled as future work a within-workspace PREVENT half that a different lane had already shipped. CONSEQUENCE, and the reason this spec exists: two open areas in one workspace CANNOT share a logical name, so the ambiguity ledger is STRUCTURALLY ZERO -- not untested, unreachable -- until two workspaces can be open at once and cross-workspace names may repeat. R112 sec 6a predicted exactly this ('would record zero for the wrong reason, and a zero that means nothing was tested is exactly the false green trap-4 is about') and the instrument built under that ruling walked into it. The ledger line is therefore a TRIPWIRE for AIF-078 stage 4, not a migration counter, and it prints even at zero so that 'no collision occurred' and 'nothing is instrumented' cannot look alike (AIF-118). WHAT THE MARKERS PROVE is the two-directories case, which nothing else covers: USE_AGAIN's alias arms cover the same file opened twice and the explicit-alias refusal, never R112's actual measurement of twelve basenames shared across dbf/x64, dbf/x32 and dbf/vfp. This opens two of them read-only. N_T1 parks the first instance on record 2 while the second sits at record 1, telling two copies of the same data apart BY FIELD VALUE, and proves `SELECT students` still reaches the first holder -- but it would pass under first-wins too, so it is not the discriminator. N_T2 IS: `SELECT students2` must reach the second instance, and with no rename there is no such name, SELECT fails, the current area stays parked on Martin, and the marker READS RED rather than vanishing -- arranged that way because an errored marker prints nothing rather than going red (USE_AGAIN's finding). Read-only: no fixture is created and nothing is erased. Explicit-run until soaked, then promote to default.",
        true,
        false,
        RegressionValidator::RemainingDefaultV1,
        true
    },
    {
        "WSMULTI",
        "workspace_multi_regression.dts",
        "MULTIPLE WORKSPACES: siblings, nesting, and one FILE open in two of them (AIF-078 stage 3/4 evidence; registered 2026-08-22 under D8 sec 7 -- it existed, was mutation tested, and was UNREACHABLE BY NAME because nothing listed it here). Why it exists given workspace_scope_regression already passes: that file proves a scoped close spares DEFAULT, and DEFAULT is the ancestor of everything, so an implementation that closed 'everything except area 0' would pass it. SIBLINGS are the discriminator between 'scoped to a workspace' and 'scoped away from the root'. WSM_T1 is that arm -- WSALPHA and WSBETA are peers, WSALPHA is closed, BETA's sentinel must still read. WSM_T2 IS THE ARM THAT MATTERS MOST and it is about ONE file, not two: MWSHARE.DBF is opened in WSALPHA and again in WSBETA, so the two workspaces disagree about who owns a single handle; close WSALPHA and BETA must still read MWSHARE. If close releases by FILE rather than by workspace MEMBERSHIP, BETA loses a table it never closed -- a failure invisible in any test where each workspace holds distinct files. Every assertion is a POSITIVE READ of a sentinel that must survive: nothing here claims an area is EMPTY, because no marker in this language can (the evaluator binds a null area unless the area is OPEN, and an ERRORED MARKER PRINTS NOTHING RATHER THAN GOING RED, so a suite can lose a claim silently and still report a full green). Absence is proven only by contrast. WSM_G0..G5 are setup guards and WSM_G4 -- share actually open in ALPHA -- is the one that caught this file's own earlier FALSE GREEN, where WSM_T2 asserted a file survived that the arm had never opened; if a guard reds, treat every WSM_T* as UNPROVEN rather than passing. MUTATION TESTED 2026-08-22: WSM_T1 and WSM_T2 were both mutated to expect 'MUTANT' and the suite re-run, so the arms are demonstrated able to red and independent of one another. Prefix is WSM_ rather than WS_ so a combined run can tell these apart from the scope regression. NOTE for AIF-120 R112: this script does NOT drive the name-ambiguity ledger non-zero, and R112's measured-zero gate needs its own fixture. CORRECTED 2026-09-11, AND THE CLAUSE IT REPLACES IS WORTH READING FOR WHY. It said the reason was that 'cmd_use.cpp auto-renames a duplicate stem, so it yields MWSHARE/MWSHARE2 rather than a collision'. That was true when written and is now FALSE. cmd_use.cpp's alias probe swept every engine slot with no workspace filter, so opening MWSHARE into WSALPHA renamed it on account of DEFAULT's area 5 -- a workspace the caller was not standing in. Under R134 (2026-08-31, THE ALIAS IS THE PATH, COMPOSED NOT STORED) DEFAULT:MWSHARE and WSALPHA:MWSHARE are already distinct, so there was never a collision to resolve; the sweep was defending a bare-name uniqueness that ruling abolished. Scoped to the current workspace 2026-09-11, so all three instances are now named MWSHARE and WORKDESK reports them under 'Names open in more than one area'. THE LEDGER CLAIM SURVIVES THE CHANGE UNALTERED because the ledger records WITHIN-workspace ambiguity only, which this script still never produces -- the conclusion held while the reason under it stopped being true, which is exactly the shape a summary has to be re-measured for rather than inherited. NO ARM MOVED: every SELECT in this file addresses a SLOT NUMBER, which is absolute, so neither the alias scoping nor SELECT's own scoping the same day can reach WSM_T1, WSM_T2 or any guard. Verified by reading the .dts before the change, not after. Self-bootstrapping sentinels; teardown retires WSGAMMA, WSALPHA and WSBETA (AIF-078 D10.3, 2026-08-23 -- since D10.1 each WORKSPACE NEW writes a birth row, so without this the spec would leave three permanent catalog rows behind per run; the nested WSGAMMA goes first because DESTROY refuses a parent that still has children). Explicit-run until soaked, then promote to default. PROMOTED to the default suite 2026-08-23, WITH ITS COST STATED. Since D10.1 every WORKSPACE NEW writes a BIRTH ROW, and D10.3 retirement supersedes rather than deletes, so this spec adds catalog rows to WORKSPACES.dbf on EVERY run and a default-suite spec runs every time. Measured 2026-08-23: the catalog holds 143 rows, none deleted-flagged, 28 of them workspace-spec residue. Its teardown still retires what it declared, which is what keeps the NAMES free for the next run -- the rows are history by design (D10.3) and the growth is the price of keeping it. Named here so a future reader finds a decision rather than a surprise. SUPERSEDED 2026-08-29 BY THE L2 CATALOG BRACKET, and the clause above is LEFT STANDING because it was true when it was written. These rows no longer land in WORKSPACES.dbf at all. A spec flagged mints_catalog runs inside CatalogBracket, which re-points the WORKSPACES slot at a per-run scratch root and restores it from a destructor; it sits in run_regression_script, the ONE place any spec is run, so an EXPLICIT single-spec run is bracketed exactly as REGRESSION CURATED SUITE is. MEASURED ON THE 2026-08-29 PROMOTING RUN: this spec's rows went to data/tmp/wscat_run_80, 3 of them, and the L3 isolation arm read the PRODUCTION catalog at 264 rows BOTH BEFORE AND AFTER the whole suite. THE MINT COUNT DID NOT CHANGE AND WAS NEVER WRONG -- what changed is WHERE IT LANDS, and that is the whole correction. The four bracketed default-suite specs still mint exactly TEN rows between them (WORKSPACE_SCOPE 2, WSMULTI 3, WSLADDER 3, RELSCOPE2 2), the same ten the L2 comment in this file measured as 252 -> 262 on 2026-08-28 -- so the per-spec numbers corroborate rather than contradict. What is void is every projection built on top of them: a row count per run cannot be multiplied into megabytes of a durable catalog that is not being written. The cost is a throwaway directory under the gitignored TMP slot. MWXSHAKE joined the suite the same day at 16 rows, so the suite now mints 26 per run and the production total still did not move. So 'the growth is the price of keeping it' names a price this suite has STOPPED PAYING.",
        true,
        true,  // AIF-078 L2: mints catalog rows -- bracket it
        RegressionValidator::WorkspaceMarkersV1
    },
    {
        "RELSCAN",
        "rel_scanlimit_honesty_regression.dts",
        "SCAN-LIMIT HONESTY (AIF-074 P1.3 / RDB-06, plus REL SCANLIMIT reach OQ-1). Registered 2026-08-22 under D8 sec 7: the script was authored 2026-07-29 with four documented assertions and was never listed here, so it could not be run by name -- coverage the house had already paid for and could not reach. 'Scan-limit truncation' here means RESULT-SET rows cut off by the relation engine's scan-step cap; it is unrelated to x64base long-name mangling. T1: REL SCANLIMIT reports and sets, a control previously unreachable from the CLI. T2 is the RED path -- with the limit set to 1, REL LIST's match-count scan must warn 'REL: scan limit (1) reached; results may be incomplete.' T3 WAS CLAIMED BY THE SCRIPT HEADER AND DID NOT RUN -- caught 2026-08-22 on the spec's first run by name, which is what registering it bought, and CLOSED 2026-08-28 by doing exactly what that entry prescribed. The header promised 'warning appears ONCE per REL command even with multiple children' while the fixture declared exactly ONE child (REL ADD RSLPAR RSLCHD), folded T3 into T2's comment, and emitted no RELSCAN-T3 block; the latch (note_scan_truncated) was real and simply UNEXERCISED. A second child (RSLCHD2) and its own marked block now exercise it. T1, T2 and T4 are DELIBERATELY UNTOUCHED and still run against a single child, so every assertion already registered against their blocks reads the same output -- the fix is additive, because perturbing a registered assertion to close a different gap is how a suite stops meaning what it says. Registered with the gap named rather than papered over: this summary previously repeated the header's claim, which is the defect the house keeps finding one layer up. T4: with the default limit restored the same REL LIST is warning-free. Read rule, and it is the whole point: the T2 block MUST CONTAIN the warning and the T4 block MUST NOT -- an honest incomplete result announces itself, and a silent truncation reads exactly like a complete answer. Related, recorded 2026-08-22 as NOT FIXED and FIXED 2026-08-28: relations_api::scan_truncated() was declared with the promise 'consumers may poll scan_truncated() to label results as possibly incomplete' and had ZERO pollers -- set internally, cleared by cmd_rel.cpp, read by nobody. It now has three. REL JOIN and REL ENUM restate truncation AT THE RESULT with the limit and the row count, because the latch prints once at the MOMENT of truncation, which lands above the rows a reader then scrolls to. REL LIST says something DIFFERENT on purpose: it reports match COUNTS, and a truncated count is not a short list, it is a WRONG NUMBER in the shape of a right one, so it is told it is reading LOWER BOUNDS (T5). cmd_RELATIONS_LIST also now owns its own latch cycle, because RELATIONS and REL_LIST are registered directly (shell_commands.cpp) and never pass through cmd_REL's per-command clear -- by those names it would have warned about another command's truncation or, already latched, stayed silent about its own. The OK line still prints after a truncated result: suppressing it changes what a script parsing the command sees, which is a ruling and not a cleanup, so the warning is ADDITIVE and this spec's read rule still holds. T6 and T7 cover the neighbouring honesty defect fixed in the same commit: REL ENUM's refusal used to read 'enum_emit_for_current_parent failed', naming WHERE it failed and never WHY, so a correct refusal read as a crash; it now DERIVES the one cause determinable there -- no explicit path plus a child count other than one cannot yield a unique chain -- names the children, and otherwise says it refused WITHOUT inventing a reason. MUTATING, SANDBOX only: throwaway RSLPAR/RSLCHD/RSLCHD2, and the session scan limit is restored to the 500000 default at the end. Explicit-run.",
        false
    },
    {
        "XWSREL",
        "cross_workspace_relation_refusal.dts",
        "AIF-149 REFUSAL HONESTY: the message must say WHERE the area is. add_relation resolves both endpoints through a resolver SCOPED to the current workspace, so an area open in ANOTHER workspace is not refused -- it is INVISIBLE, and until 22991263e the refusal reported invisibility as absence: 'add failed (parent/child not open)' for an area that IS open. NOTHING DECIDED THAT A RELATION MAY NOT CROSS A WORKSPACE. Owner 2026-08-30: 'I don't think we are saying relations can't exist outside of workspace, even nested, I think we mean we haven't developed it yet, or decided whether to leave that gate open.' The FEATURE is PARKED with the gate open (multi-workspace is in HARDENING and crossing is capability); this spec guards the HARDENING half, which is true whichever way the feature lands. T2 IS WHY T1 MEANS ANYTHING: T1 names a table open in the other workspace and its block must contain 'is open in workspace XWSB'; T2 names a table open NOWHERE and its block must contain 'not open' and MUST NOT contain 'is open in workspace'. Collapse the two messages back into one -- the likely edit -- and T2 gains a sentence it must not have. ASSERTED BY TRANSCRIPT, NOT BY FIELD VALUE, and that is a departure stated rather than hidden: relation_workspace_scope.dts asserts by field value 'never by console text' and is right to, but the thing under test HERE IS A REFUSAL and a refusal writes no field. So the RELSCAN idiom applies -- a marked block that MUST CONTAIN a line, and one that MUST NOT. The two field-value guards carry what the arms cannot: G0 proves the fixture, and G1 proves a SAME-workspace ADD still succeeds and slaves, which is the counterweight for making refusals ungated. If G1 reds, every arm below it is UNPROVEN. WHAT IT CANNOT PROVE, NAMED: the defect under the wording defect was that every add-failure path reported through emit_rel_diag, which opens 'if (!g_verbose) return;', and g_verbose defaults to DOTTALK_EXTRA_DIAGNOSTICS -- ON under DOTTALK_PROFILE=DEV, OFF under PROD (CMakeLists.txt:172-177) -- while the caller is a bare 'if (!add_relation(...)) return;' (cmd_relations.cpp:500), so on a PROD build a failing SET RELATION could print NOTHING AT ALL. THIS SPEC RUNS UNDER DEV AND THEREFORE CANNOT TELL THE GATED AND UNGATED BUILDS APART. It discriminates the WORDING; proving the PROD half needs a PROD-profile build, which no run has produced. T3 WAS DECLARED UNVERIFIED IN ADVANCE AND THE FIRST RUN REWROTE IT, which is what declaring it bought. It aims at refresh_from_parent_name's former bare 'if (!child) continue;', now tripping the relation truncation latch. The first draft evicted the child with CLOSE and the block came back EMPTY; measured afterwards rather than guessed, CLOSE calls clear_relations_involving_table (cmd_close.cpp:134, called at :265) which drops EVERY relation the closed table appears in as parent OR child, so the edge was gone before the refresh ran. THE ARM NOW USES 'USE', AND THE DIFFERENCE IS ITSELF THE FINDING: cmd_use.cpp contains no relation handling whatsoever, so there are TWO ways to take a table out of an area and only ONE of them tells the relation store. CLOSE keeps the store consistent; USE leaves an edge naming a table that is no longer open -- the exact state the latch exists to announce, and the only ordinary command sequence that reaches it. RULED THE SAME HOUR, and the ruling is what makes this arm permanent: USE STAYS A CURSOR OPERATION. Owner 2026-08-30, ruling on this asymmetry the hour it was found: 'i argue use needs [no] overcomplicating with relations -- you set your cursor -- use -- and return if you must.' So the two verbs are NOT inconsistent, they are DIFFERENT ACTS. CLOSE retires a table and tidies the store after it. USE re-points an area, and the operator owns what that leaves behind. AND THAT RULING IS WHAT MAKES THE LATCH RIGHT RATHER THAN A STOPGAP. If USE is MEANT to leave an edge naming a table that is no longer open, then that state is legitimate and permanent, and the only defensible treatment is for the refresh to SAY SO when it walks past it. The bare `if (!child) continue;` was not a missing USE fix -- it was silence over a state the language deliberately allows. A spec arm that might not fire is the WSENV blind-arm defect; saying so in advance and reading the first run for the answer is the form that pays. RUNTIME-PROVEN 2026-08-30 on c773f8b7: T3 prints 'relation XWSAP -> XWSAC was NOT refreshed: XWSAC is not open; results may be incomplete.' It prints TWICE and that is expected -- once before the block because SELECT performs its own autorefresh and trips the latch in its own cycle, once inside because REL REFRESH clears the latch at command dispatch and trips it again. The arm is NOT rearranged to hide the first: a spec that tidies its own transcript teaches the next reader that SELECT does not refresh. MUTATING, SANDBOX only: throwaway XWSAP/XWSAC/XWSBC and workspaces XWSA/XWSB, all retired in teardown along with REL CLEAR ALL. Explicit-run until soaked.",
        false,
        true  // WORKSPACE NEW writes birth rows -- bracket it
    },
    {
        "SCRATCHTAB",
        "scratch_sidecar_not_a_table.dts",
        "SCRATCH IS NOT A TABLE (AIF-133, 2026-08-26). SSC_T1 IS THE DISCRIMINATOR AND IT IS PHRASED POSITIVELY ON PURPOSE: it asks whether the table in AREA 0 is the REAL one, not whether the scratch table is absent. A FIELDMGR restructure leaves <stem>.__fldbak.dbf beside the real table; both directory scans in the tree tested the EXTENSION only, so the backup was opened as a work area -- and because the scan SORTS BY FILENAME and '.__fldbak' sorts before '.dbf', it did not tag along at the end, IT TOOK AREA 0 and shifted every area after it. A posture saved from that state records a backup as the active table, a MINIDB save carries its bytes, and WRITEBACK returns them to disk; measured 2026-08-26, STUDENTS.__fldbak.dbf was a 22,425-byte member of a live container, 17 percent of that payload. THE ABSENCE FORM WAS UNAVAILABLE, not merely inelegant: no marker in this language can assert emptiness (USE_AGAIN, three cuts) and an ERRORED marker PRINTS NOTHING rather than going red, so 'the scratch is gone' could be lost silently inside a full green. Asking which table landed in area 0 is answerable, and it is a FIELD comparison rather than a console read -- the FIELDMGR_APPEND doctrine that a spec asserting SHAPE passes green on a blanked table. The two fixtures carry DIFFERENT marks (REAL and BACK) for exactly that reason: if both said REAL the arm would pass on either build. GUARDS: SSC_G0 proves the real table carries REAL, SSC_G1 proves the backup EXISTS and carries BACK. G1 is the load-bearing one -- without it an arm reading REAL cannot separate 'the scratch was correctly skipped' from 'the scratch was never created', and the second is a fixture failure wearing a fix's clothes, which is the WSL_G4/G5 lesson restated. ISOLATED BY CONSTRUCTION: it opens a DIRECTORY, so a stray table from another spec could take area 0 on its own; it therefore creates and scans its own directory under SANDBOX rather than trusting what the shared sandbox contains. VERIFIED AGAINST BOTH BUILDS BEFORE REGISTRATION, which is the only way to know a discriminator discriminates: on the pre-fix binary Area 0 opened SSTAB.__fldbak.dbf, 2 tables, SSC_T1 read .F.; on the post-fix binary Area 0 opened SSTAB.dbf, 1 table, SSC_T1 read .T. -- and BOTH GUARDS READ .T. IN BOTH RUNS, so only the arm moved. Run twice on the fixed build to prove the teardown: the second run starts clean rather than reading the first run's fixture. NOTED IN PASSING AND NOT FIXED: teardown must name the backup in full as SSTAB.__fldbak.dbf, because 'ERASE SSTAB.__fldbak CONFIRM' answers 'Table not found' while the file is sitting there -- the table-token form appends .dbf only when it does not already see an extension, and '.__fldbak' looks like one. ERASE cannot address a name whose second segment resembles an extension: the same root cause as the scan defect, in a different verb, and a third instance of it. Self-bootstrapping, self-erasing, leaves an empty directory. Explicit-run until soaked.",
        false
    },
    {
        "ADDOPEN",
        "workspace_additive_open.dts",
        "WORKSPACE OPEN IS ADDITIVE (R128, owner 2026-08-26: \"open should be additive or it will kill the other workspaces, if a person wants it open by itself then they can close all of the other workspaces first like a sane person\"). WAO_T1 IS THE DISCRIMINATOR and it asks the answerable question rather than asserting an absence: after opening WAOA and then WAOB, does AREA 0 STILL HOLD WAOA'S TABLE. Under the replacing OPEN it holds WAOB's, so the arm reads .F. and goes RED -- it does not merely print nothing, which is the failure mode USE_AGAIN established this language cannot escape when an arm asks whether something is gone. MEASURED BOTH WAYS on 2026-08-26 against two binaries built from the same tree: baseline read T1 .F., T2 .F., T4 .F.; the R128 build read all four .T. WAO_T2 is the placement half -- WAOB landed BESIDE WAOA at area 1 rather than over it, which is what proves the areas came from find_free_area_for_current_workspace and not from the old loop's assumption that it owned slots 0..N-1. That assumption is why removing workspace_close_all() alone would have been WORSE than the defect: the loop closed whatever sat in each slot it wanted, so an additive caller over an unchanged loop would have stomped the low slots, which is precisely where another workspace's areas live. WAO_T3 AND T4 COVER RE-ENTRY, the case R128 sec 4.3 left open and the owner then ruled: a second OPEN of a directory already open RE-ENTERS its workspace and adds only what is not already there. T4 discriminates (baseline .F.); T3 IS GREEN UNDER BOTH IMPLEMENTATIONS AND IS NOT A DISCRIMINATOR -- stated rather than implied, because a reader counting green arms would otherwise credit it with proving something. It is here because a re-entry that disturbed the surviving area would show up nowhere else in this spec. GUARDS WAO_G0/G1/G2 read each fixture ON ITS OWN before any of them is opened as a workspace, and they EARNED THEIR PLACE on 2026-08-26: an edit that added the third fixture put its SET PATH before the second table's CREATE, so WAOT2 was built in the wrong directory. G1 went red on BOTH binaries and correctly marked T2 and T4 unproven, which is a fixture failure caught wearing its own clothes rather than a verb failure's. Without the guards the same edit would have read as a regression in OPEN; without them an arm reading the wrong MARK cannot tell a broken OPEN from a table that never carried the value. Both guards read .T. on BOTH binaries, so the fixture is sound and the red arms are the verb. WAO_T5 IS THE SCOPED-SAVE ARM, the other half of R128 and the half that was a LIVE defect: workspace_save_to_string() swept every MAX_AREA slot with no workspace discriminator, so with two workspaces populated WORKSPACE SAVE <name> wrote the OTHER one's areas into your posture. It is asserted by WHERE THE NEXT AREA LANDS rather than by counting what is absent -- save WAOX while WAOY is also populated, reload, ADD a third table, and slot 1 must read CCC; under the sweep the posture carries both, the reload fills 0 and 1, the ADD lands at 2 and slot 1 reads BBB. IT BUILDS ITS TWO WORKSPACES WITH NEW AND ADD AND NOT WITH OPEN, AND THAT IS THE WHOLE POINT: a first cut used OPEN and read GREEN ON BOTH BINARIES, because under the replacing OPEN the second open closes the first and there is never a second populated workspace to save from. THE ADDITIVE DEFECT WAS MASKING THE SAVE DEFECT -- which is also why the save defect was rarely reached in the field, and it is a reminder that a discriminator has to be checked against the old build and not merely reasoned about. NEW and ADD are untouched by R128 and additive on both builds, so T5 exercises the serializer and nothing else. WHAT THIS SPEC DOES NOT COVER, stated rather than implied: (a) THE CROSS-ROOT COLLISION REFUSAL: two directories whose leaf is the same name cannot share a workspace, and OPEN refuses naming both paths and pointing at AS <name>. That was FOUND BY RUNNING IT -- the first cut decided re-entry on the NAME alone, which answers the same for 'same directory again' and 'a different directory that collides', the AIF-118 shape inside the guard written to prevent an ambiguity -- and it now turns on a session-local origin map. A spec for it needs two directories sharing a leaf under different roots, and the discriminator is WORKSPACE MEMBERSHIP rather than area content (under the bug the foreign table opens into the WRONG workspace at the SAME slot), which REGISTRY reports only as console text; a field-value arm needs a catalog read. Not faked, not claimed. (b) AS <name> WAS UNCOVERED HERE UNTIL R131. On 2026-08-29 the three OPEN lines in this spec gained an explicit `AS`, because R131 withdrew the leaf naming they had been relying on; the SEMANTICS ARE UNCHANGED -- WAOA and WAOB are still two separate workspaces, which is what T1/T2/T4 were measured against on both binaries on 2026-08-26, and only the spelling moved from implicit to typed. So this spec now exercises the AS form incidentally rather than deliberately, and the deliberate coverage of AS is OPENJOIN. RESIDUE: this spec DESTROYs both workspaces it mints, so neither name keeps a live catalog row and a later run mints fresh rather than adopting; the superseded rows remain, which is the history D10.3 exists to keep. Explicit-run until soaked, then promote.",
        false,
        true  // AIF-078 L2: mints catalog rows -- bracket it (NEW x2 + SAVE <name> MEMO)
    },
    {
        "PKEYS",
        "workspace_load_posture_keys.dts",
        "A POSTURE RECORDS A KEY, NOT AN ADDRESS (R130, owner 2026-08-27: \"regarding LOAD, no problem, we don't save slots, we allocated them as they are available, do we need a slot provider??\"). PK_T1 AND PK_T2 ARE THE DISCRIMINATORS and they ask the answerable question rather than asserting an absence: after LOADing a posture into a THIRD workspace, do engine slots 0 and 1 STILL HOLD workspace A's tables, still parked where A parked them. workspace_load_from_stream() replayed each recorded AREA number as an ENGINE ADDRESS -- open_into_area(n, ...) calls get_area_0based(n) and A.close() on that exact slot -- so it could only be safe if slot n was free, and workspace_close_all() at cmd_workspace.cpp:2405 was the PRECONDITION that made address replay work. THE CLOSE WAS NOT THE DEFECT. Closing every workspace at once is correct AT SHUTDOWN (owner: \"everybody has database fun until they shutdown their app and all of the workspaces close at one time\"); the defect was LOAD borrowing shutdown's hammer as a precondition. DELETING THE CLOSE ALONE WOULD HAVE BEEN WORSE THAN THE DEFECT, and three of this spec's five arms exist only to prove that: without a recorded-key -> allocated-slot map, the loader allocates past the occupied range and a bare CURSOR 0 still reaches engine slot 0 -- now another workspace's table -- and MOVES ITS CURSOR. AIF-137's shape as a WRITE, on user data, driven by a saved file, and with no instrument at all where AIF-137 at least had one. PK_T3, PK_T4 AND PK_T5 ARE GREEN ON THE PRE-FIX BINARY FOR THE WRONG REASON AND THE SPEC SAYS SO IN ITS OWN TEXT: with the slot space emptied first, the recorded number and the allocated slot coincide by accident, so they discriminate against a NEW implementation whose map is wrong and against nothing else. A green PK_T3 on the old build is not evidence and must not be reported as one. THE FIVE ARMS ARE READ IN THREE WORLDS, not two: TODAY (close_all empties everything, the loaded tables take slots 0 and 1, workspace A is gone), NO MAP (A survives at 0 and 1, the loaded tables allocate to 2 and 3, but CURSOR/CURRENT still address 0 and 1 so A's cursors are DRIVEN and the loaded tables are left at row 1), and R130 (A untouched, loaded tables at 2 and 3 with their recorded cursors restored through the map). Every arm is .F. in the NO MAP world; T1 and T2 are .F. in TODAY as well. MEASURED ON THE PRE-FIX BINARY 2026-08-27 (build 09:20:07, 9e1376e1 dirty), and the prediction was written down before the run: all eight guards .T., PK_T1 .F., PK_T2 .F., PK_T3/T4/T5 .T. The transcript shows the brute close firing inside the LOAD -- \"WORKSPACE: 2 area(s) closed\" and \"REL: cleared all\" -- with PKWSA's areas as its victims. The post-fix reading is recorded in the session closeout, not here. T1 AND T2 CANNOT GO BLANK, AND THAT IS ENGINEERED: an errored marker in this language PRINTS NOTHING rather than going red (USE_AGAIN, three cuts), so an arm that would read a CLOSED area disappears silently instead of failing. Both fixture families therefore use the SAME FIELD NAME (LBL) with DIFFERENT VALUES, so slots 0 and 1 are readable in all three worlds and the comparison is always a real field read -- the FIELDMGR_APPEND doctrine that a spec asserting SHAPE passes green on a blanked table. ADDRESSING IS SLOTS FOR THE SURVIVORS AND NAMES FOR THE TRAVELLERS, AND THE DIFFERENCE FROM RELWSNAME IS DELIBERATE: that spec forbade name addressing because its fixtures shared names by design, so a name could not say which table it read. HERE THE FOUR NAMES ARE UNIQUE, and PK_T3/T4 ask the only question a slot cannot -- wherever the loaded table LANDED, is its cursor where the posture said. A slot-addressed T3 would have to name a slot, and the slot moving is the entire point. GUARDS: PK_G0a..G0d prove each fixture alone before any workspace exists; PK_G1a/G1b prove workspace B landed in slots 0 and 1 BEFORE the save, which is what makes the posture record keys 0 and 1 -- if B landed elsewhere the posture says something else and every arm is meaningless; PK_G2a/G2b prove workspace A occupies 0 and 1 and is parked on the rows the arms expect. IF ANY GUARD READS .F., TREAT EVERY ARM AS UNPROVEN RATHER THAN AS FAILING. WHAT THE FIX COVERS BEYOND THE ARMS, stated because the arms do not reach it: the loader's KEY handler resolved a posture's KEY <table> <field> line through the UNSCOPED find_open_area_by_name_ci and then WROTE through it (unique_reg::set_unique_field / set_primary_field), so under an additive LOAD a posture could stamp a unique-key declaration onto another workspace's same-named table -- AIF-137's shape, third instance, inside the same function. Scoped in the same change and NOT covered by any arm here. ALSO NOT COVERED: WORKSPACE SAVE emits CURRENT from eng->currentArea() with NO scope check while filtering every AREA and CURSOR line through sc.contains(area0), so a scoped save taken while the engine sits in another workspace writes a FOREIGN slot number into the posture. The loader now ignores and REPORTS an unmappable CURRENT rather than guessing, but this spec never produces one. RESIDUE: three workspaces minted and all three destroyed, so no name keeps a live catalog row; the superseded rows remain, which is the history D10.3 exists to keep. The posture pk_posture.dtschema is left in the workspaces root and overwritten each run -- prior art keyregr_sandbox.dtschema. Fixtures self-bootstrap in DBF/SANDBOX/PKA and DBF/SANDBOX/PKB and are erased at the end, leaving two empty directories. Explicit-run until soaked, then promote.",
        false,
        true  // AIF-078 L2: mints catalog rows -- bracket it (NEW + OPEN..AS x2 + SAVE <name>)
    },
    {
        "RELWSNAME",
        "relation_parent_workspace_crossing.dts",
        "THE RELATION STORE IS PARTITIONED BY WORKSPACE AND THE RELATION PARENT WAS NOT (AIF-137, 2026-08-27). AIF-078 I1.2 scoped the STORE and relation_workspace_scope.dts proves that half; it CANNOT reach this one, and its own text says why -- it uses DISTINCT table names per workspace (RSAP/RSAC vs RSBP/RSBC) so a name can never collide, which is exactly the case this file supplies. The store was scoped; THE NAMES INSIDE IT WERE NOT. refresh_from_parent_name() took a string and called find_open_area_by_name_ci(), which sweeps every open area and returns the LOWEST engine slot with no workspace filter, so a refresh issued while standing in one workspace resolved its parent AND its child to ANOTHER workspace's areas. FOUND BY RUNNING AN INSTRUMENT, NOT BY READING: R112's ambiguity ledger was built 2026-08-22 and could not fire, R128 made two populated workspaces ordinary on 2026-08-26, and on 2026-08-27 the first reading of it printed 'resolved to area 0 [REL refresh parent]' with the current handle at 3 -- ON THE SECOND WORKSPACE OPEN, before any table name was typed, with REL LIST reporting an EMPTY STORE. IT NEEDED NO SET RELATION TO OCCUR: current_parent_name() falls through to infer_parent_from_workarea() when no override is set, so the unscoped resolution is on the DEFAULT path and not only the shorthand one. The relation-scope spec RECORDED this in 2026-08-23 as 'the next workspace-blind piece of relation state ... should not be found by surprise'; it was not a surprise, it was measured. TWO ARMS IN OPPOSITE DIRECTIONS, BOTH RED BEFORE AND BOTH GREEN AFTER, MEASURED ON TWO BINARIES 2026-08-27. RPC_T1 is the NEGATIVE half and the main discriminator: workspace A's child is parked on a sentinel row and must STILL BE THERE after a refresh issued inside workspace B -- under the defect the refresh drove A's child off it. RPC_T2 is the POSITIVE half: workspace B's own child must have FOLLOWED B's parent -- under the defect B's child was never touched at all and sat where it was parked. BOTH ARMS ARE NEEDED because 'the wrong one moved' and 'the right one did not' are different failures, and a half-fix that stopped touching A without starting to drive B would show T1 green and T2 red. ADDRESSING IS BY ENGINE SLOT AND NEVER BY NAME, AND THAT IS LOAD-BEARING: SELECT <name> is itself unscoped -- the same defect wearing a different verb -- so a name-addressed arm could not say which table it read, and it would silently re-point the day R129 sec 6.2 lands. GUARDS RPC_G0a/G0b prove each fixture on its own before any workspace exists; RPC_G1a/G1b prove the two directories landed in the slots the arms address (these go RED under a REPLACING open, which is the correct reading -- the arrangement would not exist); RPC_G1c proves the sentinel park; RPC_G2 proves the parent is on the key the child must follow, without which the child's destination is undefined. IF ANY GUARD READS .F., TREAT BOTH ARMS AS UNPROVEN RATHER THAN AS FAILING. FIXTURES ARE BUILT, NOT BORROWED, and that was a correction: an attempt to read the shipped dbf/x64 fixtures with a classic-DBF parser reported eight BLANK records, because those files carry version byte 0x64 -- this project's own 64-bit header -- and the extended block was consumed as two bogus field descriptors. An empty result is not a measurement, and an arm built on 'x64's BUILDING is empty' would have been fiction. THE RUN ENUMERATED THE FIX SURFACE THAT READING HAD MISSED: distinct ledger tags showed REL add parent and REL add child crossing as well, so the fix covers ELEVEN sites and not the two the first reading found -- and a grep AFTER scoping the six the spec drives found FIVE MORE on REPORTING paths (REL matchcount parent/child, REL preview child, REL enum parent/child) which are THE COUNT DISCIPLINE and WHICH THIS SPEC DOES NOT COVER; a future edit could unscope any of the five and this suite would stay green. ALSO NOT COVERED AND NOT FIXED: REL LIST ALL resolves through build_open_area_index_ci(), a whole MAP on the same unscoped primitive, so a tree listing can still walk into another workspace. A SECOND FINDING CAME OUT OF THE FIXTURE PHASE AND CORRECTS THIS FILE'S OWN PRIOR TEXT: the ledger fired with 'ws 1 area 0, ws 1 area 2' -- BOTH IN DEFAULT -- because CREATE opens a second same-named table with NO auto-rename, unlike USE. So the claim recorded here that the ledger is 'STRUCTURALLY ZERO -- not untested, unreachable -- until two workspaces can be open at once' is FALSE and has been since before R128. Those two in-workspace hits still print after the fix, deliberately: the scoped resolver drops the cross-workspace hits, which were never ambiguity but this defect, and keeps the in-workspace residue, which is the number R112 sec 6a's measured zero is actually about. Residue: two superseded catalog rows per run (D10.1 mint, D10.3 retirement). Explicit-run until soaked, then promote.",
        false,
        true  // AIF-078 L2: mints catalog rows -- bracket it (OPEN..AS x2)
    },
    {
        "WSLADDER",
        "workspace_identity_ladder.dts",
        "WORKSPACE IDENTITY LADDER: a workspace is born durable, and can die durable (AIF-078 D10.1/D10.2/D10.3, 2026-08-23). WSL_T4 IS THE DISCRIMINATOR and it is one line: destroy WSLADR1, create WSLADR1 again, and the second WS_ID must be GREATER than the first. That can only pass if retirement actually reached the catalog -- if WORKSPACE DESTROY silently no-ops, supersedes the wrong row, or writes a flag that does not stick, the name still has a live chain, the second NEW ADOPTS it, and the two ids are EQUAL. It separates a real retirement from a cheerful message, which is the defect shape this house keeps finding. ASSERTIONS READ THE CATALOG TABLE, not the console: WORKSPACES.dbf is an ordinary x64 table -- the map drawn in the same ink as the territory -- so the spec opens it and compares FIELDS, per the FIELDMGR_APPEND doctrine that a spec asserting SHAPE passes green on a blanked table. WSL_T1/T2/T3 read the birth row itself: FMT 'BIRTH 1' (self-describing rather than inferred), SIZE_B 0 (no payload), PREV_ID 0 (it IS the chain root, which is what D10.2 makes identity). WSL_T5 reads the RETIRED row and finds it still present and flagged SUPERSEDED -- retirement is supersession, not deletion, so a destroyed workspace leaves a record rather than a hole, and SUPERSEDED keeps ONE meaning ('no longer the current state of this name') whether a newer save replaced it or nothing did. WSL_T6/T7 are the refusal arms and neither claims anything is absent: USE_AGAIN established over three cuts that no marker in this language can assert emptiness and that an ERRORED marker PRINTS NOTHING rather than going red, so both ask the answerable question instead -- did the KNOWN OCCUPANT SURVIVE. T6: DEFAULT refuses destruction (invariant I1 needs it to outlive every other workspace) and its sentinel still reads. T7: a workspace still holding an area refuses, and the area is still readable -- destroy does not cascade, so it can never be the thing that silently orphaned an open area. NOT COVERED, stated rather than implied: ADOPTION ACROSS A PROCESS BOUNDARY. WORKSPACE NEW refuses a duplicate name within a session, so one process cannot ask a second NEW to adopt. It was proven by hand instead (2026-08-23, build 05:27:07: two datarun processes, 'WS_ID 110' then 'WS_ID 110' + ADOPTED), and a two-process fixture is the chartered follow-up; this spec does not claim it. GUARDS: if any WSL_G* reds, treat every WSL_T* as UNPROVEN -- the catalog predicates depend on locating the right row, and the refusal arms depend on a sentinel actually having been written. WSL_G4/G5 EXIST BECAUSE THE FIRST RUN NEEDED THEM: the fixture wrote APPEND BLANK, which this shell does not take -- BLANK falls through as an unrecognized argument, APPEND prints its usage, nothing is appended, and REPLACE reports 'no current record'. CORRECTED 2026-09-05: THIS SHELL NOW TAKES IT, and the sentence before this one is left standing because it was true of every build up to that date. cli::preprocess_for_dispatch rewrites APPEND BLANK to APPEND_BLANK, runtime-proven the same day (COUNT 0 -> APPEND BLANK -> COUNT 1, on a build 4 minutes newer than the source). WHAT DOES NOT CHANGE IS WHY G4/G5 EXIST. The lesson was never 'this shell lacks a verb' -- it was that the spec guarded its catalog reads and not its sentinel WRITES, so a fixture failure wore a verb failure's clothes and would have been a FALSE GREEN had the unwritten field compared equal. That holds for every unguarded input regardless of which verbs work. THE HAZARD ALSO RECURRED AFTER BEING WRITTEN HERE, on 2026-09-05, to an author who had read this entry: cmd_append_blank.cpp's own usage block said APPEND BLANK was 'the friendly command spelling when routed by the dispatcher' and nothing routed it -- a conditional whose condition was false, filed next to the code, out-arguing a correct warning filed here. A warning filed somewhere true does not outrank a falsehood filed somewhere obvious, and that is the transferable half of this paragraph. Both sentinel tables were created EMPTY, and WSL_T6 and WSL_T7 went RED while the verb under test had behaved perfectly, printing both refusals exactly as designed. A FIXTURE failure wearing a VERB failure's clothes -- and had the unwritten field happened to compare equal it would have been a FALSE GREEN instead. The spec had guarded its catalog reads and not its sentinel writes, the same omission WSMULTI's WSM_G4 was added to close: guard every input an arm reads, not only the interesting ones. This verb is also where xbase::workspace::destroy() finally gets a call site: defined, correct, and CALLED BY NOTHING since stage 3, the fifth AIF-079 instance this lane catalogued and the first it closed. Self-bootstrapping WSLDEF/WSLOCC in SANDBOX, erased at the end; leaves retired catalog rows behind BY DESIGN -- that is the history D10.3 keeps and what WSL_T5 reads. Explicit-run until soaked, then promote to default. PROMOTED to the default suite 2026-08-24, ON A STEWARD RULING ABOUT ITS COST AND AFTER THAT COST WAS ACTUALLY MEASURED. This spec was held back longer than any other in this lane because it carries the most catalog residue of any spec -- minting and retiring WS_IDs IS its subject matter -- and the residue question was open. It was framed as a disk question and that framing was wrong. MEASURED 2026-08-24 by parsing WORKSPACES.dbf at record boundaries: 150 rows, ZERO deleted-flagged, 132 SUPERSEDED, 18 live. SNAPSHOT is a memo field and WORKSPACES.dtx is 2.74 MB against a 104 KB table, so the worry was that each residue row drags a snapshot with it -- IT DOES NOT. 110 of 150 rows carry a memo pointer and ZERO of the 39 workspace-spec rows do. Residue is 703 bytes a row: one REGRESSION CURATED SUITE costs 4,921 bytes of DBF and 0 bytes of memo, so a thousand runs is 4.7 MB. The steward accepted that cost. WHAT THE MEASUREMENT FOUND INSTEAD, and it is why this spec is safe to promote while others would not be: eighteen rows are SUPERSEDED=0, i.e. LIVE HEADS, and thirteen of those are test and probe fixtures that were never retired (goneprobe, goneprobe2, partialprobe, ls_probe, ls_idxprobe, cycle_from_ram, v3_regress, sess_regress, wm_regress, minidb_regress, minidb_sidecar, ram_hydrate_src, LADDERTEST). A spec that mints a name which already has a live row does not get a fresh workspace -- IT ADOPTS, inheriting whatever the previous run left there, which is history-dependence wearing a green suit. THIS SPEC RETIRES EVERYTHING IT MINTS and WSL_T4 is the arm that proves it: destroy WSLADR1, create it again, second WS_ID must be GREATER. That arm cannot pass if a live row survived. So the property promotion actually requires is the property this spec already asserts about itself. NOTE THE ONE ROW IT LEAVES LIVE: LADDERTEST (rec 110) is a live head in the catalog today and this spec does not create it -- it predates the lane and is listed above as one of the thirteen. It is not this spec's residue and is not this spec's to clean up; it is named here so a reader counting LADDER-ish rows does not attribute it to this file. A WORKSPACE PURGE verb was ruled in on the same day and is designed separately (claude/AIF078_DESIGN_WORKSPACE_PURGE.md); when it exists the thirteen live heads are what it should be pointed at first, NOT this spec's superseded rows, which are the history D10.3 exists to keep. VERIFIED IN-SUITE 2026-08-24, and it CORRECTS THE ARITHMETIC ABOVE. Promoted, then run inside REGRESSION CURATED SUITE on the same build. All seven WSL_T* arms and all five WSL_G* guards read .T.; WSL_T4 saw WS_ID 156 retired and 157 minted, greater as required. Order-independence is demonstrated rather than assumed: this spec's own opening teardown printed 'WORKSPACE DESTROY: no such workspace: WSLADR1' -- the previous run's names had been properly retired, so it started from a clean slate INSIDE a suite that had already run fourteen specs ahead of it. THE PER-RUN COST IS NOT 7 ROWS, IT IS 10. The 4,921-byte figure above was measured BEFORE this promotion and is the pre-promotion number; this spec mints three of its own (WSLADR1 twice, because WSL_T4 destroys and re-creates it, plus WSLADR2). Measured on the promoting run: the catalog went 150 -> 160 rows, WS_IDs 151-160, of which 156/157/158 are this spec's. So one REGRESSION CURATED SUITE now costs 10 rows = 7,030 bytes of DBF and still 0 bytes of memo, and a thousand runs is 6.7 MB. Recorded as a correction rather than by editing the 4,921 away, because both numbers are true of the moment they describe and a summary that silently retunes its own measurements is the defect this house keeps finding one layer up. SUPERSEDED 2026-08-29 BY THE L2 CATALOG BRACKET, and the clause above is LEFT STANDING because it was true when it was written. These rows no longer land in WORKSPACES.dbf at all. A spec flagged mints_catalog runs inside CatalogBracket, which re-points the WORKSPACES slot at a per-run scratch root and restores it from a destructor; it sits in run_regression_script, the ONE place any spec is run, so an EXPLICIT single-spec run is bracketed exactly as REGRESSION CURATED SUITE is. MEASURED ON THE 2026-08-29 PROMOTING RUN: this spec's rows went to data/tmp/wscat_run_81, 3 of them -- exactly the three this entry already claims (WSLADR1 twice, WSLADR2 once) -- and the L3 isolation arm read the PRODUCTION catalog at 264 rows BOTH BEFORE AND AFTER the suite. THE MINT COUNT DID NOT CHANGE AND WAS NEVER WRONG -- what changed is WHERE IT LANDS, and that is the whole correction. The four bracketed default-suite specs still mint exactly TEN rows between them (WORKSPACE_SCOPE 2, WSMULTI 3, WSLADDER 3, RELSCOPE2 2), the same ten the L2 comment in this file measured as 252 -> 262 on 2026-08-28 -- so the per-spec numbers corroborate rather than contradict. What is void is every projection built on top of them: a row count per run cannot be multiplied into megabytes of a durable catalog that is not being written. The cost is a throwaway directory under the gitignored TMP slot. MWXSHAKE joined the suite the same day at 16 rows, so the suite now mints 26 per run and the production total still did not move. BOTH BYTE FIGURES ABOVE ARE THEREFORE VOID AS DURABLE-CATALOG COSTS: 4,921 bytes, 7,030 bytes, 4.7 MB and 6.7 MB all described growth in WORKSPACES.dbf, and WORKSPACES.dbf no longer grows on a regression run. The ROW counts they were computed from stand. Kept rather than deleted for the reason the sentence before this one gives: they are true of the moment they describe, and this is the third time this entry has been corrected by measuring instead of inheriting.",
        true,
        true,  // AIF-078 L2: mints catalog rows -- bracket it
        RegressionValidator::WorkspaceMarkersV1
    },
    {
        "WSPURGE",
        "workspace_purge_regression.dts",
        "WORKSPACE DELETE (spelled PURGE until 2026-08-24; the alias is still accepted and PG_T5 keeps it exercised): catalog rows are FLAGGED, never packed (AIF-078, steward ruling 2026-08-24 \"A -- flag, never pack\"; design claude/AIF078_DESIGN_WORKSPACE_PURGE.md). THE VERB WAS RENAMED BECAUSE THE OWNER READ ITS OUTPUT: \"how could you ever locate a purged row, it is gone forever, delete is a flag and that means the row still exists just ignored.\" Correct -- the verb sets the delete flag and SUPERSEDED and the row stays on disk PERMANENTLY, which is the whole design since max(WS_ID)+1 needs those rows COUNTED. The name promised removal and the code guaranteed the opposite; in xBase the pair is exact, DELETE flags and PACK removes. The name misled the OWNER reading output written by its own author, which is the proof that a name reaches further than any definition beneath it. The spec file and this spec id keep the WSPURGE spelling deliberately -- a spec id is an allocated identifier with run history behind it. PG_T5 IS A FIELD-VALUE MARKER, NOT A COMMAND RUN: its first draft was the WORKSPACE PURGE line plus a comment naming itself PG_T5, asserting nothing, so a dead alias would have printed an error and left the spec all green -- the FIELDMGR_APPEND defect committed inside the arm written to prevent it, caught before it ran. PG_T1 IS THE DISCRIMINATOR and it exists because WS_ID allocation is max(WS_ID)+1 DERIVED by scanning surviving rows -- nothing persists a high-water mark. Physically remove the newest rows and the next WORKSPACE NEW re-mints an id a purged workspace already used; D10.2 makes the chain-root WS_ID the DURABLE IDENTITY, so that is two workspaces sharing one identity across time, R5 on the time axis, undetectable after the fact. The fixture arranges the trap on purpose: WSPRG1 is minted, retired, minted and retired again so its two rows are the two HIGHEST in the catalog, both are purged, and then a NEW name must mint ABOVE the highest purged id. Pack, and PG_T1 reads .F. PG_T2/PG_T3 ARE A PAIR because ruling A has two halves and a row is WORSE OFF if only one lands: the delete flag hides the row, SUPERSEDED=1 stops scan_catalog ELECTING it live -- and that scan does not filter deleted rows, it elects on WS_NAME plus SUPERSEDED alone, so a flag-only purge would leave a row invisible to the user and still adoptable by the next NEW, the AIF-118 shape exactly. PG_T2 reads the purged row with SET DELETED OFF and asserts SUPERSEDED=1. PG_T3 WAS WRITTEN TO SHOW THE ROW GOES AWAY UNDER SET DELETED ON AND INVERTED ON ITS FIRST RUN, 2026-08-24 -- which is the most valuable thing this spec has produced. LOCATE printed 'Located.' and moved the cursor onto the purged row with the shell reporting 'Deleted visibility: HIDE (ON)' one line earlier: a DELETE-FLAGGED RECORD IS STILL REACHED BY LOCATE. The flag itself landed -- purge_durable_workspace re-reads isDeleted() from the record before counting a row done and refuses to continue if it is false, and the verb reported both rows purged -- so this is LOCATE not consulting the setting, not a write that failed. WHAT IT CORRECTS: the delete flag is NOT what protects the catalog. SUPERSEDED is. The flag's value is that scan_catalog still COUNTS the row, which is exactly what preserves the high-water mark PG_T1 asserts. Hiding was assumed rather than measured, in the design and in this spec's own header, and the assumption was wrong. PG_T3 is now a TRIPWIRE recording the measured behaviour, with PG_T3B reading the protection that actually holds off the same row in the same breath; if PG_T3 ever reads .F. again, LOCATE has GAINED delete-filtering and the arm should be repointed deliberately rather than allowed to retune itself (the IDXSTALE precedent). THE TRIPWIRE FIRED THE SAME DAY AND HAS BEEN REPOINTED DELIBERATELY. AIF-123 found the cause: filter::visible() -- the ONE gate LIST, COUNT, SMARTLIST, LOCATE, FIND, SCAN, EXPORT and logical_nav all ask, twelve callers -- applied SET FILTER and FOR and NEVER consulted SET DELETED. Not a LOCATE defect at all; LOCATE was behaving like every other caller of a gate with a missing rung. The rung had been absent since 06ba79e93 (2025-08-16), which rewrote LIST, replaced its Settings::deletedOn() read with a per-command flag, and PRESERVED THE DEFAULT WHILE SEVERING THE CONTROL -- so nothing changed on the path anyone ran and nothing could go red, for fourteen months. With the rung restored LOCATE reports 'Not Located.' and PG_T3 is INVERTED to assert that. PG_T3B is REPURPOSED rather than deleted: it used to read SUPERSEDED off the row LOCATE landed on, and with no landing it was reading a stale cursor and would have gone red for a reason unrelated to its own name; it now carries the OTHER HALF, that SET DELETED OFF still reaches the row. Both-halves is the point -- 'hidden under ON' asserts nothing without 'visible under OFF' beside it, because a build that hides unconditionally passes the first and fails the second. See SDVIS, which is built entirely on that principle. PG_T4 IS THE REFUSAL ARM AND IT GUARDS A RULE THAT CHANGED BETWEEN DESIGN AND CODE: the design said PURGE would refuse any name with a LIVE catalog row and send the caller to DESTROY first, until DESTROY's dispatch was actually read -- it resolves its target through resolve_workspace_token(), the RUNTIME registry, and answers 'no such workspace' for anything not currently declared. A catalog-only live head (the thirteen the 2026-08-24 census found: goneprobe, ls_probe, wm_regress and ten others) would have been reachable by NEITHER verb. The clause would have fenced off the exact rows the verb was ruled in to deal with -- the same mistake as calling workarea_util 'a shared home' before checking the second consumer could link it. What is refused instead is a workspace DECLARED IN THIS SESSION, whose identity must not be yanked out from under it. PG_G2 DELIBERATELY DOES NOT USE RECCOUNT(): USE_AGAIN measured that RECNO()/FOUND() render EMPTY in a '?' marker, RECCOUNT() serves compile_predicate rather than the marker path, and a marker that errors prints nothing rather than going red -- so that guard would have vanished from the suite while the count still read full. Every marker is a FIELD-VALUE comparison against WORKSPACES.dbf per the FIELDMGR_APPEND doctrine. Leaves its own rows behind flagged and superseded BY DESIGN: the file never shrinks, which is what ruling A chose, and the honest cost is 4 rows per run. SUPERSEDED 2026-08-29 BY THE L2 CATALOG BRACKET, and the clause above is LEFT STANDING because it was true when it was written. These rows no longer land in WORKSPACES.dbf at all. A spec flagged mints_catalog runs inside CatalogBracket, which re-points the WORKSPACES slot at a per-run scratch root and restores it from a destructor; it sits in run_regression_script, the ONE place any spec is run, so an EXPLICIT single-spec run is bracketed exactly as REGRESSION CURATED SUITE is. This spec is flagged mints_catalog and is EXPLICIT-RUN, so it is bracketed on the same code path -- but it was NOT run on 2026-08-29 and its 4 is therefore NOT RE-MEASURED, stated rather than assumed. What is established is the DESTINATION, which follows from the flag plus the bracket's placement and needs no run of this spec to be true: whatever it mints goes to a per-run scratch root, and 'the file never shrinks' now describes a throwaway file. Re-measure the 4 when this spec is next run. NOT COVERED, stated rather than implied: that a purged row is genuinely delete-FLAGGED as opposed to merely hidden -- DELETED() is a predicate-path function, not a marker-path one, so PG_T3 proves reachability rather than the flag byte; a unit fixture over DbArea::isDeleted() is the honest home for that claim. RE-PURGE IS IDEMPOTENT AND IS NOW REPORTED AS SUCH, which this spec's own SECOND run exposed: the fixture uses stable names, so run two found run one's rows still carrying WSPRG1 and re-purged them, and the verb announced 'Purged 4 row(s), WS_ID 161,162,165,166' when only 165 and 166 had moved. The outcome was correct -- setting SUPERSEDED on a superseded row and re-flagging a flagged one changes nothing -- but the COUNT was not, and left alone every run would report a larger number for the same work: 2, then 4, then 6, with nothing saying why. WORKSPACE WRITEBACK's rule pointed at a different loop -- a count is a fact about a loop until something declares what it SHOULD be. The verb now reads each row's state before touching it and reports transitioned and already-purged rows separately. NOT ASSERTED BY AN ARM, stated rather than implied: no marker reads those counts, because markers are field-value comparisons and counts are console text; the idempotence is visible in the transcript and verified by reading it, the IDXDIFF precedent. Explicit-run until soaked.",
        false,
        true  // AIF-078 L2: mints catalog rows -- bracket it (NEW x6; WSPRG4 is
              // minted twice by the 2026-09-06 adopt-then-DESTROY arm, and the
              // second is an ADOPTION that writes no row)
    },
    {
        "SDVIS",
        "set_deleted_visibility.dts",
        "SET DELETED VISIBILITY: the setting decides whether delete-flagged but unpurged rows are visible to displays and searches (AIF-123; restoration of a rung lost 2025-08-16). BOTH HALVES ARE ASSERTED AND THE **OFF** HALF IS THE DISCRIMINATOR. A spec that only asserts 'SET DELETED ON hides the row' passes green on a build that hides deleted rows UNCONDITIONALLY -- which is precisely the build 06ba79e93 (2025-08-16) produced and precisely what shipped for the next fourteen months. That commit rewrote LIST and replaced its Settings::deletedOn() read with a per-command flag; 523a85e54 the same day pruned the .sav still carrying the old line, after which NOTHING in the tree called Settings::deletedOn(). THE REWRITE PRESERVED THE DEFAULT AND SEVERED THE CONTROL: LIST still hid deleted rows, so no behaviour changed on the path anyone ran and nothing could go red. The only way to observe the loss is to CHANGE THE SETTING AND NOTICE NOTHING CHANGES, which is absence proven by contrast -- the same doctrine FIELDMGR_APPEND paid for, in a new place. THE FIX IS ONE RUNG IN ONE GATE: filter::visible() (filter_registry.cpp) is what LIST, COUNT, SMARTLIST, LOCATE, FIND, SCAN, EXPORT and logical_nav (first/next/prev/last -- NOT SKIP or GO, which was the error corrected by R121) all ask, twelve callers, and it applied SET FILTER and FOR and never consulted SET DELETED. Two comments asserted the rung was there -- logical_nav.hpp:19 named filter::visible() as the enforcer, scan_selector.cpp called its helper 'filter + deleted policy' -- so a reader checking found two affirmations and no code. A third was counted at the time -- foxpro_go.hpp -- and withdrawn 2026-08-24: that file is unreviewed generated prose, not a spec, and it contradicts itself on the point it was cited for. PRECEDENCE, RULED BY THE STEWARD 2026-08-24: an explicit clause beats the session default, so the gate takes a DeletedPolicy and callers carrying a clause pass CallerHandles. SD_ON_T6 IS THE ARM THAT MATTERS MOST and it exists because the owner asked about cmd_delete.cpp before this was committed: RECALL's entire purpose is delete-flagged rows, so a gate reaching it would hide every row RECALL is for and the verb would report success over an empty selection. It does not, because all four of cmd_recall's selection paths set deleted_mode=OnlyDeleted; the arm locks that in rather than trusting it. GO AND SKIP ARE THE ARMS, NOT LIST AND COUNT: markers are FIELD-VALUE comparisons per FIELDMGR_APPEND and GO/SKIP always land the cursor on a readable record, while LIST and COUNT report through console text no marker can read -- their behaviour is visible in the transcript and is NOT claimed by an arm (the IDXDIFF precedent). GO AND SKIP WERE RULED SEPARATELY ON 2026-08-24 BY R121 -- ADDRESSING IS ABSOLUTE, TRAVERSAL IS FILTERED. GO <n> names a record and lands on it under any setting, because a GO that skipped forward could not reach the record it names and would close the only route onto a flagged row for a single RECALL; SKIP, TOP and BOTTOM name a position in a SET and now walk the visible one. The single defect was navsel::resolve_mode choosing the logical view by asking only whether a SET FILTER was active. Ruled on principle: an earlier version of this entry cited include/foxpro_go.hpp as canon for the opposite, and that file turned out to be unreviewed generated prose that contradicts itself -- the citation was the steward's and is withdrawn. NOT SEPARATED, stated rather than implied: if the SD_ON_* arms red, either the flag never landed on record 2 or the setting is not consulted -- both make the row reachable under ON and this spec cannot tell them apart; the honest home for 'is the flag byte set' is a unit fixture over DbArea::isDeleted(). EXPECTED SIDE EFFECT ON WSPURGE: PG_T3 is a TRIPWIRE recording that LOCATE reached a purged row under SET DELETED ON, and this fix makes it read .F. That is the tripwire doing its job. Repoint it deliberately per its own instruction (the IDXSTALE precedent); do not let it retune itself. Disposable table, rebuilt every run, leaves nothing behind. Explicit-run until soaked.",
        false
    },
    {
        "RELSCOPE2",
        "relation_workspace_scope.dts",
        "THE RELATION STORE IS WORKSPACE-SCOPED (AIF-078 I1.2, 2026-08-23). Until this landed the relation graph was ONE process-global map, and cmd_workspace.cpp said so under a comment headed 'KNOWN OVER-REACH, STATED RATHER THAN HIDDEN': a scoped close had to clear EVERY relation, because leaving an edge pointing into an area it had just emptied is the dangling-parent shape and a dangling relation is worse than an over-eager clear. It PRINTED the cost when it could bite -- 'relations are cleared GLOBALLY ... (AIF-078 stage 3 limitation)' -- and it named its own fix. Both arms here FAIL against that implementation and PASS against the partitioned store; delete the partition and both go red. RS_T1: REL CLEAR ALL issued inside RSWSA leaves RSWSB's relation driving its child. RS_T2: a SCOPED WORKSPACE CLOSE of RSWSA does the same. ASSERTED BY FIELD VALUE, never console text: a relation's observable effect is refresh-driven slaving, so each arm moves RSWSB's parent to a DIFFERENT key, refreshes, and reads the CHILD's label -- if the relation survived the child follows and the label CHANGES; if it was collateral damage the child sits still. The two arms deliberately target different rows (B_BETA then back to B_ALPHA) because a spec that re-asserts the value it already saw proves nothing. NOTHING HERE ASSERTS RSWSA'S RELATIONS ARE GONE: no marker in this language can assert absence (USE_AGAIN, three cuts) and an errored marker PRINTS NOTHING rather than going red, so absence is proven by contrast -- and survival is the half that matters anyway, because the defect was never 'clears too little'. GUARDS: RS_G0 the fixture, RS_G1 THE RELATION WAS LIVE BEFORE THE ACT UNDER TEST -- without it an arm reading an unchanged label cannot tell 'survived' from 'never worked' -- and RS_G2 the other workspace's relation was actually rebuilt before the close. If any guard reds, treat both arms as UNPROVEN. RECORDED NOT FIXED: current_parent_override() in set_relations.cpp is still ONE global rather than per workspace; it is the REL parent shorthand and not the graph, so it does not affect these arms, but it is the next workspace-blind piece of relation state and should not be found by surprise. ALSO IN I1.2 and not covered here: set_current_handle() now REJECTS 0 at the API (D9 sec 4 item 4) -- harmless against a flat map, load-bearing against a partitioned one, since a stray 0 would drop a whole workspace's relations into the reserved 'no such workspace' bucket. Self-bootstrapping RSAP/RSAC/RSBP/RSBC in SANDBOX, erased at the end; both workspaces destroyed in teardown (D10.3). CORRECTED 2026-08-23, MEASURED: the clause that used to end here read so no catalog rows accumulate, and that is FALSE. D10.3 retirement is SUPERSESSION, not deletion -- WORKSPACE DESTROY prints History kept: every row in the chain is still there and still readable, a destroyed workspace leaves a record, not a hole. What teardown guarantees is that the NAME HAS NO LIVE ROW, so a later WORKSPACE NEW mints fresh rather than adopting; the rows themselves remain and this spec adds more on every run. Measured by parsing WORKSPACES.dbf at record boundaries: 143 rows, ZERO deleted-flagged, of which 28 are workspace-spec residue (RSWSA 4, RSWSB 4, WSLADR1 8, WSCHILD 3, WSPARENT 3, WSALPHA 2, WSBETA 2, WSGAMMA 2). The claim was inherited from this summary and repeated without measuring it, which is the defect this house keeps finding one layer up. SUPERSEDED 2026-08-29 BY THE L2 CATALOG BRACKET, and the clause above is LEFT STANDING because it was true when it was written. These rows no longer land in WORKSPACES.dbf at all. A spec flagged mints_catalog runs inside CatalogBracket, which re-points the WORKSPACES slot at a per-run scratch root and restores it from a destructor; it sits in run_regression_script, the ONE place any spec is run, so an EXPLICIT single-spec run is bracketed exactly as REGRESSION CURATED SUITE is. MEASURED ON THE 2026-08-29 PROMOTING RUN: this spec's rows went to data/tmp/wscat_run_82, 2 of them, and the L3 isolation arm read the PRODUCTION catalog at 264 rows BOTH BEFORE AND AFTER the suite. The residue census above (RSWSA 4, RSWSB 4, WSLADR1 8 and the rest) is therefore a HISTORICAL reading of a file these specs have stopped adding to; it is left standing as the record of what unbracketed running cost. THE MINT COUNT DID NOT CHANGE AND WAS NEVER WRONG -- what changed is WHERE IT LANDS, and that is the whole correction. The four bracketed default-suite specs still mint exactly TEN rows between them (WORKSPACE_SCOPE 2, WSMULTI 3, WSLADDER 3, RELSCOPE2 2), the same ten the L2 comment in this file measured as 252 -> 262 on 2026-08-28 -- so the per-spec numbers corroborate rather than contradict. What is void is every projection built on top of them: a row count per run cannot be multiplied into megabytes of a durable catalog that is not being written. The cost is a throwaway directory under the gitignored TMP slot. MWXSHAKE joined the suite the same day at 16 rows, so the suite now mints 26 per run and the production total still did not move. PROMOTED to the default suite 2026-08-23. The soak was the AIF-078 slot-lane step 1 lift, which MOVED the code this spec covers -- find_free_area_for_workspace left cmd_use.cpp for workarea_util and took its engine and membership table as arguments -- and both arms read green afterward. THE REASON FOR PROMOTION IS A MEASURED COVERAGE HOLE, not the soak alone: REGRESSION CURATED SUITE CANNOT REACH IN FREE. A grep of the whole .dts corpus finds the phrase in exactly two files, this one and the other of this pair, and both were explicit-run -- so a change to the free-slot allocator could pass the entire default suite and say nothing about the policy. That is what happened on 2026-08-23: ALL ran ten specs green over a commit that rewrote the allocator, and the allocator was not exercised once. This is also the only spec that runs IN FREE with TWO WORKSPACES OPEN AT ONCE, which is the arrangement the scoping exists for and which USE_ARGS cannot reach: measured 2026-08-23, RSWSA took engine areas 0 and 1 and RSWSB, starting with no members and so having no run to grow, took the lowest free slot 2 and then grew contiguously to 3.",
        true,
        true,  // AIF-078 L2: mints catalog rows -- bracket it
        RegressionValidator::WorkspaceMarkersV1
    },
    {
        "MWXSHAKE",
        "workspace_minidb_multi_shakedown.dts",
        "MULTI-WORKSPACE AND MINIDB IN ONE FILE, ON PURPOSE (AIF-078 + AIF-070, written 2026-08-28). THE TWO LANES ARE NOT INDEPENDENT: a MINIDB container carries a POSTURE, a posture is a picture of a WORKSPACE, and the interesting failures live where they meet -- a container hydrated into RAM lands its tables in whatever workspace is current, at slots the posture does not control. A spec exercising either alone cannot reach that seam. THE MARKER COUNT IS DERIVED, NOT DECLARED: count the lines whose marker prefix is MWX_ (guards MWX_G*, arms MWX_T1..N contiguous) and read the run against THAT. A number written here is a SECOND DECLARATION and this one already drifted -- it said 35 / 11 guards / 24 arms while the file held 40 / 14 / 26, because section 5B was added and the count beside it was not. COUNT THEM FIRST: an errored marker prints NOTHING rather than going red, so one short of the derived count is a FAILURE wearing a clean transcript. If any MWX_G* reads .F., every arm below it is UNPROVEN rather than failing. EVERY POST-LOAD ASSERTION ADDRESSES BY NAME, NEVER BY SLOT, and that is the direct lesson of 2026-08-28: R130 makes a posture's AREA numbers KEYS rather than addresses, the load prints so, and four specs carried slot-addressed arms that produced FALSE GREENS the moment their fixtures shrank -- because a marker over a CLOSED area does not error, it prints a verdict whose polarity depends on the OPERATOR ((SID >= 1) reads .T. over nothing, (SO_ID = 6) reads .F.). See claude/FINDING_MARKER_OVER_A_CLOSED_AREA_PICKS_A_SIDE.md. MULTI-WORKSPACE COVERAGE: SWITCH-then-open membership (an area joins whichever workspace is CURRENT when it is OPENED, never open-then-assign); UNDER nesting; OPEN <dir> AS <name>, which overrides the directory leaf and is itself a MINTING form; additive re-entry proven by a PARKED CURSOR SURVIVING rather than by a count a re-open could fake; scoped CLOSE with the other workspace's area still readable as the discriminator; and ONE FILE OPEN IN TWO WORKSPACES, the case a global registry cannot represent -- MWXSHARE exists in both fixture directories under the same name with different labels, so the arm can say which copy it read. The R112 ambiguity ledger fires there by design ('open in 2 areas ... first-wins is a migration step'); that is the ledger working, not an error. THE IDENTITY LADDER: DESTROY refuses DEFAULT (invariant I1), refuses a workspace still HOLDING AREAS, and refuses a parent with a CHILD -- three refusals, none of them cascading, each read by asking whether the KNOWN OCCUPANT SURVIVED rather than by claiming absence. MWX_T9 IS THE DISCRIMINATOR and it is one line of meaning: destroy a name, create it again, second WS_ID must be GREATER. If DESTROY silently no-ops or writes a flag that does not stick, the name keeps a live chain, the second NEW ADOPTS, and the ids are EQUAL. DELETE flags and never packs -- there is deliberately no WORKSPACE PACK because max(WS_ID)+1 is DERIVED from surviving rows, so deleted rows must keep being COUNTED or the next NEW inherits a deleted workspace's identity. PURGE is a retained alias whose name is wrong (in xBase DELETE flags, PACK removes) and MWX_T12 asserts it still reaches the verb rather than assuming it. DELETE refuses a workspace DECLARED IN THIS SESSION. MINIDB COVERAGE: SAVE <name> MEMO MINIDB stores a CONTAINER whose payload IS the database, against SAVE <name> MEMO which stores a POSTURE with the tables left on disk -- MWX_T23/T24 read FMT off the catalog table to prove the two rows differ on exactly that field, which is the cheapest possible proof they are not one artifact wearing two names. MINIDB implies V3 because the embedded posture must be SELF-LOCATING to survive being re-pointed at RAM. Plain LOAD ... MEMO REFUSES a MINIDB payload BY DESIGN (its tables have no disk home, and standing up empty areas over missing files is the silent-success failure this codebase hunts) and MWX_T14 reads that the session survived the refusal. LOAD ... MEMO RAM hydrates with zero disk reads; the byte counts and per-file oracle compares in the transcript are EXTERNAL measurements and are deliberately NOT claimed by an arm (the IDXDIFF precedent) -- the arms claim the ROWS ARE THERE and the MEMO SURVIVED. A hydrated table is WRITABLE (MWX_T17), and WRITEBACK returns it to real disk where MWX_T18/T19 read it back AFTER the RAM disk is unmounted, which is the only reading that proves the return leg rather than the mount. THE SHORTFALL CONTRACT: LOAD resolves and probes declared members BEFORE closing anything, so a load that cannot complete leaves the session STANDING -- MWX_T20 proves it by reading an UNRELATED open table that must not have moved. PARTIAL opts back into permissive behaviour explicitly. A MISSING INDEX does NOT refuse (MWX_T22): indexes are derived and rebuildable and deliberately outside the probe. SELF-BOOTSTRAPPING AND SELF-ERASING in DBF/SANDBOX; the writeback directory is scratch and is removed at both ends so MWX_G4's 'really removed' reading cannot inherit a previous run's leftovers. Teardown DESTROYs every workspace it declares, so the NAME has no live row and a second run MINTS rather than ADOPTS -- the rows themselves remain, because D10.3 retirement is SUPERSESSION and a destroyed workspace leaves a record, not a hole. Residue is therefore MEASURED AT 16 CATALOG ROWS PER RUN, ALL OF THEM IN A SCRATCH CATALOG, which is why this entry is flagged mints_catalog. "
        "Measured 2026-08-29: the three green runs of the 48-marker version each left 16 rows (wscat_run_73 and wscat_run_78 byte-identical at 12515 bytes with the identical multiset of MWX* names; wscat_run_83, the in-suite run, printing its own WORKSPACE CATALOG as '16 row(s): 6 live, 10 superseded' with every row MWX-named). THE NUMBER IS A DBF HEADER RECORD COUNT, NOT A FIELD PARSE -- an attempt to read WS_NAME out of that file by field offset produced nonsense on the first try, because the X64M metadata block sits INSIDE the descriptor area and shifts every offset after it. CORRECTED BEFORE IT WAS COMMITTED, and recorded rather than quietly retuned: this clause first said FOURTEEN, from 16 minus a 2-row 'baseline' read off wscat_run_77. THERE IS NO BASELINE TO SUBTRACT. The L2 bracket creates a FRESH scratch catalog per bracketed spec, so wscat_run_77 was a DIFFERENT spec's bracket and its 2 rows were never this one's floor -- a number arrived at by arithmetic over two things that were never the same measurement, which is the defect this house keeps finding one layer up. AND THE COST IS NOT WHERE THE OLDER ENTRIES IN THIS FILE SAY IT IS: because of the bracket, this spec adds ZERO rows to the PRODUCTION catalog. The L3 isolation arm read it at 264 rows both before and after the suite on the promoting run. What a REGRESSION CURATED SUITE actually pays is a 16-row scratch catalog directory under data/tmp, which is disk in a scratch tree rather than growth in the durable one. SET ORDER SURVIVAL IS COVERED, section 5B, added and run green 2026-08-28 -- the clause here used to say it was NOT covered and that no spec in the corpus proved it, which was true for about four hours. THE TAG TRAVELS IN THE ARTIFACT: a DTSCHEMA AREA line carries tag=, so the order is part of what SAVE writes and LOAD reads, and nothing else in the corpus reads it back -- losing it would be silent. IT BORROWS A SHIPPED CDX (STUDENTS under DBF/X64) because this file's own fixtures index with INDEX ON, which writes .inx, while SET ORDER TAG wants a CDX. THE DISCRIMINATOR WAS CHOSEN BY MEASURING BOTH CANDIDATES: SID order == physical order for all 200 rows, so SET ORDER TAG SID then TOP lands exactly where an engine that IGNORED the order would land -- an arm that cannot tell two implementations apart. LNAME diverges at BOTH ends and is therefore the one used: physical rec 1 Taylor against LNAME-first Anderson (rec 21), physical rec 200 Davis against LNAME-last Wilson (rec 157). MWX_G6 reads the order LIVE BEFORE THE SAVE; MWX_T25/T26 read both ends after a MEMO V3 round trip; drop the tag anywhere between and the walk goes physical. SECTION 5C IS THAT BUILT-CDX ARM, added 2026-08-29. It builds a four-row fixture whose physical and keyed orders disagree at BOTH ends (ZULU MIKE ALPHA TANGO physical; ALPHA MIKE TANGO ZULU by CLBL), reads the physical ends BEFORE any index exists (G7a/G7b -- without them T27 landing on ALPHA could be where an order-ignoring engine would have landed anyway), then CDX CREATE / CDX ADDTAG CLBL / BUILDLMDB YES / SET ORDER TAG CLBL. THE TAG NAME IS THE KEY: ADDTAG takes a name and no key expression (cmd_cdx.cpp:324-420) and cmd_buildlmdb.cpp:468-480 resolves it later by walking area.fields() for a match. A TAG NAMING NO FIELD WAS ACCEPTED IN SILENCE AND NOW IS NOT. ADDTAG validated NOTHING AT ALL -- it took the name, wrote the tag, and left the resolution to a loop that answers `if (fld < 1) return false;`, printing nothing while only the total is reported, the count discipline again. The clause here used to say that wanted an arm of its own; it got one the same day. cmd_cdx.cpp and cmd_cnx.cpp now refuse ADDTAG on a CLOSED AREA and on a name xfg::resolve_field_index_std cannot resolve -- the STANDARD resolver, the one REPLACE already refuses on (cmd_replace.cpp:822), so ADDTAG and REPLACE now answer 'what is a field name' with the SAME code rather than two that agree by luck. DROPTAG is deliberately NOT checked: dropping a tag that names nothing is how you clean up after the old behaviour. MWX_T31 IS THAT ARM and it is two claims, not one: ADDTAG on a name no field carries is REFUSED, and the table is then READ to prove the refusal CHANGED NOTHING -- a verb that refused after damaging the container would read identically in console text. STILL NOT FIXED, stated so it is not found by surprise: BUILDLMDB and REBUILD keep their OWN private normalizers (cmd_buildlmdb.cpp:475 is a raw textio::ieq with no trim and no descriptor alias; cmd_rebuild.cpp:144 normalize_field_name has no leading trim and no alias), so that is FOUR live declarations of what a field name is, and a tag arriving by any route other than ADDTAG can still be skipped in silence. REBUILD is the worse of the two -- it rebuilds the whole container in ONE backend call and then prints the OK line once per tag and reports ok = tags.size(), so a DEAD TAG IS REPORTED OK AND COUNTED. Its own comment says 'Report once per tag, but rebuild only happened once.' Teardown is one line because ERASE <table> CONFIRM sweeps same-stem sidecars across the DBF, INDEXES and LMDB roots (cmd_erase.cpp:176-205), so table, container and LMDB environment go together and CDX CREATE -- which refuses to overwrite -- finds clean ground next run. "
        "5C ALSO PRODUCED A FALSE GREEN ON ITS FIRST RUN AND THE FIX IS THE ARM: the table was opened to build the index and therefore belonged to DEFAULT, `USE` on a table already open in the current area is a NO-OP FOR MEMBERSHIP, so the workspace created around it held ZERO members and the scoped SAVE wrote an EMPTY posture -- warning twice in console text no marker can read -- while the arms read the copy still open in DEFAULT. Closing first makes the section self-checking: with no live copy anywhere, an empty posture leaves SELECT with nothing to select and the markers vanish, so a SHORT COUNT is the failure signal. PROMOTED TO THE DEFAULT SUITE 2026-08-29 on TWO CONSECUTIVE GREEN RUNS of the 48-marker version against the same engine (wscat_run_73 and wscat_run_78; 17 guards MWX_G0a..G7c, 31 arms MWX_T1..T31, 48 total, derived by grep -c '^? \"MWX_' and not read off the checklist). THE COST IS PAID KNOWINGLY: 16 catalog rows on every REGRESSION CURATED SUITE, measured above, which makes this the most expensive spec in the default suite and is the whole reason the mints_catalog flag exists -- and all 16 land in the per-run SCRATCH catalog, not the production one. THE REASON FOR PROMOTION IS A MEASURED COVERAGE HOLE, NOT THE SOAK ALONE -- the RELSCOPE2 precedent. Before this, the default suite reached ADDTAG through exactly ONE spec (INDEX_X64, twice) and reached the WORKSPACE/MINIDB SEAM through none, so the entire class this file was written for -- a posture crossing into RAM, an index order surviving a round trip, a scoped SAVE writing an EMPTY posture while the arms read a copy still open somewhere else -- could pass REGRESSION CURATED SUITE without being touched once. THE SOAK ITSELF IS THE ARGUMENT: it produced THREE FALSE GREENS in two days, each of a different shape -- a slot-addressed arm over a CLOSED area whose polarity depended on the operator, MWX_T21 reading a REAL open table the verb under test never touched, and 5C's empty posture. NONE OF THE THREE IS FINDABLE BY GREP, which is the case for paying 16 scratch rows a run rather than leaving it explicit-run. Under ALL, read the COUNT first and the verdicts second. VERIFIED IN-SUITE 2026-08-29 ON THE PROMOTING BUILD, which is what promotion actually requires and not the soak alone. Promoted, rebuilt, then run as the SIXTEENTH and last spec of REGRESSION CURATED SUITE: 17 guards and 31 arms all read .T., 48 markers, full count. ORDER-INDEPENDENCE IS DEMONSTRATED RATHER THAN ASSUMED -- it inherited a session from RELSCOPE2, closed it in its own opening WORKSPACE CLOSE, and its teardown block printed 'no such workspace' for every name it destroys, so the previous run's identities had been properly retired and it started from a clean slate. THE NEW ADDTAG GUARD FIRED LIVE IN THAT RUN: 'CDX ADDTAG: field not found: MWXNOSUCH ... Nothing was added.', with MWX_T31 then reading the table to prove the refusal changed nothing. The R112 ambiguity ledger also fired once during fixture creation ('MWXSHARE is open in 2 areas (ws 1 area 1, ws 1 area 3); resolved to area 1'), which is the ledger working as this entry describes and not an error. The L3 catalog-isolation arm read the production catalog at 264 rows both BEFORE and AFTER the suite, so the bracket held over the most catalog-hungry spec now in it. RULE 4 GAINED A SECOND HALF 2026-09-10 AND THREE ARMS PAID FOR IT. This file's read rule said ASSERTIONS ADDRESS BY NAME, NEVER BY SLOT -- adopted after R130 made a posture's AREA numbers keys and four specs produced false greens the moment their fixtures shrank. BY NAME was a complete address only while a bare name was resolved by sweeping every area in the session and taking the lowest that answered. Q8 (closed 2026-08-27) rules that an unqualified name resolves inside the CURRENT workspace and R134 gives the qualified form WS:TABLE, and scoping SELECT to honour that on 2026-09-10 turned five markers here red in one run. NONE OF THE FIVE WAS A REGRESSION IN THE ENGINE. Each was an arm reaching into a workspace it was not standing in, which first-wins had been quietly completing for it. MWX_G1a, MWX_G1b, MWX_T3, MWX_T4 and MWX_T7 are now qualified -- MWXONE:MWXP, MWXTWO:MWXQ, MWXKID:MWXK -- which is a spelling change that makes each arm say what its own name already claimed, and T3 and T7 were additionally passing on RESIDUE: a refused SELECT leaves the current area untouched, so an arm whose previous SELECT happened to land well reads the right field off the wrong reason. MWX_T1 AND MWX_T2 COULD NOT BE FIXED BY SPELLING and were rebuilt. T1 read MWXQ as proof that OPEN ... AS named a workspace, but MWXQ cannot be a member of MWXAS: the directory open's re-entry guard (cmd_workspace.cpp:1509) asks whether the FILE is open ANYWHERE, MWXTWO had opened it twenty lines earlier, so MWXAS is born holding only MWXSHARE and the arm had never touched the thing it was named for. T2 carried a second, independent defect: it documented parking the cursor on a NON-DEFAULT row and then parked with GO 1 over a one-row fixture, so it could not distinguish a surviving park from a re-open. B's MWXSHARE gained a second row, T2 parks at GO 2, and both arms now read MWXAS:MWXSHARE. "
        "MWX_T5 IS LEFT UNCHANGED AND IS ANNOTATED AS UNPROVEN, deliberately, because it needs a ruling and not an edit: its premise is that A's copy of MWXSHARE is already open when B's is added, and this script never opens A's copy at all, while WORKSPACE ADD (cmd_workspace.cpp:5946) searches EVERY area for the path, finds the copy T1 opened into MWXAS, SELECTS it and returns -- so the arm reports .T. for precisely the behaviour it was written to rule out. The duplicate-open guard is GLOBAL in all three verbs that have one (WORKSPACE OPEN, WORKSPACE ADD, USE) and all three were written when there was one workspace. Whether it becomes per-workspace is open and rides with the USE duplicate-open item. THE HEADER MARKER COUNT WAS STALE A FOURTH TIME, reading 40/14/26 against an artifact of 48/17/31 -- this entry has recorded 48 since the 2026-08-29 promotion, so the two declarations had disagreed in the tree for twelve days and the count that is CHECKED was the correct one throughout.",
        true,   // PROMOTED 2026-08-29 -- two green runs of the 48-marker version
        true,  // AIF-078 L2: mints catalog rows -- bracket it (NEW, OPEN..AS, SAVE)
        RegressionValidator::WorkspaceMarkersV1
    },
    {
        "NAV_NATURAL",
        "nav_order_natural_regression.dts",
        "AN ATTACHED CONTAINER IS NOT AN ACTIVE ORDER (AIF-148, written 2026-08-29). orderstate::hasOrder() returns `st && !st->container.empty()` -- it answers IS A CONTAINER ATTACHED. Six sites on the traversal path read it as IS AN ORDER ACTIVE. WORKSPACE OPEN attaches a .cdx to every table it lands and selects NO TAG, so the predicate said true for a table sitting in natural order, and every verb that trusted it went looking for a tag, found none, and returned failure. MEASURED on MCC STUDENTS (200 rows, CDX attached, no tag): TOP, BOTTOM, GO TOP, GO BOTTOM, GO FIRST and GO LAST all printed failed; SKIP printed 'SKIP: at end.' on record 1 and did not move; GO 5 worked. GO <n> survived because R121 already ruled addressing absolute and traversal filtered. SKIP IS THE SEVERITY AND IS WHY THIS SPEC EXISTS: the other six REFUSED, which is a wrong answer a reader can see in a transcript, and SKIP ANSWERED. WHY SIXTY REGISTERED SPECS SAID NOTHING, measured the same day and the more useful half of this entry: (a) 345 markers across the tracked corpus and NOT ONE mentions RECNO -- not laziness, a LANGUAGE LIMIT this house has already recorded four times (cnx_persist_proof, cnx_realtime_buffer_proof, cnx_realtime_index_proof, index_maintenance_failure_proof all say RECNO() RENDERS EMPTY IN A '?' MARKER and STR() does not rescue it), so NO ARM IN THE TREE CAN SAY 'the cursor is at 1'; (b) every navigation line in the corpus is followed by a marker that reads a FIELD, and USE/SELECT/CREATE have already parked the cursor on record 1, so a failed TOP and a working TOP READ IDENTICALLY -- workspace_load_shortfall.dts:149 is the shape exactly, USE STUDENTS / TOP / ? 'L_T4...' + (SID >= 1), green from record 1 and green from record 400; (c) STOP_ON_ERROR is opt-in, so a printed refusal sits above green markers and the run continues. THE COUNTERMEASURE IS STRUCTURAL, NOT DILIGENCE: every arm here PARKS THE CURSOR SOMEWHERE ELSE FIRST with GO <n> and then reads MARK, because an arm that reads row 1 on a table already standing on row 1 cannot fail. NAV_G1 is the load-bearing guard -- it asserts the PARK moved, on a row that is neither first nor last; if GO does not move, every arm below it is meaningless rather than green. THE FIXTURE SORTS BACKWARDS ON PURPOSE: ID descends as the physical order ascends, so natural order and tag order name DIFFERENT rows (natural TOP is ROW1, tag-ascending TOP is ROW6). NAV_T7/T8 ARE THE COUNTERWEIGHT and are the reason that matters -- a fix that forced natural ALWAYS would pass all six failing arms and be exactly as wrong as refusing, so two arms assert the opposite direction on the same fixture. Six arms cover TOP, BOTTOM, SKIP forward, SKIP backward, GO TOP and GO BOTTOM; GO TOP and GO BOTTOM are armed SEPARATELY from bare TOP/BOTTOM because they route differently and failed as their own line in the transcript. MINTS NOTHING, and that is deliberate: the attached-no-tag state is reached with SET INDEX TO (cmd_setindex.cpp:237-239 sets the container and then setActiveTag(A, \"\")), which is the identical state attach_workspace_index leaves behind (cmd_workspace.cpp:1123-1130) without needing a workspace to produce it -- so no catalog bracket is required. SMARTLIST for every transcript dump, never LIST (owner ruling 2026-08-29: 'list is my tool, use smartlist for tests'). NOT COVERED, stated rather than implied: the report sites that read the container predicate where they make an ordering claim -- console text, and no marker in this language can assert it. THOSE FOUR WERE CLOSED LATER THE SAME DAY and one of them was MIS-CLASSIFIED when this sentence was first written: db_tuple_stream.cpp:267 is not a report, it is a NAVIGATION MODE SELECTOR that entered OrderVector mode on the container predicate and was saved only by an empty-vector fallback downstream -- correctness by luck rather than by the predicate. Still unasserted by any arm: the corrected sites are console text or a GUI-side stream, and this language has no marker that reads either; GO FIRST / GO LAST, which failed alongside GO TOP in the same transcript and are BELIEVED to share the path, and believed is not measured; a FILTERED view, since cmd_skip.cpp pairs the order question with view_is_filtered() deliberately (R121) and this exercises the unfiltered half; and CNX, which container_supports_tag() treats identically and which is therefore expected to behave the same -- untested, unclaimed. Self-bootstrapping NAVTAG in SANDBOX, self-erasing. NOT YET RUN AT THE TIME OF WRITING -- the spec was authored against the fix in the same session and no green is claimed for it; it is explicit-run until it has been run twice, then promote. RUN AND PROMOTED 2026-08-29, build d0406cee (Aug 29 2026 12:19:47), TWO GREEN RUNS of that binary: all twelve markers .T. both times -- NAV_G0/G1/G2/G3 and NAV_T1 through T8 -- and the clause above is LEFT STANDING because it was true when it was written. THE TRANSCRIPT CORROBORATES MORE THAN THE GREENS DO, and that is the part worth keeping: the engine itself printed 'SET INDEX: CDX attached ... Use SET ORDER TO TAG <tag>' and then STATUS read 'Order: NATURAL / Index file: ...navtag.cdx / Active tag: (none)', which is the state under test SAYING ITS OWN NAME rather than being assumed; and the tag-order SMARTLIST came back RECNO 6,5,4,3,2,1, exactly inverted from physical, so the six natural arms and the two tag arms CANNOT BOTH PASS BY ACCIDENT. The mints-nothing claim was PROVEN rather than asserted: the L3 isolation arm read the production catalog at 268 rows before and after on both runs, so the suite total stays at 26 rows per run with this spec in it. The fixture worry recorded before the first run -- CDX CREATE on a CREATE X64 table under the SANDBOX index and LMDB slots, the one thing no other spec does -- was unfounded: the container built, BUILDLMDB reported OK=1, and cleanup erased all three artifacts including the .cdx.d environment. STILL NOT MEASURED, and this is the honest gap in the promotion: THE ARMS HAVE NOT BEEN RUN AGAINST THE PRE-FIX BINARY. WAO_T1 and MWXSHAKE both insist a discriminator is checked against the old build rather than reasoned about, and what exists here is the failing behaviour measured live on MCC STUDENTS in this state plus arms constructed so a cursor that does not move reads the parked MARK -- a strong argument, not a measurement. Anyone stashing the AIF-148 fix should see NAV_T1 through T6 go red while NAV_G0 through G3 stay green; if the guards red too, the fixture broke and the arms prove nothing either way. IN-SUITE VERIFICATION IS THE NEXT STEP AND HAS NOT HAPPENED: both green runs were EXPLICIT single-spec runs, which prove the spec works from a clean session and say nothing about order-independence when it inherits open areas from the spec before it -- the property MWXSHAKE's own promotion had to demonstrate rather than assume. VERIFIED IN-SUITE 2026-08-29 ON THE PROMOTING BUILD (7f5f0789, Aug 29 2026 12:54:43), and the clause above is LEFT STANDING because it was true when it was written. Run as the SEVENTEENTH and last spec of REGRESSION CURATED SUITE: twelve markers, all .T., full count. ORDER-INDEPENDENCE IS DEMONSTRATED RATHER THAN ASSUMED -- it inherited MWXSHAKE's session with the DBF, INDEXES and LMDB slots left on x64, re-pointed all three to SANDBOX in its own opening lines, and its WORKSPACE CLOSE reported ZERO areas because MWXSHAKE's teardown had already left a clean slate, so the fixture was built from nothing. THE FLAG FLIP NEEDS A REBUILD AND THAT COST A RUN: the promotion commit was made and REGRESSION CURATED SUITE run without rebuilding, so the suite ran SIXTEEN specs against a binary whose compiled-in registry still carried false. The suite was green and the spec was simply absent -- a full green over a spec that never executed, which is this file's own subject matter arriving as a process error rather than a code one. It was caught by the curated listing NONDESTRUCTIVE prints, where NAV_NATURAL still showed WITHOUT its [curated suite] tag. A LMDB-SLOT WORRY RECORDED BEFORE THE RUN IS WITHDRAWN ON MEASUREMENT: BUILDLMDB wrote to LMDB\\SANDBOX\\NAVTAG.cdx.d, following the slot exactly. MWXSHAKE section 5C lands its env in LMDB\\x64 in the same run because THAT spec sets only the DBF and INDEXES slots, which is a fixture omission there and not an engine defect here. PRE-CHANGE BINARY RUN, 2026-08-30 -- THE DEBT IS PAID AND THE PREDICTION HELD EXACTLY. Built 0655860b, the immediate parent of the fix, in an isolated worktree; confirmed pre-change FROM SOURCE rather than from a hash, isNaturalOrder being absent from the tree entirely. MEASURED: NAV_T1 through T6 all .F., NAV_G0 through G3 all .T., NAV_T7 and T8 .T. Twelve markers, and the six reds are the fix's absence rather than a broken fixture because the guards held. THE TRANSCRIPT SAYS MORE THAN THE MARKERS, as this entry always argued it would: 'TOP: failed.', 'BOTTOM: failed.' and 'GO: failed.' twice are refusals a reader can see, and 'SKIP: at end.' printed ON RECORD 1 OF 6, twice, is the wrong ANSWER that is this spec's whole reason for existing. The tag-ordered SMARTLIST came back 6,5,4,3,2,1, exactly inverted from physical, so the six natural arms and the two tag arms cannot both be passing by accident. AN UNPLANNED SECOND MEASUREMENT FELL OUT OF THE SAME RUN: the STATUS block on that binary reads 'Order       : ASCEND' beside 'Active tag  : (none)', the REPORT half of AIF-148 caught against a pre-change build without anyone setting out to catch it. On the current build the same line reads NATURAL. So this run discriminates two fixes. CATALOG FIGURE CORRECTED: the production catalog is 271 rows, not the 268 recorded above -- see the WSENV entry for the cause, which was a steward error on 2026-08-30 and not a defect.",
        true,  // PROMOTED 2026-08-29 -- two green runs, twelve markers each; VERIFIED IN-SUITE (see description)
        false,
        RegressionValidator::RemainingDefaultV1
    },
    {
        "OPENJOIN",
        "workspace_open_joins_current.dts",
        "WORKSPACE OPEN LANDS IN THE CURRENT WORKSPACE (R131, owner ruling 2026-08-29; supersedes the leaf-naming half of R128). A bare `WORKSPACE OPEN <dir>` used to derive a workspace name from the RESOLVED DIRECTORY LEAF, mint or adopt that workspace, switch into it, and open there -- so it walked OUT of the workspace the person was standing in, which is why the sanctioned R131 sequence NEW / SWITCH / SET PATH / OPEN never worked. MEASURED 2026-08-29 IN A LIVE SESSION: the one typed command `workspace open dbf` produced a workspace named `dbf` under the default slots and a workspace named `x64` after `SET PATH DBF ...\\DBF\\x64` -- same command, different name, because the NAME WAS A FUNCTION OF THE PATH SLOTS. R131 rules that a workspace owns its environment; leaf naming ran that dependency backwards. The same run also showed `workspace new mcc_x64` / `switch mcc_x64` / `workspace open dbf` leaving mcc_x64 with ZERO MEMBERS while thirteen areas opened in a workspace nobody named. R128 IS NOT REPEALED: \"we can also open two dir into two workspaces too\" (owner, 2026-08-26) survives verbatim as the AS form, together with its re-entry rule and its cross-root refusal; only the IMPLICIT name is withdrawn. WHY THIS NEEDED A SPEC AT ALL, and the part worth reading: THE DEFECT IS INVISIBLE TO AREA CONTENT. Under BOTH builds the opened table lands at the same slot holding the same value, because the allocator is asked for a free area of whatever workspace is CURRENT -- and under the old build OPEN had just made that a different workspace. So every arm that reads the opened table reads GREEN on both binaries, which is the AIF-148 shape -- a failed verb and a working verb reading identically -- arriving in a different subsystem three hours later. The discriminator has to ask WHICH WORKSPACE OWNS THE AREA, and the only instrument in this language that answers it is a SCOPED SAVE: save the workspace the person made, close, reload, and see how many areas come back. That is WAO_T5's shape, reused deliberately rather than reinvented. OJC_T1 IS THE DISCRIMINATOR and it prints a real .F. rather than a silence: under the fix OJCWS carries TWO areas, the reload fills 0 and 1, the ADD lands at 2 and slot 1 reads BBB; under the old build OJCWS carries ONE, the reload fills 0, the ADD lands at 1 and slot 1 reads CCC. OJC_T2 is the placement half and is WEAKER BY CONSTRUCTION, stated rather than implied: under the old build area 2 is never opened, so it may print NOTHING rather than .F. and arrive as a missing marker instead of a red one -- still a failure, but a different kind, and a reader should not count it as the same evidence as T1. OJC_T3 IS THE COUNTERWEIGHT and is the reason the fix cannot overshoot: a change that made EVERY open join the current workspace would pass T1 and T2 and be exactly as wrong as the defect, so T3 asserts the opposite direction on the same fixtures -- `AS <name>` must still put the opened table in a workspace of its own, so OJCWS2 comes back carrying ONE area and slot 1 reads CCC. T3 is GREEN ON BOTH BUILDS; it discriminates the OVERSHOOT, not the defect. OJC_G3 is likewise green on both and is NOT a discriminator -- it is there so a run where OPEN did nothing at all cannot be mistaken for a run where OPEN landed in the wrong workspace. WHAT THIS SPEC DOES NOT COVER, stated rather than implied: (a) THE ROOTS. R131 also wants the workspace to RECORD the directory it was opened from, and that is Q3 and still unruled -- WORKSPACES.dbf declares DBF_ROOT and IDX_ROOT only and has NO LMDB COLUMN AT ALL, so a durable answer for the third slot has nowhere to go. No arm here asserts a root, because nothing writes one. (b) DEFAULT HAS NO CATALOG IDENTITY. A bare OPEN now mints nothing, so the durable row that bare OPEN used to write is GONE for the thirteen tracked specs that use the bare form; they land in DEFAULT, which reports WS_ID (none yet). That is the trade R131 took knowingly and it is not tested here because no marker in this language can read a WS_ID. (c) the cross-root collision refusal, inherited untested from workspace_additive_open.dts. FIXTURE FRAGILITY, DISCLOSED: DBF/SANDBOX/OJCA, OJCB and OJCC are EMPTY DIRECTORIES and git does not track those, so a fresh clone will not have them -- the same standing gap WAOA/WAOB/WAOC, PKA/PKB and RPCA/RPCB already carry, inherited rather than introduced. NOT YET RUN AT THE TIME OF WRITING -- authored against the change in the same session, no green claimed; explicit-run until run twice, then promote. NOT YET RUN AGAINST THE PRE-CHANGE BINARY EITHER, which is the honest gap: WAO_T1 and MWXSHAKE both insist a discriminator is measured against the old build rather than reasoned about, and what exists here is the failing behaviour measured live plus an instrument borrowed from an arm that WAS measured both ways. Anyone stashing the R131 change should see OJC_T1 go red while OJC_G0/G1/G2/G3 and OJC_T3 stay green; if the guards red too, the fixture broke and the arms prove nothing either way. RUN AND PROMOTED 2026-08-29 ON TWO GREEN RUNS, and the clause above is LEFT STANDING because it was true when it was written. All SEVEN markers .T. both times -- OJC_G0/G1/G2/G3 and OJC_T1/T2/T3 -- with the L3 isolation arm reading six of six before and after and the production catalog at 269 rows on every read, so the spec minted nothing outside its bracket. THE TWO RUNS WERE OF TWO DIFFERENT BINARIES, cdc00895 dirty (Aug 29 2026 13:36:21) and 4fc51717 dirty (Aug 29 2026 14:05:53), which DIVERGES FROM NAV_NATURAL'S PRECEDENT of two runs of one binary and is stated rather than glossed: it is stronger evidence for stability across a rebuild and WEAKER evidence for run-to-run repeatability of one build, and a reader should know which of the two they are being handed. THE TRANSCRIPT CORROBORATES MORE THAN THE MARKERS DO. `WORKSPACE SWITCH: current handle 4 (OJCWS), depth 0, members 2` after the open is the ruling stated by the engine in its own words -- the workspace the person made COUNTING the opened table as its own -- and under the old build that line reads members 1. In the T3 half the counterweight says it as plainly from the other side: `WORKSPACE SAVE: workspace 5 (OJCWS2) ... 1 area(s). NOT saved: 1 open area(s) in other workspaces.` -- direct evidence that the AS-opened table sat somewhere else, which is stronger than the marker that infers it from where the reload puts the next ADD. IN-SUITE VERIFICATION HAS NOT HAPPENED AND IS THE NEXT STEP: both greens were EXPLICIT single-spec runs, which prove the spec works from a clean session and say nothing about order-independence when it inherits open areas and path slots from the spec before it. NAV_NATURAL had to demonstrate that rather than assume it, and so does this. NOTE FOR WHOEVER RUNS IT: this spec re-points only the DBF slot and inherits INDEXES and LMDB, which is safe today because it builds no containers -- but it is the same fixture omission recorded against MWXSHAKE section 5C, and it will stop being safe the moment an arm here needs an index. VERIFIED IN-SUITE 2026-08-29 ON THE PROMOTING BUILD (af6e9ea0 dirty, Aug 29 2026 14:12:25), and the clause above is LEFT STANDING because it was true when it was written. Run as the EIGHTEENTH and last spec of REGRESSION CURATED SUITE: seven markers, all .T., full count, with the L3 isolation arm reading six of six at both ends and the production catalog at 269 rows before and after. ORDER-INDEPENDENCE IS DEMONSTRATED RATHER THAN ASSUMED -- it inherited NAV_NATURAL's session with the DBF, INDEXES and LMDB slots left on SANDBOX rather than the x64 they carry from a clean start, re-pointed only DBF in its own opening lines, and built its fixtures from a slate NAV_NATURAL's teardown had already cleared. THE SUITE-WIDE EFFECT OF R131 WAS MEASURED IN THE SAME RUN AND IS THE MORE USEFUL HALF: the new bare-OPEN message printed inside INDEX_X32 and RELJOIN -- 'WORKSPACE OPEN: opening into the CURRENT workspace 1 (DEFAULT)' -- which is the thirteen-spec blast radius this entry predicted, observed rather than argued, and both specs read green. So bare OPEN landing in DEFAULT costs those specs nothing they were asserting. PRE-CHANGE BINARY RUN, 2026-08-30 -- THE DEBT IS PAID AND THIS ENTRY'S OWN HEDGE TURNED OUT TOO PESSIMISTIC. Built cdc00895, the immediate parent of the change, in an isolated worktree; confirmed pre-change FROM SOURCE, the 'opening into the CURRENT workspace' message being absent from that tree. MEASURED: OJC_G0 through G3 .T., OJC_T1 .F., OJC_T2 .F., OJC_T3 .T. OJC_T2 WAS PREDICTED ABOVE TO ARRIVE AS A MISSING MARKER RATHER THAN A RED ONE, on the grounds that area 2 is never opened under the old build. It printed a real .F. -- SELECT 2 landed on an area with no file and ALLTRIM(MARK) = \"CCC\" still evaluated false. The hedge was the right thing to write and the outcome was better than it; both halves are worth keeping, because a spec author who never hedges is not being careful and one whose hedges are never tested is not being measured. THE TRANSCRIPT CARRIES THE THREE LINES THIS ENTRY PREDICTED IT WOULD. 'WORKSPACE OPEN: workspace 3  name OJCB  WS_ID 2  <- DBF/SANDBOX/OJCB' is THE LEAF NAMING CAUGHT IN THE ACT, a workspace named for the directory it was opened from, which is R131's thesis running backwards. 'WORKSPACE SWITCH: current handle 2 (OJCWS), depth 0, members 1' is the members-1-versus-members-2 discriminator this entry named in advance. And 'NOT saved: 1 open area(s) in other workspaces.' -- cited above as evidence in the T3/AS half -- fires in the T1 half too on this build, which is the defect stating itself from the other side: the bare OPEN also put the table somewhere else. CATALOG FIGURE CORRECTED: the production catalog is 271 rows, not the 269 recorded above -- see the WSENV entry.",
        true,   // PROMOTED 2026-08-29 -- two green runs, seven markers each, on two different binaries; VERIFIED IN-SUITE (see description)
        true,  // mints: NEW x2, OPEN..AS, SAVE x2 -- bracket it
        RegressionValidator::WorkspaceMarkersV1
    },
    {
        "WSENV",
        "workspace_owns_its_environment.dts",
        "A WORKSPACE OWNS ITS ENVIRONMENT (R131, owner ruling 2026-08-29; sections 1, 7 and 11). The three path slots DBF, INDEXES and LMDB were GLOBAL and WORKSPACE SWITCH moved MEMBERSHIP without moving them, so with two systems open a table in one resolved its container under the other. MEASURED 2026-08-29 and it is R131's founding defect: MCC's STUDENTS answered `openCdx: LMDB env missing: ...SYSTEMS\\CASCADE_ERP\\LMDB\\STUDENTS.cdx.d` because Cascade had been opened last -- both systems stayed READABLE, and what broke was anything that had to RESOLVE a container or an LMDB env. The slots are now STAMPED on the workspace and SWITCH restores them. THE FIXTURE IS TWO TABLES WITH THE SAME NAME IN TWO ROOTS, DIFFERENT CONTENT, AND THAT IS THE WHOLE TRICK. An arm that opens a table present in only one directory CANNOT GO RED when the slot is wrong: the open fails, the area is empty, and a marker over a closed area PRINTS NOTHING rather than a verdict -- USE_AGAIN established that over three cuts and it is the single most repeated trap in this file. With RSPT.dbf in BOTH roots a wrong slot opens the WRONG TABLE and the marker reads .F. A failure has to be able to speak. RSE_T1 IS THE DISCRIMINATOR: build A and B by the owner's sanctioned sequence (NEW / SWITCH / SET PATH / OPEN), switch back to A, and open WITHOUT setting the path again. Under the fix A's slots are restored and RSPT reads AAA; before it the DBF slot is still B's and the same filename opens out of the wrong root. RSE_T2 IS THE COUNTERWEIGHT and is the reason the fix cannot overshoot -- a change that simply PINNED the slots to the first workspace would pass T1 and be exactly as wrong, so T2 asserts the opposite direction on the same fixtures. RSE_T3/T4 COVER Q1'S EXPLICIT CLAUSE, `SET PATH <slot> <value> IN <ws-or-handle>`, and they are TWO CLAIMS BECAUSE ONE IS NOT ENOUGH: the session must NOT move (T3, read by opening in the workspace you are standing in) and the binding must have LANDED on the named workspace (T4, proven by switching to it and opening with no SET PATH). An implementation that silently did nothing would pass T3 alone. RSE_T5 IS THE MISORDERING HAZARD R131 sec 7 exists to answer -- NEW then SET PATH then SWITCH binds the OLD workspace, and the remedy is to NAME the target rather than rely on standing in it. `IN` IS ALREADY THE HOUSE WORD for targeting something other than current (SET ORDER TAG ... IN <alias>, USE ... IN <n>); both of those take AREAS, and after SET PATH it can only mean a workspace because a path has no per-area meaning. WHAT THIS SPEC DOES NOT COVER, stated rather than implied: (a) THE DURABLE HALF. Whether a workspace's roots are written through to WORKSPACES.dbf is R131 sec 11.8 and is UNRULED, so nothing here reads the catalog and this spec asserts only the LIVE stamp. DBF_ROOT and IDX_ROOT are still written from the SESSION slot at birth and at SAVE, exactly as before. (b) INDEXES AND LMDB. All three slots move as a set -- there is deliberately no per-slot setter on the membership table, because a half-stamped workspace resolves tables under one system and indexes under another, which IS the founding defect -- but every arm here reads through the DBF slot, because a marker is a field-value comparison and this language has no marker that can read where a container resolved. The other two are covered by construction and not by assertion. (c) LMDB IS DERIVED (owner, 2026-08-29: 'lmdb is not used in v32, it is not used in vdisks, when we do need lmdb files we can regenerate them'), so it has NO durable column and never will; it rides the live stamp only. (d) DEFAULT. It is stamped LAZILY, on the way OUT of it, because it is built inside xbase before any command runs -- and the ORDER is load-bearing: stamping it as a TARGET instead would capture whatever the workspace being LEFT had set, so DEFAULT would inherit a foreign environment the first time anyone switched back. No arm asserts that; it is argued in the source at the SWITCH branch. SWITCH ANNOUNCES EVERY SLOT IT MOVES, deliberately: this is the one part of R131 that can change what an EXISTING script does, and a run where a spec breaks because its slots moved under it should say so in its own transcript rather than leave a reader inferring it from a failed open three screens later. FIXTURE FRAGILITY, DISCLOSED: DBF/SANDBOX/R131A and R131B are EMPTY DIRECTORIES and git does not track those, so a fresh clone will not have them -- the same standing gap WAOA/WAOB, OJCA/OJCB, PKA/PKB and RPCA/RPCB already carry, inherited rather than introduced. NOT YET RUN AT THE TIME OF WRITING, and NOT YET RUN AGAINST THE PRE-CHANGE BINARY: authored against the change in the same session, no green claimed. Anyone stashing R131 should see RSE_T1, T2, T4 and T5 go red while RSE_G0 through G3 stay green; if the guards red too, the fixture broke and the arms prove nothing either way. PROMOTED TO THE DEFAULT SUITE 2026-08-29, AND THE FIRST TWO OF ITS THREE GREEN RUNS DID NOT COUNT. RSE_T3 WAS BLIND. It was the only USE in the file not preceded by a SWITCH or a CLOSE, so T2's open was still sitting in area 0 and the USE answered 'already open in current area 0' -- the marker then read BBB off a cursor the IN clause had never touched, and would have printed .T. whether or not the clause wrongly moved the session slot. TWO GREENS OVER AN ARM THAT COULD NOT GO RED. That is the AIF-148 shape (a failed open and a working open reading identically) inside the spec whose own header warns that a failure has to be able to speak; the fixture design was sound and the SEQUENCING defeated it in one place. Remedy is one CLOSE, and the transcript now reads 'Closed.' then 'Opened RSPT' at T3. THE TRANSFERABLE RULE: A USE NOT PRECEDED BY A SWITCH OR A CLOSE IS NOT AN OPEN -- the other eight arms were checked against it rather than assumed, and all eight print 'Opened'. QUALIFYING RUNS ARE THE THREE AFTER THAT FIX: wscat_run_110, 111 and 112, all 9/9, over TWO PROCESS STARTS (110 its own, 111 and 112 sequential in one session -- three runs but two cold starts, said plainly because a repeat inside one process is the weaker of the two readings). L3 read the production catalog at 269 rows before and after every one. THE REASON FOR PROMOTION IS A MEASURED COVERAGE HOLE, NOT THE SOAK ALONE -- the RELSCOPE2 precedent. Q1's explicit clause, SET PATH <slot> <path> IN <ws-or-handle>, appears in EXACTLY ONE FILE in the whole .dts corpus and that file is this one (measured 2026-08-29 by grepping the corpus for the form; one hit). While this spec stayed explicit-run, the entire IN branch of cmd_setpath_command.cpp -- resolve the token, compute touches_session, fill a half-stamped Entry from the session before writing one slot, set_roots -- could be rewritten and pass all eighteen default specs in silence. The RESTORE half is nearly as thin: the R131 announce fired FOUR TIMES inside MWXSHAKE on the 2026-08-29 suite run, so the behaviour is OBSERVED in the default suite and ASSERTED NOWHERE IN IT -- MWXSHAKE addresses tables by name and claims nothing about the slots. THE COST, STATED: 2 catalog rows per run, both into the per-run SCRATCH catalog under the gitignored TMP slot because this entry is flagged mints_catalog, so the suite goes 26 to 28 scratch rows a run and ZERO rows to the production catalog. Cheapest bracketed spec in the suite; MWXSHAKE alone is 16. STILL OWED AND NOT CLAIMED: this spec has never been run against a PRE-CHANGE binary. The paragraph above predicts RSE_T1/T2/T4/T5 red with the guards green, and that prediction is still a prediction. VERIFIED IN-SUITE 2026-08-29 ON THE PROMOTING BUILD (dffbf8af dirty, Aug 29 2026 16:47:40), and every clause above is LEFT STANDING because it was true when it was written. Run as the NINETEENTH and last spec of REGRESSION CURATED SUITE: nine markers, all .T., full count -- RSE_G0 through G3 and RSE_T1 through T5 -- with the L3 isolation arm reading six of six at both ends and the production catalog at 269 rows before and after, so the spec minted nothing outside its bracket. Its scratch catalog was wscat_run_119; the suite's brackets ran 113 through 119. THE BLIND ARM WAS RE-READ IN-SUITE RATHER THAN ASSUMED FIXED, because that is the whole reason this entry needed a third reading: T3 printed `bound to workspace 29 (RSEWSA); the session's own slots are unchanged.` then `Closed.` then `Opened RSPT (v64) : Record count 1` -- a real close and a real open, in the suite, at the one place where two earlier greens came off a cursor nothing had touched. ORDER-INDEPENDENCE IS DEMONSTRATED RATHER THAN ASSUMED, which is the only thing an in-suite run can prove that a single-spec run cannot: WSENV inherited OPENJOIN's session with the DBF slot left on DBF/SANDBOX/OJCC rather than the x64 it carries from a clean start, re-pointed only DBF in its own opening lines, and its closing WORKSPACE CLOSE reported zero areas -- so it neither depended on what it inherited nor left anything for the next spec, and the single-slot re-pointing noted against MWXSHAKE section 5C is confirmed harmless HERE while remaining the same standing fixture omission everywhere. MWXSHAKE'S R131 ANNOUNCE LINES FIRED AGAIN and MWXSHAKE stayed green. The COUNT DIFFERS from the four recorded earlier in this entry -- three switch points this run -- and it is REPORTED RATHER THAN RECONCILED, because nothing asserts that number and I have not measured why it moved. A count is a fact about a loop until something declares what it should be. WHAT THIS RUN STILL DOES NOT SETTLE, unchanged and restated so the promotion does not read as closure: this spec has never been run against a PRE-CHANGE binary, so RSE_T1/T2/T4/T5 going red with the guards green is STILL A PREDICTION. In-suite green on the promoting build is evidence the spec is stable and order-independent; it is not evidence that it can fail. PRE-CHANGE BINARY RUN, 2026-08-30. THE DEBT THIS ENTRY RECORDED AS STILL OWED IS PAID, AND IT COST THIS ENTRY ONE OF ITS OWN CLAIMS. Built ae8fbc9d -- the immediate parent of the change -- in a detached worktree under tmp/ with its own build dir and its own data tree, so nothing here could reach the production catalog. PRE-CHANGE WAS CONFIRMED FROM SOURCE RATHER THAN FROM A COMMIT HASH: workspace_roots_bind_from_slots/_apply_to_slots are absent from workarea_util.cpp and cmd_setpath_command.cpp has no IN branch at all on that tree. THE PREDICTION ABOVE SAYS T1, T2, T4 AND T5 GO RED. MEASURED: T1 .F., T2 .T., T3 .F., T4 .F., T5 .F., G0 through G3 all .T. T2 CAME BACK GREEN. THE ENTRY CONTRADICTED ITSELF AND THE MEASUREMENT SETTLED IT. Read up: 'RSE_T2 IS THE COUNTERWEIGHT and is the reason the fix cannot overshoot.' Read down: T2 listed among the four expected reds. Both sentences are in this entry and they cannot both be right. The counterweight reading is the correct one, and the reason is structural rather than incidental: on the pre-change build the global DBF slot is simply left wherever it was last set, which is B, and B is exactly what T2 expects. T2 IS GREEN ON BOTH BUILDS BY CONSTRUCTION -- it discriminates the OVERSHOOT, a fix that pinned the slots to the first workspace, and never the defect. Same species as OJC_T3, which its own entry labels correctly. So this spec has THREE discriminators (T1, T4, T5), not four. WORSE, AND THE PART WORTH READING: T1 AND T2 WERE BOTH BLIND ON THAT BUILD. Each answered 'already open in current area 0' and NOTHING OPENED. T1 still printed .F., but by reading the stale cursor G3 left in area 0 -- not by opening out of the wrong root, which is what the T1 paragraph above describes. A RED FOR THE WRONG REASON IS NOT THE EVIDENCE AN ENTRY CLAIMS IT IS. THE TRANSFERABLE RULE WRITTEN ONE DAY EARLIER WAS TOO LOOSE, AND THIS IS THE THIRD RECURRENCE OF THE SAME SHAPE. It said A USE NOT PRECEDED BY A SWITCH OR A CLOSE IS NOT AN OPEN, and on that reading T3 was the only offender because T1/T2/T4/T5 all follow a SWITCH. On the pre-change binary all four were blind anyway. A SWITCH THAT MOVES NO SLOT CHANGES NOTHING ABOUT WHAT THE NAME RESOLVES TO. The rule in its real form: A SWITCH ONLY COUNTS AS AN OPEN WHEN IT CHANGES WHAT THE NAME RESOLVES TO, AND A SPEC CANNOT ASSUME THE BUILD UNDER TEST IS ONE WHERE IT DOES. Note how the first version failed: the other eight arms WERE checked against it, honestly and deliberately, and all eight printed 'Opened' -- ON THE FIXED BINARY, the one build where a SWITCH does move the slot. THE RULE WAS VERIFIED ON THE ONLY BUILD WHERE IT HAPPENS TO HOLD. REMEDY, AND IT IS STRUCTURAL RATHER THAN A RULE TO REMEMBER: every USE in T1 through T5 is now preceded by a CLOSE, which a reader checks by inspection. G2 and G3 are the two deliberate exceptions and are safe on any build because each is preceded by an EXPLICIT SET PATH, which changes resolution regardless of what SWITCH does. RE-MEASURED WITH THE AMENDED SPEC, SAME PRE-CHANGE BINARY: T1 .F. now printing 'Closed.' then 'Opened RSPT (v64) : Record count 1' before the marker -- A REAL OPEN OF THE WRONG TABLE, the mechanism this entry has always described and never until now performed. T2 .T. off a real open rather than a stale cursor. T3/T4/T5 .F., guards green. AND ON THE FIXED BINARY the amended spec still reads 9/9 with the four added CLOSEs visible in the transcript and no arm moved, so the change buys evidence on the old build and costs nothing on the new one. ONE STEWARD MISPREDICTION RECORDED: T3 was predicted GREEN-FOR-THE-WRONG-REASON on the theory that the old parser would reject the IN clause and so leave the session alone. It went RED, because the old SET PATH SWALLOWED 'IN RSEWSA' INTO THE PATH STRING -- 'SETPATH: DBF = ...\\R131A IN RSEWSA' with nothing but 'warning: path does not exist' -- a silent misparse rather than a usage error. A HOUSE DOCTRINE NARROWED BY THE SAME RUNS: 'a marker over a closed area PRINTS NOTHING rather than a verdict' (USE_AGAIN, three cuts) is quoted in this spec's own header as the reason for the two-tables-same-name fixture. Four counter-examples were measured on 2026-08-30 -- OJC_T2 over an empty area 2, and RSE_T3/T4/T5 each after 'USE: nothing was opened, and area 0 is untouched' -- all four printing .F. The fixture design is still right, because a wrong slot opening the WRONG TABLE beats an open that merely fails; the stated reason for it is narrower than the header claims. CATALOG FIGURE CORRECTED: the production catalog is 271 rows, not the 269 recorded above. On 2026-08-30 this spec was run against the main tree through DOTSCRIPT rather than REGRESSION WSENV -- DOTSCRIPT IS NOT BRACKETED, because CatalogBracket is a suite facility -- and minted WS_ID 270 and 271, both immediately destroyed and so SUPERSEDED with no live head left behind. The mints-nothing-outside-its-bracket claim is unaffected and the figure a future L3 arm will read is not. Steward error, recorded rather than quietly corrected.",
        true,   // PROMOTED 2026-08-29 -- three post-fix green runs (110/111/112), two process starts; VERIFIED IN-SUITE (see description)
        true,  // mints: NEW x2 -- bracket it
        RegressionValidator::WorkspaceMarkersV1
    },
    {
        "NULLASSERT",
        "vfp_null_assertions.dts",
        "NULL IS ASSERTABLE (AIF-091, 2026-09-05). The lane could CREATE a nullable VFP table, write a null, read it, display it and filter on it -- every leg graded against bytes Visual FoxPro wrote -- and REGRESSION CURATED SUITE could reach NONE of it, because no .dts asserted a null. THIS SPEC'S FIRST RUN WAS 17/21 AND THE FOUR REDS WERE ONE DEFECT: a value write stored the value AND re-committed the null bit (DbArea::set() never touched _fd_null; storeFieldsToBuffer() recomputes the bitmap FROM _fd_null), so REPLACE VNAME WITH \"restored\" left a cell that read `restored` to `?` and `.NULL.` to LIST, and survived a close and reopen. Fixed in 22c748381; the four arms are the regression. NL_T1 IS THE DISCRIMINATOR AND THE FIXTURE IS ORDERED FOR IT: rec 2's VNAME is BLANK AND NOT NULL and sits AHEAD of the nulled rec 3, and LOCATE takes the first match from the top, so a build that answers ISNULL from emptiness lands on rec 2 and reads `blankvn`. NL_T5/T6 state the problem out loud -- the nulled cell and the blank cell BOTH read empty by value, which is why ISNULL has to exist and why its argument is never evaluated. NL_T11 is the strongest single arm: with rec 3 cleared, LOCATE FOR ISNULL(VNAME) must find REC 5, which proves three things at once -- rec 3's bit actually cleared rather than being overwritten in the value area, rec 5's bit was set by the DOTTED `.NULL.` spelling, and the two rows' bits are independent. WHY NO ARM USES `? \"NAME:\" + ISNULL(f)`, WHICH WAS THE PLAN: `?` is a SHORTCUT FOR FORMULA (shortcut_resolver.hpp), FORMULA calls eval_rhs, and eval_rhs tries its OWN scalar parser first -- which is where `+` string concatenation lives and whose four builtin tables do not contain ISNULL. Only the fallback (eval_any -> compile_where_program) knows it, and in THAT AST `+` is Arith and Arith::evalString returns a NUMBER. PREDICTED FROM THE CODE, THEN MEASURED by the spec's own NL_P2 probe, which printed a bare `0` AND SWALLOWED THE LABEL -- so a spec written that way would have emitted one anonymous zero per arm and the marker-count discipline could not have seen it. This is a property of the whole FunctionCategory::Cursor category, not of one function; the catalogue already files the same note one entry above ISNULL's, about RECNO. So every marker here is a FIELD-VALUE comparison and the nulls are asserted through LOCATE FOR ISNULL(<field>), the FOR-predicate path the feature was built for. COVERAGE: bit index (T2 -- ID and VNAME do not own adjacent bits, because a Varchar owns a varlength bit too; two commits in this lane exist because that order was got wrong); field and row isolation (T3, T4, T7); the write reached DISK (T8, T9, T12 -- close and reopen, the only question a suite can ask that a staged row cannot answer for itself); the bit CLEARS (T10, T11); refusal on a non-nullable field (T13, T14); a NULL under TABLE BUFFER (T15, T16, run LAST because they touch a session setting, and buffering is restored OFF; until AIF-169 P3b, 2026-11-29, these asserted a REFUSAL because the buffer could not say NULL -- P3b gave it a null mark, the refusal was lifted by owner ruling, and they now assert the record is untouched until COMMIT and that COMMIT sets the bit). Neither refusal arm (T13, T14) claims a MESSAGE appeared -- console text is unreadable by a marker -- so both ask the answerable questions instead: did the value survive, and did the refusal leave the rest of the bitmap alone. NOT CLAIMED, stated rather than implied: that no OTHER row is null (no marker in this language can assert an absence, and an errored marker PRINTS NOTHING rather than going red); that LIST prints `.NULL.` (true, proven by hand in 11b40895a, and console text); anything about null ORDERING (opened NOINDEX throughout, and what a CDX/CNX/LMDB backend makes of a null key is unclaimed by this lane); ISNULL over a JOINED or TupleRow source; what VFP's own APPEND BLANK writes into a bitmap. 21 GRADED MARKERS -- 5 NL_G* guards, 16 NL_T* arms -- plus 3 UNGRADED NL_P* probes that are not part of the 21. COUNT THEM: a transcript with 20 is a spec that lost a claim, not a spec that passed. If any NL_G* reds, treat every NL_T* as UNPROVEN; the arms read fields of rows the guards establish. Disposable table, rebuilt every run, mints no catalog rows. Explicit-run until soaked: TWO GREEN 21/21 RUNS, 2026-09-05, the second on a build nobody had changed anything on -- the first proved the fix, the second proves the spec. PROMOTED TO THE DEFAULT SUITE 2026-09-05. THREE GREEN 21/21 RUNS BEFORE THE FLAG MOVED: two by DOTSCRIPT (the second on a build nobody had changed anything on -- the first proved the fix, the second proves the spec) and one by REGRESSION RUN NULLASSERT, which is a DIFFERENT measurement and was treated as one: it exercises the bracketed path and the L3 isolation arm, machinery a bare DOTSCRIPT never touches (L3 6/6 before, 21/21, L3 6/6 after, production catalog 279 rows on both reads). THE REASON FOR PROMOTION IS A MEASURED COVERAGE HOLE, NOT THE SOAK ALONE -- the RELSCOPE2 precedent. REGRESSION CURATED SUITE COULD NOT REACH ONE INCH OF THIS LANE: not CREATE VFP with NULL, not REPLACE ... WITH NULL, not the .NULL. spelling, not ISNULL in a predicate, not the clear path, not either refusal. Six commits of engine work behind a suite that would have stayed green through all of it. THE COST IS THE CHEAPEST IN THE SUITE: no catalog rows (none of the three minting verbs), no LMDB, no index containers, one disposable VFP table rebuilt and overwritten every run in DBF/SANDBOX -- the SDVIS pattern. IT RUNS LAST BY DECLARATION ORDER AND THAT IS THE SAFE POSITION: it re-points the DBF slot to SANDBOX and does NOT restore it (SDVIS does the same), and nothing in the suite runs after it except the L3 AFTER arm, which sets its own slots. It restores TABLE BUFFER to OFF, which is the only session setting it touches. It inherits INDEXES and LMDB rather than re-pointing them -- the same standing fixture omission recorded against MWXSHAKE section 5C and OPENJOIN, harmless here because this spec builds no containers, and it will stop being harmless the moment an arm needs an index. NOT YET VERIFIED IN-SUITE at the time of writing, which is the property a single-spec run cannot prove: order-independence when it inherits WSENV's open areas and path slots. VERIFIED IN-SUITE 2026-09-05 ON THE PROMOTING BUILD (c1678d167 plus this uncommitted registry edit; build/src/Release/dottalkpp.exe stamped Sep 5 2026 17:39), and every clause above is LEFT STANDING because it was true when it was written. THE LISTING WAS READ BEFORE THE RUN, which is the check the sentence below demands and the one NAV_NATURAL's entry records a wasted REGRESSION CURATED SUITE for: REGRESSION LIST showed NULLASSERT [curated suite], so the rebuild took and the entry was live rather than merely edited. Run as the TWENTY-SEVENTH AND LAST spec of REGRESSION CURATED SUITE: 21 of 21, full count, five NL_G* guards and sixteen NL_T* arms, with the two ungraded probes behaving exactly as this entry predicts -- NL_P1 printing .T., and NL_P2 printing a bare anonymous `0` with its label swallowed, so the `+` finding above is now reproduced INSIDE THE SUITE and not only in a single-spec run. IT MINTED NOTHING, measured rather than assumed: seven specs took scratch brackets this run, wscat_run_298 through 304, and NULLASSERT WAS NOT AMONG THEM; the L3 isolation arm read six of six at both ends and the production catalog at 279 rows before and after. ORDER-INDEPENDENCE IS DEMONSTRATED RATHER THAN ASSUMED, which is the one thing this run adds over the three that preceded it: it inherited WSENV's session with the DBF slot left on the bare data/DBF root rather than the DBF/SANDBOX its earlier greens started from, re-pointed ONLY DBF in its own opening line, and built its fixture from a slate WSENV's teardown had cleared -- so it depended on nothing it inherited, and the single-slot re-pointing noted against MWXSHAKE section 5C is confirmed harmless HERE while remaining the same standing omission everywhere. WHAT THIS RUN STILL DOES NOT SETTLE -- AND THIS PARAGRAPH IS A CORRECTION, because the sentence first committed here (a46fa95c9) said something THE SPEC'S OWN HEADER REFUTES ON LINE 171. IT IS NOT TRUE that NULLASSERT has never run against a pre-fix binary. Its FIRST RUN -- 2026-09-05, build Sep 05 2026 08:29:36 (11b40895 dirty) -- was 17 OF 21, with exactly NL_T11, NL_T12, NL_T14 and NL_T16 red and all five guards green, which is the prediction element for element; and the header records that the four arms were DELIBERATELY NOT RETUNED afterwards, so the markers that went red are the markers that ship. The four reds are a MEASUREMENT. This spec is known to be capable of failing, and it failed for the reason the fix addresses. THE REAL REMAINING GAP IS NARROWER, AND IT IS THE ONE THAT MATTERS FOR A PROMOTED SPEC: that 17/21 was taken by DOTSCRIPT. THE BRACKETED REGRESSION PATH -- the grader REGRESSION CURATED SUITE actually runs through, with its L3 isolation arm and its pass/fail rollup -- HAS ONLY EVER SEEN THIS SPEC GREEN. THAT DEBT WAS PAID 2026-09-19 AND THE BRACKETED PATH REPORTS. Two builds, FAIL then PASS, tree restored byte-identical between them. BACKED OUT (Sep 19 2026 13:18:38): NL_T11, NL_T12, NL_T14 and NL_T16 read .F., all five NL_G* guards read .T., the grader printed 'NULLASSERT: FAIL -- marker 16 mismatch' naming NL_T11 with both sides quoted, the rollup printed 'NULLASSERT: FAIL', and the L3 isolation arm read six of six at BOTH ends. RESTORED (13:21:03): all 21 markers .T., 'PASS -- 21 exact marker(s), all true and in order', rollup PASS, L3 six of six again. The four reds are the 2026-09-05 prediction element for element, on the path that had only ever seen this spec green. THE BACK-OUT WAS SIX LINES AND NOT A FILE RESTORE, which is the half worth copying. 22c748381 touched four files but only src/xbase/dbarea.cpp is the engine half, and that file has MOVED since -- 377 lines at the parent, 425 at the fix, 475 at HEAD. Restoring the parent's whole file would have backed out the fix PLUS roughly fifty lines of unrelated later work, and a red could then have been caused by either. HEAD's file was used with exactly one lambda reverted, diffed and shown to differ by those six lines and nothing else BEFORE the harness was written. The .dts was NOT touched: its four arms were deliberately never retuned after the 17/21, so restoring the spec would change what is being measured. THE GRADER FAILS FAST AND DOES NOT PRINT A COUNT ON FAILURE -- it returns at the FIRST mismatch, so the expectation of '17 of 21' was wrong about the SHAPE while right about the arms. The four reds are read off the marker LINES; the verdict off the rollup. Same property MetadataReportV1 records, second grader, and it means the arms behind the first red stay unmeasured in a failing run. AND THE HARNESS'S FIRST ATTEMPT PRODUCED A FALSE RESULT THAT READ LIKE A FINDING. Phase 2 reported FAIL too. It had not rebuilt: Copy-Item PRESERVES THE SOURCE'S LastWriteTime, the restored file came back older than the .obj phase 1 had just produced, MSBuild skipped the compile, and phase 2 re-measured the BACKED-OUT binary. Both phases stamped 13:07:33, identical. IT WAS CAUGHT BY THE BUILD-STAMP PRINT ADDED FOR THE BANNER TRAP -- an instrument for one hazard catching another -- and the stamp is now a HARD GATE that refuses to report phase 2 when the binary has not moved. A second defect in the same script: an unassigned build pipeline joined the function's output stream and polluted its return value, which is why the trap's own lines printed empty. THE BANNER TRAP REPRODUCED, SECOND INSTANCE. Both builds carry the SAME commit and the SAME dirty flag because the commit did not move and the tree is modified either way; only the TIMESTAMP separates them. tools/staging/check_soak_evidence.py proves two runs shared one build by comparing BANNERS, so it would read these two as one. METADATA_REPORTS recorded that on 2026-09-10 and this run is the corroboration. Harness: tmp/oi031/run_oi031.ps1 with dottalkpp/data/scripts/oi031_nullassert_bracketed.dts. THE ERROR IS WORTH KEEPING RATHER THAN ERASING: it is the sixth AIF-079 instance in this lane and the same shape as the others -- a claim asserted about a file without reading the file, when the file being described contained the disproof. THE FLAG FLIP NEEDS A REBUILD -- the registry is compiled in, and NAV_NATURAL's entry records a whole REGRESSION CURATED SUITE wasted on exactly that mistake, a full green over a spec that never executed, caught only because the curated listing showed it without its [curated suite] tag. Read REGRESSION LIST for the tag before believing the run. CORRECTED 2026-09-08, AND THE CORRECTED CLAUSE IS THE ONE THIS ENTRY ARGUED HARDEST FOR: \"IT RUNS LAST BY DECLARATION ORDER AND THAT IS THE SAFE POSITION\" IS FALSE. RUNNING LAST IS ONLY SAFE IF NOTHING RUNS AFTER, and an operator running an explicit spec afterward -- REGRESSION CURATED SUITE then REGRESSION PKPOLICY, which is an ordinary thing to type -- is exactly that. Measured 2026-09-08: that sequence turned four PKPOLICY markers red while PKPOLICY alone read 15 of 15, reproduced down to REGRESSION NULLASSERT then REGRESSION PKPOLICY (481 lines), then to a bare DOTSCRIPT of this spec's own file (365), then to LINES 1-278 OF IT (318) -- a cut of 23 executable lines in which NOT ONE NULL IS WRITTEN. AND THE RISK THIS ENTRY NAMED WAS THE WRONG ONE. The unrestored DBF slot was INNOCENT: it points at DBF/SANDBOX, which is where PKPOLICY builds its own fixtures anyway, and PKPOLICY re-points all three slots itself. What actually leaked was DbArea::_null_layout -- assigned in ONE place (partitionTrailingSystemField) and reset in NONE, because clearFields() and DbArea::close() are two hand-maintained teardown lists over the same members and BOTH skipped it. So this spec's CREATE VFP NULLSPEC left a VARCHAR bit layout in area 1; the next table opened there had isVarlengthField_() answer from it and storeFieldsToBuffer() write a LENGTH BYTE into the last byte of a plain C() field, on disk, with nothing refused and nothing printed. Fixed in 5e54df79e. THE LESSON FOR THIS ENTRY IS NOT THAT THE SLOT ANALYSIS WAS SLOPPY -- it was careful, and it enumerated what this spec re-points and does not restore. It is that a spec can leak state NOBODY HAS THOUGHT TO ENUMERATE, so \"it runs last\" is a statement about ORDER and never a proof of ISOLATION. VARCHARRESET (8885ab999) is the arm that now asserts the thing this paragraph could only assume: that closing a varchar table leaves its area clean. 2026-11-29 (AIF-169 marker line): the probe NL_P2 (\"label:\" + ISNULL(VNAME)) printed a bare 0 because the '?' scalar evaluator had no ISNULL() and the predicate evaluator read the label as a number. The scalar path now evaluates ISNULL, RECNO, RECCOUNT, EOF, BOF and DELETED and lexes .AND./.OR./.NOT.; the predicate path joins text + logical as .T./.F. and refuses text + number with a type-mismatch error. NL_P2 is now graded, so this spec counts 22 markers, not 21.",
        true,   // PROMOTED 2026-09-05 -- three green 21/21 runs before the flag moved (two DOTSCRIPT, one REGRESSION RUN), then VERIFIED IN-SUITE the same day, 27th and last in REGRESSION CURATED SUITE; see the summary for the coverage argument and for what the run still does not settle
        false,
        RegressionValidator::RemainingDefaultV1
    }
    ,
    {
        "NULL_CONVERT",
        "null_convert_regression.dts",
        "NULL SURVIVES EVERY CONVERSION (AIF-169 P2, owner 2026-11-29: \"continue\" on the P2 plan, and the decision card: refuse, naming field and count, when a NULL lands where NULL cannot be stored). Until P2 every rewrite path -- COPY TO ... AS, the FIELDMGR rewrite behind MODIFY STRUCTURE, SORT TO -- copied each cell as set(get()); get() of a NULL is \"\", so a NULL arrived as a blank and nothing said so. This spec builds an x64 and a VFP source holding NULL, a blank and a zero, runs every path, CLOSES ALL and grades the bits on DISK with LOCATE FOR ISNULL(): x64->x64, x64->VFP, VFP->x64 and VFP->VFP carry the declaration and every bit, and a blank or a zero stays NOT NULL (R3); the FIELDMGR rewrite keeps them; IMPORTSQL FILE ... NULL AS <token> stores NULL in a nullable field while an empty cell stays blank. The refusals are asserted twice, by the absent output (FILE(), or a sentinel row still last) and by the transcript naming field and count: COPY AS FOX26 of a table holding NULL, SORT TO while an output field holds NULL, an import aimed at a field not declared NULL, and DDL CREATE DBF MSDOS of a schema field declared nullable. A nullable table that holds no NULL still copies AS FOX26, with a note that the declaration is dropped. NOT CLAIMED: DDL's positive X64 path (it writes under TMP, which this spec cannot USE by a stable path) and NULL index keys (P4). CHANGED 2026-11-29 (owner \"all in recommended order\"): SORT TO now keeps a VFP or X64 source's format through the COPY TO ... AS field rules (xbase/rewrite_specs.hpp), so it CARRIES NULL -- NC_T17 through NC_T17F read an x64 and a VFP sort back from disk -- instead of refusing. The SORT refusal stays for a classic source, which cannot hold NULL, so this spec no longer reaches it. Plain COPY TO (a byte copy) is now measured too, NC_T17G/H, and DDL's positive X64 path, NC_T17I (TMP pointed at the sandbox for that one command): 30 markers, and 4 refusal fragments instead of 5.",
        true,   // PROMOTED 2026-11-30 (owner card): two PASS on build a5c14ecc (Nov 30 2026 05:48:12), coordination/SOAK_EVIDENCE.md
        false,
        RegressionValidator::NullConvertV1,
        true    // routed channel: the COPY and SORT refusals print through cli::cmdout
    },
    {
        "NULL_INDEX",
        "null_index_regression.dts",
        "NULL IN AN INDEX KEY (AIF-169 P4, owner \"go\" 2026-11-29). Until P4 every key builder read the cell with get(), and get() of a NULL is \"\", so a NULL was keyed exactly like a blank: it sorted among the blanks, and a blank -> NULL edit kept the same key, so the index never moved the row. The rulings read back: a blank in a nullable column is a VALUE (R3); NULL is the LOWEST value, first under ASC and last under DESC (card 2026-11-29); an equality SEEK never lands on a NULL row (R5). One fixture (BRAVO, NULL, blank, ALPHA, NULL) on three backends, because they key differently: the LMDB-backed CDX stores key bytes, so a tag over a nullable field puts a class byte ahead of each key (xindex/null_key.hpp) -- graded for order, DESC, SEEK, a live blank -> NULL and NULL -> value edit, and a BUILDLMDB rebuild that must agree with the live order; CNX stores recnos and orders from the live table -- the same arms; native CDX-V64 in RAM is static -- order, DESC, and a REINDEX after the edit. NOT CLAIMED: INX (INDEX ON) keys, which still put a NULL among the blanks (P4 follow-up); the refusal of an LMDB tag built before P4 on a nullable field (the P4 engine cannot write one, so CdxBackend::setTag's check is reviewed, not run). CHANGED 2026-11-30 (owner card, option A): CNX and native CDX used to put a BLANK after every value while LMDB put it before; all three now order NULL, then blank, then values, and NX_C4/NX_C5 and NX_N3/NX_N4 pin it (31 markers).",
        true,   // PROMOTED 2026-11-30 (owner card): two PASS on build a5c14ecc (Nov 30 2026 05:48:12), coordination/SOAK_EVIDENCE.md
        false,
        RegressionValidator::NullIndexV1
    },
    {
        "FORMULA_MARKERS",
        "formula_markers_regression.dts",
        "WHAT A '?' MARKER CAN SAY (AIF-169 marker line, owner 2026-11-29: \"Fix the marker line\"). Before the fix a marker of the form \"LABEL:\" + <expr> printed a bare 0 -- the label swallowed -- whenever <expr> used .AND./.OR./.NOT., RECNO(), RECCOUNT(), EOF(), BOF(), DELETED() or ISNULL(): the scalar evaluator behind '?' had none of them, so the expression fell to the predicate evaluator, which read the label as a number. NULL_CONVERT lost 5 markers and NULL_INDEX 4 to it on their first runs. Now the scalar path lexes the dotted operators and evaluates those cursor functions against the open table; the predicate path joins text + a logical as .T./.F.; and text + a number there refuses with an operator/operand type mismatch error that FORMULA prints, instead of a silent 0. Twelve FM_ markers (one per form, on an X64 fixture with a NULL row and a blank row; EOF() and BOF() on a second, empty table, because SKIP here stops on the last row instead of stepping onto an EOF row) plus the refusal text. CHANGED 2026-11-30 after the first Windows run: FM_8/FM_9 moved to the empty table, and a logical field now reads as a logical value in the scalar path (it printed the byte T). MUTATING (SANDBOX; the table is erased at the end).",
        true,   // PROMOTED 2026-11-30 (owner card): two PASS on build a5c14ecc (Nov 30 2026 05:48:12), coordination/SOAK_EVIDENCE.md
        false,
        RegressionValidator::FormulaMarkersV1
    },
    {
        "NULL_INX",
        "null_inx_regression.dts",
        "NULL IN AN INX KEY (AIF-169, owner 2026-11-29: \"all in recommended order\", INX after the marker line). INDEX ON and REINDEX keyed every row from get(), and get() of a NULL is \"\", so a NULL was keyed exactly like a blank: it sorted among the blanks and INDEXSEEK for a blank could land on it. INX now uses the P4 rule (include/cli/inx_null.hpp): a nullable field's key carries a class byte, NULL 0x00 and value 0x01, so NULL is first under ASC and last under DESC and a seek probe never equals a NULL key; a 2INX key over a nullable field is one byte longer, which is also how an INX written before the change is recognised. SET INDEX and INDEXSEEK refuse such a file by name and REINDEX INX rebuilds it. INX attaches to classic tables only, so the fixture is a VFP table. Nineteen NI_ markers (2INX ASC and DESC, 1INX, a blank -> NULL edit rebuilt by REINDEX INX, an old-format file rebuilt and re-attached), three INDEXSEEK results read from the transcript, and the two refusals. Not covered: USE ... INDEX and WORKSPACE restore attach an INX without the SET INDEX check. MUTATING (SANDBOX; ERASE sweeps the tables and their .inx files).",
        true,   // PROMOTED 2026-11-30 (owner card): two PASS on build a5c14ecc (Nov 30 2026 05:48:12), coordination/SOAK_EVIDENCE.md
        false,
        RegressionValidator::NullInxV1,
        true    // routed channel: the SET INDEX refusal prints through cli::cmdout
    },
    {
        "X64NULLASSERT",
        "x64_null_assertions.dts",
        "x64 NATIVE NULL IS ASSERTABLE (AIF-169 P1, 2026-11-29). The x64 twin of NULLASSERT. Until P1, CREATE X64 ... NULL made a NOT NULL field and said nothing: the x64 writer wrote every descriptor's flags as zero and never read the NULL declaration. P1 gives x64 a declared trailing null bitmap (DESIGN_X64_NATIVE_NULL_V1 sections 3.1-3.4; rulings R1-R3). 22 graded lines, 6 guards (XN_G*) and 16 arms (XN_T*), every one a field-value comparison after LOCATE FOR ISNULL(...), as in NULLASSERT. Nine nullable fields make the bitmap two bytes and F9 owns bit 8, so XN_T4 and XN_T10 can only pass if the second byte is placed and sized right. XN_T3 nulls a date. XN_T13 is R2: an APPEND BLANK row is blank, not NULL. XN_T14 asks PRIMARY on a NULL field and requires that nothing was generated; XN_T15 is its control, PRIMARY on a NOT NULL field of the same table generating KEYNO = 7. NOT CLAIMED HERE: byte layout, byte identity of tables with no NULL field, and the reader's refusals of tampered headers -- a marker cannot read bytes, and those live in the ctest dottalkpp_x64_null_format_test. Not in the curated suite until it has three green runs.",
        true,   // PROMOTED 2026-11-30 (owner "yes"): two PASS on build 0c098c84 (Nov 30 2026 06:03:08), coordination/SOAK_EVIDENCE.md
        false,
        RegressionValidator::RemainingDefaultV1
    }
    ,
    {
        "PKPOLICY",
        "pk_policy_regression.dts",
        "PRIMARY KEY POLICY: WHAT HOLDS TODAY, AND WHAT THE POLICY WORK MUST MAKE HOLD (AIF-156, 2026-09-06). x64base DECLARES a primary key (SET UNIQUE FIELD <f> PRIMARY), GENERATES it on APPEND into a BLANK key field inside try_lock_table/unlock_table so max+1 is taken by one writer at a time, and RESERVES a deleted row's key until PACK because a deleted row can be RECALLed -- all three deliberate, all three worth keeping, and NONE of them enforcement. IT ENFORCED THE KEY NOWHERE, MEASURED 2026-09-06 on build Sep 05 2026 21:18:51: a native REPLACE wrote a duplicate over a PRIMARY key and it SURVIVED A CLOSE AND REOPEN, and SQLSEL INSERT committed a second duplicate through the table buffer and WAL. ALL THREE OF THE ARMS THAT EXISTED THAT DAY WENT GREEN, RE-MEASURED 2026-09-07 on build Sep 07 2026 09:20:18: SQLSEL INSERT and SQLSEL UPDATE are refused at validate_field_constraint_for_store, which both reach through evaluate_store_expression, and native REPLACE now writes through xbase::cli::replaceFieldStored() -- the field-write funnel declared in include/xbase_cli.hpp on 2026-07-30 and never defined until AIF-156 built it. AND THREE OF THREE WAS NOT AN ENFORCED KEY: this spec has never asked about CALCWRITE, REPLACE_MULTI, BROWSE or RECORDVIEW editing, COPY, SORT or IMPORTSQL, and a crude count found roughly 86 candidate direct-write call sites across 21 files -- CORRECTED 2026-09-07 TO 28 SITES IN 19 FILES, 27 after CALCWRITE was routed. The 86 was a crude grep that counted comments, counted these very registry summaries (which discuss replaceFieldStored at length inside string literals), and counted name-keyed wrapper calls like w.set(\"ID\", ...) that are not field writes. tools/staging/check_field_write_callers.py is the measurement -- CORRECTED 2026-09-07 TO 28 SITES IN 19 FILES, 27 after CALCWRITE was routed. The 86 was a crude grep that counted comments, counted these very registry summaries (which discuss replaceFieldStored at length inside string literals), and counted name-keyed wrapper calls like w.set(\"ID\", ...) that are not field writes. tools/staging/check_field_write_callers.py is the measurement. What closes that gap is a STATIC gate over the callers, because no runtime marker can enumerate a call site. VALIDATE UNIQUE then found what it was built to find. FIFTEEN GRADED MARKERS, DERIVED NOT DECLARED: seven guards PKP_G1..G7 and eight arms PKP_T1..T8, contiguous -- count them, because an errored marker in this language PRINTS NOTHING rather than going red and a transcript with fourteen is a spec that lost a claim. PKP_G5 EXISTS BECAUSE THE FIRST RUN OF THIS SPEC WAS BLIND ON PART B: Part A closes PKPOL to build the dirty fixture, a bare SELECT 1 then selected an area with NO FILE OPEN, and T4/T5/T6 printed .F. because NOTHING RAN -- the value this spec expects today, so it PASSED. The right answer for the wrong reason, and a ratchet that could never have fired when enforcement arrived. G5 reopens the table and is a HARD GATE on the acceptance count. A CLOSE FOLLOWED BY A SELECT IS NOT AN OPEN, which is the USE_AGAIN/WSENV/MWXSHAKE-5C shape arriving for the fifth recorded time, in a spec whose own header warns about it. THE HALVES ARE GRADED DIFFERENTLY AND THAT IS THE DESIGN. PART A (G1..G4, T1..T3) is green today and locks in what already works; PKP_T1 deletes record 3 and requires the next APPEND to issue 4, PKP_T2 recalls record 3 and requires it to still read 3, which is the pair that would red if the generator ever stopped scanning deleted rows -- the exact trap an index-backed fast path falls into, and the reason compute_next_numeric() is still an O(n) scan on purpose. PART B (T4..T8) is the ACCEPTANCE CRITERION for write-time refusal and is GREEN AS OF 2026-09-07, asserted as FIVE SEPARATE ARMS rather than one because native REPLACE, SQLSEL INSERT, SQLSEL UPDATE and the two legacy verbs each reach a field write by their own path and a fix wired into one is not evidence about the other -- which is exactly what happened: the first increment turned T5 and T6 green and left T4 untouched, and had this been one arm instead of three that transcript would have read as a win. THE SAME LESSON THEN ARRIVED ONE LEVEL UP: three arms is itself too few for the native side, which has at least five doors across three files, and the answer was to CONSOLIDATE THE ROUTE rather than mint arms -- one funnel, plus a static gate proving nobody goes around it. THE VALIDATOR IS A RATCHET THAT FAILS IN BOTH DIRECTIONS: kPkAcceptanceExpected records how many Part B arms were green when this spec was last reviewed, so enforcement ARRIVING fails the spec until a human bumps the constant deliberately, and enforcement REGRESSING fails it too. Without that, a permanently-red half is DEF_FAMILY's mistake repeated -- markers with no grader, green by construction. NOT CLAIMED, stated rather than implied: PERSISTENCE ACROSS A RESTART (the declaration lives in a process-local map that unique_registry.cpp calls 'not persistent schema metadata'; a .dts runs in ONE process so no marker here can ask the question, and a two-run harness is step 1 of the lane); CONCURRENCY (one writer cannot exercise the table lock); REFERENTIAL INTEGRITY (out of scope, nothing here declares a foreign key). EVERY ANSWER IS A FIELD READ, never console text: if the cell still holds its original value the write was refused, if it holds the new one it was not. EXPLICIT-RUN AND IT MUST STAY THAT WAY WHILE PART B IS RED -- a partially-red spec must not enter REGRESSION CURATED SUITE. Promote on the NULLASSERT precedent only after Part B is green and soaked: two green runs on a build nobody changed anything on, then the flag moves, then a REBUILD, then read REGRESSION LIST for the [curated suite] tag BEFORE believing the run. SECOND INCREMENT 2026-09-07, RATCHET 3 -> 5: PKP_T7 and PKP_T8 measure the LEGACY bare INSERT and UPDATE verbs -- cmd_sql_insert.cpp and cmd_sql_update.cpp, registered at shell_commands.cpp:458-459. THEY ARE A SECOND DOOR AND T5/T6 NEVER TOUCHED IT: those two measure SQLSEL INSERT and SQLSEL UPDATE, which are different files reached by a different registration, so 'three of three' had described an enforced key for a day while a bare INSERT could still write a duplicate primary key. PKP_G6 AND PKP_G7 SHIPPED WITH THEM AND ARE THE MORE INTERESTING HALF: T7 and T8 both read 'refused' from a write NOT HAPPENING, and a verb that did nothing at all -- unregistered, unparsed, or a WHERE matching no row -- reads identically. G6 proves the INSERT verb appends, G7 proves the UPDATE verb's WHERE reaches record 3, and both write a NON-KEY field so neither is a second measurement of the policy. That is PKP_G5's lesson for the sixth recorded time in this tree and the first time it was designed in rather than discovered after. T7 ALSO ASKS WHETHER THE REFUSAL LEFT A BLANK ROW: the legacy INSERT appends first and writes second, so a gate before the field write rather than before appendBlank() would refuse the duplicate and still grow the table, which is why the arm reads LNAME = 'EPS' and not LNAME <> 'DUP7'. REPLACE_MULTI WAS GATED THE SAME DAY AND IS STILL UNASSERTED HERE, named rather than counted, because multirep_buffering_regression.dts was retired to _to_delete/ on 2026-09-04 and nothing replaced it -- a fix with no arm, recorded as one. AND THIS SPEC'S OWN ERASE FOUND A SEPARATE DEFECT ON 2026-09-07: it reported 'FAILED: PKPOL.dbf.tbj (used by another process)', which was the process's own leaked handle. enlist_sql_transaction opens the write-ahead journal before any change exists, cmd_ROLLBACK calls journal_note_rollback only inside `if (!tb.empty())`, and a transaction the primary-key gate refuses never buffers a change -- so an EMPTY transaction leaked the FILE* for the life of the process and orphaned a header-only .tbj. Fixed by closing the journal in release_sql_transaction, the pair of the enlist that opened it. IT WAS ONLY VISIBLE BECAUSE ERASE HAD JUST LEARNED TO SWEEP .tbj: the orphan had been landing silently for as long as the journal has existed, and an older one with a WSL-era path was sitting in the same directory. THIRD INCREMENT 2026-09-23, RATCHET 5 -> 7 AND MARKERS 15 -> 19 (18 for one red run -- see below): PKP_G8, PKP_T9 and PKP_T10 measure IMPORTSQL FILE, the SIXTH door and the first BULK CREATION path this spec asks about -- cmd_importsql.cpp's row loop was append_fenced() plus raw area.set() with no gate and no mint, so on a stamped table a source file's duplicate keys landed silently and a key field beyond the source columns stayed BLANK, the one state the funnel then refuses to let anyone repair. THE OWNER RULING IS THE DESIGN: identity is house-owned, meaning is data. A source key may embed meaning (a VIN does) and is DEMOTED to an ordinary data column, never imported into the house key; the house key is minted at append. Columns map BY POSITION, so coverage of the key is knowable from the column count and the refusal fires BEFORE THE FIRST ROW. T9 reads the refusal from GO 6 failing with the cursor parked on EPS -- by data, the T5/T7 shape. T10 imports past the key into a table whose key is deliberately NOT named SID, because plan_sid_if_needed mints that spelling with no declaration at all (PKP_P1 proves it) and an arm the magic name would satisfy measures the name, not the import path. G8 is G6's reason a third time: both arms read rows appearing or not appearing, and an unparsed verb or a missing fixture file also appends nothing, so the verb is proven on an unkeyed table first. The fixtures are pk_import_covers_key.psv and pk_import_data_only.psv, COMMITTED at the data root -- tracked data files under dottalkpp/data are precedented (the help DBFs, the schema txt files); bufvis2_probe.csv sits there too but is untracked scratch and is NOT the precedent -- because EXPORTSQL is still a stub and no script-side command writes a text file, so a fixture the spec reads must exist before the spec runs. AND THE EXTENDED SPEC'S FIRST RUN WENT RED, WHICH IS THE RATCHET WORKING: on build Sep 23 2026 16:01:40, T9 read .F. -- not because enforcement failed but because the section's CREATEs had CLOSED PKPOL out of area 1 (CREATE closes the current area before writing, its own usage says so), so the import refused for the WRONG reason and the arm was blind. G8 and T10 were witnessed green on that same red run (PKEY minted 2), so the mint and the verb were already proven. PKP_G9 is the correction -- T9's own fixture-open guard, the exact G5 shape, markers 18 -> 19 -- and the seventh recorded arrival of A CLOSE FOLLOWED BY A SELECT IS NOT AN OPEN, this time caught by the validator BEFORE anything was committed rather than by the owner after. Disposable PKPOL/PKPDIRTY/PKIMPG/PKIMP tables in DBF/SANDBOX, erased at both ends; mints no catalog rows.",
        false,
        false,
        RegressionValidator::PkPolicyV1,
        true // VALIDATE UNIQUE and the shell both print through routed channels
    }
    ,
    {
        "PKDURABLE",
        "pk_durability_regression.dts",
        "A PRIMARY KEY DECLARATION SURVIVES A RESTART, AND THIS IS THE ONLY SPEC IN THE TREE THAT CAN SAY SO (AIF-156, 2026-09-07). A .dts RUNS IN ONE PROCESS -- not a gap in PKPOLICY but a LIMIT OF THE INSTRUMENT, and PKPOLICY's own header says so under NOT CLAIMED: no marker in it can distinguish a designation READ BACK from the x64 header from one merely remembered in a map that had not died yet. Until 2026-09-07 the answer was the second. unique_registry.cpp held the designation in a static std::unordered_map under its own boundary comment 'not persistent schema metadata', so a fresh session without a redeclare let REPLACE overwrite a primary key IN SILENCE on a build where all three PKPOLICY arms read green. THE SPEC IS A THIN WRAPPER AND ASSERTS ALMOST NOTHING ITSELF. The measurement runs in TWO CHILD PROCESSES: run 1 creates PKDUR, declares SET UNIQUE FIELD EMPNO PRIMARY, mints keys 1 and 2, and EXITS LEAVING THE TABLE ON DISK -- deliberately, because every other fixture in this tree cleans up after itself and this one must outlive its process or there is nothing to reopen; run 2 opens it, ISSUES NO DECLARATION AT ALL, and tries to duplicate the key. GRADING HAPPENS IN C++ BECAUSE IT MUST: `!` is std::system(), so a child's stdout never passes through the stream AlternateCapture swaps, and a transcript-reading validator would see NONE of the child markers. The children write theirs through SET ALTERNATE and validate_pk_durability() READS THOSE CAPTURES OFF DISK. A VALIDATOR CAN OPEN A FILE AND A MARKER CANNOT -- that asymmetry is the only reason a cross-process claim is assertable here at all. WHAT THE SPEC ITSELF CONTRIBUTES is the one thing the captures cannot supply: PKDUR_G0 prints before the shell-out and PKDUR_G1 after it, so a transcript with G0 and no G1 says the launch DIED -- PowerShell, an execution policy, an unbuilt runtime -- which is a different finding from a durability failure and must not be reported as one. FIFTEEN CHILD MARKERS, TEN OF THEM GUARDS, AND TWO ARMS THAT ARE SUPPOSED TO PRINT .F. -- the validator grades against an EXPECTED VALUE rather than against green, because a spec whose correct reading includes a red cannot be graded any other way. PKD_W3 is the load-bearing one: it proves the refusal fires IN THE DECLARING PROCESS, so a red in run 2 cannot be confused with enforcement being broken on this build entirely, and the validator reports UNPROVEN rather than FAIL when a guard reds. PKD_T2 closes and reopens after the refusal, because a write that got through and merely failed to flush would read green on T1 and red there. MISSING IS COUNTED SEPARATELY FROM RED, the house COUNT THE MARKERS rule applied to a file instead of a transcript: an errored marker prints nothing rather than going red, so seven of eight green is a lost claim wearing a clean face. THE CHILD LAUNCHER INVOKES THE EXE DIRECTLY and does not go through datarun.ps1, because that calls Update-DotTalkRuntimeExe which may COPY the runtime -- and the parent process holding the launcher open IS that runtime; copying over a running binary fails on Windows. It copies nothing and sets no environment. FIRST MEASURED 2026-09-07 by the standalone driver tools/staging/pk_durability_two_run.ps1 on build Sep 07 2026 12:55:02: 8 markers, 8 green, 0 red, 0 missing, with 'REPLACE: SID: is the PRIMARY key and cannot be written.' printed by a process that never declared the key. NOT CLAIMED, stated rather than implied: THE LONG-NAME HAZARD -- primary_field() returns a NAME and is_primary_field_() compares it against field_name_upper(), and SID is three characters, so this fixture CANNOT expose a mismatch between a long logical name and its 10-byte descriptor token, the exact class AIF-157 consolidated onto xfg::resolve_field_index_std; CONCURRENCY (two processes in sequence, not at once); and everything the write funnel does not cover -- CALCWRITE, REPLACE_MULTI, BROWSE and RECORDVIEW editing, COPY, SORT, IMPORTSQL. Durability of the DESIGNATION says nothing about completeness of the REFUSAL. THE VALIDATOR HAS BEEN OBSERVED REPORTING PASS ON A RUN THAT NEVER HAPPENED, AND THE FIX WAS WHERE THE GUARD SITS, NOT WHAT IT CHECKS. MEASURED 2026-09-07 on build Sep 07 2026 14:24:17: a session started WITHOUT DOTTALK_ALLOW_HOST_COMMANDS=1 printed BANG: refused for member.ai.regression, the children never ran, and the validator graded the .alt captures left on disk by the PREVIOUS successful run and reported PASS -- 8 of 8 markers green across TWO PROCESSES. G0 and G1 were honestly green and COULD NOT have caught it: the bang command RETURNS NORMALLY AFTER A REFUSAL, so reached-the-shell-out and shell-out-returned are both true on a run where nothing launched. They separate a launcher that DIED from one that RAN, never one that was never permitted to start. The stale-capture hazard was KNOWN -- it was written into the commit message that introduced it -- and the deletion was placed in the CHILD LAUNCHER, downstream of the very gate that refuses to start the launcher. THE FIRST REPLACEMENT WAS ALSO WRONG AND ALSO MEASURED, the same day: a transcript check for the launcher's own completion line, which a child process CANNOT deliver, because its stdout goes to the console handle and never passes through the stream the routed capture swaps. It turned a passing measurement red while the children's lines sat on the operator's screen, and pk_durability_child.ps1's own header comment had already said so in as many words. WHAT HOLDS NOW: the PARENT clears both captures in run_regression_script BEFORE anything the host-command policy can refuse, confirms they are gone by asking the filesystem rather than reading remove()'s verdict, and prints a pre-clear sentinel that validate_pk_durability() requires. A refused shell-out therefore leaves NO capture at all and is reported as an unrun measurement. THE TRANSFERABLE RULE, worth more than this spec: A GUARD AGAINST EVIDENCE SURVIVING A RUN HAS TO SIT WHERE THE RUN CANNOT SKIP IT, AND IT HAS TO ANNOUNCE ITSELF ON A CHANNEL THE GRADER ACTUALLY READS. EXPLICIT-RUN, and it should stay that way until the nesting is understood: this is the first spec that LAUNCHES PROCESSES, and what a `!` shell-out does inside REGRESSION CURATED SUITE -- to the routed channel, to path slots, to a suite that already holds files open -- is UNMEASURED. Mints no catalog rows. The two child scripts carry absolute paths and that is a known debt recorded in their commit. AIF-158, 2026-09-08 -- THE FIXTURE WAS RENAMED AND THE RENAME WAS THE INSTRUMENT. PKDUR is now (EMPNO N(6,0), SID N(6,0), LNAME C(12)) with EMPNO declared PRIMARY and SID declared NOWHERE. SID stays as a LIVE CONTROL riding in the same row as the arm, written by the same APPEND: plan_sid_if_needed() mints any field with that spelling and asks no registry and no header, so PKD_G5 green beside PKD_T3 tells generation-by-name apart from generation-by-stamp. AN EARLIER CUT OF THIS MEASUREMENT HAD NO SUCH CONTROL, READ GREEN, AND PROVED ONLY THAT THE FIXTURE'S KEY FIELD WAS NAMED SID. The rename immediately exposed a defect no spec in the tree could see: finalize_appended_record() ran two generators in sequence and compute_next_numeric() restores its cursor with A.readCurrent(), which RELOADS THE RECORD BUFFER FROM DISK -- so the second generator's scan destroyed the first one's value and the declared primary key reached disk BLANK, in the declaring process, unfillable afterwards because the funnel refuses every write to a primary key. Every fixture in this tree that generates a key names it SID, so exactly one generator ever fired and there was nothing to destroy. Fixed by planning all key values first and applying them in one pass. IT THEN MEASURED THE ASYMMETRY IT WAS EXTENDED FOR, and the answer was a defect: unique_reg::primary_field() read the FILE while unique_reg::list_unique_fields() read the process map only, so a fresh process ENFORCED a key it would not MINT. PKD_T3 read .F. Fixed by merging the header-stamped primary into list_unique_fields, file first and cache second, the shape primary_field() has used since AIF-156; PKD_T3 now reads .T. PKD_T3B AND PKD_T4 ARE EXPECTED RED AND THAT IS NOT A CONCESSION. T3B is the complementary half of T3 -- both read EMPNO, one asks '= 3' and the other '= 0' -- and it exists so the arm cannot be made unfalsifiable by writing down only the outcome its author expected; measured the same day, a BLANK numeric field is not zero, so T3B reads .F. either way. T4 tries to overwrite a minted key by hand and the refusal IS the policy, so a GREEN T4 would mean enforcement had been lost.",
        false,
        false,
        RegressionValidator::PkDurabilityV1,
        true, // the spec's own markers print through the routed channel
        true  // AIF-156: needs a `!` shell-out; see ActingIdentityBracket
    }
    ,
    {
        "ODBC_DRIVER",
        "odbc_driver_regression.dts",
        "THE ODBC DRIVER REGRESSION (AIF-177, owner ruling 2026-12-07: the driver joins the REGRESSION system as one explicit-run spec). A thin wrapper on PKDURABLE's shape: the spec shells out to tools/odbc_inspect/Invoke-OdbcRegression.ps1, which runs the inspection harness once per driver flavor (nolmdb, then lmdb). Each flavor builds its driver from the working tree, runs the bindings/odbc ctest suite, generates fresh fixtures plus a copy of the Cascade ERP tables, and runs the probe matrix (tools/odbc_inspect/probes.psd1) through the Windows Driver Manager; reports go to build-odbc-regression/reports (gitignored). GRADING HAPPENS IN C++ BECAUSE IT MUST: the child's stdout never reaches the routed capture, so validate_odbc_driver() reads the child's summary file from the TMP slot, whose path the runner passes in X64BASE_ODBC_REGRESSION_SUMMARY. The runner deletes the old summary BEFORE the shell-out and prints a sentinel the validator requires, so stale evidence cannot grade (PKDURABLE's lesson). PASS needs both flavors' lines to read PASS and the verdict line to read PASS; a flavor line that is missing is a FAIL, never a skip. WHAT THE PROBES COVER: connection and SQLGetInfo, type info, SELECT (WHERE, ORDER BY, joins, aggregates, alias without AS), parameters, catalog calls (SQLTables, SQLColumns, nullability agreement, primary keys, statistics, special columns, empty foreign-key and procedure sets), SQLFetchScroll(NEXT) and its HY106 refusals, .NET clients, ACCESS=READWRITE DML with transactions, locks and crash recovery, memo copy-on-write, lmdb index maintenance, and the Cascade ERP: 43 table and view counts against the bundle's SQLite carrier and the GL journal balance (14,794.75). REQUIREMENTS: DOTTALK_ALLOW_HOST_COMMANDS=1, Windows, Visual Studio 2022 C++ tools, CMake, 64-bit PowerShell 7, vcpkg and .venv312. EXPLICIT-RUN: a run builds two drivers and takes minutes. Writes no table, catalog row, DSN or installed driver. Mints no catalog rows.",
        false,
        false,
        RegressionValidator::OdbcDriverV1,
        true, // the spec's own markers print through the routed channel
        true  // needs a `!` shell-out; see ActingIdentityBracket
    }
    ,
    {
        "MOODLERO",
        "moodlero_regression.dts",
        "THE MOODLE READ-ONLY REGRESSION (AIF-197, ruling M-k: opt-in, against the local moodle-docker sandbox). OPT-IN: with DOTTALK_MOODLE_TEST_SITE unset it reports UNMEASURED and does not run, and the same when the build has no MOODLE (non-DEVELOPMENT products), when DOTTALK_ALLOW_HOST_COMMANDS/DOTTALK_ALLOW_NETWORK are off, or when the acting member may not use MOODLE's network verbs (AI members never may). Those refusals are correct behavior, so none of them is a FAIL. WHEN IT RUNS, the runner first sets X64BASE_MOODLE_SITE to the test site for this process (so the operator's saved site is not changed), deletes that site's old MDL* tables and checks they are gone (a table from an earlier run cannot grade: PKDURABLE's lesson), prints a sentinel the validator requires, and points the DBF slot at the table directory so the script's bare USE lines open this run's tables; both are put back afterwards. The script proves three refusals that send nothing (a _view_ function name, plain http to a non-loopback host, a token typed on the command line), runs PROBE and PULL (5 of 5 steps), then reads the claims back FROM THE TABLES: MDLSITE one row as lti_student1, MDLCOURSE has LTI101, MDLASSIGN has Lab 1 out of 100, MDLGRADE has the assign row at 87. The test site must be the seeded sandbox (labtalk/lti/sandbox/moodle_sandbox.sh up, seed, ws-token). Every MDLRO_ marker must print and read .T.; a missing marker is counted apart from a red one. NOT CLAIMED: CONTENTS, SUBMISSION and CALENDAR values, DPAPI tokens (Windows), and writes to Moodle (there are none). EXPLICIT-RUN. Writes only the test site's MDL* tables under DATA/lms/moodle. Mints no catalog rows.",
        false,
        false,
        RegressionValidator::MoodleReadOnlyV1,
        true, // MOODLE prints with std::cout; markers through the routed channel
        false // no shell-out; MOODLE refuses AI members, so no identity is assumed
    }
    ,
    {
        "CANVASRO",
        "canvasro_regression.dts",
        "THE CANVAS READ-ONLY REGRESSION (AIF-198, ruling CV-l: opt-in; the offline fixture server first, the canvas-lms sandbox as the live second check). OPT-IN: with DOTTALK_CANVAS_TEST_SITE unset it reports UNMEASURED and does not run, and the same when the build has no CANVAS (non-DEVELOPMENT products), when DOTTALK_ALLOW_HOST_COMMANDS/DOTTALK_ALLOW_NETWORK are off, or when the acting member may not use CANVAS's network verbs (AI members never may). Those refusals are correct behavior, so none of them is a FAIL. WHEN IT RUNS, the runner sets X64BASE_CANVAS_SITE to the test site for this process (the operator's saved site is not changed), deletes that site's old CNV* tables and checks they are gone, prints a sentinel the validator requires, and points the DBF slot at the table directory; both are put back afterwards. The script proves three refusals that send nothing (access_token= in CALL, plain http to a non-loopback host, a token typed on the command line), runs PROBE and PULL (6 of 6 steps), then reads the claims back FROM THE TABLES: CNVSITE one row as Casey Student (fake), CNVCOURSE has CNV101 at 87.50, CNVASSIGN has Lab 1 out of 100, CNVGRADE has Lab 1 scored 87.5. Only values the fixture server (labtalk/canvas/fixtures/canvas_fixture_server.py, token via --write-token) and the seeded sandbox (labtalk/canvas/sandbox/canvas_sandbox.sh up, token) share are graded, so either may be the test site. Every CNVRO_ marker must print and read .T.; a missing marker is counted apart from a red one. NOT CLAIMED: ids, CONTENTS, SUBMISSION and CALENDAR values, throttling and same-origin paths (the fixture's unit tests and the C2a proof hold those), DPAPI tokens (Windows), and writes to Canvas (there are none). EXPLICIT-RUN. Writes only the test site's CNV* tables under DATA/lms/canvas. Mints no catalog rows.",
        false,
        false,
        RegressionValidator::CanvasReadOnlyV1,
        true, // CANVAS prints with std::cout; markers through the routed channel
        false // no shell-out; CANVAS refuses AI members, so no identity is assumed
    }
    ,
    {
        "TAGFIELD",
        "index_field_name_resolution.dts",
        "A CDX TAG IS A FIELD NAME, AND THE INDEX LAYER NOW ASKS THE SAME RESOLVER EVERYONE ELSE ASKS (AIF-157 step 3, 2026-09-06). xfg::resolve_field_index_std is the house answer to 'which field is this name' -- it trims, lets logical names win, and for x64 tables accepts the generated 10-byte DBF descriptor token as an alias when it maps uniquely. Eleven files called it and NOTHING UNDER src/xindex/ DID: activeTagFieldIndex1() was upper-only with no trim and no alias, cdx_native_backend and cnx_backend each carried a field_index_for_tag_() (byte-for-byte copies of each other), dbarea_adapt carried a seventh-hand field_index_ci(), and BUILDLMDB had its own loop. All are routed onto the standard resolver and nothing in the corpus exercised what that changed. TWO CLAIMS, TWO MECHANISMS. (1) A tag name LONGER THAN TEN BYTES: the CDX tag directory stores names in char name[32] NUL-padded, trim_copy strips only isspace, and NUL is not isspace -- so field_name_core_ had to absorb the NUL handling that was the ONE capability the retired backend matchers had and the standard resolver lacked. Without it the consolidation was a quiet downgrade. (2) The X64 DESCRIPTOR TOKEN as an alias: COURSE_TITLE_LONG is 17 bytes and its token is COURSE_TIT, which the old upper-only compare could never have matched. THE DISCRIMINATOR IS THE ROW, NOT THE VALUE -- every marker reads TAILKEY, six bytes with nothing about its own resolution in question, and the three orders disagree at both ends, so a tag resolved to the WRONG FIELD reads T2 where T3 is demanded and an engine that walked physically reads T1. UNCOVERED AND NAMED: the mangled ~n token for two fields colliding at ten bytes, and logical-wins-over-a-colliding-token. Both want a second cut; '~' in a tag argument is an unmeasured question about the tokenizer and putting an untested parse inside the arm that proves the resolver would muddy both results. Sets all THREE path slots explicitly -- written the day MWXSHAKE was found red for re-setting two of three after a WORKSPACE SWITCH (R131). SECTION 2 ADDS THE CNX BRANCH (2026-09-06): SET ORDER TAG has TWO validation gates and they are different code -- cmd_setorder.cpp:804 asks cdx_has_tag() (which checks the CONTAINER's tag directory) and :811 asks cnx_has_tag() (which walks area.fields(), making it the SEVENTH field-name matcher in this lane and the one the first sweep missed, because that sweep went through src/xindex/ plus BUILDLMDB and stopped). It compared up_copy(trim(f.name)) with no NUL handling and no alias, so on an x64 table with an ATTACHED CNX -- legal, and by AIF-099 an attached container wins tag resolution -- it REFUSED a descriptor-token tag the resolver accepts, refusal first. Its `#n` ordinal form is NOT routed and must not be: the resolver returns -1 for `#3`, so folding it away would be the quiet downgrade field_name_core_ existed to prevent. SECTION 3 IS THE SECOND CUT (2026-09-06) AND IT IS WHERE THE POLICY ACTUALLY HAS TO CHOOSE: sections 1 and 2 never made the resolver decide anything, because every name there matched one field by one rule, so 'logical names win' had nothing to win against. plan_x64_unique_fallback walks fields IN ORDER and gives the plain token to whoever asks first, so the contest only exists when the field whose LOGICAL NAME is the contested spelling comes AFTER the field that took it as a TOKEN: STUDENT_LAST_NAME -> STUDENT_LA, STUDENT_LABEL -> STUDENT_~1, STUDENT_LA -> STUDENT_~2. Now `STUDENT_LA` is both field 3's authoritative name and field 1's descriptor token, and rule 1 says field 3 wins (T11). T10 is the MANGLED token, deferred in the first cut until '~' was measured: cmd_SETORDER reads arguments with `args >> t` (whitespace-delimited), '#' is the ordinal sigil and '~' is special to nothing. T9 is not a formality -- without it T11's negative ('not field 1') is unfalsifiable, since nothing else shows field 1 is reachable. FOUR ROWS because three cannot separate four worlds: physical T1, field 1 T2, field 2 T3, field 3 T4. STILL NOT COVERABLE FROM A FIXTURE: the resolver's ambiguity branch, which cannot fire -- the planner guarantees distinct tokens and for a generated token field_name_core_ and descriptor_key agree exactly, so at most one field can match. It is defence-in-depth, not dead weight; what is wrong is the resolver's comment implying the RESOLVER decides uniqueness when the PLANNER does. READ RULE: fourteen markers must print and all fourteen read .T.; grep -c '^? \"TAGF_'.",
        false
    }
    ,
    {
        "VARCHARRESET",
        "varchar_area_reset_regression.dts",
        "A CLOSED VARCHAR TABLE MUST NOT POISON ITS AREA (2026-09-08). DbArea::_null_layout is assigned in ONE place -- partitionTrailingSystemField() -- and was reset in NONE, because clearFields() and DbArea::close() are TWO HAND-MAINTAINED TEARDOWN LISTS over the same members and both skipped it. So a VFP table with a VARCHAR field left its bit layout in the work area when it closed; the next table opened there had isVarlengthField_() answer from the stale layout, and storeFieldsToBuffer() took the VARCHAR BRANCH for a plain C() field -- writing the value correctly and then a LENGTH BYTE into that field's last byte. have_bitmap was false on the new table, so NOTHING WAS REFUSED AND NOTHING WAS PRINTED, and the bad byte reached DISK. THE VALUE WAS NEVER LOST: \"GAMMA\" was written correctly and CHR(5) was glued to its end, where ALLTRIM cannot remove it because it is not a space -- which is why the symptom read as a lost write and was not one. THIS SPEC EXISTS BECAUSE THE FIX SHIPPED WITHOUT AN ARM. The defect was found by a SECOND-ORDER symptom -- REGRESSION CURATED SUITE then an explicit REGRESSION PKPOLICY went red on four markers while PKPOLICY alone read 15 of 15 -- and EIGHT hypotheses were refuted by measurement before the AREA was suspected at all: the magic name SID, the declaration, a second APPEND, is_unique_field(), the std::cout rdbuf swap, TABLE BUFFER, the nullable table, and the regression harness itself. Nothing in the corpus asserted that closing a varchar table leaves an area clean, so nothing could see it. FOUR CASES IN FOUR AREAS, EACH DROPPING ONE PROPERTY of the caught shape, so a future red says WHICH property returned rather than merely that something did: A intervening X64 three-field (shape change alone), B intervening VFP with no varchar and no null (VFP-ness alone), C intervening VFP with V(10) AND NO NULL (the varchar alone), D the caught shape with V(10) NULL. MEASURED PRE-FIX: A green, B green, C RED, D RED -- B and C differ by ONE CHARACTER, C(10) against V(10), which is what identified the varchar and exonerated nullability, VFP-ness and shape change. AREAS ARE CONTAMINATED INDEPENDENTLY (area 2 stayed clean while area 1 was broken in the same process) and that is what lets four cases share one run without poisoning each other. NINE GUARDS AND SIX ARMS, FIFTEEN GRADED MARKERS -- count them, an errored marker PRINTS NOTHING rather than going red. Every case carries intervening_live and arm_key_minted because a red arm and a case that NEVER EXECUTED read identically; a failed guard returns UNPROVEN, not FAIL. VAR_TD_survived_reopen closes and reopens because the corruption was DURABLE and a buffer read cannot see that. NOT CLAIMED: that _extras and _null_flags are cleared on close -- as of 2026-09-08 DbArea::close() still leaves BOTH standing and no marker here can see them; that any field index other than #2 is safe; that a different varchar WIDTH behaves the same; anything across a RESTART. EXPLICIT-RUN UNTIL SOAKED on the NULLASSERT precedent -- two green runs on a build nobody changed anything on, THEN the flag moves, THEN a REBUILD, THEN read REGRESSION LIST for the [curated suite] tag BEFORE believing the run. Disposable tables in DBF/SANDBOX, erased at both ends; mints no catalog rows. PROMOTED TO THE DEFAULT SUITE 2026-09-08, AND THE SENTENCE ABOVE ABOUT BEING EXPLICIT-RUN IS LEFT STANDING BECAUSE IT WAS THE CONDITION AT THE TIME. THREE GREEN 15/15 RUNS BEFORE THE FLAG MOVED, and the last two are the ones that count: build Sep 08 2026 15:13:56 (first green), then 15:23:52 TWICE WITH NOTHING CHANGED IN BETWEEN. The middle run alone would NOT have satisfied the soak -- a NULLASSERT summary string was edited between runs one and two, and \"a string literal cannot affect execution\" is exactly the harmlessness argument this lane spent a day being wrong about, so a third run was taken rather than the argument made. THE REASON FOR PROMOTION IS A MEASURED COVERAGE HOLE, NOT THE SOAK -- the RELSCOPE2 and NULLASSERT precedent. REGRESSION CURATED SUITE could not reach ONE INCH of this: a closed varchar table poisoning its area wrote BAD BYTES TO DISK with nothing refused and nothing printed, and the suite stayed green through all of it. The defect surfaced only when an operator typed REGRESSION CURATED SUITE and then REGRESSION PKPOLICY. THE VALIDATOR HAS BEEN PROVEN TO FAIL BEFORE PROMOTION, which is the half DEF_FAMILY's entry says is usually left unmeasured: no rebuild is needed because the .dts is DATA read at runtime, so the registered spec was swapped for deliberately broken copies and restored in a finally block (verified byte-identical after). Breaking an ARM read FAIL naming VAR_TC_varchar_alone with its full diagnosis and 15 markers still printed, exactly one red; breaking a GUARD read UNPROVEN naming VAR_GC_intervening_live and correctly did NOT report it as a failing arm. THE COST IS NEAR ZERO: no catalog rows (none of the three minting verbs, mints_catalog is false), no LMDB, no index containers, nine disposable tables in DBF/SANDBOX erased at both ends. IT RUNS LAST BY DECLARATION ORDER AND THAT IS NOT CLAIMED AS SAFE -- see the correction filed against NULLASSERT in this same file (8fba98c5c), which is that \"it runs last\" is a statement about ORDER and never a proof of ISOLATION. What IS true here is that it runs AFTER NULLASSERT, the spec whose leaked state started this, so the in-suite run is a live check of the fix under the exact sequence that produced the original red.",
        true,   // PROMOTED 2026-09-08 -- three green 15/15 runs, the last two on a
                // build nobody changed anything on; see the summary for the
                // coverage argument and for the validator's proven FAIL path
        false,
        RegressionValidator::VarcharAreaResetV1,
        true // markers are `?` output; the routed capture is a SUPERSET, per PKPOLICY
    },
    {
        "METAREPORT",
        "metadata_report_regression.dts",
        "THE REPORTS THAT NAME A CONTAINER, AN ENV OR AN ORDER MUST NAME THE ONE THE ENGINE ACTUALLY USES (2026-09-10, from the metadata scan of the same day). Four verified falsehoods shipped as ab9905e56 and NOT ONE OF THEM HAD AN ARM: REGRESSION CURATED SUITE was green through the whole defect and would have stayed green through its return. This spec is that missing instrument. IT IS GRADED BY A VALIDATOR AND NOT BY MARKERS, AND THAT IS FORCED RATHER THAN CHOSEN. Every claim here is CONSOLE TEXT -- a path, an envdir, a parenthetical -- and a marker in this language is a FIELD-VALUE comparison, the limit already recorded against LIST, COUNT and RECNO (the IDXDIFF precedent). MetadataReportV1 reads the routed capture and grades EIGHT FENCED BLOCKS, MR-P1 through MR-P8. A MISSING BLOCK IS A FAILURE, never a skipped check: that is the house COUNT THE MARKERS rule applied to fences, because a spec that quietly stops printing one of its eight would otherwise pass while asserting seven things. NOT ONE ASSERTION IS A LITERAL PATH. Every path claim is either an EQUALITY BETWEEN TWO VERBS' ANSWERS or a claim about an EXTENSION, so a clone on another drive letter grades identically and renaming the fixture touches nothing in the validator. Comparisons fold case, because these are Windows paths and a case-only difference is not a defect; the ORIGINALS are printed on failure. THE DISCRIMINATOR IS A SLOT THAT MOVES, AND THAT CORRECTS THIS TREE'S OWN WRITTEN ASSUMPTION. Both the scan and ab9905e56's commit message said proving the CDX INFO repair needed a two-workspace fixture with doubled basenames and divergent INDEXES/LMDB roots, and that no such fixture existed. IT NEEDS NO FIXTURE AT ALL. Attach a container, then re-point the INDEXES slot somewhere the container is not: a build whose reuse branch fires answers from the ATTACHMENT, a build that falls through to resolve_cdx_token(stem) answers from the SLOT. One SET PATH line replaced a fixture nobody had built. MR-P1 IS A CONTROL AND IS NOT EVIDENCE, stated so it is never read as one: while the slot still agrees with the attachment BOTH builds answer the same thing, and P1's only job is to supply the value P2 is measured against. If P1 names no container the validator reports UNPROVEN rather than FAIL, because an arm with no reference value has not failed, it has not run. MR-P3 IS THE MIRROR AND THE HALF THAT BIT HARDEST, and it must be READ BY THE EXTENSION AND NOT BY THE VERDICT. With a .cnx attached the old predicate FIRED and handed the .cnx path to a CDX verb, which then reported not-found on a file that exists. In this block 'file not found' is the CORRECT answer -- the x32 tree has no .cdx -- so what is graded is that the path ends .cdx and that no .cnx appears anywhere in the block. An arm that graded the verdict would have read this backwards. MR-P4 IS AN ORACLE FROM CODE NOBODY CHANGED. SET INDEX prints the env the backend opens; P5's echoed envdir must equal it. That is what makes the claim assertable without a literal path, and it is the same shape as the SQLSEL specs' use of SQLite: the reference comes from an instrument the change under test cannot have moved. The two slots are DIFFERENT ROOTS in this run on purpose, so gluing '.d' onto the container path lands under INDEXES while the backend opens what resolve_lmdb_env_for_cdx() returns, rooted at LMDB. MR-P8 IS THE COUNTERWEIGHT AND IS THE REASON THE FIX CANNOT OVERSHOOT. A change that forced PHYSICAL unconditionally would pass P6 and P7 and be EXACTLY as wrong as the defect was, so a chosen tag must still bring a real direction back -- asserted in the SAME run, four lines below the PHYSICAL readings, so the two cannot both be accidents. EXPLICIT-RUN, AND IT MUST STAY THAT WAY UNTIL IT IS SOAKED. Promotion doctrine is the NULLASSERT precedent: two green runs on a build NOBODY CHANGED ANYTHING ON, then the flag moves, then a REBUILD, then read REGRESSION LIST for the [curated suite] tag BEFORE believing the run -- NAV_NATURAL's entry records a whole REGRESSION CURATED SUITE wasted on skipping that last step. The soak is now enforced by tools/staging/check_soak_evidence.py, which blocks a false->true flip that does not name two PASS runs on ONE build in coordination/SOAK_EVIDENCE.md. THE VALIDATOR WENT RED ON 2026-09-10 AND THE DEBT IS PAID -- but read what it MEASURED, not what it was predicted to. The three repaired .cpp files were restored from 0db8c64d3 into the working tree, rebuilt, run, restored to HEAD, rebuilt and run again: FAIL then PASS on the SAME fixtures one minute apart (builds Sep 10 2026 15:20:10 and 15:21:17), L3 six of six at both ends of both runs. A validator that has only ever passed has an unmeasured FAIL path -- DEF_FAMILY's recorded mistake -- and this one no longer does. MR-P2 WAS CONFIRMED AND THE PREDICTION UNDERSTATED IT. It was predicted to name a container under INDEXES\\SANDBOX. It did -- and there IS one there, carrying FOUR tags against the attached container's SIX. So the pre-fix verb did not error and did not come up empty: it confidently reported a FOUR-TAG DIRECTORY FOR A SIX-TAG TABLE. That is R131's defect in the flesh, a report about one workspace's tree for a table opened out of another's, delivered with nothing to suggest anything was wrong. A prediction of 'not found' would have been the comfortable answer and it was not the true one. MR-P3's EVIDENCE IS IN THE TRANSCRIPT AND WAS NOT GRADED, and that distinction is load-bearing rather than pedantic: THIS VALIDATOR FAILS FAST, so it returned at MR-P2 and never reached MR-P3. What the pre-fix transcript carries inside the MR-P3 block is `CDX INFO: invalid header.` -- NOT the predicted 'names the .cnx', and worse than it. The old predicate handed a perfectly good CNX to a CDX parser, which pronounced the file CORRUPT. A user meeting that line would believe their index was damaged. Corroborated BY TRANSCRIPT, not by the grader, and recorded that way rather than smoothed into a claim the run did not make. MR-P5, MR-P6 AND MR-P7 REMAIN PREDICTIONS, for the same fail-fast reason, and each needs its own targeted back-out to reach: restore cmd_setlmdb.cpp alone for MR-P5, cmd_setorder.cpp alone for MR-P7. MR-P6 sits behind MR-P5 in the same file and needs the report-only half backed out by itself. Stated as OWED rather than left implied by 'the validator went red'. MR-P1, MR-P4 AND MR-P8 STAYED GREEN ON BOTH BUILDS exactly as designed -- the first two because they are references, MR-P8 because it discriminates the OVERSHOOT and never the defect. The controls held, so the red is the fix's absence rather than a broken fixture, which is the reading the whole control/measurement split exists to make available. AND THE TWO BUILDS ARE INDISTINGUISHABLE BY BANNER. Both printed `5ccad4b7 dirty`: the commit did not move, and the tree carries unrelated modifications either way, so the dirty flag says nothing. Only the build TIMESTAMP differs. tools/staging/check_soak_evidence.py proves two runs used ONE build by comparing banners -- so A RESTORED-FILE BUILD IS INVISIBLE TO IT, and a soak taken either side of one would read as the same build when it was not. Harmless here, because nothing was promoted. It is not harmless in general, and this run is the evidence for it. NOT CLAIMED, stated rather than implied: CDX INFO'S PER-TAG COUNTS. Both readings print root_off=0 and recs=0 for EVERY tag of a container over a 200-row table, while the CNX reader in the same transcript prints entries=200 for the same six tag names. Two readings fit -- the fields are wrong, or CDX INFO does a header-only read and displays two unpopulated fields as though authoritative -- and this spec cannot separate them. It is the same species as the four repaired here and was found the same way, by reading a report instead of trusting it. RESOLVED BY SOURCE 2026-09-22, and it was the SECOND reading, sharpened: the fields are honestly zero ON DISK. Only the NATIVE rebuild (cdx_native_backend.cpp's RUN8 writer) sets root_page_off/stats_rec/updated_ts and writes the tag directory back; BUILDLMDB -- the x64 default flow -- reads the directory for tag NAMES only, builds every key into the LMDB env, and never writes the directory back, exactly as the M0 reconciliation recorded stats_rec 'available and unused'. The CNX reader prints entries=200 because ITS build path (the RUN1 writer) does populate the same fields. The repair went where the defect was, the PRESENTATION: CDX INFO now appends a pathless note when the container's LMDB env exists, naming which build path maintains those fields and pointing at LMDB INFO for the live keys. Pathless BY DESIGN so this validator holds unchanged: MR-P3 fails any line mentioning a .cnx and the note names no path at all; MR-P1/P2 read only the 'CDX file' line. Also not claimed: anything about a SECOND workspace, and anything about the ORDER a cursor actually walks (that is NAV_NATURAL's job; this spec asserts only what the reports SAY). COST AND FOOTPRINT: READ-ONLY. It opens shipped fixtures, creates no table, erases nothing, and mints NO catalog row -- none of the three minting verbs appear, so mints_catalog is false. It re-points the DBF, INDEXES and LMDB slots and the harness restores them. It sets ECHO OFF and STOP_ON_ERROR OFF and does not restore them, which is the DEF_FAMILY shape and harmless where it sits. FIXTURE DEPENDENCIES, so a red is diagnosable: DBF/x64 STUDENTS with INDEXES/x64/STUDENTS.cdx and its LMDB env, and DBF/x32 STUDENTS with INDEXES/x32/STUDENTS.cnx. All ship. P2 is only a discriminator because INDEXES/SANDBOX is a DIFFERENT root from INDEXES/x64; it does not matter whether a STUDENTS.cdx happens to sit there. PROMOTED TO THE DEFAULT SUITE 2026-09-23, and the EXPLICIT-RUN sentence above is LEFT STANDING because it was the condition at the time. The soak: two PASS runs on ONE build, banner 'dottalk++ beta 1.b, 632c737a  (Sep 22 2026 20:44:51)' -- run 2's banner transcribed directly from the operator's console; run 1's banner was cut from the paste but its identity is PINNED BY RUN 2'S OWN DATARUN HEADER, which staged the same exe ('built 405 min ago', newest candidate unchanged) seconds after run 1 completed -- a documented derivation, not a reconstruction, recorded the same way in coordination/SOAK_EVIDENCE.md. Both runs also verified the CDX INFO honesty note live: present in MR-P1/P2 where the env exists, absent in MR-P3, validator 8/8 untouched. THE REASON IS THE MEASURED COVERAGE HOLE THIS ENTRY OPENS WITH, the RELSCOPE2 precedent: four verified falsehoods about containers, envs and order shipped as ab9905e56 while REGRESSION CURATED SUITE stayed green, because no default spec read a metadata report at all. The cost supports it: READ-ONLY, no catalog rows, shipped fixtures only. STILL OWED AND UNCHANGED BY PROMOTION: the MR-P5/P6/P7 targeted back-outs. IN-SUITE POSITION: this entry declares EARLY in the registry, so unlike NULLASSERT it does NOT run last; it sets ECHO OFF and STOP_ON_ERROR OFF without restoring them, which the DEF_FAMILY precedent treats as harmless -- and the first post-flip REGRESSION CURATED SUITE is the measurement of that claim, not a proof offered in advance. The flip needs a REBUILD; read REGRESSION LIST for the [curated suite] tag BEFORE believing the run. VERIFIED IN-SUITE 2026-09-23 -- the first post-flip REGRESSION CURATED SUITE on the rebuilt registry: specs run 33, passed 33, FAILED 0, the headline arithmetic exactly as predicted (31 defaults plus the two arms), and this spec's own 8/8 mid-suite with the honesty note present in MR-P1/P2 and absent in MR-P3, same as standalone. CORRECTED 2026-09-23: the IN-SUITE POSITION sentence above said this entry declares EARLY and does not run last. MEASURED FALSE by that same run -- this entry is declared LAST in the registry array (after VARCHARRESET) and EXECUTED last among the defaults, immediately before the GRPMINT and L3 arms. The sentence is left standing because that is how corrections are filed here; the error was the author's reading of the array, not anything the engine did. What the position claim existed to guard still got measured, from the other end: the unrestored ECHO OFF / STOP_ON_ERROR OFF had only the two arms downstream, and both graded green (GRPMINT absent-before/present-after with GM_D0 credited, L3 6/6), so no NULLASSERT-shape leak was observed. That is a claim about THIS declaration order only, never a proof of isolation -- the 8fba98c5c ruling against NULLASSERT applies here verbatim: 'it runs last' is a statement about ORDER. A future re-ordering of the registry re-opens the question and the next post-reorder ALL is its measurement. MR-P5/P6/P7 BACK-OUTS: DEBT PAID 2026-09-23, all on commit 648a7a3e, each cycle FAIL then PASS on consecutive incremental builds. MR-P5 (whole pre-fix cmd_setlmdb.cpp from 0db8c64d3, clean because ab9905e56 is the ONLY commit to touch either file since): FAIL naming P5, envdir echoed under INDEXES against the P4 oracle's LMDB root, exactly as predicted -- and that transcript's P6 block shows TAG '' (ASC), the P6 defect present but ungraded behind the fail-fast, corroborated BY TRANSCRIPT the same way the 09-10 run corroborated P3. MR-P7 (whole pre-fix cmd_setorder.cpp): FAIL naming P7, bare SET ORDER claiming (ASC); P6 read PHYSICAL first, which also measures that P6 does not live in cmd_setorder.cpp. MR-P6 needed a VARIANT -- the pre-fix file with the envdir half of the fix put back, machine-diffed against 0db8c64d3 to prove it differs ONLY in that half -- and its red run shows P5 passing then P6 failing on TAG '' (ASC), the two halves separated at last. AND THE FIRST MR-P6 ATTEMPT WAS NOT A RUN, which is the finding worth the detour: the variant was installed with PowerShell copy, which preserves the SOURCE file's LastWriteTime; the copied file read older than its .obj, MSBuild compiled NOTHING, and the 'FAIL-expected' run printed PASS from the previous build's binary. The build TIMESTAMP in the banner caught it -- identical to the prior run's, Sep 23 2026 04:36:06 twice -- and the rerun with the mtime touched went red as predicted. That is check_soak_evidence's banner doctrine at single-build granularity: a run whose build stamp did not move is not a run, however plausible its verdict.",
        true,   // PROMOTED 2026-09-23 -- soak rows in coordination/SOAK_EVIDENCE.md
        false,  // mints no catalog row: none of the three minting verbs appear
        RegressionValidator::MetadataReportV1,
        true    // SET ORDER: / SET LMDB: are cli::cmdout; a cout rdbuf swap
                // cannot see them (the COUNT_LIST_VERBOSE lesson)
    },
    {
        "SCOPE_NAV",
        "scope_nav_regression.dts",
        "LOCATE, CONTINUE, LIST NEXT AND INDEX ON ON x64, AS THE USER MANUAL TEACHES THEM (2026-12-06). The user-manual proof runs of that day found four defects on build 23452b21, each in a form the manual wanted to teach: (1) a plain CONTINUE after LOCATE never matched, because cmd_continue.cpp prefixed \"FOR \" to the stored predicate and eval_bool cannot read that -- CONTINUE FOR <expr> worked because it took the other branch; (2) LIST NEXT <n> fell through the option parser and printed the default 20 rows; (3) LOCATE walked A.top()/A.skip(1), which is physical, so under SET ORDER TO TAG LNAME it stopped on the first PHYSICAL match; (4) INDEX ON on an x64 table wrote a .inx the table then refuses. Owner ruling 2026-12-06, option A (dBASE/VFP practice): on x64, INDEX ON <f> TAG <f> adds the tag to the structural CDX (created if missing) through CDX CREATE / CDX ADDTAG / BUILDLMDB / SET ORDER TO TAG, and makes it the controlling order. Nine SN_ markers (four LOCATE/CONTINUE arms in physical order, the order INDEX ON set, three LOCATE/CONTINUE arms in LNAME order, a second DESC tag into the same container) plus transcript evidence a marker cannot see: three LIST NEXT summaries (NEXT counts records VISITED, so NEXT 3 FOR MAJOR = ARTS from rec 2 lists two), the malformed-NEXT refusal, the two INDEX ON refusals on x64 (TAG not the field, an INX format token), INDEX STATUS naming the new order (it used to print the INDEX ON usage), and the classic VFP table still writing its .inx. Self-bootstrapping SANDBOX fixtures, erased at both ends; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::ScopeNavV1,
        true    // INDEX refusals and INDEX: written are cli::cmdout lines
    },
    {
        "DOTSCRIPT_OUT",
        "dotscript_out_regression.dts",
        "DOTSCRIPT OUT WRITES THE WHOLE RUN (2026-12-06). OUT was documented as a full transcript and was a std::cout rdbuf tee, so it wrote LIST and STRUCT rows and none of the command messages that go through cli::cmdout -- LOCATE, COUNT, PACK, ERASE, SET ORDER and the rest (user-manual proof run of that day). OUT is now a TAP on OutputRouter: an extra sink that sees the routed stream (which std::cout joins inside every shell command) and that nests, so it neither refuses nor displaces REGRESSION ... LOG or SET ALTERNATE. The spec runs dotscript_out_inner.dts with OUT into DATA/tmp/dotscript_out_regression.txt; DotscriptOutV1 reads that file back and requires, IN ORDER, a routed line (Located.), a std::cout line (the DO_COUT_MARKER marker) and two more routed lines (PACK complete., ERASE complete.). The run transcript must also carry the DOTSCRIPT OUT (write) line, which prints only after the file opened and was truncated, so last run's file cannot pass for this one. Self-bootstrapping SANDBOX table erased by the inner script; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::DotscriptOutV1,
        true    // the DOTSCRIPT OUT line itself is printed on the routed stream
    },
    {
        "TUPTALK",
        "tuptalk_regression.dts",
        "TUPTALK, GRADED FOR THE FIRST TIME (2026-12-08). The CLI health check of that day found the curated suite reached TUPTALK only as one bare call in NONDESTRUCTIVE, which prints help; ADD, LIST, NORMALIZE, DUMP, every PUSH form and both EXPORT formats were asserted by nothing, and the only exercise lived in unregistered canaries. TuptalkV1 grades ten exact blocks: ADD keeps raw as typed; NORMALIZE drops a thousands separator and a trailing zero, maps MM/DD/YYYY and YYYY-MM-DD to YYYYMMDD and yes to T, and reports 12ABC and maybe as INVALID rather than coercing them; DUMP tells three states apart: a stored norm, 'invalid' for an entry NORMALIZE rejected (it read 'not normalized yet' before the 2026-12-08 fix), and 'not normalized yet' for an entry added after NORMALIZE; PUSH by name, 1-based number and unique prefix, with a miss refused; PUSH ALL FILTER and its PUSH FILTER alias; PUSH ROW as the schema-aligned row (C left, N right, blank D and L keep width); EXPORT lines; four refusals that leave the buffer intact; PUSH with no open area; and DECIMAL N (T10, fixed 2026-12-08): REPLACE stores N(8,2) the dBASE way, so PUSH reads 12.50, PUSH ROW reads '    3.33' (10/3 rounded) and '   -7.00', and an overflow REPLACE is refused with the field left unchanged. Both export files are read back EXACTLY, CSV quoting with a doubled embedded quote and TSV unquoted. Each export path is first written from a decoy buffer, so an export that printed but did not write leaves the decoy and goes red. NOT CLAIMED: TUPVALIDATE and TUPEXPORT. Disposable SANDBOX TTREG and TTNUM erased at both ends; writes DATA/tmp/tuptalk_regression.csv and .tsv; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::TuptalkV1,
        true    // FORMULA block markers are routed; TUPTALK itself is std::cout
    },
    {
        "RELSAVE",
        "rel_save_load_regression.dts",
        "REL SAVE / REL LOAD ROUND TRIP (2026-12-08). The CLI health check of that day found nothing in the tree ran REL SAVE or REL LOAD -- not the suite, not a spec, not a canary. Three X64 fixtures, child rows written in REVERSE key order so a child that did not move reads the wrong label. Both JSON shapes: ON <pf> TO <cf> writes parent_fields/child_fields, ON <field> writes fields as well. The round trip is graded BY VALUE: after CLEAR ALL the child must NOT follow the parent (the control), after LOAD both children MUST follow on both rows. LOAD replaces the live set, proven by a relation shown live before LOAD and gone after it. Stale-file guard: the dataset is first saved EMPTY, and loading that must refuse ('no relations found') and keep the live set; the real save overwrites it, so a save that printed OK and wrote nothing goes red on the JSON read-back. A missing dataset refuses and changes nothing. FIXED THE SAME DAY AND PINNED: REL SAVE/LOAD AS <dataset> (T7; AS was taken as a path), crossed with the DATASET form both ways so both must reach one file; and REL SAVE/LOAD <path> (T8; the path was uppercased), saved to a lowercase path that the OK line must echo in lowercase. Both carry the empty-save stale-file guard. NOT CLAIMED: the DEFAULT form, left alone because it would overwrite the operator's own relations file. Disposable SANDBOX RSLPAR/RSLCHD/RSLSIB erased at both ends; leaves DATA/.relations/relsave_regression.json and relsave_regression_as.json and DATA/tmp/relsave_regression_path.json (overwritten each run); mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::RelSaveLoadV1,
        true    // REL messages are cli::cmdout lines
    },
    {
        "DESCRIBE",
        "describe_regression.dts",
        "DESCRIBE, SELF-DESCRIBING OBJECTS PHASE D1 (2026-12-14, owner rulings D-a..D-l). DESCRIBE reports what an open table says about itself for a user interface: FACTS (name, type, length, decimals, nullable, primary) that nothing may override, and HINTS (display width in character cells, alignment, caption) each tagged with the rule it came from. DescribeV1 grades the TEXT report exactly (DS-T1): a DateTime stored in 8 bytes displays 14 and an Integer stored in 4 displays 11, a nullable N(4,2) widens to the six-cell .NULL. marker, numbers align right, and PRIMARY is read from the x64 header; the describe_v1 JSON document (DS-T2) is PARSED and compared whole to the expected document, keys in contract order, so a reordered or renamed key goes red; five refusals (DS-T3: AS TABLE without a path, FIT without a screen size (FIT itself is DESCRIBE_FIT's, D3a), FUNCTION D4, an unknown alias, an unknown form); and LIST's projection path now shows a DateTime whole (DS-T4). Before D1 that path sized the column from the stored length and cut the value to 8 characters -- the AIF-197 fix had reached the full-row path only. Both LIST paths, DESCRIBE and the GUI snapshot now take the value width from one function, cli::fielddisp. NOT CLAIMED: stored captions, formats and domains (D2), AS TABLE, FIT, non-table objects, and the GUI snapshot's hints (no GUI in a script run). Disposable SANDBOX DSCFIX erased at both ends; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::DescribeV1,
        true    // DESCRIBE lines are cli::cmdout; SMARTLIST is std::cout
    },
    {
        "DESCRIBE_STORED",
        "describe_stored_regression.dts",
        "DESCRIBE STORED DISPLAY PROPERTIES, SELF-DESCRIBING OBJECTS PHASE D2 (2026-12-14, owner rulings D-a..D-l). A database stores display hints for its tables -- caption, message key, format, align, width, hidden, help -- and named display DOMAINS, written from the DDL schema file (a field's \"display\" object, a top-level \"domains\" list) and kept per DATABASE like the AIF-184 rule catalog: schemas/SYSDISPFLD and schemas/SYSDISPDOM, supersede chain under a table FLOCK. DescribeStoredV1 grades: DDL CREATE DBF stores 3 field rows and 1 domain (DSS-T1); DESCRIBE shows the stored caption, the domain's format/align/width tagged domain:MONEY, hidden, and the database the hints came from (DSS-T2, exact); the JSON carries each hint with provenance and the msgid (DSS-T3, parsed); DDL DISPLAY re-run on the same schema writes nothing (DSS-T4, exact); a child database's table resolves the parent's domain and its own stored width beats the domain's (DSS-T5, exact); a misspelled display key is refused by name with nothing stored and the earlier caption survives (DSS-T6, exact); and DESCRIBE AS TABLE writes one X64 row per field with provenance columns and refuses to overwrite (DSS-T7); DDL VALIDATE catches the misspelled key with the writer's own rules (DSS-T8). FIELDS CAPTIONS (2026-12-14) adds the stored caption per field, \"-\" where none is stored (DSS-T9, exact); plain FIELDS is unchanged and graded by FIELD_REPORTS. NOT CLAIMED: LIST and ODBC do not yet use stored hints (LIST keeps the derived value width; ODBC labels are a later step), FIT (D3), non-table objects (D4). Fixture database systems/describe_fixture (+ child/); its tables and catalogs are erased at both ends. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::DescribeStoredV1,
        true    // DESCRIBE lines are cli::cmdout; DDL and SMARTLIST are std::cout
    },
    {
        "DESCRIBE_FIT",
        "describe_fit_regression.dts",
        "DESCRIBE FIT, SELF-DESCRIBING OBJECTS PHASE D3a (2026-12-15, owner rulings D-a..D-l; owner go 2026-12-15). Every browser (LIST, the TUI browsers, the GUI grid) worked out on its own how many columns fit across a screen and how a record form splits into pages. DESCRIBE FIT <cols>x<rows> answers that once from the same field descriptions DESCRIBE reports (derived plus stored hints), in character cells only (ruling D-f), reading no rows, provenance derived:fit_v1; rules in include/cli/field_fit.hpp: grid chrome 3 lines (header, divider, status), hidden fields skipped, column width = max(display width, caption), capped at the screen and flagged cut, one-cell gap, packed in field order onto pages of columns; record form chrome 2 lines, label = widest caption, ' : ', value = rest of the line, two-up when the widest value fits in half the line, wider values and memos flagged. DescribeFitV1 grades: DDL CREATE stores the fixture's 6 display rows (DSF-T1); FIT 80x25 (DSF-T2) and FIT 132x43 (DSF-T3) TEXT reports exact, including stored captions widening ID to 12 for 'Order number', SHIPTO C(100) cut to 80 and whole at 132, INTERNAL (hidden) left out, the memo flagged; the FIT 80x25 JSON block parsed and compared whole, keys in order (DSF-T4); FIT 1000x8 gives one page of columns and a two-up form of 6 fields a page over 2 pages (DSF-T5); six refusals exact (DSF-T6: no size, a malformed size, out of range, with AS TABLE, on an agent, twice). NOT CLAIMED: no surface reads FIT yet (TUI and generated Workbench switch over in D3b); wide glyphs count one cell; dates display at their stored length as LIST does. Fixture database systems/describe_fit_fixture; its table and catalogs are erased at both ends. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::DescribeFitV1,
        true    // DESCRIBE lines are cli::cmdout; DDL is std::cout
    },
    {
        "TRANSFORM_PICTURE",
        "transform_picture_regression.dts",
        "TRANSFORM() PICTURES, SELF-DESCRIBING OBJECTS PHASE U2 (2026-12-14, owner rulings U-a..U-h). Before U2, TRANSFORM() returned its input unchanged, so a stored display FORMAT could not be applied anywhere. U2 adds one formatter, cli::picture (include/cli/picture.hpp, header-only because fn_string.cpp is in four link closures), used by TRANSFORM(), RecordView::formatted and the display catalog's writer. Ruling U-c: a stated VFP-style subset, the rest refused by name -- function codes @! @Z @B @J @I @R @$, template 9 # * . , X ! A N L and literals; refused: every other code (@K @T @S @D @E @L @X @C @^) and the template characters $ and Y. TransformPictureV1 grades, inside [ ] so padding counts: 13 number pictures -- group separators, rounding half away from zero (2.675 -> 2.68), a leading 0, a negative sign, asterisk fill, overflow as asterisks across the width, @Z @B @$ (TP-T1); 6 text pictures -- @! and !, @R inserting literals vs literals writing over data, @J, @I, no picture (TP-T2); and 5 refusals naming what is unsupported, the last from DDL VALIDATE on a stored format (fixture describe_fixture/DSCFMT.schema.json) (TP-T3). A builtin's refusal sentence now reaches FORMULA (rhs_eval.cpp; before, it said only 'function evaluation failed'). NOT CLAIMED: RecordView::formatted has no caller until U4/U6; dates; SET CURRENCY/POINT/SEPARATOR (not built). Read-only. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::TransformPictureV1,
        true    // ? output and DDL lines
    },
    {
        "FIELD_REPORTS",
        "field_reports_regression.dts",
        "FIELD-LIST REPORT GOLDENS, SELF-DESCRIBING OBJECTS PHASE U1 (2026-12-14, owner rulings U-a..U-h: \"yes on all, but protect our code\"). Phase U moves the old field-list reports onto the shared DESCRIBE fact layer (cli::fielddisp::describe_fields); ruling U-a says their printed text must not change. FieldReportsV1 records that text BEFORE the move and grades it RAW -- leading and trailing spaces and blank lines count, only a carriage return and the CLI prompt prefix are removed: FIELDS header, divider and rows (FR-T1), STRUCT title, header and rows (FR-T2), and DBAREA's Fields section from its title to the closing divider (FR-T3), over one X64 table holding C N D L M T I Y B F, a nullable field, a PRIMARY field and a 13-character name. STRUCT prints a name longer than its 12-cell column as the x64 descriptor token (CUSTOMER_NAME -> CUSTOMER_N, owner 2026-12-15; it used to overrun the column). DBAREA names every type from the house type registry (DateTime, Integer, Currency, Double, Float; owner 2026-12-15; it used to print T I Y B F as Other). RECORDED AS IS, NOT ENDORSED: FIELDS' header does not follow its name width. Fixing it is a separate owner decision and changes this spec with it. NOT CLAIMED: path, workspace and index lines (machine-specific), TUI RECORDVIEW (no TUI in a script run), FIELDMGR SHOW (engine core, U-g). Disposable SANDBOX FRFIX erased at both ends; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::FieldReportsV1,
        true    // FIELDS rows and DBAREA are std::cout; titles are cli::cmdout
    },
    {
        "AGENT_MERMAID",
        "agent_mermaid_regression.dts",
        "AGENT OBJECTS, PHASE A1 (AIF-204, 2026-12-15, owner rulings A-a..A-j). An agent object is a named, catalogued job that code, scripts, TALK and the GUI call by name; it acts with the caller's agency and has no member row of its own. A1 builds the registry (cli::agents), AGENT LIST, DESCRIBE AGENT, the derived catalog TMP/agents/SYSAGENT, the append-only run log TMP/agents/SYSAGENTRUN, and the first agent, MERMAID: a Mermaid erDiagram of open tables. AgentMermaidV1 grades: AGENT LIST (AGM-T1: MERMAID active, CLEANUP proposed for A3); DESCRIBE AGENT MERMAID (AGM-T2); AGENT MERMAID AGMPAR draws AGMPAR and the one table related to it but no other, PK from the x64 header, types as stated (N(8,2), D, L), one relation line labelled 'ID = PAR_ID' (AGM-T3, printed text exact AND the written file AGMPAR_er.mmd compared byte for byte, indentation included); AGENT MERMAID ALL draws five tables and three relations, sorted, with cardinality taken ONLY from declared PRIMARY keys: parent side primary gives AGMPAR ||--o{ AGMCHD with FK PAR_ID, child side primary is a lookup and gives AGMLKP ||--o{ AGMCHD with FK KID, neither is drawn dotted as '(no declared key)' because an xBase relation does not say which side is the many (AGM-T4, text and file); seven refusals each naming why or the phase that brings the feature (AGM-T5: interactive A2, unknown alias, charts A2, APPLY on a PRODUCE agent, TO without a file, CLEANUP proposed A3, unknown agent); AGENT LIST AS TABLE (AGM-T6) read back by SQLSEL (AGM-T7); and the run log's last nine rows are exactly the nine calls of T3-T5, refusals included, with class, APPLY flag, verdict and item count (AGM-T8). NOT CLAIMED: charts of data, interactive mode, SVG (A2), CLEANUP (A3), the AGENT() function and TALK (A4); Mermaid validity is checked by mermaid-cli outside this spec. Disposable SANDBOX AGMPAR/AGMCHD/AGMSOLO/AGMLKP/AGMNOTE erased at both ends; leaves TMP/agents/AGMPAR_er.mmd, ALL_er.mmd and SYSAGENT (overwritten each run) and appends to SYSAGENTRUN (gitignored). Mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::AgentMermaidV1,
        true    // AGENT and DESCRIBE lines are cli::cmdout; SQLSEL and ? are std::cout
    },
    {
        "BULKNUM",
        "bulk_numeric_regression.dts",
        "BULK NUMERIC WRITES (2026-12-08). The numeric fix of that day made N and F store the dBASE way and refused an overflow at the write gate REPLACE, SQL and ODBC share; the bulk writers did not use that gate. IMPORT wrote every CSV cell unchecked -- text or a too-wide number went into an N field -- and a cell that failed to store still wrote and counted its row. Now IMPORT checks EVERY cell of EVERY row through the same gate before the first append, and one bad cell refuses the whole import, naming the data row, column and field, with nothing appended (stricter than VFP, which keeps the rows before the bad one). BulkNumericV1 grades four exact blocks: good values import (12.5, 3.333 rounding to 3.33, -7, and an empty cell that still stores a blank); a too-wide number in data row 2 refuses and row 1 of that file is NOT appended; text in the numeric column refuses the same way; and COPY TO AS MSDOS and SORT carry decimal N through right-justified, read as the stored row bytes. The CSV feeds are EXPORTed from character tables, so the text is exactly what was typed. NOT CLAIMED: COPY TO AS and SORT refuse a foreign file's bad N/F cell and copy an all-asterisk overflow marker as it is -- no DotScript can write such a cell, so that arm is graded by dottalkpp_field_codec_test (numeric_cell_copyable) and was measured by hand on crafted dBASE III files. Disposable SANDBOX BNSRC/BNWIDE/BNTEXT/BNDST/BNCOPY/BNSORT erased at both ends; writes DATA/tmp/bulknum_good.csv, bulknum_wide.csv and bulknum_text.csv; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::BulkNumericV1,
        true    // FORMULA markers and IMPORT lines are routed
    },
    {
        "TBLNAMELEN",
        "tblnamelen_regression.dts",
        "TABLE NAMES MUST FIT THE FILE SYSTEM (2026-12-15, owner ruling: cap 192). A table name becomes a file name, file names are limited to 255 bytes, and the engine puts files beside a table whose names are longer than the table's own: .dbf plus, at worst, the read-lock lease tail .lock.r<pid>_<clock>_<seq>, 63 bytes in all. The build used to accept 256-byte names; measured on Linux before the fix, a 235-byte name was CREATEd and then SQLSEL answered 'read refused -- cannot create lock'. Now CMake refuses a TABLE_NAME_MAX above 255 - 63 = 192, create_dbf() refuses a longer name by name before anything is written (so CREATE, COPY TO AS, SORT TO, DDL CREATE, IMPORTSQL and the catalogs all get it), and the byte-copy COPY TO checks it itself. TblNameLenV1 grades: a 120-byte name is created, takes a read lease (SQLSEL), PACKs, and takes a FIELDMGR rewrite whose temp file is longer than the name (TNL_T1 markers; 120, not the cap, because on Windows MAX_PATH also applies and a 192-byte name only fits a very short folder -- measured on Grimwood 2026-12-15, where the first cut's 192 in dbf\\sandbox was refused at 237 characters); a 193-byte name is refused, by name and length, with no file left, by CREATE (TNL-T2), COPY TO and COPY TO AS X64 (TNL-T3), SORT TO (TNL-T4) and DDL CREATE DBF (TNL-T5). NOT CLAIMED: the Windows full-path check (MAX_PATH 259 with the lock-file tail) depends on where the tree sits and is proven by hand, as is a name exactly at the cap; opening a table made by a build with a larger cap is not graded. Disposable SANDBOX TNLA... (120 bytes, plus its FIELDMGR backup) and TNLB... (193 bytes) erased at both ends; reads systems/tblnamelen_fixture/TNLDDL.schema.json; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::TblNameLenV1,
        true    // CREATE/COPY/DDL refusals are cli::cmdout
    },
    {
        "EXPORTMEMO",
        "export_memo_text_regression.dts",
        "EXPORT ... MEMO TEXT (2026-12-15, owner approval in thread 'Plan data format import and export', on the condition that nothing is lost for workspaces and minidb). Plain EXPORT writes a memo field's stored value, which on an x64 table is the memo object id, so a CSV of a NOTES column held numbers. The opt-in clause MEMO TEXT (CSV and PIPE) writes each memo's text through cli_memo::read_memo_text_strict, which never falls back to the id: a blank or never-written slot (APPEND BLANK space-fills it, id 0x2020202020202020) is empty text, and any memo it cannot read as text refuses the whole export by row and field, writing to a side file that is renamed into place only on success. ExportMemoTextV1 grades 16 true markers and three exact blocks: default EXPORT still writes the object id (T1); MEMO TEXT writes quotes, a comma, a line break and UTF-8, and IMPORT reads them back to the same text and length, a blank memo back empty (T2); PIPE and the named-area form run (T3); a table carried in a WORKSPACE SAVE ... MEMO MINIDB container and hydrated into RAM exports its memo text and that file re-imports on disk unchanged (T4); SDF is refused with no file (EXM-T5); an x64 table whose memo object cannot be read (EXBAD, its .dtx replaced by an empty store with COPY FILE) is refused, an existing file at the destination survives and no side file is left (EXM-T6); a FoxPro memo the reader refuses (dbf/memo/MEMO_VFP) is refused (EXM-T7). NOT CLAIMED: CRLF inside a memo comes back from IMPORT as LF (data-format ruling F-a); binary DTX objects and General/Picture values have no CLI fixture. Disposable SANDBOX EXMEMO, EXBACK, EXBACK2, EXDFLT, EXKEEP, EXBAD, EXNONE erased at both ends; tmp/exm_* files; dbf/memo/MEMO_VFP only read; workspace memo exm_regress under the L2 bracket. Explicit-run until soaked.",
        false,
        true,   // AIF-078 L2: WORKSPACE SAVE exm_regress MEMO MINIDB mints a catalog row
        RegressionValidator::ExportMemoTextV1,
        true    // EXPORT/IMPORT counts and refusals are cli::cmdout lines
    },
    {
        "IMPORTSQL_CSV",
        "importsql_csv_quoted_regression.dts",
        "IMPORTSQL READS QUOTED CSV AND STORES MEMO TEXT (2026-12-15 PT, AIF-206 data formats lane, found planning the CSV round trip through the engine's own commands). Two defects. IMPORTSQL split every physical line on every delimiter and ignored quotes, so a quoted \"Smith, Jane\" or a quoted cell holding a line break failed with 'expected N column(s), found M' and no engine command could profile or load an ordinary quoted CSV; DELIM COMMA now reads through the reader IMPORT uses (src/cli/csv.cpp read_record and split_line: quotes, doubled quotes, embedded commas, line breaks joined with LF, a UTF-8 BOM before the header dropped), while PIPE and TAB keep the plain split because a quote there is data. And IMPORTSQL FILE put a memo cell's text into the x64 memo's 8-byte object-id slot, so every memo read back empty while it reported 'Rows imported' (measured on the build before this change with a plain pipe feed); it now stores the text through memo_field_store::store_user_value, the call IMPORT makes. IMPORTSQL SCHEMA also proposes M for a column whose values hold a line break. ImportsqlCsvQuotedV1 grades seven true markers and one exact block: three rows land (IQ_T1); an embedded comma stays in its cell (T2); the quoted line break lands in the memo, LEN 17 with LF inside (T3); a doubled quote decodes to one (T4); a plain memo cell is stored (T5, the id-slot defect); an empty quoted cell is blank (T6); PIPE keeps a quote as data (T7); IMPORTSQL SCHEMA on the quoted file proposes CUSTOMER_NAME C and NOTES M (IQ-T8). Negative control on the pre-change build: IQ_T1..T6 .F., T7 held, IQ-T8 'SCHEMA: FAILED'. Disposable SANDBOX IQT and IQP erased at both ends; reads DATA/importsql_csv_quoted.csv and DATA/importsql_pipe_quote.psv; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::ImportsqlCsvQuotedV1,
        false   // IMPORTSQL reports on std::cout; markers are ? lines
    },
    {
        "DDL_SEED_CSV",
        "ddl_seed_csv_regression.dts",
        "DDL CREATE ... SEED CSV LOADS MEMO COLUMNS, FAILS HONESTLY, AND RECORDS ITS SOURCE (2026-12-16 PT, AIF-206 data formats lane, found moving the CSV loader onto DDL schema_json_v1 + SEED CSV + EMIT SIDECARS instead of a side tool). Two defects: SEED CSV opened the new table without the memo attach USE does, so a memo column failed on its first cell ('memo backend not attached') and left a blank row; and DDL CREATE DBF still said OK with seeded_rows = 1, because it judged the load only by a non-zero row count. SEED CSV now attaches the memo store (cli_memo::memo_auto_on_use, as CREATE does), fails unless IMPORTSQL FILE reached IMPORT: OK (importsql_last_file_ok), and then removes the DBF and any companion it added; IMPORTSQL FILE itself refuses a memo column with no memo store before the first append. Two additions: a schema field may carry source_name (its column name in the source file), which VALIDATE checks is a non-empty string and EMIT SIDECARS copies into <T>.ddl.json; and SEED CSV reports source_bytes and source_sha256 (security::sha256_hex_file, 1 MiB blocks) on its OK lines and in <T>.load.json source{}. DdlSeedCsvV1 grades five true markers and four blocks by required lines (paths in the blocks differ by machine): DS-T1 IMPORT: OK, seeded_rows = 2, source_bytes = 84 and the fixture's SHA-256 (DATA/ddl_seed_csv.csv is -text in .gitattributes, CRLF bytes on every OS); DS_T2 two rows; DS_T3 the quoted line break is in the memo; DS_T4 the plain memo is stored; DS_T5 the sidecars exist; DS-T6 a refused row fails the CREATE and says the table was removed; DS_T7 neither DSB.dbf nor DSB.dtx is left; DS-T8 VALIDATE refuses a non-string and an empty source_name; DS-T9 VALIDATE passes the good schema. Negative control, the development code before this change (eb3ae37, Linux): DS-T1 read 'IMPORT: FAILED ... memo backend not attached after 0 row(s) were written' and then 'DDL CREATE DBF: OK, seeded_rows = 1' with one blank row kept, and no source lines; on an older build DS_T3/T4 read .F. and DS-T6 had no removal line. Disposable SANDBOX tables DSQ and DSB erased at both ends (the JSON sidecars stay in the gitignored dbf/sandbox, as ERASE leaves them); mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::DdlSeedCsvV1,
        false   // DDL and IMPORTSQL report on std::cout; markers are ? lines
    },
    {
        "JSON_ROWS",
        "json_rows_regression.dts",
        "JSON AND NDJSON ROWS IN AND OUT THROUGH THE ENGINE'S OWN COMMANDS (2026-12-16 PT, AIF-206 data formats lane M2; owner card 'Engine EXPORT/IMPORT JSON'). IMPORTSQL FILE ... FORMAT JSON|NDJSON reads flat JSON objects (RFC 8259; NDJSON per JSON Lines, one object per line, blank lines skipped) through a second row reader into the same pass one and the same row writer as a delimited file, so every gate (field store, constraints, primary-key policy, all or nothing) applies unchanged; nlohmann's SAX parser keeps each number's source text. A key matches the field named like the key normalized as a CSV header (Customer Name -> CUSTOMER_NAME). Refused, not converted: an unknown key (IMPORT skips an unknown CSV column silently; JSON does not), a nested object or array, a value of the wrong JSON type for its field (string for C M D T, number for N F I B Y, true/false for L), and null into a field not declared NULL. null is NULL; a missing key is blank. DDL CREATE ... SEED JSON|NDJSON loads through it with the sidecars, source_bytes and source_sha256 SEED CSV has. EXPORT ... JSON|NDJSON writes one object per row through the block reader (cli::bulk::RowSource), keys = field names, memos always as text (strict reader), NULL as null, and a blank number/date/logical left out so it round-trips as blank. JsonRowsV1 grades ten true markers and four blocks by required lines: JR-T1 SEED NDJSON loads 3 rows with the fixture's bytes and SHA-256 (DATA/json_rows/*.ndjson are -text); JR_T2..T10 field values (key mapping, escaped line break in a memo, 12.50, null -> NULL, true/false, ISO date, missing keys blank, the u00e9 and quote escapes decoded); JR-T11 and JR-T12 re-seed the table's own EXPORT NDJSON and EXPORT JSON and pin those files' SHA-256 (byte-exact output); JR-T13 four refusals, each removing its table; JR_T14 nothing left behind. Disposable SANDBOX tables in dbf/sandbox/jsonrows removed with ERASE DIR at both ends; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::JsonRowsV1,
        false   // IMPORTSQL, DDL and EXPORT counts are std::cout / cmdout lines; markers are ? lines
    },
    {
        "SQLITE_SCHEMA",
        "sqlite_schema_regression.dts",
        "DDL SCHEMA FROM SQLITE: ONE SQLITE TABLE OR VIEW -> schema_json_v1 (2026-12-16 PT, AIF-206 data formats lane M3 step S2; owner-approved plan with rulings S-a..S-f). DDL SCHEMA FROM SQLITE <db> TABLE <t> TO <schema.json> [OVERWRITE] opens the database READ-ONLY (sqlite_open_mode ReadOnly, PR 294: a path typo fails, it never creates an empty file) and writes a schema from the columns' DECLARED types through the one written rule in include/sqlite/sqlite_type_map.hpp (ruling S-b: no type guessing from values) -- the rule the Chinook mirror generator already used, widened with SQLite's own affinity names: INTEGER family -> I, BIGINT -> N(20,0), NUMERIC(p,s) -> N(p+2,s), REAL/DOUBLE/FLOAT -> B, CHAR family (n) -> C(n) with no 254 clamp, TEXT/CLOB -> M, DATE -> D, DATETIME/TIMESTAMP -> T, BOOLEAN -> L. NOT NULL or a primary-key column is required, every other field nullable; a column name that is not an identifier becomes the IMPORTSQL header name (Person ID -> PERSON_ID) and EVERY field keeps the column name as source_name; plain indexes become CNX indexes (expression and partial indexes are skipped and listed in x-sqlite.skipped); foreign keys become SOFT relations with their ON DELETE/UPDATE. The file is written to a side name and renamed into place. SqliteSchemaV1 grades five blocks by required lines and four true markers: SS-T1 every declared type of the PEOPLE fixture maps (2 indexes, 1 relation, 1 skipped); SS-T2 DDL VALIDATE accepts the output; SS-T3 DDL CREATE DBF X64 builds a table from it; SS_T4 both files exist; SS_T5 a row written through the field names (PERSON_ID, a 300-byte C field); SS-T6 a view maps; SS-T7 seven refusals each ending 'Nothing was written.' (BLOB, no declared type, NUMERIC without (p,s), two columns becoming one field, unknown table, missing file, existing output without OVERWRITE); SS_T8 no refused output exists and the missing database was not created. The fixture database is built in the script with SQLITE EXEC, so no binary file is kept in the tree; its hash differs by SQLite version and is not pinned. Disposable files in dbf/sandbox/sqlschema removed with ERASE DIR at both ends; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::SqliteSchemaV1,
        false   // DDL reports on std::cout; markers are ? lines
    },
    {
        "SQLITE_IMPORT",
        "sqlite_import_regression.dts",
        "IMPORTSQL FILE ... FORMAT SQLITE AND DDL CREATE ... SEED SQLITE (2026-12-16 PT, AIF-206 data formats lane M3 step S3; owner-approved plan with rulings S-a..S-f). A third row reader beside CSV and JSON: one SQLite table or view, opened READ-ONLY (a missing database is never created), read in rowid order (a view or WITHOUT ROWID table in SQLite's scan order) into the same text cells the JSON reader makes, so pass one (every cell typed for its field before any row is written), the field store and primary-key gates and the one row writer are unchanged. Columns map to fields by name, normalized as a CSV header (Person ID -> PERSON_ID); a column that matches no field is REFUSED (IMPORT skips an unknown CSV column; SQLite does not); a field with no column is blank. INTEGER and REAL go in as text (SQLite's own REAL rendering), TEXT as its bytes; a BLOB is refused (ruling S-b). NULL is NULL in a field declared NULL; ruling S-c: into any other field it is stored blank, as an empty CSV cell is, and counted ('NULL stored as blank: N'); NULL AS is refused with FORMAT SQLITE. DDL CREATE ... SEED SQLITE <db> TABLE <t> loads through it with removal on failure and load.json source{type SQLITE, table, sha256, bytes}. FOUND AND FIXED HERE: a SEED whose source file is missing left the empty new table behind (every SEED format); it is now removed. SqliteImportV1 grades three blocks by required lines and twelve true markers: SI-T1 DDL SCHEMA then SEED SQLITE loads 3 rows; SI_T2..T8 values (key from a quoted column name, UTF-8 and a quote, 12.50, ISO date and datetime, 1/0 booleans, a line break in a memo, NULL kept NULL in nullable fields, a comma kept); SI-T9 IMPORTSQL FILE from a VIEW into fields not declared NULL prints 'NULL stored as blank: 2'; SI_T10/T10B 3 rows and blanks, not NULLs; SI-T11 five refusals (BLOB value, a column with no field, an unknown table, a missing database, NULL AS) with SI_T11B; SI_T12 no refused table left and no database created. The fixture database is built in the script with SQLITE EXEC (no binary in the tree). Disposable files in dbf/sandbox/sqlimport removed with ERASE DIR at both ends; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::SqliteImportV1,
        false   // IMPORTSQL and DDL report on std::cout; markers are ? lines
    },
    {
        "CNX_VDISK",
        "cnx_vdisk_regression.dts",
        "CNX ON THE VDISK (2026-12-08, DEV-43 finding F7). CNX was brought to x64 so RAM tables could have an index that stays in order as they are edited (XIDX-TXN-02 M1), but every proof of that ran on disk. On the vdisk CNX CREATE made the container in RAM and then CNX ADDTAG, REBUILD and SET CNX all reported file not found, because each tested existence with a plain fs::exists that cannot see the RAM registry; they now ask xbase::ramfs for a virtual path. CnxVdiskV1 grades six exact true markers on an X64 table in RAM: REBUILD builds the tag (CV_T1), a REPLACE re-places the row with no rebuild (CV_T2/T3), the permutation is intact (CV_T4), a REBUILD agrees with the maintained order (CV_T5), and an edit made after that survives CLOSE and a reopen in RAM, so the close saved into ramfs and the reopen read it back (CV_T6). Before the fix CV_T1, T3, T4 and T6 read false (T2 and T5 hold by coincidence of physical order). NOT CLAIMED: a vdisk .cdx still routes to native CDX-V64, there is no automatic CDX-to-CNX fallback, and the index manager's own attach path is untouched. RAM only; VDISK UNMOUNT at both ends; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::CnxVdiskV1,
        false   // markers are ? lines on std::cout
    },
    {
        "CNX_ADDTAG",
        "cnx_addtag_regression.dts",
        "CNX ADDTAG ON A BUILT CONTAINER (2026-12-08, DEV-43 finding F8). The tag directory sat in place at offset 4096 with no reserved room and REBUILD appends the first RUN1 block right after it, so CNX ADDTAG grew the directory over that block: [CNX READ FAILED] tag=LNAME root=4192, and the order fell back to physical until the next REBUILD. The bug hid whenever the first tag had been edited since its build, because the close-save appended a fresh block and repointed the tag. The directory now moves to end of file when growth would overwrite data, under the same shadow-paging rule (header written last as the commit point). CnxAddtagV1 grades seven exact true markers on a disk X64 table closed straight after REBUILD with no edits, the case that failed: LNAME still reads in order after ADDTAG SID (CA_T1/T2), the new SID tag builds (CA_T3), LNAME is still right after that REBUILD (CA_T4), a second growth with the directory already moved leaves both earlier tags readable (CA_T5/T6), and the third tag builds (CA_T7). Before the fix CA_T1 read false and the run printed [CNX READ FAILED]; the later markers held only because the order fell back, so CA_T1 is the arm that grades F8, and the CTest dottalkpp_cnx_dev43_test also fails on that string. Disposable CNXADR erased at both ends; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::CnxAddtagV1,
        false   // markers are ? lines on std::cout
    },
    {
        "CNX_SEEK",
        "cnx_seek_regression.dts",
        "KEYED SEEK AND INDEXSEEK UNDER A CNX ORDER (2026-12-08, DEV-43 section 9, owner go-ahead the same day). CNX stores no keys -- a RUN1 tag is a permutation of record numbers -- and CnxBackend::seek handed the value to a key search over all-empty keys, so it located nothing; SEEK under a CNX order therefore walked the table in physical order, O(n), never produced a SET NEAR candidate, and INDEXSEEK fell through to a legacy .inx lookup and printed 0. CnxBackend::lowerBoundLive now binary-searches the permutation comparing live field values through the same derive/compare rules the order was built by (the move upsert already makes), about log2(n) record reads; SEEK and INDEXSEEK both use it for the ACTIVE tag, confirm every landing against the field, and fall back to the scan when the keyed route cannot vouch for its answer (SEEK on another field, a needle that does not derive under the field's type). CnxSeekV1 grades twelve exact true markers on a disk X64 table whose physical and LNAME orders differ -- a duplicate lands on the lowest recno (CS_T1), case-blind (T2), first in order (T3), a miss leaves the cursor (T4), SET NEAR ascending (T5), a deleted duplicate skipped (T6), a value placed by a realtime edit found with no rebuild and the replaced value gone (T7/T8), a numeric tag by number and by value 40.00 (T9/T10), SEEK on a non-tag field still answers (T11), SET NEAR descending (T12) -- plus three exact INDEXSEEK lines: ZEBRA 4, NOBODY 0, MZZ SOFT 2. Before the change T5 and T12 read false and INDEXSEEK printed 0 for all three (measured 2026-12-08); the rest held through the scan, which is the point: the keyed route gives the SAME answers. Disposable CNXSK erased at both ends; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::CnxSeekV1,
        false   // markers and INDEXSEEK lines are std::cout
    },
    {
        "CNXENGINE",
        "cnx_engine_regression.dts",
        "SET INDEXENGINE: THE SORTED PERMUTATION AND THE SESSION B+TREE GIVE ONE ORDER (2026-12-13, B+tree reuse step 3, owner card 'Go as planned'). Under the default SORTED engine a CNX edit copies the whole permutation, O(n) per edit; SET INDEXENGINE TO BPTREE keeps each tag's order in a session B+tree (include/xindex/bptree.hpp) keyed by the same sortkey::Entry and ordered by the same sortkey::less a REBUILD sorts with, O(log n) per edit, and writes its leaves back as the same RUN1 permutation, so the file cannot tell which engine maintained it. One literal script (rows and edits generated once from seed 20261213) runs twice in RAM, on CEXS under SORTED and CEXB under BPTREE, walking LNAME (C) and AMT (N) after REBUILD (P0), 20 REPLACEs that move values (P1), 6 APPENDs (P2), CLOSE and reopen (P3), a REBUILD (P4), 4 DELETEs (P5) and, on CEXB, SET INDEXENGINE TO SORTED and a reattach (P6). CnxEngineV1 FAILS unless every phase walks every row, the two tables agree in every phase, P2 = P3 = P4 on both (maintained = saved = rebuilt), P1 differs from P0, CEXB P6 = P5, the four SEEK markers are true and both INDEXENGINE states were shown. MUTATION-CHECKED 2026-12-13 on Linux: reversing the tree comparator turns it red. NOT CLAIMED: speed (that is the IDXBENCH ruling, B-k); native CDX-V64 and LMDB are untouched; the engine is not recorded with a workspace (ruling B-j). RAM only, VDISK UNMOUNT at both ends; mints no catalog row; leaves SET INDEXENGINE at SORTED. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::CnxEngineV1,
        true    // INDEXENGINE status lines are routed (print_message)
    },
    {
        "INDEXBENCH",
        "indexbench_regression.dts",
        "INDEXBENCH LOGS ITS RUN INTO IDXBENCH (2026-12-13, ruling B-k 'yes'; processor count as a dimension per the owner the same day). INDEXBENCH times the CNX index layer under SET INDEXENGINE SORTED and BPTREE (BUILD, SEEK, RANGE, INSERT, UPDATE, DELETE, MIXED 90/10, SKIP one step in index order; SKIP added 2026-12-14 PT) and a SQLSEL range COUNT under SET PARALLEL workers (SCAN), and appends one row per engine x size x op to the x64 table IDXBENCH with WORKERS, HWTHREADS, STORAGE, PLATFORM and BUILD, plus a 'why, and can it improve' NOTE on every row where an engine lost. TIMINGS ARE NOT GRADED: they belong to the machine. IndexBenchV1 grades six exact true markers on a RAM run at 50 and 200 rows, 20 ops, workers 1 and 2 with LOGDIR edu: 36 rows landed (IB_T1), a BPTREE row carries its tree height and a SORTED row none (T2/T3), a losing row carries a NOTE (T4), a SCAN row was logged at 2 workers (T5), storage is RAM (T6); and the transcript shows INDEXENGINE: SORTED afterwards, so the run restored the setting. A SQLSEL scan that is refused stops the run instead of timing as a win (checked by pointing it at a missing table). RAM only, VDISK UNMOUNT at both ends; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::IndexBenchV1,
        true    // INDEXBENCH and INDEXENGINE lines are routed (print_line)
    },
    {
        "BUILDLMDB_BULK",
        "buildlmdb_bulk_regression.dts",
        "THE BULK BUILDLMDB WRITES THE SAME BYTES AS THE ROW-BY-ROW ONE (2026-12-15, owner card 'Go: full speed round'). BUILDLMDB now reads the table ONCE for all tags in 4 MiB blocks, sorts each tag's (key || recno) entries in memory (one thread per tag) and writes them with MDB_APPEND; BUILDLMDB ROWWISE keeps the old builder as the reference. Each fixture table is built both ways into two LMDB slots (lmdb/sandbox/blb_bulk and blb_row) and every DBI is dumped with LMDBDUMP; BuildLmdbBulkV1 FAILS unless every expected DBI was dumped both ways and every key/value line agrees. Fixtures: BLBA covers C, N, F, I, D, Y and B keys, two NULLable fields (AIF-169 class byte) with NULLs, and DELETED records; BLBM is 3,000 generated rows on two tags whose keys arrive out of order with heavy duplication, so the sort is exercised; BLBE is an EMPTY table. Two more arms read the honesty fixes: BLBG (40,000 rows, C(240)) built at MAPSIZE 8M must say 'map grown' and 'done OK=1 of 1'; built ROWWISE at 8M it must say INCOMPLETE, and SET ORDER must then refuse with the needs-rebuild message until a bulk rebuild clears it (BLB_G1). Timings are not graded. Mutates SANDBOX only; every table is erased at the end. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::BuildLmdbBulkV1,
        true    // BUILDLMDB lines are routed (print_message); LMDBDUMP is std::cout, also in the capture
    },
    {
        "LMDB_MAP_GROWTH",
        "lmdb_map_growth_regression.dts",
        "A FULL LMDB INDEX MAP GROWS ON THE WRITE PATH (2026-12-15 PT, OI-076; owner design 2026-12-09, build card 'Go, as planned'). BUILDLMDB sizes and grows its own map, but a write that kept an attached tag current (APPEND, IMPORT, REPLACE, COMMIT) died on MDB_MAP_FULL; measured 2026-12-15 PT on Linux g++ 13.3, this script crashed the unchanged engine (segmentation fault: a failed commit was followed by an abort of the freed transaction). Now the CDX and single-tag LMDB backends warn once per environment at 80% used, double a full map (said aloud) and retry the write once, and adopt a map another process grew (MDB_MAP_RESIZED, not graded: one process). Fixture LMG (ID N(6,0), BIG C(240), blank keys) built at MAPSIZE 8M with 200 rows, then APPEND MANY 24000 and 16000 with the tag attached. LmdbMapGrowthV1 FAILS unless the 80% line appears exactly once and before the growth line, the 'grown 8 MiB -> 16 MiB' line exactly once, and five true markers hold: 40,200 rows, the ordered walk reaches recno 1 and 40200, and after CLOSE/reopen a REPLACE keeps the tag current (SEEK finds it, it sorts last). Mutates SANDBOX only; LMG erased at both ends. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::LmdbMapGrowthV1,
        false   // the LMDB: lines and the markers are std::cout
    },
    {
        "RELSEEK",
        "rel_seek_regression.dts",
        "THE KEYED RELATION HOP (2026-12-15 PT, thread 'Run TPC-H SF1 through RelTalk'; owner: 'fix the reltalk hop problem'). A relation hop read the child from record 1 until the key matched (lookup) or to the end (REL ENUM): parent rows x child rows. On the TPC-H-derived bundle at SF0.001 that was 97% of a RelTalk run and SF1 projected to years. Now a hop on a NUMERIC child key seeks the child's index tag for that field (the child's own manager when its active tag is the field; otherwise a private read-only open for the length of one REL or TUPEXPORT command) and keeps the scan's answer: same record for a lookup, same rows in record order for ENUM. Character child keys seek too (owner ruling 2026-12-15 PT) unless the tag holds a value with a leading blank or the needle reads as a number. Every arm runs under REL SEEK ON and OFF on one fixture. RelSeekV1 FAILS unless eleven true markers hold (a deleted first copy is skipped, an all-deleted key and an absent key send the child to the top, the first copy by record wins, a blank key, a character parent against a numeric key compared as numbers, a two-field relation confirmed on both fields, a character child key seeked with the same answer (owner ruling 2026-12-15 PT), a character tag holding a value with a leading blank scanned instead (the scan trims, a key does not), a child under REL SEEK MIN scanned with the same answer, and the child can be ERASEd after the keyed hops); the REL ENUM block under ON equals the block under OFF line for line and is not empty; and the REL SEEK STATUS lines show the ON arms seeked with no fallback while the OFF, leading-blank and MIN arms seeked nothing. Fixture RSKCHD (200 rows, keys 1..100 twice, three deleted) and RSKPAR (6 rows); SANDBOX only, both erased at both ends; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::RelSeekV1,
        true    // REL ENUM tuple rows are routed (cli::cmdout); markers and STATUS ride along
    },
    {
        "IDXORACLE",
        "idx_cnx_oracle_regression.dts",
        "CNX IS THE ORDERING ORACLE FOR THE EDU IDX SORT LAB (2026-12-08, owner go-ahead the same day). IDX is the memory-only student sort lab and had no way to show its order, so nothing could check it; IDX SHOW now prints position, record number and key. CNX orders through derive_sort_entry_/sort_entry_less_ and, like IDX, breaks ties by record number, so for every field both must give the same record sequence. A 6-row disk X64 fixture (RID = recno) with ties, mixed case, negatives, 9 vs 10, decimals and leading spaces; every algorithm IDX ALGOS lists is run on LNAME, LNAME DESC, AMT (N), QTY (I), HIRED (D) and NOTE (C) and walked against CNX. KEYS TYPED IS THE DEFAULT (owner ruling 2026-12-08, '1 typed keys for lessons'): IDX now orders through xindex/sort_key.hpp, the rules CNX itself uses, moved out of cnx_backend.cpp so there is no second copy to drift. IdxOracleV1 FAILS if an algorithm IDX ALGOS lists was not exercised (adding a sort without testing it goes red), if two algorithms disagree on a field, or if any KEYS TYPED tag differs from CNX. KEYS TEXT IS THE LESSON: AMT, QTY and NOTE are also built with raw text keys and must read the pinned text order (9 after 100.25/100, leading spaces first) AND differ from CNX -- before the ruling that was IDX's only behaviour, measured the same day. IDX LOG OFF for the run; disposable IDXORC erased at both ends; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::IdxOracleV1,
        false   // IDX SHOW rows and CNXO markers are std::cout
    },
    {
        "IDXALGO_STD",
        "idx_algo_std_regression.dts",
        "IDX SORT LAB, ONE GRADED SPEC PER ALGORITHM: STD (2026-12-08). Three 5-row textbook inputs -- MIX (C A E B D, average), SRT (sorted, best) and REV (reversed, worst) -- built with SORT STD, ascending and MIX descending; IdxAlgoV1 grades the exact IDX SHOW record order of all four tags. STD's compare count depends on the compiler's std::sort, so counts are not graded for STD. IDX LOG OFF for the run; disposable IDXALG erased at both ends. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::IdxAlgoV1,
        true    // compares/swaps print through cli::cmdout: routed channel
    },
    {
        "IDXALGO_BUBBLE",
        "idx_algo_bubble_regression.dts",
        "IDX SORT LAB, ONE GRADED SPEC PER ALGORITHM: BUBBLE (2026-12-08). Same three 5-row textbook inputs as IDXALGO_STD; IdxAlgoV1 grades the exact order of every tag AND the exact compares/swaps, which for bubble sort with its early exit are the textbook numbers: MIX 9/4 (ascending and descending, since DESC reverses an ascending sort), sorted 4/0 (n-1, the best case), reversed 10/10 (n(n-1)/2, the worst case). IDX LOG OFF for the run; disposable IDXALG erased at both ends. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::IdxAlgoV1,
        true    // compares/swaps print through cli::cmdout: routed channel
    },
    {
        "IDXALGO_STABLE",
        "idx_algo_stable_regression.dts",
        "IDX SORT LAB, ONE GRADED SPEC PER ALGORITHM: STABLE (2026-12-13, B+tree lane step 2; switch names owner-agreed the same day). STABLE is std::stable_sort, the sort INDEX ON, SORT, CNX and native CDX actually use, so the lab can reproduce production order exactly rather than only std::sort's. Same three 5-row textbook inputs as IDXALGO_STD; IdxAlgoV1 grades the exact IDX SHOW order of all four tags. Counts depend on the compiler's library (libstdc++ and MSVC differ), so, as for STD, they are not graded. IDX LOG OFF for the duration. Disk, default slots, self-erasing; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::IdxAlgoV1,
        true    // compares/swaps print through cli::cmdout: routed channel
    },
    {
        "IDXALGO_BPTREE",
        "idx_algo_bptree_regression.dts",
        "IDX SORT LAB, ONE GRADED SPEC PER ALGORITHM: BPTREE (2026-12-13, B+tree lane step 2). Every key is inserted into the in-memory B+tree of include/xindex/bptree.hpp (the owner's 2025 adaptation, fixed in place in step 1) and the order is read off the leaf chain. ORDER 4, the smallest the tree allows, so five rows split one leaf and IDX SHOW <tag> TREE has two levels to print. The tree compares row positions through the lab's one counted comparison, so its counts are this tree's own and the same on every compiler: IdxAlgoV1 grades the exact order, the exact compares/swaps (swaps are 0: a tree moves entries, it does not swap them) and the height and split count from the 'tree' line. Same three 5-row textbook inputs as IDXALGO_STD. IDX LOG OFF for the duration. Disk, default slots, self-erasing; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::IdxAlgoV1,
        true    // compares/swaps and the tree line print through cli::cmdout: routed channel
    },
    {
        "IDXRUNLOG",
        "idx_runlog_regression.dts",
        "IDX RUN LOG (2026-12-08). Every IDX ON appends one row to IDXRUNS, an x64 table under <DBF_X64>/edu (education data, gitignored, not metadata): RUN_AT (UTC), ALGO, RECS, COMPARES, SWAPS, MOVES, SORT_US, BUILD_US, FIELD, FTYPE, DIRECTION, TAG, TBL. The spec points the log at the sandbox with IDX LOG TO, builds BUBBLE ASC and STD DESC over a 5-row input, builds a third with IDX LOG OFF, and reads the log through SQLSEL. IdxRunLogV1 grades the two rows exactly (STD compares masked: compiler-dependent), the UTC stamp, TBL naming the table, that LOG OFF appended nothing, and that IDX LOG TO DEFAULT puts the path back. The sandbox log and IDXRL are erased at both ends; the real run log is never written. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::IdxRunLogV1,
        false   // SQLSEL rows and IRL_ markers are std::cout
    },
    {
        "RULES_DB",
        "rules_db_regression.dts",
        "FIELD RULES PER DATABASE, TODAY'S BEHAVIOUR (AIF-184 P0, 2026-12-08). Rules come from a file binding (<db>/schemas/tables/<TABLE>.rules naming a rule in <db>/schemas/rules.meta, <db> being the first folder with a schemas folder walking up from the table), and nothing else since P5 retired the hidden field-name catalog, with PRIMARY from the x64 header merged on top. Nothing covered it. RulesDbV1 grades twelve exact true markers, ten over systems/rules_fixture, a database of its own: a file-bound AGE >= 18 refuses 17 (the hidden rule would allow it) and takes 20 (RD_T1/T2); a file-bound free-text rule frees STATE (T3); a file-bound ENUM refuses Q and takes Y (T4/T5); unbound STATUS and PRICE have no rule and take Q and -1 (T6/T7); a table with no .rules file takes \"Dublin\" and \"WA\" in STATE (T8/T9); SQLSEL UPDATE, the path ODBC uses, obeys the file rule (T10); the data root's seeded ENROLL.STATUS binding (STATUS_AIS, ENUM A,I,S) refuses Q and takes I on a disposable ENROLL under data/tmp (T11/T12). FLIPPED BY AIF-184 P5 (2026-12-09), which retired the hidden name-keyed catalog: before it, T6..T8 read refusals and the spec had ten markers. Disposable RLA, RLB and tmp ENROLL erased at both ends; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::RulesDbV1,
        false   // RD_ markers are ? lines on std::cout
    },
    {
        "RULES_CATALOG",
        "rules_catalog_regression.dts",
        "FIELD RULES CATALOG (AIF-184 P1/P2, 2026-12-08). RULE IMPORT turns a database's text rules into <db>/schemas/SYSRULE + SYSRULEBIND; RULE BIND overrides one value (blank inherits, '-' clears); RULE DEFINE adds a rule; RULE UNBIND frees the field (before AIF-184 P5 retired the hidden catalog it handed the field back to the hidden bootstrap rule); the SQL path obeys the same catalog; a nested database inherits definitions from its parent and may shadow one by name; superseded rows are kept with ACTIVE = F; RULE EXPORT writes the table files back. Graded by RC_ markers.",
        false,
        false,
        RegressionValidator::RulesDbV1,
        false   // RC_ markers are ? lines on std::cout
    },
    {
        "RULES_MINIDB",
        "rules_minidb_regression.dts",
        "FIELD RULES TRAVEL WITH A MINIDB (AIF-184 P3, 2026-12-08, owner ruling R-n). WORKSPACE SAVE ... MEMO MINIDB carries schemas/SYSRULE.dbf and schemas/SYSRULEBIND.dbf derived at save: the in-scope tables' live bindings plus every rule they name, flattened from wherever in the folder chain it is defined, no history. After WORKSPACE LOAD ... MEMO RAM a RAM table resolves its rules SEALED, only against a schemas folder in the VFS. RM_ markers: a carried override refuses 20 and takes 21; a child-database table's inherited rule was flattened in; a disk change made after the save is not seen; RULE BIND on a RAM table writes the RAM catalog; and a posture-only workspace hydrated from disk into RAM carries the same derived pair (before P3 a RAM table climbed out of the mount onto the data root's schemas). systems/rules_fixture parent and child; disposable tables and catalogs erased at both ends. Explicit-run until soaked.",
        false,
        true,   // AIF-078 L2: mints catalog rows (SAVE <name> MEMO MINIDB, SAVE <name> MEMO) -- bracket it
        RegressionValidator::RulesDbV1,
        false   // RM_ markers are ? lines on std::cout
    },
    {
        "RULES_UNIQUE_COPY",
        "rules_unique_copy_regression.dts",
        "UNIQUE LIVES IN THE RULE TABLES AND COPIES CARRY THEIR RULES (AIF-184 P4, owner rulings R-f, R-o and A, 2026-12-08/09). SET UNIQUE FIELD <f> ON|OFF in a database that keeps SYSRULE/SYSRULEBIND writes the field binding's UNIQUE_FLG (OFF retires a flag-only binding); RULE UNBIND keeps the flag; RULE BIND keeps it too. COPY TO and SORT TO carry the source table's bindings into the destination database's catalog under the new table name, copying in any named rule the destination cannot see (ORIGIN names its source), and report it in one line. A copy that would land in no database at all is refused before anything is written unless WITHOUT RULES is given. Ruling A: a database whose rules are still text files is never written implicitly (the AIF-185 opt-in would change that). RU_ markers: the flag written, retired and kept; a same-database COPY and SORT carry the MIN 21 override (20 refused, 21 taken) and the UNIQUE flag; a copy into another catalog database enforces there and flattened AGE_ADULT in; the no-database copy is refused and WITHOUT RULES writes it. systems/rules_fixture plus a scratch database under the gitignored dottalkpp/logs; disposable tables and catalogs erased at both ends; mints no workspace catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::RulesDbV1,
        false   // RU_ markers are ? lines on std::cout
    },
    {
        "EOF_SEMANTICS",
        "eof_semantics_regression.dts",
        "THE END-OF-FILE POSITION (2026-12-09, owner: \"always go for gold\"). dBASE and VFP park a cursor that runs off the end on a phantom record one past the last: RECNO() = RECCOUNT()+1, EOF() .T., every field blank, nothing writable. This engine had no such position: positioning refused anything past the last record, so EOF() was .T. only on an EMPTY table, SKIP past the end printed 'SKIP: at end.' and stayed put, and a missed LOCATE, CONTINUE or SEEK restored the record the search started on -- so DO WHILE .NOT. EOF() ... SKIP could not end, and a REPLACE after a missed LOCATE overwrote the start row (found by the AIF-184 P4 spec, whose LOCATE-miss markers passed falsely). Now DbArea::gotoEof() parks there; readCurrent/writeCurrent/deleteCurrent/recallCurrent refuse at it; REPLACE, REPLACE multi and CALCWRITE say 'no current record'; SKIP past the end (natural and ordered, including an overshooting SKIP n) parks at EOF and SKIP before the first sets BOF() on row 1; SKIP -n from EOF steps back onto the last row IN THE ACTIVE ORDER; LOCATE/CONTINUE/SEEK misses park at EOF; FOUND() is new and reads the last LOCATE/CONTINUE/SEEK in the area (SET NEAR positions with FOUND() .F., as VFP). EO_T1..T18, eighteen markers. CNX_SEEK CS_T4/CS_T8 were flipped from 'the miss left the cursor on MILLER' to 'the miss parks at EOF' the same day. Disposable EOFSEM under data/tmp, erased before and after; mints no catalog rows. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::RulesDbV1,
        false   // EO_ markers are ? lines on std::cout
    },
    {
        "IMPORT_INDEX",
        "import_index_regression.dts",
        "BULK IMPORTS KEEP THE ATTACHED INDEX; CREATE ... OVERWRITE RETIRES THE OLD ONE (2026-12-08, found building the Chinook sample, where a join over a stale order returned wrong counts with no error). IMPORT and IMPORTSQL appended rows without maintaining the attached index: COUNT under the order stayed at the old number while RECCOUNT() grew, and SEEK missed every imported key. Both now place each appended row in the attached index the way COMMIT does (empty before-image, written row as after-image) and mark the order stale, with a warning, if a row cannot be placed. DDL CREATE DBF ... OVERWRITE replaced the table but left its .cdx and LMDB env, and the next USE attached that stale index to the new table; it now retires the old table's indexes, LMDB envs, memo store and journal before it writes, naming each, and refuses with nothing written if one cannot be removed. ImportIndexV1 grades eight exact true markers on an X64 table with a CDX tag: after IMPORT the top is the imported key and SEEK finds another (II_T1/T2); after IMPORTSQL SEEK finds an imported key, the second row in order is imported, and the bottom is the largest key, so all six rows are in the index (II_T3..T5); OVERWRITE removed the old .cdx (II_T6); the recreated table is empty and usable (II_T7/T8). Negative control on the pre-change build: II_T1..T6 .F.; T7/T8 held, so II_T6 is the arm that grades OVERWRITE. Disposable SANDBOX IXI erased at both ends; reads DATA/import_index_rows.csv/.psv and DATA/schemas/import_index_ddl.schema.json; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::ImportIndexV1,
        false   // markers are ? lines on std::cout
    },
    {
        "IMPORTSQL_ISO",
        "importsql_iso_regression.dts",
        "IMPORTSQL ISO DATES AND DATETIMES, ALL-OR-NOTHING (2026-12-08, found building the Chinook sample). IMPORTSQL handed each value to its field as text, and the field store takes only compact stamps, so every ISO date and datetime landed blank; a row the write gate refused stopped the import part way and the rows before it stayed. IMPORTSQL now converts each value for its TARGET field with the same ISO rules SQL INSERT uses (T holds UTC per the 2026-12-04 ruling; Z or a numeric offset is converted, a bare time is taken as UTC) and checks every row before the first append, so one bad value refuses the whole file, naming line, column and field, with nothing appended -- the ruling IMPORT got the same day (BULKNUM). ImportsqlIsoV1 grades seven exact true markers: an ISO and a compact date land in D (IS_T1/T2); an ISO datetime with Z lands as that stamp (T3); +02:00 is converted to UTC (T4); an empty cell stays blank and a compact stamp is kept (T5); a file whose second row has Feb 30 is refused whole, the table keeps 4 rows and its good first row was not appended (T6/T7). Negative control on the pre-change build: IS_T1, T3, T4, T6 and T7 .F.; T2 and T5 held. Disposable SANDBOX ISOT erased at both ends; reads DATA/import_iso_ok.psv and DATA/import_iso_bad.psv; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::ImportsqlIsoV1,
        false   // markers are ? lines on std::cout
    },
    {
        "TABLE_FILE_SET",
        "table_file_set_regression.dts",
        "A FILE COMMAND TAKES ITS OWN TABLE'S FILES, AND ALL OF THEM (2026-12-08, owner yes to fixing both data-loss bugs found by the table file set survey, docs/maintenance/TABLE_FILE_SET_BOM_SCOPING_V1.md). ERASE -- and DDL CREATE ... OVERWRITE, which shares its list in include/cli/table_companions.hpp -- claimed every tag index whose name merely started with the table's name, so ERASE BOMA deleted BOMAB_ID.inx, another table's index; a tag file now belongs to a table only as <stem> or <stem>_<tag>, and a longer table name in the same folder wins it. COPY TO, COPY TO ... AS X64 and SORT TO copied an x64 table's memo slots but not its store, USE then made an empty .dtx, and every memo read blank with no warning; the store (include/cli/memo_store_carry.hpp) now travels with every COPY TO form and with SORT TO, and COPY TABLE lists .dtx beside the table instead of under IDXROOT. SORT TO with a bare name wrote to the data root; it now writes beside the source table, as COPY TO does. TableFileSetV1 grades ten exact true markers: memo text survives COPY TO, WITH SIDECARS and AS X64 (FS_T4..T6); SORT TO lands beside the source and keeps memo text in sorted order (FS_T7/T8); ERASE keeps a neighbour's index that has no separator and a longer-named table's family (FS_T1/T2), removes its own CDX (FS_T9) and still deletes its own tag family (FS_T3); the neighbour still opens (FS_T10). Negative control on the pre-change build: FS_T1/T2/T4/T6/T7/T8 .F.; T3/T5/T9/T10 held. Disposable SANDBOX tables erased at both ends; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::TableFileSetV1,
        false   // markers are ? lines on std::cout
    },
    {
        "SCRIPT_LOOKUP",
        "script_lookup/script_lookup_regression.dts",
        "ONE SCRIPT SEARCH ORDER AT THE PROMPT AND INSIDE A SCRIPT (AIF-145 script side, owner rulings S-1..S-5 2026-12-09). Until then a script looked for a bare name in its own folder ONLY -- SET PATH SCRIPTS and DATA/scripts were never reached, so DO chinook from a bundle script was not found, and a same-named file beside the caller ran in silence -- while the prompt used SCRIPTS alone. Now a bare name is looked for in the calling script's folder, then SET PATH SCRIPTS, then DATA/scripts, then per-user folders that exist; a qualified relative path means DATA everywhere; a name found in more than one place runs the first and prints what it shadowed; DOTSCRIPT WHICH shows the search; SCRIPTS is the fourth slot a workspace holds and SWITCH restores it. The spec lives in DATA/scripts/script_lookup so it IS the caller; three copies of slk_probe (beside it, in alt/, in DATA/scripts) make a wrong rung run the wrong file. ScriptLookupV1 grades eight exact true markers: sibling beats DATA/scripts (SL_T1); nested reaches DATA/scripts (T2) and the SCRIPTS slot (T3); DATA/scripts still searched with SCRIPTS elsewhere (T4); sibling beats the SCRIPTS copy (T5); a qualified path means DATA not the caller folder (T6); SCRIPTS set in workspace SLKWS is restored on SWITCH back and not carried into DEFAULT (T7); ./ and ../ written in a script stay relative to that script (T8; 18 tracked scripts say DO ..\\x64). Negative control, Windows 2026-12-09, the pre-change build: T2, T3, T4, T6 and T7 .F.; T1, T5 and T8 held. Mints workspace SLKWS, so it runs with the catalog redirected. Explicit-run until soaked.",
        false,
        true,   // WORKSPACE NEW SLKWS mints a catalog row
        RegressionValidator::ScriptLookupV1,
        false   // markers are ? lines on std::cout
    },
    {
        "SET_VERBOSE_SQLSEL",
        "set_verbose_sqlsel_regression.dts",
        "SET VERBOSE AND THE SQLSEL ROUNDING NOTE (2026-12-09, Derald ruling). Extra decimals written by SQLSEL round half away from zero (1.257 into N(10,2) stores 1.26) and the statement records SQLSTATE 01S07 naming the column; ODBC returns that warning. The CLI keeps it quiet by default, because a printed note would change the transcript of every script that writes such a value; the new session switch SET VERBOSE (default OFF, never turned on for --script) prints the recorded note once per rounded column after the statement's own line. SetVerboseSqlselV1 grades six exact blocks and six true markers: bare SET VERBOSE reports OFF and SET USAGE lists the switch (SV-T0); OFF, an UPDATE that rounds prints only its row-count line and stores 1.26 (SV-T1); ON, an UPDATE rounding two columns over two rows prints the note once per column (SV-T2); ON, exactly the field's decimals prints no note (SV-T3); ON, INSERT rounds and notes the same way (SV-T4); SET VERBOSE OFF is quiet again (SV-T5). Disposable SANDBOX SVQT erased at both ends; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::SetVerboseSqlselV1,
        true    // SET VERBOSE replies are cli::cmdout lines
    },
    {
        "FOR_DOLLAR_LIST",
        "for_dollar_list_regression.dts",
        "THE $ OPERATOR, UNKNOWN CHARACTERS, AND LIST'S CLAUSES (2026-12-15 PT, found by the HELP store rebuild; owner ruling: $ has the Visual FoxPro meaning). COUNT FOR \"implemented\" $ TEXT printed 0 over 494 matching HELP_LINE rows and LIST ALL FOR the same predicate printed every row: the expression lexer had no $ and returned an unknown character as END OF INPUT, so compile_where's leftover-text check passed on the bare string. LIST FIELDS TOPICKEY FOR TOPICKEY = \"DOT|PACK\" printed every row: LIST had no FIELDS clause and dropped the first unknown word with the rest of the line, FOR included. Now `a $ b` is AT(a, b) > 0 (case-sensitive; AT(\"\", x) is 0 as in VFP), any other unknown character refuses, and LIST takes FIELDS <list>, the dBASE form LIST <f1>, <f2>, and refuses a word it does not know. ForDollarListV1 grades six COUNT blocks (C1 is the discriminator: 1, the pre-fix build printed 0; C6 refuses '@'), four true markers ($ in LOCATE and ?, AT with an empty search string), and seven LIST blocks with the Cursor: line set aside (L1 is the discriminator: one column, two rows; the pre-fix build printed both columns and four rows). Negative control, cloud Linux 2026-12-15 on the pre-change build c50cc2c: every C block 0, M1/M2/M4 not .T., L1-L3 printed all four rows. Disposable SANDBOX FDLFIX erased at both ends; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::ForDollarListV1,
        true    // COUNT's number and refusals are cli::cmdout lines
    },
    {
        "COUNT_EVAL_REFUSE",
        "count_eval_refuse_regression.dts",
        "COUNT REFUSES A PREDICATE IT CANNOT EVALUATE (2026-12-15 PT, owner 'yes'). COUNT compiles its FOR and refuses one that does not compile, but it exempts predicates with a function call, which run on a per-row path the compiler does not model. A broken function predicate -- an unknown function, a wrong argument count, a character value where a logical is needed -- then failed on every row, cli::scan::collect_selected_recnos read each failure as 'no match', and COUNT printed a confident 0. The selector now counts rows it could not evaluate (SelectionResult::eval_error_rows, first message in eval_error) and COUNT refuses with that message instead of a number; eval_bool also stops reporting a character value AS its error text. CountEvalRefuseV1 grades E1-E3 (the discriminators: the pre-change build prints 0 for each), E4 and E5 (the counterweight: a working function predicate still counts, alone and with LIST, so refusing every function predicate goes red), and E6 (COUNT LIST refuses and prints no rows). Disposable SANDBOX CERFIX erased at both ends; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::CountEvalRefuseV1,
        true    // COUNT's number and refusals are cli::cmdout lines
    },
    {
        "WRITE_FOR_REFUSE",
        "write_for_refuse_regression.dts",
        "DELETE, RECALL AND REPLACE REFUSE A FOR THEY CANNOT USE, BEFORE ANY ROW CHANGES (owner ruling 2026-12-15 PT: 'pros win -- we don't have a legacy to protect'). After COUNT_EVAL_REFUSE the writing commands still had the hole: DELETE FOR and RECALL FOR read every row whose predicate could not be evaluated as a non-match and printed '0 deleted' / '0 recalled'; and REPLACE, which has no FOR or WHILE clause, took the whole tail as the value, so REPLACE TOPICKEY WITH \"X\" FOR <pred> STORED the text of the clause in the field. DELETE FOR and RECALL FOR now read SelectionResult::eval_error_rows after selection and before any write, and refuse with the first message; REPLACE refuses a FOR or WHILE word that stands outside quotes and parentheses. WriteForRefuseV1 grades six exact blocks and three true markers: W1/W3/W5 are the discriminators (each refusal followed by a reading that proves nothing changed: COUNT DELETED stays 0, then 1; the field keeps DOT|PACK), W2/W4 the counterweight (a working function FOR still deletes and recalls), M2 the quoted word FOR is still a value, W7/M3 WHILE refuses. Negative control, cloud Linux 2026-12-15 on the pre-change build: W1 '0 deleted', W3 '0 recalled', M1 and M3 .F. (the clause text was written). COPY has no FOR clause and already refuses one. Disposable SANDBOX WFRFIX erased at both ends; mints no catalog row. Explicit-run until soaked.",
        false,
        false,
        RegressionValidator::WriteForRefuseV1,
        true    // DELETE/RECALL counts and the refusals are cli::cmdout lines
    }
}};

// THE COUNT ABOVE IS HAND-MAINTAINED, and two PRs that each add one spec
// against the same base merge cleanly and leave it one short (2026-12-15:
// PR 276 DESCRIBE_FIT + PR 281 TBLNAMELEN -> MSVC C2078 "too many
// initializers" on development). Too MANY entries is that compile error.
// Too FEW is silent -- the trailing slots are value-initialised to a spec
// with no name -- so this assert turns it into a compile error too. When
// you add a spec, bump the count; when two lanes do, the second merge fails
// here or at C2078 instead of shipping an empty spec.
static_assert(kRegressionSpecs.back().name != nullptr,
              "kRegressionSpecs: the declared count is larger than the number of entries");

std::string trim_copy(std::string s)
{
    const auto is_ws = [](unsigned char c) { return std::isspace(c) != 0; };
    while (!s.empty() && is_ws(static_cast<unsigned char>(s.front()))) {
        s.erase(s.begin());
    }
    while (!s.empty() && is_ws(static_cast<unsigned char>(s.back()))) {
        s.pop_back();
    }
    return s;
}

std::string upper_copy(std::string s)
{
    for (char& c : s) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return s;
}

// Mirrors upper_copy; used by REGRESSION FIND for case-insensitive matching.
std::string lower_copy(std::string s)
{
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

const RegressionSpec* find_regression_spec(const std::string& token)
{
    const std::string key = upper_copy(trim_copy(token));
    for (const auto& spec : kRegressionSpecs) {
        if (key == spec.name) return &spec;
    }
    return nullptr;
}

// Normalize a spec's script path separators for the host filesystem.
//
// kRegressionSpecs stores subdirectory paths with Windows backslashes
// ("canaries\\x64_matrix_metrics_boundary_canary.dts"). On Windows that is a
// path separator; on Linux it is an ordinary filename character, so the whole
// string is treated as one impossible filename and the script is never found.
//
// Measured 2026-07-30 on WSL: 22 of 32 specs carry backslash paths, including
// 5 of the 8 DEFAULT-suite entries. REGRESSION CURATED SUITE therefore ran 3 of 8 default
// suites and reported the rest as "script not found" WITHOUT failing the run --
// a green-looking Linux regression pass missing five eighths of its default
// coverage. The engine is cross-platform; the harness quietly was not.
//
// Fixing it here rather than editing 22 string literals keeps the specs readable
// in their authored form and makes any future backslash entry work too. '/' is
// accepted on Windows as well, so this is safe in both directions.
static std::string normalize_script_separators(const std::string& raw)
{
    std::string out = raw;
    for (char& c : out) {
        if (c == '\\') c = '/';
    }
    return out;
}

// Resolves a script TOKEN, not a spec. Split out 2026-08-28 so the L3
// isolation arm -- which is deliberately NOT a registered spec -- resolves
// through the same SCRIPTS-slot path every spec does. A second resolver for
// the arm would be a second answer to "where do scripts live", which is the
// shape this lane keeps finding.
std::filesystem::path resolve_script_token(const std::string& token)
{
    namespace fs = std::filesystem;

    const std::string script = normalize_script_separators(token);
    const fs::path raw(script);
    if (raw.is_absolute()) return raw.lexically_normal();

    try {
        const fs::path scripts_root = dottalk::paths::get_slot(dottalk::paths::Slot::SCRIPTS);
        if (!scripts_root.empty()) {
            const fs::path rooted = (scripts_root / raw).lexically_normal();
            if (fs::exists(rooted) && fs::is_regular_file(rooted)) {
                return fs::weakly_canonical(rooted);
            }
            return rooted;
        }
    } catch (...) {
    }

    return shell_resolve_script_path(script);
}

std::filesystem::path resolve_regression_script_path(const RegressionSpec& spec)
{
    return resolve_script_token(spec.script);
}

// Related process chains, not directory buckets. A spec may belong to several
// groups; execution still follows the canonical registry order, once per spec.
struct RegressionGroup {
    const char* name;
    const char* process;
    const char* members;
    const char* setup;
    bool group_mint = false;
};
const RegressionGroup kRegressionGroups[] = {
    {"WORKSPACE", "open -> scope/name resolution -> navigation -> close/restore",
     "WORKSPACE_SCOPE USE_ARGS NAME_AMBIG WSMULTI WSLADDER RELSCOPE2 NAV_NATURAL OPENJOIN WSENV",
     "Workspace scripts prepare their own fixtures; catalog minters are isolated."},
    {"INDEX_WRITEBACK", "record update -> index maintenance -> seek -> buffered visibility",
     "INDEX_X32 INDEX_X64 X64_METRICS SQLSEL_BUFFER_VIS NULLASSERT VARCHARRESET",
     "x32/x64 index fixtures and SQL buffer fixtures; no child processes."},
    {"SQL_QUERY", "mode routing -> select -> joins -> equivalent execution paths",
     "SQLMODE_SMOKE SQLSEL_SELECT_V1 SQLSEL_INNER_JOIN SQLSEL_JOIN_EDGES SQLSEL_LEFT_JOIN SQLSEL_JOIN_FAMILY SQLSEL_PARALLEL SQLSEL_CASCADE SQLSEL_NULL_CASE SQLSEL_STORED_NULL SQLSEL_ORDERBY SQLSEL_WHERE_SEEK SQLSEL_RANGE_SEEK SQLSEL_TEXT_SEEK SQLSEL_SEMI_ANTI SQLSEL_JOIN_KEYREAD SQLSEL_PREDICATES SQLSEL_JOIN_SUBQUERY SQLSEL_DERIVED SQLSEL_COMMA_JOIN SQLSEL_SUBQUERY_FILTER SQLSEL_SUBQUERY_BOOL SQLSEL_DS_ROUND2 SQLSEL_WINDOW SQLSEL_SET_HASH SQLSEL_QUALIFIER EXPR_UNKNOWN_NAME SQLSEL_DML_NULL SQLSEL_DATE_ARITH",
     "SQL scripts create SANDBOX fixtures; SQLite oracle supplied by the engine."},
    {"SQL_DML", "SQL mutations -> transactions -> index maintenance -> read visibility",
     "SQLSEL_DML SQLSEL_BUFFER_VIS INDEX_X64 NULLASSERT",
     "SQL DML and buffer fixtures; scripts bootstrap their own environments.", true},
    {"RELATIONS", "relation setup -> workspace boundaries -> joins -> cursor navigation",
     "RELJOIN SQLSEL_INNER_JOIN WORKSPACE_SCOPE RELSCOPE2 NAV_NATURAL OPENJOIN",
     "Relation/workspace fixtures; catalog-writing specs use scratch isolation."},
    {"LANGUAGE", "tokenization -> script execution -> expression evaluation -> definitions",
     "DOTSCRIPT_EXPR DOTSCRIPT_PARITY LEXING DEF_FAMILY EVALDIFF",
     "DotScript fixtures and expression oracle; no host shell required."},
    {"FIELD_TYPES", "decode -> null handling -> area reuse -> buffered reads",
     "NONDESTRUCTIVE NULLASSERT VARCHARRESET SQLSEL_BUFFER_VIS",
     "Type/null and buffer fixtures; scripts select their own environment."},
    {"DURABILITY", "primary-key policy -> commit -> reopen in another process",
     "PKPOLICY PKDURABLE",
     "Requires Windows PowerShell, child runtime and DOTTALK_ALLOW_HOST_COMMANDS=1; see SHOW PKDURABLE.", true},
    {"ODBC_DRIVER", "build driver -> ctest -> probe matrix -> Cascade oracle, both flavors",
     "ODBC_DRIVER",
     "Requires VS 2022 C++, CMake, PowerShell 7 x64, vcpkg, .venv312 and DOTTALK_ALLOW_HOST_COMMANDS=1; see SHOW ODBC_DRIVER."},
    {"WORKSPACE_PERSISTENCE", "save -> reload -> session restoration -> RAM hydration -> writeback",
     "WORKSPACE_MEMO WORKSPACE_V3 WORKSPACE_RAM WORKSPACE_SESSION WORKSPACE_WRITEBACK",
     "Extended fixtures: MCC/cascade workspaces and x64 tables. Some specs are not graded; PARTIAL is not PASS."}
};

bool group_contains(const RegressionGroup& group, const std::string& name) {
    std::istringstream members(group.members);
    std::string member;
    while (members >> member) if (member == name) return true;
    return false;
}
const RegressionGroup* find_regression_group(const std::string& name) {
    for (const auto& group : kRegressionGroups)
        if (upper_copy(name) == group.name) return &group;
    return nullptr;
}
void print_regression_groups() {
    std::cout << "Related process groups (SHOW GROUP <name> for membership/setup):\n";
    for (const auto& group : kRegressionGroups)
        std::cout << "  " << group.name << " -- " << group.process << "\n";
}
void print_regression_group(const RegressionGroup& group) {
    std::cout << "REGRESSION GROUP " << group.name << "\n  Process: " << group.process
              << "\n  Setup: " << group.setup << "\n  Runtime: not yet measured for this group.\n"
              << "  Mandatory checks: isolation BEFORE/AFTER, FIXTUREDET\n";
    if (group.group_mint) std::cout << "  Additional check: GRPMINT\n";
    for (const auto& spec : kRegressionSpecs) if (group_contains(group, spec.name))
        std::cout << "  " << spec.name << " -> " << spec.script
                  << (spec.validator == RegressionValidator::None ? " [NOT GRADED]" : " [graded]") << "\n";
    std::cout << "Use SHOW <test> for its detailed fixture and assertion contract.\n";
}

void print_regression_usage()
{
    std::cout
        << "Usage:\n"
        << "  REGRESSION USAGE\n"
        << "  REGRESSION LIST\n"
        << "  REGRESSION GROUPS\n"
        << "  REGRESSION SHOW GROUP <name>\n"
        << "  REGRESSION GROUP <name> [QUIET] [LOG [<path>]]\n"
        << "  REGRESSION FIND <words...>       (search names/scripts/summaries)\n"
        << "  REGRESSION SEARCH <words...>     (alias of FIND)\n"
        << "  REGRESSION SHOW <name>\n"
        << "  REGRESSION <name>                [QUIET] [LOG [<path>]]\n"
        << "  REGRESSION RUN <name>            [QUIET] [LOG [<path>]]\n"
        << "  REGRESSION CURATED SUITE                   [QUIET] [LOG [<path>]]\n"
        << "  REGRESSION GRPFAIL [QUIET] [LOG [<path>]] (AIF-160 two-pass group apply failure)\n"
        << "  REGRESSION GRPNATIVE [QUIET] [LOG [<path>]] (AIF-160 the retry after a group commit)\n"
        << "  REGRESSION GRPMINT [QUIET] [LOG [<path>]] (AIF-160 the SYS group catalog mints itself)\n"
        << "  REGRESSION FIXTURECHECK [QUIET] [LOG [<path>]] (prove the missing-fixture detector can fire)\n"
        << "  REGRESSION TRIGGERVETO [NORMAL|SELFTEST|MULTIREP|AFTER|RECOVERY] [QUIET] [LOG [<path>]]\n"
        << "Notes:\n"
        << "  - ALL is retired; use CURATED SUITE. GROUPS lists related process chains.\n"
        << "    SHOW GROUP lists membership/setup; GROUP executes selected tests once.\n"
        << "  - QUIET and LOG work with every execution form, in either order.\n"
        << "    Duplicate options/extra tokens refuse execution. Quote paths with spaces.\n"
        << "    Bare LOG overwrites its stable TMP file; write failures report an error.\n"
        << "  - REGRESSION launches DOTSCRIPT; selected specs also validate marked\n"
        << "    transcript evidence and set final PASS/FAIL error status.\n"
        << "  - Scripts are expected to bootstrap their own environment.\n"
        << "  - LIST shows curated stable entrypoints rather than every historical script.\n"
        << "  - FIND is the question-to-spec bridge: LIST and SHOW both assume you\n"
        << "    already know the NAME. All terms must match. THE SPEC IS THE HOW-TO --\n"
        << "    read the script for worked usage, or RUN it to watch it work.\n"
        << "  - CURATED SUITE runs the curated default suite in declared order, and ends on a\n"
        << "    SUMMARY: counts, the names of anything that FAILED, and the names of\n"
        << "    every spec that is NOT GRADED -- ran, printed, and was checked by\n"
        << "    nothing. The command's exit status comes from that tally.\n"
        << "  - LOG tees the run to a file; bare LOG writes it under the TMP slot.\n"
        << "    Includes routed messages, stderr and regression child output.\n"
        << "  - QUIET hides bulk screen output only; grading and logging are unchanged.\n"
        << "    Omit QUIET for the complete screen dump.\n"
        << "    A log that cannot be opened REFUSES the run rather than running it\n"
        << "    unlogged.\n"
        << "  - EVERY run -- CURATED SUITE or a single spec -- is bracketed by the L3 catalog\n"
        << "    isolation arm, which reads the PRODUCTION workspace catalog before\n"
        << "    and after and proves its own detector first. Count its markers: an\n"
        << "    errored marker PRINTS NOTHING rather than going red.\n"
        << "  - GRPMINT runs inside CURATED SUITE and also stands alone. It points the SYS\n"
        << "    slot at a directory that DOES NOT EXIST, asserts the group catalog\n"
        << "    is ABSENT, commits a two-table group, and asserts the directory,\n"
        << "    GROUPS.dbf and GROUPMEM.dbf were created by that commit. Read it as\n"
        << "    ABSENT-THEN-PRESENT: GM_D0 is the detector and a green GM_G1 means\n"
        << "    nothing without it.\n"
        << "  - AN UNGRADED SPEC IS STILL READ. Its transcript is checked for the\n"
        << "    engine's file-not-found line, and a spec that could not open its\n"
        << "    fixture reports UNMEASURED rather than 'not graded'. A spec that ran\n"
        << "    and asserted nothing, and a spec that never started, are different\n"
        << "    facts and used to print the same word.\n"
        << "  - FIXTURECHECK proves that detector can fire. Its positive case is a\n"
        << "    LIVE one: it opens a table that cannot exist and requires the\n"
        << "    detector to match what THIS BUILD printed, so a reworded engine\n"
        << "    message reds it instead of blinding it. Two canned cases guard the\n"
        << "    other direction, against matching a spec that only QUOTES the\n"
        << "    words. It runs in the default suite, before the specs it guards.\n"
        << "  - THE FIXTURE READ TAKES BOTH CHANNELS -- the std::cout tee AND an\n"
        << "    ALTERNATE capture -- because the engine prints its open failure\n"
        << "    through the ROUTED channel, which no rdbuf swap can see. FIXTURECHECK\n"
        << "    prints FD_C0_channel_that_carried_it as an OBSERVATION, never a\n"
        << "    verdict. If an operator SET ALTERNATE is already running, the read is\n"
        << "    degraded to the tee and each ungraded spec says so in one line.\n"
        << "  - HOST-SHELL SPECS (PKDURABLE, ODBC_DRIVER) run as member.ai.regression\n"
        << "    and need DOTTALK_ALLOW_HOST_COMMANDS=1 plus a live\n"
        << "    USER GRANT host.shell TO member.ai.regression (grants lapse after\n"
        << "    their HOURS window). Without both, BANG refuses and the spec cannot pass.\n"
        << "    ODBC_DRIVER builds and probes both driver flavors; it takes minutes.\n"
        << "  - HARVEST is the top-layer shakedown for newly promoted surfaces.\n"
        << "  - LANGUAGE proves es/fr/de/it USAGE rendering across the localized command surface.\n";
}

void print_regression_list()
{
    std::cout << "Curated regressions:\n";
    for (const auto& spec : kRegressionSpecs) {
        std::cout << "  " << spec.name;
        if (spec.in_default_suite) std::cout << "  [curated suite]";
        std::cout << "\n"
                  << "    " << spec.summary << "\n"
                  << "    " << spec.script << "\n";
    }
}

void print_regression_show(const RegressionSpec& spec)
{
    const std::filesystem::path resolved = resolve_regression_script_path(spec);

    std::cout << "REGRESSION: " << spec.name << "\n"
              << "  Summary : " << spec.summary << "\n"
              << "  Script  : " << spec.script << "\n"
              << "  Resolved: " << resolved.string() << "\n"
              << "  Curated : " << (spec.in_default_suite ? "yes" : "no") << "\n";
}

// REGRESSION FIND <words> -- the question-to-spec bridge (owner ruling
// 2026-08-12: "the regression tests are also how-tos").
//
// The specs ARE the documentation. They are the only documentation in this
// tree that cannot drift silently, because a stale one goes RED -- whereas on
// the day this was written, three separate prose surfaces describing WORKSPACE
// were found stale at once (the @dottalk.usage block, the runtime USAGE text,
// and a hand-written operations doc). So FIND deliberately adds NO new prose:
// it searches the summaries that already exist beside the specs and are
// already printed by LIST. The FAQ content IS the spec corpus.
//
// What it fixes: LIST and SHOW both assume you already know the NAME. Nobody
// arrives knowing to type WORKSPACE_MINIDB when the question is "how do I put
// a database inside a memo". FIND closes exactly that gap and nothing else.
//
// Every term must match (AND, not OR) -- with 44 rich summaries a single
// common word matches almost everything, which is not an answer.
void print_regression_find(const std::string& terms_raw)
{
    std::vector<std::string> terms;
    {
        std::istringstream ts(lower_copy(trim_copy(terms_raw)));
        std::string t;
        while (ts >> t) terms.push_back(t);
    }
    if (terms.empty()) {
        std::cout << "REGRESSION FIND: give one or more words to search for.\n"
                     "  Searches regression NAMES, script filenames and summaries.\n"
                     "  Example: REGRESSION FIND memo ram\n";
        return;
    }

    std::size_t hits = 0;
    for (const auto& spec : kRegressionSpecs) {
        const std::string hay =
            lower_copy(std::string(spec.name) + " " + spec.script + " " + spec.summary);

        bool all = true;
        for (const auto& t : terms) {
            if (hay.find(t) == std::string::npos) { all = false; break; }
        }
        if (!all) continue;

        ++hits;
        std::cout << "  " << spec.name << "\n"
                  << "    script : " << spec.script << "\n"
                  << "    run    : REGRESSION RUN " << spec.name << "\n"
                  << "    detail : REGRESSION SHOW " << spec.name << "\n";
    }

    if (hits == 0) {
        std::cout << "REGRESSION FIND: no regression matches all of those terms.\n"
                     "  Try fewer or broader words, or REGRESSION LIST to browse.\n";
        return;
    }
    std::cout << "REGRESSION FIND: " << hits << " match(es). The SCRIPT is the how-to --\n"
                 "  read it for worked usage, or REGRESSION RUN it to watch it work.\n";
}

// ---------------------------------------------------------------------------
// AIF-078 L2 -- THE CATALOG BRACKET.
//
// A spec flagged mints_catalog runs with the WORKSPACES slot pointed at a
// per-run scratch root, so its WORKSPACE NEW rows land in a throwaway catalog
// and PRODUCTION IS NOT WRITTEN. Measured cost before this landed: exactly ten
// rows per REGRESSION CURATED SUITE, 252 -> 262 on 2026-08-28, from four specs.
//
// RAII, AND THAT IS THE REQUIREMENT RATHER THAN THE STYLE. The plan asked for
// a restore that survives a throw, because L0 measured what the alternative
// costs: a mistyped path was ACCEPTED -- SETPATH validates non-blockingly --
// and the session ran several commands redirected at a garbage directory.
// Nothing was damaged only because WORKSPACE NEW refused correctly. The engine
// behaved well; that is not a substitute for an unconditional restore. A
// destructor runs on the normal path, on a throw, and on an early return, and
// there is no fourth path for someone to forget.
//
// THE SCRATCH ROOT IS PER RUN, NOT PER SESSION. l0probe and l1verify both use
// a fixed directory and say so; that is fine for a probe run by hand and wrong
// for a suite, because two sessions running REGRESSION CURATED SUITE at once would share
// one catalog and mint into each other. Each bracket CLAIMS its own directory,
// so concurrent sessions cannot collide and successive specs in one run cannot
// inherit each other's rows.
//
// CORRECTED 2026-08-28: this paragraph used to end "the name carries the
// process id and a monotonic counter". It never did -- that was the first
// cut's ::_getpid() spelling, withdrawn before the commit for the reason the
// next block gives, and the sentence survived the code it described. Two
// statements of one mechanism, one of them false, three paragraphs apart in a
// single comment: AIF-143's shape, in prose rather than in declarations.
//
// ensure_catalog() calls fs::create_directories(catalog_dir()), so the root
// does not have to exist first -- measured 2026-08-28. SETPATH will still warn
// that it does not exist. That warning is EXPECTED here and is the same one a
// typo produces, which is a defect recorded against SETPATH and not fixed by
// this change.
// UNIQUENESS BY CLAIMING THE DIRECTORY, NOT BY NAMING THE PROCESS.
//
// The obvious spelling is <tmp>/wscat_run_<pid>_<n>, and the first cut wrote
// exactly that -- with ::_getpid(), which is Windows-only and would not have
// survived the first portable build. The tree ALREADY has a portable answer,
// dottalk::locks::current_pid() with the right #ifdef, but it sits in an
// ANONYMOUS NAMESPACE in lock_cleanup.cpp and is not exported. Copying its
// #ifdef here would put a second answer to "what is my process" in the tree,
// which is the shape this project keeps finding and paying for.
//
// So this does not ask. fs::create_directory returns TRUE only if THIS CALL
// created the directory, and FALSE if it already existed -- so the first n
// that returns true is a root nobody else holds. Two processes racing the same
// n cannot both win. That is stronger than a pid-derived name, which is unique
// only because pids happen to be, and it needs no platform knowledge at all.
//
// The roots are NOT deleted on the way out. They are the evidence of what a
// bracketed spec minted, they live under the TMP slot which is gitignored
// scratch, and deleting them would throw away the only record of a run that
// went wrong. Sweeping old ones is a follow-up, not this change.
static std::filesystem::path claim_scratch_root()
{
    const std::filesystem::path base =
        dottalk::paths::get_slot(dottalk::paths::Slot::TMP);

    std::error_code ec;
    std::filesystem::create_directories(base, ec);

    for (unsigned n = 1; n < 100000; ++n) {
        const std::filesystem::path cand =
            base / ("wscat_run_" + std::to_string(n));
        ec.clear();
        if (std::filesystem::create_directory(cand, ec) && !ec)
            return cand;
    }

    // Cannot happen short of 100k undeleted roots. Named rather than silent,
    // because a bracket that quietly reused somebody's root would produce
    // exactly the cross-contamination it exists to prevent.
    std::cout << "REGRESSION: WARNING -- could not claim a fresh scratch "
                 "catalog root under " << base.string()
              << "; falling back to a shared one.\n";
    return base / "wscat_run_overflow";
}

// ONE PLACE KNOWS HOW TO PUT THE SLOT BACK. Two things now move the WORKSPACES
// slot inside a suite run -- the per-spec bracket below, and the L3 arm, which
// moves it in DotScript. Both need the same unconditional restore, and two
// copies of a restore is how one of them drifts. So the restore lives here and
// is composed into the bracket rather than duplicated beside it.
//
// The saved value is captured in the MEMBER INITIALISER, before anything in
// any owner's constructor body can move the slot, and the destructor takes no
// condition: restoring a slot that never moved is a no-op, while skipping a
// restore that was needed is the defect. The message text is unchanged from
// the L2 commit on purpose -- transcripts and the AIF-078 record cite it.
class WorkspacesSlotGuard {
public:
    WorkspacesSlotGuard()
        : saved_(dottalk::paths::get_slot(dottalk::paths::Slot::WORKSPACES))
    {
    }

    ~WorkspacesSlotGuard()
    {
        dottalk::paths::set_slot(dottalk::paths::Slot::WORKSPACES, saved_);
        std::cout << "REGRESSION: catalog restored to " << saved_.string() << "\n";
    }

    const std::filesystem::path& saved() const { return saved_; }

    WorkspacesSlotGuard(const WorkspacesSlotGuard&) = delete;
    WorkspacesSlotGuard& operator=(const WorkspacesSlotGuard&) = delete;

private:
    std::filesystem::path saved_;
};

// THE SAME SHAPE FOR THE SYS SLOT (AIF-160), and a separate class rather than a
// parameter on the one above because the two are restored by DIFFERENT owners:
// WorkspacesSlotGuard backstops a script that moves the catalog in DotScript,
// while this backstops C++ that moves SYS around a single arm. Sharing one
// class would mean every user of either carried the other's slot.
//
// IT ANNOUNCES ONLY WHEN THE SLOT ACTUALLY MOVED. The restore itself is
// unconditional: putting back a slot that never moved is a no-op, while
// skipping a restore that was needed points the group log -- engine state that
// cannot be rebuilt from anything -- at a scratch directory for the rest of the
// session.
class SysSlotGuard {
public:
    SysSlotGuard()
        : saved_(dottalk::paths::get_slot(dottalk::paths::Slot::SYS))
    {
    }

    ~SysSlotGuard()
    {
        const std::filesystem::path now =
            dottalk::paths::get_slot(dottalk::paths::Slot::SYS);
        dottalk::paths::set_slot(dottalk::paths::Slot::SYS, saved_);
        if (now != saved_) {
            std::cout << "REGRESSION: SYS slot restored to " << saved_.string()
                      << "\n";
        }
    }

    SysSlotGuard(const SysSlotGuard&) = delete;
    SysSlotGuard& operator=(const SysSlotGuard&) = delete;

private:
    std::filesystem::path saved_;
};

// THE SCRATCH ROOT THIS ARM CLAIMS IS KEPT BY DEFAULT AND DISCARDED ON ONE
// PATH ONLY. There are five ways out of the mint arm and four of them are the
// ones somebody will want to open, so the default is KEEP: a default of
// "remove" would need four correct calls to get right, this needs one. The
// success path discards, because the TMP slot already carries hundreds of
// wscat_run_* roots that nothing sweeps and an arm running in every suite must
// not add one per run to that pile.
class ScratchRootKeeper {
public:
    explicit ScratchRootKeeper(std::filesystem::path root)
        : root_(std::move(root))
    {
    }

    void discard() { discard_ = true; }

    ~ScratchRootKeeper()
    {
        if (!discard_) {
            std::cout << "  Scratch root KEPT for inspection: "
                      << root_.string() << "\n";
            return;
        }
        std::error_code ec;
        std::filesystem::remove_all(root_, ec);
        if (ec) {
            std::cout << "  REGRESSION: could not remove the scratch root "
                      << root_.string() << ": " << ec.message() << "\n";
        }
    }

    ScratchRootKeeper(const ScratchRootKeeper&) = delete;
    ScratchRootKeeper& operator=(const ScratchRootKeeper&) = delete;

private:
    std::filesystem::path root_;
    bool                  discard_ = false;
};

// ---------------------------------------------------------------------------
// ACTING-IDENTITY BRACKET -- AIF-156, owner ruling 2026-09-07.
//
// THE MEASUREMENT THIS EXISTS FOR CANNOT BE MADE ANY OTHER WAY. A .dts runs in
// ONE process, so no marker in the corpus can assert anything across a restart;
// the only route is a `!` shell-out, and `!` is refused because the shell BOOTS
// as member.public (identity_admin.cpp: g_acting = kAnon) and never
// authenticates. That refusal is CORRECT and is not being removed -- BANG is
// arbitrary shell execution and gating it is the right default.
//
// WHAT THIS DOES INSTEAD is assume a NAMED identity for the duration of ONE
// flagged spec and put the previous one back. The grant lives in the identity
// tables where an auditor can read it, not in this code: nothing here creates a
// member, and nothing here grants a permission. If member.ai.regression does
// not exist or has no live host.shell grant, the shell-out is refused exactly
// as it is today and the spec's own guards report an unrun measurement rather
// than a passing one.
//
// SCOPE IS THE POINT. Restoration is by destructor so an exception or an early
// return cannot leave the suite elevated, and the previous key is captured by
// VALUE because acting_member_key() returns a reference to the very global this
// overwrites.
class ActingIdentityBracket {
public:
    explicit ActingIdentityBracket(const std::string& spec_name)
        : prev_(dottalk::identity::acting_member_key())   // by value, deliberately
    {
        dottalk::identity::set_acting_member(kShellIdentity);
        std::cout << "REGRESSION: " << spec_name << " runs as " << kShellIdentity
                  << " (was " << prev_ << ") -- it needs a host shell.\n"
                  << "  The host-command policy still applies on top of this; the "
                     "identity is restored when the spec returns.\n";
    }

    ~ActingIdentityBracket()
    {
        dottalk::identity::set_acting_member(prev_);
        std::cout << "REGRESSION: acting identity restored to " << prev_ << "\n";
    }

    ActingIdentityBracket(const ActingIdentityBracket&) = delete;
    ActingIdentityBracket& operator=(const ActingIdentityBracket&) = delete;

    static constexpr const char* kShellIdentity = "member.ai.regression";

private:
    std::string prev_;
};

class CatalogBracket {
public:
    explicit CatalogBracket(const std::string& spec_name)
    {
        const std::filesystem::path scratch = claim_scratch_root();
        dottalk::paths::set_slot(dottalk::paths::Slot::WORKSPACES, scratch);

        std::cout << "REGRESSION: catalog BRACKETED for " << spec_name << "\n"
                  << "  production catalog : " << guard_.saved().string()
                  << "  (untouched)\n"
                  << "  scratch catalog    : " << scratch.string() << "\n";
    }

    CatalogBracket(const CatalogBracket&) = delete;
    CatalogBracket& operator=(const CatalogBracket&) = delete;

private:
    // Declared FIRST so it is constructed FIRST: it must read the production
    // root before the constructor body redirects the slot, and it must be
    // destroyed LAST.
    WorkspacesSlotGuard guard_;
};

// PATH-SLOT BRACKET -- the leak CatalogBracket's reasoning never covered.
//
// MEASURED 2026-09-06, one fresh session, three commands:
//     REGRESSION CNXLIVE    -> 7/7 green
//     REGRESSION MWXSHAKE   -> MWX_G6, MWX_T25, MWX_T26 RED, and the engine
//                              printed the cause: "SET ORDER: openCdx: LMDB env
//                              missing: ...\data\lmdb\STUDENTS.cdx.d"
//     REGRESSION CNXLIVE    -> 7/7 green again
//
// MWXSHAKE did not fail on its own behaviour. CNXLIVE ran first, its `DO x32`
// moved the INDEXES slot to INDEXES\x32 and left LMDB where it found it, and
// MWXSHAKE inherited both. The same MWXSHAKE line that printed
// "INDEXES = ...\INDEXES\SANDBOX, LMDB = ...\LMDB\SANDBOX" inside REGRESSION
// ALL printed "INDEXES = ...\INDEXES\x32, LMDB = ...\data\lmdb" here. Same
// spec, same line, different session history.
//
// THE CHANNEL IS R131. A workspace carries its own environment, DEFAULT
// included, and DEFAULT captures whatever the session slots hold. So a spec
// that moves a slot writes it into DEFAULT, and the NEXT spec gets it back the
// moment it does WORKSPACE SWITCH DEFAULT. The leak runs in both directions and
// through every spec, which is why it reads as "the suite poisons whatever runs
// after it" rather than as one bad actor.
//
// WHAT MAKES IT BITE is a spec setting SOME of the three slots. `DO x32` moves
// DBF and INDEXES and not LMDB; several specs do the same. A spec that sets two
// of three inherits the third from whoever ran before it, and inherits it
// silently -- openCdx then fails on a path nothing in the spec ever named.
//
// UNCONDITIONAL, unlike CatalogBracket's mints_catalog flag. A spec that mints
// catalog rows can be identified by reading it; a spec that moves a path slot
// cannot, because DO, SET PATH and WORKSPACE SWITCH all move slots and any of
// them can arrive through a nested script. Restoring a slot that never moved is
// a no-op; skipping a restore that was needed is the defect -- the same
// argument WorkspacesSlotGuard's destructor already makes.
//
// THE THREE R131 SLOTS ONLY. Not SCRIPTS -- resolve_regression_script_path
// reads it and the note at the call site says this must not disturb it. Not
// WORKSPACES -- CatalogBracket owns that one and nesting two owners over one
// slot is how a restore gets skipped.
//
// IT ANNOUNCES ONLY WHEN A SLOT ACTUALLY MOVED. A line per spec would drown the
// transcript and teach people to skim it; a line only when something leaked is
// the signal, and it names the spec so the leak has an owner.
class PathSlotBracket {
public:
    explicit PathSlotBracket(std::string spec_name)
        : spec_(std::move(spec_name)),
          dbf_(dottalk::paths::get_slot(dottalk::paths::Slot::DBF)),
          indexes_(dottalk::paths::get_slot(dottalk::paths::Slot::INDEXES)),
          lmdb_(dottalk::paths::get_slot(dottalk::paths::Slot::LMDB)),
          // AIF-160. SYS WAS NOT WATCHED HERE UNTIL GRPMINT NEEDED TO MOVE IT.
          // The bracket exists so a spec cannot hand the rest of the suite a
          // moved slot, and the one slot holding state that CANNOT BE REBUILT
          // FROM ANYTHING was the one it did not look at. A leaked SYS slot
          // points the group log somewhere else in silence, and silence is the
          // exact failure this class was written to make impossible.
          sys_(dottalk::paths::get_slot(dottalk::paths::Slot::SYS))
    {
    }

    ~PathSlotBracket()
    {
        restore_one(dottalk::paths::Slot::DBF,     dbf_,     "DBF");
        restore_one(dottalk::paths::Slot::INDEXES, indexes_, "INDEXES");
        restore_one(dottalk::paths::Slot::LMDB,    lmdb_,    "LMDB");
        restore_one(dottalk::paths::Slot::SYS,     sys_,     "SYS");
    }

    PathSlotBracket(const PathSlotBracket&) = delete;
    PathSlotBracket& operator=(const PathSlotBracket&) = delete;

private:
    void restore_one(dottalk::paths::Slot slot,
                     const std::filesystem::path& saved,
                     const char* label) const
    {
        const std::filesystem::path now = dottalk::paths::get_slot(slot);
        if (now == saved) return;
        dottalk::paths::set_slot(slot, saved);
        std::cout << "REGRESSION: path slot " << label
                  << " was left at " << now.string()
                  << " by " << spec_
                  << "; restored to " << saved.string() << "\n";
    }

    std::string spec_;
    std::filesystem::path dbf_;
    std::filesystem::path indexes_;
    std::filesystem::path lmdb_;
    std::filesystem::path sys_;
};

class TeeStreamBuf final : public std::streambuf {
public:
    TeeStreamBuf(std::streambuf* visible, std::streambuf* captured)
        : visible_(visible), captured_(captured)
    {
    }

protected:
    int_type overflow(int_type ch) override
    {
        if (traits_type::eq_int_type(ch, traits_type::eof())) {
            return traits_type::not_eof(ch);
        }
        const char c = traits_type::to_char_type(ch);
        if (traits_type::eq_int_type(visible_->sputc(c), traits_type::eof()) ||
            traits_type::eq_int_type(captured_->sputc(c), traits_type::eof())) {
            return traits_type::eof();
        }
        return ch;
    }

    std::streamsize xsputn(const char* text, std::streamsize count) override
    {
        const std::streamsize visible_count = visible_->sputn(text, count);
        const std::streamsize captured_count = captured_->sputn(text, count);
        return (visible_count == count && captured_count == count) ? count : 0;
    }

    int sync() override
    {
        return (visible_->pubsync() == 0 && captured_->pubsync() == 0) ? 0 : -1;
    }

private:
    std::streambuf* visible_;
    std::streambuf* captured_;
};

std::string clean_transcript_line(std::string line)
{
    if (!line.empty() && line.back() == '\r') line.pop_back();
    line = trim_copy(std::move(line));
    while (line.size() >= 2 && line[0] == '.' && line[1] == ' ') {
        line = trim_copy(line.substr(2));
    }
    return line;
}

bool transcript_block(const std::string& transcript,
                      const std::string& begin_marker,
                      const std::string& end_marker,
                      std::vector<std::string>& lines,
                      std::string& error)
{
    const std::size_t begin = transcript.find(begin_marker);
    if (begin == std::string::npos) {
        error = "missing marker " + begin_marker;
        return false;
    }

    const std::size_t body = transcript.find('\n', begin);
    if (body == std::string::npos) {
        error = "marker has no body " + begin_marker;
        return false;
    }

    const std::size_t end = transcript.find(end_marker, body + 1);
    if (end == std::string::npos) {
        error = "missing marker " + end_marker;
        return false;
    }

    std::istringstream in(transcript.substr(body + 1, end - body - 1));
    std::string line;
    while (std::getline(in, line)) {
        line = clean_transcript_line(std::move(line));
        if (!line.empty() && line != ".") lines.push_back(std::move(line));
    }
    return true;
}

std::string canonical_table_row(const std::string& line)
{
    std::istringstream in(line);
    std::string cell;
    std::string row;
    bool first = true;
    while (std::getline(in, cell, '|')) {
        if (!first) row.push_back('\x1f');
        row += trim_copy(std::move(cell));
        first = false;
    }
    return row;
}

std::string display_table_row(std::string row)
{
    std::string out;
    for (char c : row) {
        if (c == '\x1f') {
            out += " | ";
        } else {
            out.push_back(c);
        }
    }
    return out;
}

bool is_sqlite_separator(const std::string& line)
{
    bool saw_dash = false;
    for (char c : line) {
        if (c == '-') {
            saw_dash = true;
        } else if (c != '+' && c != '|' && c != ' ' && c != '\t') {
            return false;
        }
    }
    return saw_dash;
}

bool sqlsel_rows_from_block(const std::vector<std::string>& lines,
                           std::vector<std::string>& rows,
                           std::string& error)
{
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const std::size_t suffix = lines[i].find(" row(s) selected.");
        if (suffix == std::string::npos) continue;

        std::size_t count = 0;
        std::istringstream count_in(lines[i].substr(0, suffix));
        if (!(count_in >> count)) {
            error = "cannot read SQLSEL row count";
            return false;
        }
        if (count == 0) {
            error = "SQLSEL block is silently empty";
            return false;
        }
        if (i < count + 1) {
            error = "SQLSEL block has fewer rows than its reported count";
            return false;
        }

        const std::size_t first_row = i - count;
        for (std::size_t r = first_row; r < i; ++r) {
            rows.push_back(canonical_table_row(lines[r]));
        }
        return true;
    }

    error = "SQLSEL block has no row-count footer";
    return false;
}

bool sqlite_rows_from_block(const std::vector<std::string>& lines,
                           std::vector<std::string>& rows,
                           std::string& error)
{
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (!is_sqlite_separator(lines[i])) continue;
        for (std::size_t r = i + 1; r < lines.size(); ++r) {
            rows.push_back(canonical_table_row(lines[r]));
        }
        if (rows.empty()) {
            error = "SQLite oracle block is silently empty";
            return false;
        }
        return true;
    }

    error = "SQLite oracle block has no table separator";
    return false;
}

struct SqlselOraclePair {
    const char* actual;
    const char* oracle;
    bool unordered = false;
};

template <std::size_t N>
bool validate_sqlsel_oracle_rows(const std::string& transcript,
                                 const char* label,
                                 const std::array<SqlselOraclePair, N>& pairs)
{
    std::size_t passed = 0;
    for (const SqlselOraclePair& pair : pairs) {
        std::vector<std::string> actual_lines;
        std::vector<std::string> oracle_lines;
        std::vector<std::string> actual_rows;
        std::vector<std::string> oracle_rows;
        std::string error;

        if (!transcript_block(transcript, std::string(pair.actual) + "-BEGIN",
                              std::string(pair.actual) + "-END", actual_lines, error) ||
            !sqlsel_rows_from_block(actual_lines, actual_rows, error) ||
            !transcript_block(transcript, std::string(pair.oracle) + "-BEGIN",
                              std::string(pair.oracle) + "-END", oracle_lines, error) ||
            !sqlite_rows_from_block(oracle_lines, oracle_rows, error)) {
            std::cout << label << ": FAIL -- " << pair.actual
                      << " vs " << pair.oracle << ": " << error << "\n";
            return false;
        }

        if (pair.unordered) {
            std::sort(actual_rows.begin(), actual_rows.end());
            std::sort(oracle_rows.begin(), oracle_rows.end());
        }
        if (actual_rows != oracle_rows) {
            std::cout << label << ": FAIL -- " << pair.actual
                      << " vs " << pair.oracle
                      << (pair.unordered ? " row multiset mismatch\n" : " row mismatch\n")
                      << "  SQLSEL rows: " << actual_rows.size() << "\n";
            for (const std::string& row : actual_rows) {
                std::cout << "    " << display_table_row(row) << "\n";
            }
            std::cout << "  SQLite rows: " << oracle_rows.size() << "\n";
            for (const std::string& row : oracle_rows) {
                std::cout << "    " << display_table_row(row) << "\n";
            }
            return false;
        }
        ++passed;
    }
    return passed == pairs.size();
}

std::size_t transcript_count(const std::string& transcript,
                             const std::string& fragment)
{
    std::size_t count = 0;
    for (std::size_t pos = 0;
         (pos = transcript.find(fragment, pos)) != std::string::npos;
         pos += fragment.size()) {
        ++count;
    }
    return count;
}

template <std::size_t N>
bool require_cdx_metadata_erased(const char* label,
                                 const std::array<const char*, N>& table_stems)
{
    for (const char* stem : table_stems) {
        std::filesystem::path meta =
            dottalk::paths::resolve_index(std::string(stem) + ".cdx");
        meta += ".meta";

        std::error_code ec;
        const bool exists = std::filesystem::exists(meta, ec);
        if (ec) {
            std::cout << label << ": FAIL -- could not inspect cleanup path '"
                      << meta.string() << "': " << ec.message() << "\n";
            return false;
        }
        if (exists) {
            std::cout << label << ": FAIL -- cleanup left CDX metadata '"
                      << meta.string() << "'\n";
            return false;
        }
    }
    return true;
}

template <std::size_t N>
bool require_transcript_fragments(const std::string& transcript,
                                  const char* label,
                                  const std::array<const char*, N>& required)
{
    for (const char* fragment : required) {
        if (transcript.find(fragment) == std::string::npos) {
            std::cout << label << ": FAIL -- missing required evidence: "
                      << fragment << "\n";
            return false;
        }
    }
    return true;
}

template <std::size_t N>
bool require_exact_transcript_block(const std::string& transcript,
                                    const char* label,
                                    const char* marker,
                                    const std::array<const char*, N>& expected)
{
    std::vector<std::string> actual;
    std::string error;
    if (!transcript_block(transcript, std::string(marker) + "-BEGIN",
                          std::string(marker) + "-END", actual, error)) {
        std::cout << label << ": FAIL -- " << error << "\n";
        return false;
    }
    if (actual.size() != expected.size()) {
        std::cout << label << ": FAIL -- " << marker << " expected "
                  << expected.size() << " line(s), got " << actual.size() << "\n";
        return false;
    }
    for (std::size_t i = 0; i < expected.size(); ++i) {
        if (actual[i] != expected[i]) {
            std::cout << label << ": FAIL -- " << marker << " line " << (i + 1)
                      << " mismatch\n"
                      << "  expected: " << expected[i] << "\n"
                      << "  actual  : " << actual[i] << "\n";
            return false;
        }
    }
    return true;
}

bool validate_sqlsel_buffer_visibility(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 5> pairs{{
        {"SQLSEL-BV-S1", "SQLSEL-BV-O1"},
        {"SQLSEL-BV-S2", "SQLSEL-BV-O2"},
        {"SQLSEL-BV-S3", "SQLSEL-BV-O3"},
        {"SQLSEL-BV-S4", "SQLSEL-BV-O4"},
        {"SQLSEL-BV-S5", "SQLSEL-BV-O5"}
    }};
    static constexpr std::array<const char*, 1> dirty_preview{{
        "1 | MATH"
    }};
    static constexpr std::array<const char*, 3> required{{
        "BV_C1_dirty_query_cursor_restored:.T.",
        "BV_C2_rollback_query_cursor_restored:.T.",
        "BV_C3_commit_query_cursor_restored:.T."
    }};

    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL BUFFER ORACLE", pairs) ||
        !require_exact_transcript_block(transcript, "SQLSEL BUFFER ORACLE",
                                        "SQLSEL-BV-DIRTY-TUPLE", dirty_preview) ||
        !require_exact_transcript_block(transcript, "SQLSEL BUFFER ORACLE",
                                        "SQLSEL-BV-DIRTY-TUPLE-AFTER", dirty_preview) ||
        !require_transcript_fragments(transcript, "SQLSEL BUFFER ORACLE", required)) {
        return false;
    }

    std::cout << "SQLSEL BUFFER ORACLE: PASS -- " << pairs.size() << '/'
              << pairs.size() << " committed row sets equal SQLite; dirty preview 2/2; "
              << "cursors 3/3; rollback and commit distinguished.\n";
    return true;
}

// COUNT LIST / COUNT VERBOSE -- the behaviours folded out of the retired `SQL`
// scanner (owner ruling 2026-09-04).
//
// CLV_T3 IS THE ONLY ARM THAT CAN REFUTE THE DEFECT THIS CHANGE WAS MADE FOR,
// and the others exist to keep it honest. The retired scanner walked the table
// with a private loop that never consulted SET FILTER, so it reported the
// UNFILTERED population. With `SET FILTER TO MAJOR = "CSCI"` the fixture's
// logical rowset is three rows, two of them matching -- so `scanned 3,
// matched 2` is the reading only a filter-honouring implementation produces.
// The unfiltered arm above it (`scanned 5, matched 3`) would read identically
// against the defect and proves nothing on its own; it is here so that a
// failure can be localized to the filter rather than to the fixture.
//
// CLV_T0 IS A NON-REGRESSION ARM, not a feature arm. The fold must not have
// changed what a bare COUNT prints, so this asserts the block is EXACTLY one
// line carrying the number. An extra row line leaking into the default path
// would be invisible to every fragment check in this file.
// THIS VALIDATOR READS THE ALTERNATE CAPTURE, NOT THE std::cout TEE, and the
// difference is the whole reason the first run of this spec went red. Every
// line COUNT prints -- the number, the row lines, the scanned/matched summary --
// goes through cmd_count.cpp's local print_line, whose sink is
// OutputRouter::out(). The tee cannot see that channel, so on 2026-09-04 CLV-T0
// read "expected 1 line(s), got 0" while the operator watched the line print.
// The spec carries capture_routed_channel = true and run_regression_script
// hands this function the SET ALTERNATE file instead.
// WORKDESK -- the desk, asserted.
//
// THE FIRST VALIDATOR OVER THIS SURFACE. WSREPORT is `status: supported` and
// carried no spec at all; its old `Workspace` block showed AREA slots under a
// workspace heading and never called the workspace table, so there was nothing
// stable to assert even in principle. What makes WORKDESK checkable is that its
// order is chosen rather than inherited: xbase::workspace::handles() walks an
// unordered_map, and observe() sorts, which also puts DEFAULT (handle 1) first
// on every run.
//
// NOTHING HERE ASSERTS A HANDLE OR A WS_ID BY VALUE except DEFAULT's handle 1,
// which is an invariant of the membership table ("there is no state in which
// handle 1 does not exist"). WDKA's and WDKB's handles depend on how many
// workspaces the session already made and their WS_IDs are ADOPTED from the
// catalog when the name has a live chain -- asserting either would fail this
// spec for a reason that has nothing to do with the desk.
//
// AND THE ARM'S TOPOLOGY IS LOAD-BEARING, not incidental. What the desk's
// fanout section detects is ONE NAME IN TWO AREAS, and `USE <t> AGAIN` -- the
// obvious way to write this fixture, and the way the first two cuts did write
// it -- provably cannot produce that: cmd_use.cpp resolves the alias before it
// touches the area and renames the second instance to WDARM2. The arm opens
// two DIFFERENT files that share a basename, from two directories, through
// WORKSPACE OPEN, which dedupes on path and not on name. That is the shape the
// condition actually takes in a live session.
bool validate_workdesk(const std::string& transcript)
{
    static constexpr std::array<const char*, 12> required{{
        "WORKDESK-ARM-BEGIN",

        // GUARDS. The two fixtures read ALONE, before a workspace exists.
        // They share a basename and differ in content, which is the only
        // thing that can tell "the desk reported a doubled NAME" from "the
        // desk reported one file twice". Without them an absent fanout
        // section proves nothing either -- the TRG_W0 lesson, applied.
        "WD_G0_fixture_a_reads_AAA:.T.",
        "WD_G1_fixture_b_reads_BBB:.T.",

        // THE SAME TWO FILES, NOW THROUGH TWO WORKSPACES. W1 is the
        // discriminator: if the desk's doubled name were one file seen
        // twice, area 1 would read AAA.
        "WD_W0_area0_is_workspace_a_and_reads_AAA:.T.",
        "WD_W1_area1_is_workspace_b_and_reads_BBB:.T.",

        // Phase 1: standing in DEFAULT. Handle 1 is safe to assert -- there
        // is no state in which handle 1 does not exist.
        "Current ws  : DEFAULT (handle 1)",

        // Phase 2: the header FOLLOWS the switch, and the current marker
        // lands on the row it names. Handles deliberately unasserted.
        "Current ws  : WDKB (handle ",
        "* WDKB  (handle ",

        // The current AREA belongs to WDKA while the current WORKSPACE is
        // WDKB -- legal, and the desk must say so. The owning handle is
        // session-dependent, so the sentence is asserted and the number is
        // not; it is split in two because that is what pins both ends of it.
        "-- NOTE: area 0 belongs to workspace ",
        ", not to the current workspace",

        // The doubled name is reported with its owning workspaces.
        "    WDARM :",

        "WORKDESK-ARM-END"
    }};
    if (!require_transcript_fragments(transcript, "WORKDESK", required)) {
        std::cout << "WORKDESK: FAIL.\n"
                     "  LOOK FIRST at the two fixture directories. This arm needs\n"
                     "  DBF/SANDBOX/R131A and DBF/SANDBOX/R131B to EXIST -- they are\n"
                     "  empty directories and git does not track those, the same\n"
                     "  standing gap WAOA/WAOB, OJCA/OJCB, PKA/PKB and RPCA/RPCB\n"
                     "  already carry. Missing directories fail the guards first, at\n"
                     "  WD_G0, for a reason that is not about WORKDESK.\n";
        return false;
    }

    // THE DISCRIMINATOR. The desk renders twice; the fanout section must appear
    // EXACTLY ONCE -- phase 2 and not phase 1. A block emitted unconditionally
    // fails here as loudly as one never emitted, which is the whole reason to
    // count rather than to check presence.
    const std::size_t fanout =
        transcript_count(transcript, "Names open in more than one area");
    if (fanout != 1) {
        std::cout << "WORKDESK: FAIL -- expected the name-fanout section EXACTLY "
                     "once across two renders, got " << fanout << ".\n"
                     "  0 means the doubled name was not detected. NOTE WHAT DOES NOT\n"
                     "  CAUSE THAT: `USE <t> AGAIN` never doubles a name -- cmd_use.cpp\n"
                     "  uniquifies the alias (WDARM -> WDARM2) and announces it, so a\n"
                     "  second handle on ONE file is invisible here by design. Two\n"
                     "  cuts of this spec were written that way and were wrong. The\n"
                     "  condition is two DIFFERENT files sharing a basename, opened by\n"
                     "  a route that skips that arm.\n"
                     "  2 means the block is printed whether or not a name is doubled,\n"
                     "  which would make its presence meaningless.\n";
        return false;
    }

    // Both phases rendered. The desk header line is unique to this report.
    const std::size_t renders = transcript_count(transcript, "  Recursion   : ");
    if (renders != 2) {
        std::cout << "WORKDESK: FAIL -- expected 2 desk renders, got "
                  << renders << ".\n";
        return false;
    }

    // INVARIANT I1. An open area owned by no workspace cannot legally exist,
    // so this arm must never produce one. Asserted as an ABSENCE because a
    // fragment check can only ever prove something IS there.
    if (transcript.find("INVARIANT I1 VIOLATED") != std::string::npos) {
        std::cout << "WORKDESK: FAIL -- the desk reported an I1 violation: an open\n"
                     "  area owned by no workspace. This arm opens two areas, both\n"
                     "  through WORKSPACE OPEN into a named workspace, so this should\n"
                     "  be unreachable.\n";
        return false;
    }

    std::cout << "WORKDESK: PASS -- the header follows SWITCH, DEFAULT sorts first,\n"
                 "  the current marker lands on the named workspace, the current area\n"
                 "  is reported as belonging to a workspace that is not the current\n"
                 "  one, and two different files sharing one name are reported exactly\n"
                 "  once and only when it is true. No I1 violation.\n";
    return true;
}

bool validate_count_list_verbose(const std::string& transcript)
{
    static constexpr std::array<const char*, 1> t0{{"5"}};
    if (!require_exact_transcript_block(transcript, "COUNT LIST/VERBOSE", "CLV-T0", t0)) {
        return false;
    }

    static constexpr std::array<const char*, 6> required{{
        // T1: LIST names the predicate's field and prints no verdict.
        "[rec 1] GPA=",
        "[rec 5] GPA=",
        // T2: unfiltered scope.
        "scanned 5, matched 3",
        // T3: THE DISCRIMINATOR -- the filtered scope.
        "scanned 3, matched 2",
        // T4: the reserved verb answers, and points at the command that replaced it.
        "SQL: reserved verb -- it no longer scans records.",
        "COUNT VERBOSE FOR <expr>"
    }};
    if (!require_transcript_fragments(transcript, "COUNT LIST/VERBOSE", required)) {
        return false;
    }

    // The reserved verb must not have COUNTED. Two verbose runs are expected in
    // the whole transcript (T2 and T3); a third would mean `SQL COUNT FOR ...`
    // still scanned something, which is the retirement failing silently.
    const std::size_t summaries = transcript_count(transcript, "scanned ");
    if (summaries != 2) {
        std::cout << "COUNT LIST/VERBOSE: FAIL -- expected exactly 2 scanned/matched "
                     "summaries, got " << summaries
                  << ". A third means the reserved SQL verb still scans.\n";
        return false;
    }

    std::cout << "COUNT LIST/VERBOSE: PASS -- default output unchanged, LIST and\n"
                 "  VERBOSE report from the same selection, and SET FILTER narrows\n"
                 "  the rowset the retired scanner ignored.\n";
    return true;
}

// DEF_FAMILY -- the runtime DEF-family testbed (RUNTIME_DEF_FAMILY lane).
//
// WHY THIS EXISTS AT ALL, and it is the finding rather than the feature: until
// 2026-09-05 THIS SPEC HAD NO VALIDATOR. It carried DEF-FAMILY-REGRESSION-BEGIN
// and -END -- the exact affordance require_exact_transcript_block consumes, the
// same one BV_C1, S5A and J6A use -- and NOTHING IN THIS FILE CONSUMED THEM. Its
// own header said "Expected (grep the transcript between BEGIN/END)": the grader
// was a human eye. MEASURED, not inferred: on 2026-09-05 REGRESSION RUN DEF_FAMILY
// printed its transcript, both L3 arms reported 6/6, and DEF_FAMILY reported NO
// VERDICT OF ANY KIND -- neither PASS nor FAIL nor a marker count. A spec in that
// state CANNOT GO RED, so promoting it to the default suite would have added a
// permanently green line that means nothing. An unrunnable gate reads exactly like
// an ungated lane, and this one had the SHAPE of a graded spec, which is worse
// than having no shape at all.
//
// WHY AN EXACT BLOCK AND NOT FRAGMENTS. Nothing here is a data row. Every claim is
// "this label is IMMEDIATELY FOLLOWED BY this answer", and fragments prove presence,
// not adjacency: `hello` appearing somewhere in the transcript is not evidence that
// GREETFN() returned it. The block asserts content, order and COUNT at once, and the
// count is what catches an arm that quietly stopped printing.
//
// WHY NOT .T. MARKERS, which is the house default and is wrong here: DEFCMD's whole
// subject is the output of an EXECUTED COMMAND, and a marker cannot see console text
// -- the standing limit recorded against NULLASSERT one entry-family over. The
// transcript block can see it. For DEFCMD it is the only instrument that can.
//
// TWO KNOWN BRITTLENESSES, STATED HERE RATHER THAN DISCOVERED IN A RED RUN:
//   - LOCALE. "Unknown command: PINGCMD" is MessageId::UnknownCommand rendered
//     en-US; helpdata_messages.cpp carries it/es/fr/de renderings of that same id.
//     Run the suite under another locale and this arm reds for a reason that is not
//     a defect. No other arm in this block is localized.
//   - UI TEXT. Any added echo line in cmd_defcmd/cmd_deffn breaks the block. That is
//     the POINT for an undeliberate change, and one edit to this array for a
//     deliberate one.
//
// ROUTED CHANNEL -- the spec carries capture_routed_channel = true, and it must.
// "Unknown command: PINGCMD" is CommandRegistry::run -> cli::cmdout::print_line
// (command_registry.cpp:203), a channel a std::cout rdbuf swap CANNOT SEE. That is
// the CLV lesson of 2026-09-04, one day old when this was written, and skipping it
// here would have cost the same red run for the same instrument reason. The other
// twenty-one lines are raw std::cout out of cmd_defcmd/cmd_deffn and reach the same
// file because shell.cpp:574 wraps every shell command in push_cout_redirect(), so
// both channels share one stream and interleave correctly.
//
// NOT CLAIMED, stated rather than implied: that a DEFFN body can USE its arguments.
// It cannot -- the MVP body returns its stored text and ignores argv -- so the one
// argument arm here (DEFCMD_args) is about a COMMAND, not a function. When the
// formula body lands this block grows an arm; until then the gap is the spec's and
// not the validator's, and a reader should not mistake a green DEF_FAMILY for
// evidence that custom functions take parameters.
bool validate_def_family(const std::string& transcript)
{
    static constexpr std::array<const char*, 22> expected{{
        "EXAMPLE_TEST_expect_OK:",
        "OK",
        "DEFCMD: defined PINGCMD",
        "DEFCMD_invoke_expect_DEFCMD_BODY_OK:",
        "DEFCMD_BODY_OK",
        "DEFCMD_args_expect_DEFCMD_BODY_OK_a_b:",
        "DEFCMD_BODY_OK a b",
        "Scratch commands (1):",
        "PINGCMD = DEFCMD_BODY_OK",
        "UNDEFCMD: removed PINGCMD",
        "DEFCMD_removed_expect_Unknown_PINGCMD:",
        "Unknown command: PINGCMD",
        "DEFFN: defined GREETFN",
        "DEFFN_resolve_expect_hello:",
        "hello",
        "DEFFN_compose_expect_HELLO:",
        "HELLO",
        "Custom functions (1):",
        "GREETFN",
        "UNDEFFN: removed GREETFN",
        "DEFFN_removed_expect_error:",
        "FORMULA error: function evaluation failed -- in: GREETFN()"
    }};

    if (!require_exact_transcript_block(transcript, "DEF FAMILY",
                                        "DEF-FAMILY-REGRESSION", expected)) {
        return false;
    }

    std::cout << "DEF FAMILY: PASS -- 22 line(s), exact and in order. DEFCMD and DEFFN\n"
                 "  each DEFINE, INVOKE, LIST and REMOVE at runtime with no rebuild;\n"
                 "  DEFFN resolves inside `?` and composes with a builtin (UPPER);\n"
                 "  both are GONE after removal -- the command unknown, the function\n"
                 "  refusing to evaluate.\n";
    return true;
}

bool validate_sqlsel_select_oracle(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 12> pairs{{
        {"SQLSEL-S1", "SQLSEL-O1"},
        {"SQLSEL-S2", "SQLSEL-O2"},
        {"SQLSEL-S3", "SQLSEL-O3"},
        {"SQLSEL-S4", "SQLSEL-O4"},
        {"SQLSEL-S6Q", "SQLSEL-O6"},
        {"SQLSEL-S8A", "SQLSEL-O8A"},
        {"SQLSEL-S8D", "SQLSEL-O8D"},
        {"SQLSEL-S9", "SQLSEL-O9"},
        {"SQLSEL-S10A", "SQLSEL-O10A"},
        {"SQLSEL-S10F", "SQLSEL-O10F"},
        {"SQLSEL-S13Q", "SQLSEL-O13"},
        {"SQLSEL-S14", "SQLSEL-O14"}
    }};
    static constexpr std::array<const char*, 10> required{{
        "S5A_cursor_parked_before:.T.",
        "S5B_cursor_unmoved_after:.T.",
        "S12_cursor_unmoved_after_slice2:.T.",
        "SQLSEL: table 'NOSUCHTABLE' is not open.",
        "SQLSEL: LIMIT expects a non-negative integer (got 'abc').",
        "SQLSEL: ORDER BY field 'NOSUCHFIELD' is not in SQLSTU.",
        "SQLSEL: ORDER BY direction must be ASC or DESC (got 'SIDEWAYS').",
        "SQLSEL: ORDER BY does not apply to COUNT(*).",
        // Unknown-name fix B (2026-12-12): refused at plan time now, before
        // any row is read, so an empty table refuses too.
        "SQLSEL: column 'NOSUCH' was not found in SQLSTU.",
        "SQLSEL: predicate evaluation failed: incompatible field/literal types in comparison"
    }};
    static const std::string limit_report = "SQLSEL: LIMIT reached;";
    static const std::string sort_report = " -- materialized sort over ";

    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL SELECT ORACLE", pairs) ||
        !require_transcript_fragments(transcript, "SQLSEL SELECT ORACLE", required)) {
        return false;
    }
    const std::size_t limit_count = transcript_count(transcript, limit_report);
    if (limit_count != 2) {
        std::cout << "SQLSEL SELECT ORACLE: FAIL -- expected 2 LIMIT reports, got "
                  << limit_count << "\n";
        return false;
    }
    const std::size_t sort_count = transcript_count(transcript, sort_report);
    if (sort_count != 4) {
        std::cout << "SQLSEL SELECT ORACLE: FAIL -- expected 4 sort-path reports, got "
                  << sort_count << "\n";
        return false;
    }

    std::cout << "SQLSEL SELECT ORACLE: PASS -- " << pairs.size() << '/'
              << pairs.size() << " row sets equal SQLite; cursors 3/3; "
              << "typed expression projection proven; refusals 7/7; "
              << "LIMIT reports 2/2; sort paths 4/4.\n";
    return true;
}

bool validate_sqlsel_join_oracle(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 4> pairs{{
        {"SQLSEL-J1-J2", "SQLSEL-O1"},
        {"SQLSEL-J3", "SQLSEL-O3"},
        {"SQLSEL-J4", "SQLSEL-O4"},
        {"SQLSEL-J5", "SQLSEL-O5"}
    }};

    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL JOIN ORACLE", pairs)) {
        return false;
    }

    static constexpr std::array<const char*, 5> required{{
        "J6A_left_cursor_restored:.T.",
        "J6B_right_cursor_restored:.T.",
        "SQLSEL: column 'SID' is ambiguous; qualify it with a table alias.",
        "SQLSEL: JOIN ON columns must be qualified (got 'SID').",
        "SQLSEL: table 'NOSUCH' is not open."
    }};
    if (!require_transcript_fragments(transcript, "SQLSEL JOIN ORACLE", required)) {
        return false;
    }

    static const std::string access_prefix =
        "SQLSEL: INNER JOIN access path -- ";
    static const std::string seek_path =
        "SQLSEL: INNER JOIN access path -- CDX seek";
    static const std::string scan_path =
        "SQLSEL: INNER JOIN access path -- nested-loop scan";
    static const std::string hybrid_path =
        "SQLSEL: INNER JOIN access path -- hybrid";
    const std::size_t access_path_count = transcript_count(transcript, access_prefix);
    const std::size_t seek_path_count = transcript_count(transcript, seek_path);
    const std::size_t scan_path_count = transcript_count(transcript, scan_path);
    const std::size_t hybrid_path_count = transcript_count(transcript, hybrid_path);
    if (access_path_count != pairs.size() || seek_path_count != 2 ||
        scan_path_count != 2 || hybrid_path_count != 0) {
        std::cout << "SQLSEL JOIN ORACLE: FAIL -- expected 4 access paths"
                  << " (2 CDX seek, 2 nested-loop scan, 0 hybrid); got "
                  << access_path_count << " (" << seek_path_count << " CDX seek, "
                  << scan_path_count << " nested-loop scan, " << hybrid_path_count
                  << " hybrid)\n";
        return false;
    }

    static constexpr std::array<const char*, 1> cleanup_tables{{"SQLJENR"}};
    if (!require_cdx_metadata_erased("SQLSEL JOIN ORACLE", cleanup_tables)) {
        return false;
    }

    std::cout << "SQLSEL JOIN ORACLE: PASS -- " << pairs.size() << '/' << pairs.size()
              << " row sets equal SQLite; cursors 2/2; refusals 3/3; access paths "
              << access_path_count << '/' << pairs.size()
              << " (CDX seek 2, scan 2); cleanup 1/1.\n";
    return true;
}

bool validate_sqlsel_join_edges(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 4> pairs{{
        {"SQLSEL-JE-NUM-SEEK", "SQLSEL-JE-ON1"},
        {"SQLSEL-JE-NUM-SCAN", "SQLSEL-JE-ON2"},
        {"SQLSEL-JE-CHAR-SEEK", "SQLSEL-JE-OC1"},
        {"SQLSEL-JE-CHAR-SCAN", "SQLSEL-JE-OC2"}
    }};
    static constexpr std::array<const char*, 9> required{{
        "JE_C1_numeric_left_cursor_restored:.T.",
        "JE_C2_numeric_right_cursor_restored:.T.",
        "JE_C3_char_left_cursor_restored:.T.",
        "JE_C4_char_right_cursor_restored:.T.",
        "JE_T1_caller_table_lock_preserved:.T.",
        "SQLSEL: INNER JOIN access path -- CDX seek (inner=SQLJNR, tag=ID, probes=3, candidates=3).",
        "SQLSEL: INNER JOIN access path -- nested-loop scan (outer=5 row(s), inner=4 row(s)).",
        "SQLSEL: INNER JOIN access path -- CDX seek (inner=SQLJCR, tag=CKEY, probes=3, candidates=8).",
        "SQLSEL: INNER JOIN access path -- nested-loop scan (outer=4 row(s), inner=6 row(s))."
    }};
    static constexpr std::array<const char*, 2> refusals{{
        "SQLSEL: joined table aliases must be distinct.",
        "SQLSEL: JOIN ON must compare one column from each table."
    }};

    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL JOIN EDGES ORACLE", pairs) ||
        !require_exact_transcript_block(transcript, "SQLSEL JOIN EDGES ORACLE",
                                        "SQLSEL-JE-REFUSALS", refusals) ||
        !require_transcript_fragments(transcript, "SQLSEL JOIN EDGES ORACLE", required)) {
        return false;
    }

    static const std::string transaction_prefix =
        "SQLSEL: INNER JOIN read transaction -- table fence (";
    static const std::string numeric_fence =
        "SQLSEL: INNER JOIN read transaction -- table fence (SQLJNL -> SQLJNR).";
    static const std::string character_fence =
        "SQLSEL: INNER JOIN read transaction -- table fence (SQLJCL -> SQLJCR).";
    if (transcript_count(transcript, transaction_prefix) != 4 ||
        transcript_count(transcript, numeric_fence) != 2 ||
        transcript_count(transcript, character_fence) != 2) {
        std::cout << "SQLSEL JOIN EDGES ORACLE: FAIL -- expected 4 canonical read "
                     "transactions (2 numeric, 2 character)\n";
        return false;
    }

    static const std::string access_prefix =
        "SQLSEL: INNER JOIN access path -- ";
    static const std::string seek_path =
        "SQLSEL: INNER JOIN access path -- CDX seek";
    static const std::string scan_path =
        "SQLSEL: INNER JOIN access path -- nested-loop scan";
    static const std::string hybrid_path =
        "SQLSEL: INNER JOIN access path -- hybrid";
    const std::size_t access_path_count = transcript_count(transcript, access_prefix);
    const std::size_t seek_path_count = transcript_count(transcript, seek_path);
    const std::size_t scan_path_count = transcript_count(transcript, scan_path);
    const std::size_t hybrid_path_count = transcript_count(transcript, hybrid_path);
    if (access_path_count != 4 || seek_path_count != 2 || scan_path_count != 2 ||
        hybrid_path_count != 0) {
        std::cout << "SQLSEL JOIN EDGES ORACLE: FAIL -- expected 4 access paths"
                  << " (2 CDX seek, 2 nested-loop scan, 0 hybrid); got "
                  << access_path_count << " (" << seek_path_count << " CDX seek, "
                  << scan_path_count << " nested-loop scan, " << hybrid_path_count
                  << " hybrid)\n";
        return false;
    }

    static constexpr std::array<const char*, 2> cleanup_tables{{"SQLJNR", "SQLJCR"}};
    if (!require_cdx_metadata_erased("SQLSEL JOIN EDGES ORACLE", cleanup_tables)) {
        return false;
    }

    std::cout << "SQLSEL JOIN EDGES ORACLE: PASS -- " << pairs.size() << '/'
              << pairs.size() << " row sets equal SQLite; cursors 4/4; refusals 2/2; "
              << "read transactions 4/4; caller lock preserved; "
              << "access paths 4/4 (CDX seek 2, scan 2, hybrid 0); "
              << "probe/candidate counts exact; cleanup 2/2.\n";
    return true;
}

bool validate_sqlsel_left_join(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 7> pairs{{
        {"SQLSEL-LJ-SEEK-ROWS", "SQLSEL-LJ-O1"},
        {"SQLSEL-LJ-SEEK-COUNT", "SQLSEL-LJ-O2"},
        {"SQLSEL-LJ-SCAN-ROWS", "SQLSEL-LJ-O3"},
        {"SQLSEL-LJ-SCAN-COUNT", "SQLSEL-LJ-O4"},
        {"SQLSEL-LJ-SEEK-WHERE", "SQLSEL-LJ-O5"},
        {"SQLSEL-LJ-SCAN-WHERE", "SQLSEL-LJ-O6"},
        {"SQLSEL-LJ-UNKNOWN-OR-TRUE", "SQLSEL-LJ-O7"}
    }};
    static constexpr std::array<const char*, 9> required{{
        "LJ_C1_left_cursor_restored:.T.",
        "LJ_C2_right_cursor_restored:.T.",
        "LJ_T1_caller_table_lock_preserved:.T.",
        "SQLSEL: LEFT JOIN access path -- CDX seek (inner=SQLLJR, tag=ID, probes=5, candidates=4).",
        "SQLSEL: LEFT JOIN access path -- nested-loop scan (outer=6 row(s), inner=6 row(s)).",
        "SQLSEL: LEFT JOIN left-extended 2 row(s) with <UNMATCHED> right-side cells.",
        "L2 | ",
        "L3 | <UNMATCHED>",
        "L5 | <UNMATCHED>"
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL LEFT JOIN ORACLE", pairs) ||
        !require_transcript_fragments(transcript, "SQLSEL LEFT JOIN ORACLE", required)) {
        return false;
    }

    const std::size_t seek_count = transcript_count(
        transcript, "SQLSEL: LEFT JOIN access path -- CDX seek");
    const std::size_t scan_count = transcript_count(
        transcript, "SQLSEL: LEFT JOIN access path -- nested-loop scan");
    const std::size_t hybrid_count = transcript_count(
        transcript, "SQLSEL: LEFT JOIN access path -- hybrid");
    const std::size_t fence_count = transcript_count(
        transcript, "SQLSEL: LEFT JOIN read transaction -- table fence (SQLLJL -> SQLLJR).");
    const std::size_t extended_count = transcript_count(
        transcript, "SQLSEL: LEFT JOIN left-extended 2 row(s) with <UNMATCHED> right-side cells.");
    if (seek_count != 3 || scan_count != 4 || hybrid_count != 0 ||
        fence_count != pairs.size() || extended_count != pairs.size()) {
        std::cout << "SQLSEL LEFT JOIN ORACLE: FAIL -- expected paths 3 seek/4 scan/0 hybrid, "
                  << "fences 7, extension reports 7; got "
                  << seek_count << '/' << scan_count << '/' << hybrid_count << ", "
                  << fence_count << ", " << extended_count << "\n";
        return false;
    }

    static constexpr std::array<const char*, 1> cleanup_tables{{"SQLLJR"}};
    if (!require_cdx_metadata_erased("SQLSEL LEFT JOIN ORACLE", cleanup_tables)) {
        return false;
    }

    std::cout << "SQLSEL LEFT JOIN ORACLE: PASS -- " << pairs.size() << '/'
              << pairs.size() << " row sets equal SQLite; blank and produced absence distinct; "
              << "outer WHERE and UNKNOWN proven; left-extended reports 7/7; cursors 2/2; "
              << "caller lock preserved; paths 3 seek/4 scan/0 hybrid; read fences 7/7; "
              << "cleanup 1/1.\n";
    return true;
}

bool validate_sqlsel_join_family(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 14> pairs{{
        {"SQLSEL-JF-RIGHT-SEEK-ROWS", "SQLSEL-JF-O1", true},
        {"SQLSEL-JF-RIGHT-SEEK-COUNT", "SQLSEL-JF-O2", true},
        {"SQLSEL-JF-FULL-SEEK-ROWS", "SQLSEL-JF-O3", true},
        {"SQLSEL-JF-FULL-SEEK-COUNT", "SQLSEL-JF-O4", true},
        {"SQLSEL-JF-RIGHT-SCAN-ROWS", "SQLSEL-JF-O5", true},
        {"SQLSEL-JF-RIGHT-SCAN-COUNT", "SQLSEL-JF-O6", true},
        {"SQLSEL-JF-FULL-SCAN-ROWS", "SQLSEL-JF-O7", true},
        {"SQLSEL-JF-FULL-SCAN-COUNT", "SQLSEL-JF-O8", true},
        {"SQLSEL-JF-CROSS-ROWS", "SQLSEL-JF-O9", true},
        {"SQLSEL-JF-CROSS-COUNT", "SQLSEL-JF-O10", true},
        {"SQLSEL-JF-RIGHT-SEEK-WHERE", "SQLSEL-JF-O11", true},
        {"SQLSEL-JF-FULL-SEEK-WHERE", "SQLSEL-JF-O12", true},
        {"SQLSEL-JF-RIGHT-SCAN-WHERE", "SQLSEL-JF-O13", true},
        {"SQLSEL-JF-FULL-SCAN-WHERE", "SQLSEL-JF-O14", true}
    }};
    static constexpr std::array<const char*, 12> required{{
        "JF_C1_left_cursor_restored:.T.",
        "JF_C2_right_cursor_restored:.T.",
        "JF_T1_caller_table_lock_preserved:.T.",
        "SQLSEL: RIGHT JOIN access path -- CDX seek (inner=SQLJFR, tag=ID, probes=5, candidates=5).",
        "SQLSEL: RIGHT JOIN access path -- nested-loop scan (outer=6 row(s), inner=7 row(s)).",
        "SQLSEL: FULL JOIN access path -- CDX seek (inner=SQLJFR, tag=ID, probes=5, candidates=5).",
        "SQLSEL: FULL JOIN access path -- nested-loop scan (outer=6 row(s), inner=7 row(s)).",
        "SQLSEL: CROSS JOIN access path -- nested-loop scan (outer=6 row(s), inner=7 row(s)).",
        "2 |  | 2 | R2",
        "<UNMATCHED> | <UNMATCHED> | 7 | ",
        "3 | <UNMATCHED> | <UNMATCHED> | <UNMATCHED>",
        "6 | L6_ONLY | <UNMATCHED> | <UNMATCHED>"
    }};
    static constexpr std::array<const char*, 3> refusals{{
        "SQLSEL: CROSS JOIN does not accept an ON clause.",
        "SQLSEL: RIGHT JOIN requires ON <left-column> = <right-column>.",
        "SQLSEL: FULL JOIN requires ON <left-column> = <right-column>."
    }};

    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL JOIN FAMILY ORACLE", pairs) ||
        !require_exact_transcript_block(transcript, "SQLSEL JOIN FAMILY ORACLE",
                                        "SQLSEL-JF-REFUSALS", refusals) ||
        !require_transcript_fragments(transcript, "SQLSEL JOIN FAMILY ORACLE", required)) {
        return false;
    }

    const std::size_t right_seek = transcript_count(
        transcript, "SQLSEL: RIGHT JOIN access path -- CDX seek");
    const std::size_t right_scan = transcript_count(
        transcript, "SQLSEL: RIGHT JOIN access path -- nested-loop scan");
    const std::size_t full_seek = transcript_count(
        transcript, "SQLSEL: FULL JOIN access path -- CDX seek");
    const std::size_t full_scan = transcript_count(
        transcript, "SQLSEL: FULL JOIN access path -- nested-loop scan");
    const std::size_t cross_scan = transcript_count(
        transcript, "SQLSEL: CROSS JOIN access path -- nested-loop scan");
    const std::size_t hybrid = transcript_count(
        transcript, "JOIN access path -- hybrid");
    const std::size_t fence_count = transcript_count(
        transcript, "JOIN read transaction -- table fence (SQLJFL -> SQLJFR).");
    const std::size_t right_extended = transcript_count(
        transcript, "SQLSEL: RIGHT JOIN right-extended 3 row(s) with <UNMATCHED> left-side cells.");
    const std::size_t full_left_extended = transcript_count(
        transcript, "SQLSEL: FULL JOIN left-extended 2 row(s) with <UNMATCHED> right-side cells.");
    const std::size_t full_right_extended = transcript_count(
        transcript, "SQLSEL: FULL JOIN right-extended 3 row(s) with <UNMATCHED> left-side cells.");
    if (right_seek != 3 || right_scan != 3 || full_seek != 3 || full_scan != 3 ||
        cross_scan != 2 || hybrid != 0 || fence_count != pairs.size() ||
        right_extended != 6 || full_left_extended != 6 || full_right_extended != 6) {
        std::cout << "SQLSEL JOIN FAMILY ORACLE: FAIL -- expected RIGHT 3 seek/3 scan, "
                     "FULL 3 seek/3 scan, CROSS 2 scan, 0 hybrid, 14 fences, "
                     "and extension reports RIGHT 6/FULL-left 6/FULL-right 6; got "
                  << right_seek << '/' << right_scan << ", "
                  << full_seek << '/' << full_scan << ", " << cross_scan << ", "
                  << hybrid << ", " << fence_count << ", " << right_extended << '/'
                  << full_left_extended << '/' << full_right_extended << "\n";
        return false;
    }

    static constexpr std::array<const char*, 1> cleanup_tables{{"SQLJFR"}};
    if (!require_cdx_metadata_erased("SQLSEL JOIN FAMILY ORACLE", cleanup_tables)) {
        return false;
    }

    std::cout << "SQLSEL JOIN FAMILY ORACLE: PASS -- " << pairs.size() << '/'
              << pairs.size() << " row multisets equal SQLite; RIGHT/FULL absence and "
              << "outer WHERE/UNKNOWN and CROSS product proven; cursors 2/2; caller lock "
              << "preserved; refusals 3/3; paths RIGHT 3 seek/3 scan, FULL 3 seek/3 scan, "
              << "CROSS 2 scan; hybrid 0; fences 14/14; extension reports 18/18; "
              << "cleanup 1/1.\n";
    return true;
}

bool validate_sqlsel_set_operations(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 7> pairs{{
        {"SQLSEL-SO-DISTINCT", "SQLSEL-SO-O1", true},
        {"SQLSEL-SO-UNION", "SQLSEL-SO-O2", true},
        {"SQLSEL-SO-UNION-ALL", "SQLSEL-SO-O3", true},
        {"SQLSEL-SO-INTERSECT", "SQLSEL-SO-O4", true},
        {"SQLSEL-SO-EXCEPT", "SQLSEL-SO-O5", true},
        {"SQLSEL-SO-PRECEDENCE", "SQLSEL-SO-O6", true},
        {"SQLSEL-SO-DATE", "SQLSEL-SO-O7", true}
    }};
    static constexpr std::array<const char*, 3> cursors{{
        "SO_C1_left_cursor_restored:.T.",
        "SO_C2_right_cursor_restored:.T.",
        "SO_C3_third_cursor_restored:.T."
    }};
    static constexpr std::array<const char*, 6> refusals{{
        "SQLSEL: set operands have 1 and 2 columns; counts must match.",
        "SQLSEL: set operand column 1 has incompatible types 'N' and 'C'.",
        "SQLSEL: set operand column 1 has incompatible types 'D' and 'C'.",
        "SQLSEL: INTERSECT ALL is not part of the SQLsel P4.5 set-operation contract.",
        "SQLSEL: every set operator requires a SELECT operand on both sides.",
        "SQLSEL: P4.5 set expressions do not accept ORDER BY or LIMIT; materialize or filter each source before combining it."
    }};
    static constexpr std::array<const char*, 8> operation_reports{{
        "SQLSEL: DISTINCT reduced 5 row(s) to 4 row(s).",
        "SQLSEL: UNION set operation -- left=5, right=5, output=6.",
        "SQLSEL: UNION ALL set operation -- left=5, right=5, output=10.",
        "SQLSEL: INTERSECT set operation -- left=5, right=5, output=2.",
        "SQLSEL: EXCEPT set operation -- left=5, right=5, output=2.",
        "SQLSEL: INTERSECT set operation -- left=5, right=1, output=1.",
        "SQLSEL: UNION set operation -- left=5, right=1, output=5.",
        "SQLSEL: UNION set operation -- left=4, right=3, output=3."
    }};

    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL SET OPERATIONS ORACLE", pairs) ||
        !require_exact_transcript_block(transcript, "SQLSEL SET OPERATIONS ORACLE",
                                        "SQLSEL-SO-REFUSALS", refusals) ||
        !require_transcript_fragments(transcript, "SQLSEL SET OPERATIONS ORACLE", cursors) ||
        !require_transcript_fragments(transcript, "SQLSEL SET OPERATIONS ORACLE",
                                      operation_reports)) {
        return false;
    }

    std::cout << "SQLSEL SET OPERATIONS ORACLE: PASS -- " << pairs.size() << '/'
              << pairs.size() << " row multisets equal SQLite; DISTINCT and four set "
                 "operators proven; typed date compatibility and two typed refusals proven; "
                 "INTERSECT precedence proven; cursors 3/3; refusals 6/6.\n";
    return true;
}

// AIF-169 M1: the Cascade battery. Pairs are unordered because N-type CDX keys
// order lexicographically and the oracle is a multiset claim, not an order claim.
// CASOR-S14 grades the F1 fix: character `+` in a projection concatenates (2026-11-28).
// CASOR-S15/S16 (v1.3, item 4) are the full v_Three_Way_Match and v_Trial_Balance views.
// CASOR-S17/S18 (v1.4, Q-D1) are the full aging views with a pinned as-of date.
bool validate_sqlsel_cascade_oracle(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 18> pairs{{
        {"CASOR-S01", "CASOR-O01", true},
        {"CASOR-S02", "CASOR-O02", true},
        {"CASOR-S03", "CASOR-O03", true},
        {"CASOR-S04", "CASOR-O04", true},
        {"CASOR-S05", "CASOR-O05", true},
        {"CASOR-S06", "CASOR-O06", true},
        {"CASOR-S07", "CASOR-O07", true},
        {"CASOR-S08", "CASOR-O08", true},
        {"CASOR-S09", "CASOR-O09", true},
        {"CASOR-S10", "CASOR-O10", true},
        {"CASOR-S11", "CASOR-O11", true},
        {"CASOR-S12", "CASOR-O12", true},
        {"CASOR-S13", "CASOR-O13", true},
        {"CASOR-S14", "CASOR-O14", true},  // F1 arm: character + concatenation (fixed 2026-11-28)
        {"CASOR-S15", "CASOR-O15", true},  // v_Three_Way_Match: CASE/COALESCE/ROUND over SUM(a*b)
        {"CASOR-S16", "CASOR-O16", true},  // v_Trial_Balance: COALESCE(SUM(..),0.0), empty aggregates
        {"CASOR-S17", "CASOR-O17", true},  // v_AR_Aging as of 2026-04-30: date - date (Q-D1)
        {"CASOR-S18", "CASOR-O18", true}   // v_AP_Aging as of 2026-04-30: LEFT JOIN + date - date
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL_CASCADE", pairs)) return false;
    std::cout << "SQLSEL_CASCADE: 18/18 Cascade row multisets equal SQLite.\n";
    return true;
}

// AIF-169 M2: SQL NULL, CASE, COALESCE and expression aggregates (owner 2026-11-28).
// Ruling: blank is a value, not NULL. Refusals are checked as fragments because the
// parse-error prefix belongs to the SQLSEL front end, not to this spec.
bool validate_sqlsel_null_case(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 12> pairs{{
        {"NC-S01", "NC-O01", true},
        {"NC-S02", "NC-O02", true},
        {"NC-S03", "NC-O03", true},
        {"NC-S04", "NC-O04", true},
        {"NC-S05", "NC-O05", true},
        {"NC-S06", "NC-O06", true},
        {"NC-S07", "NC-O07", true},
        {"NC-S08", "NC-O08", true},
        {"NC-S09", "NC-O09", true},
        {"NC-S10", "NC-O10", true},
        {"NC-S11", "NC-O11", true},
        {"NC-S12", "NC-O12", true}
    }};
    // AIF-169 P3a: the VFP-nullable IS NULL refusal retired -- SQLSEL now reads
    // stored NULL, graded by SQLSEL_STORED_NULL.
    static constexpr std::array<const char*, 2> refusals{{
        "CASE ... WHEN needs THEN",
        "aggregate argument 'QTY,PRICE' must be one column or expression"
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL_NULL_CASE", pairs)) return false;
    for (const char* fragment : refusals) {
        if (transcript_count(transcript, fragment) != 1) {
            std::cout << "SQLSEL_NULL_CASE: FAIL -- expected exactly one refusal containing '"
                      << fragment << "'; got " << transcript_count(transcript, fragment) << ".\n";
            return false;
        }
    }
    std::cout << "SQLSEL_NULL_CASE: PASS -- 12/12 row multisets equal SQLite; refusals 2/2.\n";
    return true;
}

// AIF-169 P3a: SQLSEL over STORED NULL (owner 2026-11-29). Pairs and the .dts
// come from tools/cascade_erp/aif169/gen_stored_null.py; regenerate both together.
bool validate_sqlsel_stored_null(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 24> pairs{{
        {"SN-S01", "SN-O01", true},  // stored NULLs display .NULL.; the blank NAME of ID 3 stays blank
        {"SN-S02", "SN-O02", true},  // IS NULL is true for the stored NULL only
        {"SN-S03", "SN-O03", true},  // IS NOT NULL keeps the blank: blank is a value
        {"SN-S04", "SN-O04", true},  // a comparison with a stored NULL is UNKNOWN, so the row is dropped
        {"SN-S05", "SN-O05", true},  // NOT UNKNOWN is still UNKNOWN (three-valued logic)
        {"SN-S06", "SN-O06", true},  // COALESCE and CASE see the stored NULL
        {"SN-S07", "SN-O07", true},  // COUNT(*) counts rows; COUNT/SUM/MIN/MAX(col) skip stored NULLs
        {"SN-S08", "SN-O08", false},  // GROUP BY makes one NULL group, and it sorts first under ASC
        {"SN-S09", "SN-O09", false},  // the NULL group sorts last under DESC
        {"SN-S10", "SN-O10", true},  // SUM over only stored NULLs is NULL
        {"SN-S11", "SN-O11", true},  // DISTINCT keeps exactly one NULL
        {"SN-S12", "SN-O12", false},  // ORDER BY: NULL is the lowest value, first under ASC
        {"SN-S13", "SN-O13", false},  // ORDER BY ... DESC puts NULLs last
        {"SN-S14", "SN-O14", false},  // explicit NULLS LAST under ASC
        {"SN-S15", "SN-O15", false},  // explicit NULLS FIRST under DESC
        {"SN-S16", "SN-O16", false},  // expression projection, two ORDER BY keys, NULLS LAST on the first
        {"SN-S17", "SN-O17", true},  // an equi-join never matches NULL to NULL
        {"SN-S18", "SN-O18", true},  // LEFT JOIN: a stored NULL key (.NULL.) beside the unmatched cell it causes
        {"SN-S19", "SN-O19", false},  // an outer-join absence sorts as NULL: lowest
        {"SN-S20", "SN-O20", true},  // LEFT JOIN from the side whose NULL key matches nothing
        {"SN-S21", "SN-O21", true},  // WHERE over a stored NULL inside a join
        {"SN-S22", "SN-O22", true},  // VFP nullable table: stored NULL displays .NULL., blank stays blank
        {"SN-S23", "SN-O23", true},  // VFP nullable table: IS NULL reads the _NullFlags bit (was a refusal)
        {"SN-S24", "SN-O24", true},  // three-table join: x64 and VFP NULLs and an absence in one row source
    }};
    static constexpr std::array<const char*, 2> refusals{{
        "ORDER BY NULLS must be followed by FIRST or LAST",
        "ORDER BY: unexpected 'DESC' after the key"
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL_STORED_NULL", pairs)) return false;
    for (const char* fragment : refusals) {
        if (transcript_count(transcript, fragment) != 1) {
            std::cout << "SQLSEL_STORED_NULL: FAIL -- expected exactly one refusal containing '"
                      << fragment << "'; got " << transcript_count(transcript, fragment) << ".\n";
            return false;
        }
    }
    // AIF-169 (2026-11-29): the aggregate split names a NULL apart from a
    // blank (R3). SN-S07 over QTY (5, 3, NULL, NULL, 7, 2) skips two NULLs.
    {
        const char* split = "aggregate -- 4 of 6 row(s) carried a value; 2 NULL.";
        if (transcript.find(split) == std::string::npos) {
            std::cout << "SQLSEL_STORED_NULL: FAIL -- missing the NULL aggregate split '"
                      << split << "'.\n";
            return false;
        }
    }
    std::cout << "SQLSEL_STORED_NULL: PASS -- 24/24 row sets equal SQLite; refusals 2/2; "
                 "NULL aggregate split named.\n";
    return true;
}

// Multi-key ORDER BY round (2026-12-10, owner card "Go, typed comparison").
// Every pair is ORDERED: the order is the claim.
bool validate_sqlsel_orderby(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 15> pairs{{
        {"OB-S01", "OB-O01", false},  // aggregate: alias then name, both DESC
        {"OB-S02", "OB-O02", false},  // aggregate: 1-based ordinals
        {"OB-S03", "OB-O03", false},  // aggregate: key = a select item's text, spaced differently; Top-N
        {"OB-S04", "OB-O04", false},  // C holding digits sorts as text, case-sensitive
        {"OB-S05", "OB-O05", false},  // Top-N under DESC: negatives, NULL last, tie in record order
        {"OB-S06", "OB-O06", false},  // Top-N under ASC: NULLs first
        {"OB-S07", "OB-O07", false},  // expression projection: three keys, mixed directions
        {"OB-S08", "OB-O08", false},  // expression projection: ordinals, Top-N
        {"OB-S09", "OB-O09", false},  // D by its stamp, second key breaks ties
        {"OB-S10", "OB-O10", false},  // join: keys from both tables, Top-N
        {"OB-S11", "OB-O11", false},  // index ride backward, tie at the cut in record order
        {"OB-S12", "OB-O12", false},  // index ride forward with a WHERE
        {"OB-S13", "OB-O13", false},  // index ride ignores the area's DESCEND state
        {"OB-S14", "OB-O14", false},  // a C tag is not ridden
        {"OB-S15", "OB-O15", false},  // a NULLS override is not ridden
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL_ORDERBY", pairs)) return false;
    struct Exact { const char* fragment; std::size_t count; };
    static constexpr std::array<Exact, 7> lines{{
        {"SQLSEL: ORDER BY AMT DESC -- index ride on tag AMT (backward), 3 row(s) read for LIMIT 3; no sort.", 1},
        {"SQLSEL: ORDER BY AMT ASC -- index ride on tag AMT (forward), 3 row(s) read for LIMIT 2; no sort.", 1},
        {"SQLSEL: ORDER BY AMT ASC -- index ride on tag AMT (forward), 3 row(s) read for LIMIT 3; no sort.", 1},
        {"SQLSEL: ORDER BY CODE ASC -- materialized sort over 8 matching row(s).", 2},
        {"SQLSEL: ORDER BY AMT ASC NULLS LAST -- materialized sort over 8 matching row(s).", 1},
        {"SQLSEL: ORDER BY position 9 is out of range (the select list has 2 column(s)).", 1},
        {"SQLSEL: ORDER BY direction must be ASC or DESC (got 'SIDEWAYS').", 1},
    }};
    for (const Exact& line : lines) {
        const std::size_t got = transcript_count(transcript, line.fragment);
        if (got != line.count) {
            std::cout << "SQLSEL_ORDERBY: FAIL -- expected " << line.count << " line(s) '"
                      << line.fragment << "'; got " << got << ".\n";
            return false;
        }
    }
    const std::size_t rides = transcript_count(transcript, "-- index ride on tag");
    if (rides != 3) {
        std::cout << "SQLSEL_ORDERBY: FAIL -- expected 3 index rides; got " << rides << ".\n";
        return false;
    }
    std::cout << "SQLSEL_ORDERBY: PASS -- 15/15 ordered row sets equal SQLite; 3 index rides, "
                 "2 declined rides, 2 refusals.\n";
    return true;
}

// Index-driven WHERE round (2026-12-11, owner card "Go, as planned").
// Every pair is ORDERED: rows read through a seek must come in record order.
bool validate_sqlsel_where_seek(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 14> pairs{{
        {"WS-S01", "WS-O01", false},  // equality on a tagged N field
        {"WS-S02", "WS-O02", false},  // GRP = 2 AND AMT > 9: two tags intersected
        {"WS-S03", "WS-O03", false},  // number on the left; 12.5 finds 12.50
        {"WS-S04", "WS-O04", false},  // qualified name
        {"WS-S05", "WS-O05", false},  // no candidates: COUNT(*) 0
        {"WS-S06", "WS-O06", false},  // aggregate over the seek
        {"WS-S07", "WS-O07", false},  // C field: seeked since the 2026-12-12 text round
        {"WS-S08", "WS-O08", false},  // OR: not seeked
        {"WS-S09", "WS-O09", false},  // after UPDATE through the seek
        {"WS-S10", "WS-O10", false},  // the AMT tag followed the UPDATE
        {"WS-S11", "WS-O11", false},  // staged update/insert/delete seen inside the transaction
        {"WS-S12", "WS-O12", false},  // after ROLLBACK
        {"WS-S13", "WS-O13", false},  // after COMMIT the tag agrees
        {"WS-S14", "WS-O14", false},  // SET INDEXTXN OFF: not seeked, same rows
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL_WHERE_SEEK", pairs)) return false;
    struct Exact { const char* fragment; std::size_t count; };
    static constexpr std::array<Exact, 10> lines{{
        {"SQLSEL: WHERE access path -- CDX seek (tag=GRP, key=2, candidates=4).", 4},
        // WS-S07 since the 2026-12-12 text round: a C equality seeks the upper-cased key.
        {"SQLSEL: WHERE access path -- CDX seek (tag=NAME, key='six', candidates=1).", 1},
        // WS-S02 since the 2026-12-11 range round: GRP's list intersected with AMT > 9.
        {"SQLSEL: WHERE access path -- CDX seek (tag=GRP, key=2; tag=AMT, range=>9, candidates=3).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=AMT, key=12.5, candidates=3).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=GRP, key=3, candidates=2).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=GRP, key=9, candidates=0).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=GRP, key=1, candidates=2).", 2},
        {"SQLSEL: WHERE access path -- CDX seek (tag=AMT, key=13.5, candidates=1).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=GRP, key=2, candidates=5).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=ID, key=", 5},
    }};
    for (const Exact& line : lines) {
        const std::size_t got = transcript_count(transcript, line.fragment);
        if (got != line.count) {
            std::cout << "SQLSEL_WHERE_SEEK: FAIL -- expected " << line.count << " line(s) '"
                      << line.fragment << "'; got " << got << ".\n";
            return false;
        }
    }
    const std::size_t seeks = transcript_count(transcript, "SQLSEL: WHERE access path -- CDX seek");
    if (seeks != 18) {
        std::cout << "SQLSEL_WHERE_SEEK: FAIL -- expected 18 seeks; got " << seeks << ".\n";
        return false;
    }
    std::cout << "SQLSEL_WHERE_SEEK: PASS -- 14/14 ordered row sets equal SQLite; 18 seeks, "
                 "2 statements not seeked.\n";
    return true;
}

// Multi-field and range WHERE seeks (2026-12-11, owner card "Combine single-field tags").
// Every pair is ORDERED: rows read through a seek must come in record order.
bool validate_sqlsel_range_seek(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 15> pairs{{
        {"RS-S01", "RS-O01", false},  // GRP = 2 AND QTY = 5: two equality lists intersected
        {"RS-S02", "RS-O02", false},  // equality AND range
        {"RS-S03", "RS-O03", false},  // two bounds on one field
        {"RS-S04", "RS-O04", false},  // empty range
        {"RS-S05", "RS-O05", false},  // QTY < 5 contains 0 (blank keys): not seeked
        {"RS-S06", "RS-O06", false},  // number on the left
        {"RS-S07", "RS-O07", false},  // two lower bounds: the tighter one wins
        {"RS-S08", "RS-O08", false},  // closed point range
        {"RS-S09", "RS-O09", false},  // COUNT(*) over equality AND decimal range
        {"RS-S10", "RS-O10", false},  // OR: not seeked
        {"RS-S11", "RS-O11", false},  // negative-only range; blank row dropped by the recheck
        {"RS-S12", "RS-O12", false},  // after UPDATE through a range: AMT tag followed
        {"RS-S13", "RS-O13", false},  // after DELETE through an intersection
        {"RS-S14", "RS-O14", false},  // staged update + insert seen inside the transaction
        {"RS-S15", "RS-O15", false},  // after ROLLBACK
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL_RANGE_SEEK", pairs)) return false;
    struct Exact { const char* fragment; std::size_t count; };
    static constexpr std::array<Exact, 14> lines{{
        {"SQLSEL: WHERE access path -- CDX seek (tag=GRP, key=2; tag=QTY, key=5, candidates=2).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=GRP, key=2; tag=QTY, range=>3, candidates=4).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=QTY, range=>=3 <8, candidates=8).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=QTY, range=>100, candidates=0).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=QTY, range=>5, candidates=7).", 2},
        {"SQLSEL: WHERE access path -- CDX seek (tag=QTY, range=>=5 <=5, candidates=3).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=GRP, key=1; tag=AMT, range=>=10, candidates=2).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=QTY, range=<0, candidates=1).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=QTY, range=>=6 <=7, candidates=2).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=GRP, key=3; tag=QTY, range=>5, candidates=3).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=AMT, range=>20, candidates=4).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=GRP, key=3, candidates=1).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=ID, key=1, candidates=1).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=QTY, range=>40, candidates=0).", 2},
    }};
    for (const Exact& line : lines) {
        const std::size_t got = transcript_count(transcript, line.fragment);
        if (got != line.count) {
            std::cout << "SQLSEL_RANGE_SEEK: FAIL -- expected " << line.count << " line(s) '"
                      << line.fragment << "'; got " << got << ".\n";
            return false;
        }
    }
    const std::size_t seeks = transcript_count(transcript, "SQLSEL: WHERE access path -- CDX seek");
    if (seeks != 16) {
        std::cout << "SQLSEL_RANGE_SEEK: FAIL -- expected 16 seeks; got " << seeks << ".\n";
        return false;
    }
    std::cout << "SQLSEL_RANGE_SEEK: PASS -- 15/15 ordered row sets equal SQLite; 16 seeks, "
                 "2 statements not seeked.\n";
    return true;
}

// Text, date and IN-list WHERE seeks (2026-12-12, owner card "Go, as planned").
bool validate_sqlsel_text_seek(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 17> pairs{{
        {"TX-S01", "TX-O01", false},  // C equality, case folded
        {"TX-S02", "TX-O02", false},  // a literal with spaces is trimmed
        {"TX-S03", "TX-O03", false},  // number-looking text: not seeked ('12' = '0012')
        {"TX-S04", "TX-O04", false},  // text IN
        {"TX-S05", "TX-O05", false},  // numeric IN, a duplicate and a missing value
        {"TX-S06", "TX-O06", false},  // IN holding 0: not seeked
        {"TX-S07", "TX-O07", false},  // D equality
        {"TX-S08", "TX-O08", false},  // D lower bound
        {"TX-S09", "TX-O09", false},  // D upper bound: the blank date decided by the WHERE
        {"TX-S10", "TX-O10", false},  // D IN
        {"TX-S11", "TX-O11", false},  // ISO text literal on D: not seeked
        {"TX-S12", "TX-O12", false},  // text AND date intersected
        {"TX-S13", "TX-O13", false},  // SET CASE ON: the WHERE narrows the seek's candidates
        {"TX-S14", "TX-O14", false},  // after UPDATE through a C seek
        {"TX-S15", "TX-O15", false},  // staged update + insert seen inside the transaction
        {"TX-S16", "TX-O16", false},  // after ROLLBACK
        {"TX-S17", "TX-O17", false},  // a leading-space value in the tag: not seeked
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL_TEXT_SEEK", pairs)) return false;
    struct Exact { const char* fragment; std::size_t count; };
    static constexpr std::array<Exact, 14> lines{{
        {"SQLSEL: WHERE access path -- CDX seek (tag=CODE, key='abc', candidates=3).", 2},
        {"SQLSEL: WHERE access path -- CDX seek (tag=CODE, key='xyz', candidates=1).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=CODE, in=3 key(s), candidates=4).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=ID, in=3 key(s), candidates=2).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=DAY, key=20260105, candidates=2).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=DAY, range=>=20260105, candidates=4).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=DAY, range=<20260104, candidates=4).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=DAY, in=2 key(s), candidates=2).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=CODE, key='ABC'; tag=DAY, range=>20260102, candidates=2).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=CODE, key='zzz', candidates=1).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=GRP, key=9, candidates=1).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=ID, key=1, candidates=1).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=CODE, key='QQQ', candidates=0).", 1},
        {"SQLSEL: WHERE access path -- CDX seek (tag=CODE, key='qqq', candidates=0).", 1},
    }};
    for (const Exact& line : lines) {
        const std::size_t got = transcript_count(transcript, line.fragment);
        if (got != line.count) {
            std::cout << "SQLSEL_TEXT_SEEK: FAIL -- expected " << line.count << " line(s) '"
                      << line.fragment << "'; got " << got << ".\n";
            return false;
        }
    }
    const std::size_t seeks = transcript_count(transcript, "SQLSEL: WHERE access path -- CDX seek");
    if (seeks != 15) {
        std::cout << "SQLSEL_TEXT_SEEK: FAIL -- expected 15 seeks; got " << seeks << ".\n";
        return false;
    }
    std::cout << "SQLSEL_TEXT_SEEK: PASS -- 17/17 ordered row sets equal SQLite; 15 seeks, "
                 "4 statements not seeked.\n";
    return true;
}

// Semi/anti-join round (2026-12-13): correlated EXISTS / NOT EXISTS / IN plans.
bool validate_sqlsel_semi_anti(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 11> pairs{{
        {"SA-S01", "SA-O01", false},  // NOT EXISTS, two-column key
        {"SA-S02", "SA-O02", false},  // EXISTS, the key written the other way round
        {"SA-S03", "SA-O03", false},  // FK-check shape: IS NOT NULL guards + NOT EXISTS
        {"SA-S04", "SA-O04", false},  // an extra inner-only term
        {"SA-S05", "SA-O05", false},  // two numeric keys
        {"SA-S06", "SA-O06", false},  // an OR: not hashed
        {"SA-S07", "SA-O07", false},  // a correlated IN reads every match
        {"SA-S08", "SA-O08", false},  // NOT EXISTS, one key, duplicate parents
        {"SA-S09", "SA-O09", false},  // SET CASE ON
        {"SA-S10", "SA-O10", false},  // SELECT * inside EXISTS
        {"SA-S11", "SA-O11", false},  // an equality beside a cross-table inequality
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL_SEMI_ANTI", pairs)) return false;
    struct Exact { const char* fragment; std::size_t count; };
    static constexpr std::array<Exact, 7> lines{{
        {"SQLSEL: correlated subquery read once -- 7 row(s), 2 column(s), hashed on 2 key(s), first match.", 5},
        {"SQLSEL: correlated subquery read once -- 7 row(s), 3 column(s), hashed on 2 key(s), first match.", 2},
        {"SQLSEL: correlated subquery read once -- 7 row(s), 2 column(s), not hashed, first match.", 1},
        {"SQLSEL: correlated subquery read once -- 7 row(s), 2 column(s), hashed on 1 key(s).", 1},
        {"SQLSEL: correlated subquery read once -- 7 row(s), 1 column(s), hashed on 1 key(s), first match.", 1},
        {"SQLSEL: correlated subquery read once -- 7 row(s), 2 column(s), hashed on 1 key(s), first match.", 1},
        {"SQLSEL: correlated subquery read once --", 11},
    }};
    for (const Exact& line : lines) {
        const std::size_t got = transcript_count(transcript, line.fragment);
        if (got != line.count) {
            std::cout << "SQLSEL_SEMI_ANTI: FAIL -- expected " << line.count << " line(s) '"
                      << line.fragment << "'; got " << got << ".\n";
            return false;
        }
    }
    std::cout << "SQLSEL_SEMI_ANTI: PASS -- 11/11 ordered row sets equal SQLite; 10 plans hashed "
                 "(7 on two keys), 1 OR not hashed, 10 stop at the first match.\n";
    return true;
}

// TPC-E round 4 (2026-12-13): multi-join sources read by key.
bool validate_sqlsel_join_keyread(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 11> pairs{{
        {"KR-S01", "KR-O01", false},  // derived driver of 5 ids, chain of two key reads
        {"KR-S02", "KR-O02", false},  // WHERE seek, then a key read
        {"KR-S03", "KR-O03", false},  // INNER JOIN ON, duplicate history keys
        {"KR-S04", "KR-O04", false},  // LEFT JOIN: optional side read in full
        {"KR-S05", "KR-O05", false},  // more than 1,000 keys: read in full
        {"KR-S06", "KR-O06", false},  // character key, case folded
        {"KR-S07", "KR-O07", false},  // number-looking character key: read in full
        {"KR-S08", "KR-O08", false},  // a NULL driver key is skipped
        {"KR-S09", "KR-O09", false},  // SET CASE ON
        {"KR-S10", "KR-O10", false},  // staged change: that table read in full
        {"KR-S11", "KR-O11", false},  // after ROLLBACK
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL_JOIN_KEYREAD", pairs)) return false;
    struct Exact { const char* fragment; std::size_t count; };
    static constexpr std::array<Exact, 11> lines{{
        {"SQLSEL: join source read by key -- t (tag TID): 5 key(s) from d, 5 of 2400 row(s);", 2},
        {"SQLSEL: join source read by key -- h (tag TID): 5 key(s) from t, 10 of 2400 row(s);", 2},
        {"SQLSEL: join source read by key -- h (tag TID): 60 key(s) from t, 60 of 2400 row(s);", 2},
        {"SQLSEL: join source read by key -- t (tag SYM): 1 key(s) from s, 480 of 2400 row(s);", 2},
        {"SQLSEL: join source read by key -- h (tag TID): 480 key(s) from t, 480 of 2400 row(s);", 2},
        {"SQLSEL: join source read by key -- t (tag TID): 2 key(s) from h, 2 of 2400 row(s);", 1},
        {"SQLSEL: join source read by key --", 11},
        {"SQLSEL: join source read by WHERE seek -- t (tag=ACCT, key=5): 60 of 2400 row(s).", 1},
        {"SQLSEL: join source read by WHERE seek -- t (tag=ACCT, key=6): 60 of 2400 row(s).", 1},
        {"SQLSEL: join source read by WHERE seek -- t (tag=ACCT, key=7): 60 of 2400 row(s).", 1},
        {"SQLSEL: join source read by WHERE seek --", 3},
    }};
    for (const Exact& line : lines) {
        const std::size_t got = transcript_count(transcript, line.fragment);
        if (got != line.count) {
            std::cout << "SQLSEL_JOIN_KEYREAD: FAIL -- expected " << line.count << " line(s) '"
                      << line.fragment << "'; got " << got << ".\n";
            return false;
        }
    }
    std::cout << "SQLSEL_JOIN_KEYREAD: PASS -- 11/11 ordered row sets equal SQLite; 11 sources "
                 "read by key, 3 by WHERE seek, the rest in full.\n";
    return true;
}

// Comparison readiness round 1 (2026-12-15): T-field comparisons (OI-085),
// EXISTS (SELECT 1) (OI-086), LIKE ESCAPE (OI-069), DDL SEED CSV (OI-087).
bool validate_sqlsel_standard_sql(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 18> pairs{{
        {"DT-S01", "DT-O01", false}, {"DT-S02", "DT-O02", false}, {"DT-S03", "DT-O03", false},
        {"DT-S04", "DT-O04", false}, {"DT-S05", "DT-O05", false}, {"DT-S06", "DT-O06", false},
        {"DT-S07", "DT-O07", false}, {"DT-S08", "DT-O08", false}, {"DT-S09", "DT-O09", false},
        {"DT-S10", "DT-O10", false}, {"DT-S11", "DT-O11", false}, {"DT-S12", "DT-O12", false},
        {"DT-S13", "DT-O13", false}, {"DT-S14", "DT-O14", false}, {"DT-S15", "DT-O15", false},
        {"DT-S16", "DT-O16", false}, {"DT-S17", "DT-O17", false}, {"DT-S18", "DT-O18", false},
    }};
    struct Exact { const char* fragment; std::size_t count; };
    static constexpr std::array<Exact, 6> lines{{
        {"DTS_T1_rejects_wrote_no_table:.T.", 1},
        {"DTS_T2_seeded_rows_6:.T.", 1},
        {"DDL CREATE DBF: REFUSED -- REJECTS is not supported", 1},
        {"  seeded_rows = 6", 1},
        {"cannot compare a date-time with 'yesterday'", 1},
        {"'2005-02-30 00:00:00' is not a valid date-time", 1},
    }};
    for (const Exact& line : lines) {
        const std::size_t got = transcript_count(transcript, line.fragment);
        if (got != line.count) {
            std::cout << "SQLSEL_STANDARD_SQL: FAIL -- expected " << line.count << " line(s) '"
                      << line.fragment << "'; got " << got << ".\n";
            return false;
        }
    }
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL_STANDARD_SQL", pairs)) return false;
    std::cout << "SQLSEL_STANDARD_SQL: PASS -- 18/18 ordered row sets equal SQLite; 2 refusals; "
                 "SEED CSV loaded 6 rows; REJECTS refused with nothing written.\n";
    return true;
}

// Comparison readiness round 3 (2026-12-15 PT): joined rows filtered as they
// are built, filtered probes, the read-once choice, and plain COUNT by block.
bool validate_sqlsel_join_stream(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 5> pairs{{
        {"JS-S01", "JS-O01", false}, {"JS-S02", "JS-O02", false}, {"JS-S03", "JS-O03", false},
        {"JS-S04", "JS-O04", false}, {"JS-S05", "JS-O05", false},
    }};
    struct Exact { const char* fragment; std::size_t count; };
    static constexpr std::array<Exact, 3> lines{{
        {"SQLSEL: WHERE pushdown -- l: 1466 of 2400 row(s) kept when the inner side was read once", 1},
        {"SQLSEL: INNER JOIN access path -- CDX seek (inner=JSL, tag=K, probes=4, candidates=24).", 1},
        {"JSC_T1_count_leaves_the_record:.T.", 1},
    }};
    for (const Exact& line : lines) {
        const std::size_t got = transcript_count(transcript, line.fragment);
        if (got != line.count) {
            std::cout << "SQLSEL_JOIN_STREAM: FAIL -- expected " << line.count << " line(s) '"
                      << line.fragment << "'; got " << got << ".\n";
            return false;
        }
    }
    static constexpr std::array<std::pair<const char*, const char*>, 3> counts{{
        {"JSC-1", "997"}, {"JSC-2", "1000"}, {"JSC-3", "2400"},
    }};
    for (const auto& c : counts) {
        std::vector<std::string> block;
        std::string error;
        if (!transcript_block(transcript, std::string(c.first) + "-BEGIN", std::string(c.first) + "-END", block, error)) {
            std::cout << "SQLSEL_JOIN_STREAM: FAIL -- " << c.first << ": " << error << "\n";
            return false;
        }
        bool seen = false;
        for (const std::string& raw : block) {
            if (clean_transcript_line(raw) == c.second) seen = true;
        }
        if (!seen) {
            std::cout << "SQLSEL_JOIN_STREAM: FAIL -- " << c.first << " did not print COUNT " << c.second << ".\n";
            return false;
        }
    }
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL_JOIN_STREAM", pairs)) return false;
    std::cout << "SQLSEL_JOIN_STREAM: PASS -- 5/5 ordered row sets equal SQLite; inner side read once, "
                 "filtered probes, COUNT 997/1000/2400.\n";
    return true;
}

// TPC-H gaps round A (2026-12-11): SQL predicate words and aggregate forms.
bool validate_sqlsel_predicates(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 20> pairs{{
        {"PR-S01", "PR-O01", false}, {"PR-S02", "PR-O02", false}, {"PR-S03", "PR-O03", false},
        {"PR-S04", "PR-O04", false}, {"PR-S05", "PR-O05", false}, {"PR-S06", "PR-O06", false},
        {"PR-S07", "PR-O07", false}, {"PR-S08", "PR-O08", false}, {"PR-S09", "PR-O09", false},
        {"PR-S10", "PR-O10", false}, {"PR-S11", "PR-O11", false}, {"PR-S12", "PR-O12", false},
        {"PR-S13", "PR-O13", false}, {"PR-S14", "PR-O14", false}, {"PR-S15", "PR-O15", false},
        {"PR-S16", "PR-O16", false}, {"PR-S17", "PR-O17", false}, {"PR-S18", "PR-O18", false},
        {"PR-S19", "PR-O19", false}, {"PR-S20", "PR-O20", false},
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL_PREDICATES", pairs)) return false;
    if (transcript_count(transcript, "SQLSEL: HAVING subquery evaluated once -- 135.00.") != 1) {
        std::cout << "SQLSEL_PREDICATES: FAIL -- expected the HAVING subquery to run once (135.00).\n";
        return false;
    }
    std::cout << "SQLSEL_PREDICATES: PASS -- 20/20 ordered row sets equal SQLite.\n";
    return true;
}

// TPC-H gaps round B (2026-12-11): subquery predicates over a joined query.
bool validate_sqlsel_join_subquery(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 14> pairs{{
        {"JS-S01", "JS-O01", false}, {"JS-S02", "JS-O02", false}, {"JS-S03", "JS-O03", false},
        {"JS-S04", "JS-O04", false}, {"JS-S05", "JS-O05", false}, {"JS-S06", "JS-O06", false},
        {"JS-S07", "JS-O07", false}, {"JS-S08", "JS-O08", false}, {"JS-S09", "JS-O09", false},
        {"JS-S10", "JS-O10", false}, {"JS-S11", "JS-O11", false}, {"JS-S12", "JS-O12", false},
        {"JS-S13", "JS-O13", false}, {"JS-S14", "JS-O14", false},
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL_JOIN_SUBQUERY", pairs)) return false;
    const auto in_lists = transcript_count(transcript, "SQLSEL: IN subquery run once --");
    const auto grouped = transcript_count(transcript, "SQLSEL: correlated aggregate subquery run once, grouped by 1 key(s)");
    // 7 since the re-profile round (2026-12-11): the character answer (S03),
    // the answer holding NULL (S04) and the nested single-table IN inside S12
    // are now run once too (SQLSEL_SUBQUERY_FILTER); before, 4.
    if (in_lists != 7 || grouped != 5) {
        std::cout << "SQLSEL_JOIN_SUBQUERY: FAIL -- expected 7 IN lists run once and 5 grouped plans (got "
                  << in_lists << " and " << grouped << ").\n";
        return false;
    }
    std::cout << "SQLSEL_JOIN_SUBQUERY: PASS -- 14/14 ordered row sets equal SQLite; 7 IN lists run once, "
                 "5 grouped plans.\n";
    return true;
}

// TPC-H gaps round C (2026-12-11): derived tables and WITH names.
bool validate_sqlsel_derived(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 14> pairs{{
        {"DT-S01", "DT-O01", false}, {"DT-S02", "DT-O02", false}, {"DT-S03", "DT-O03", false},
        {"DT-S04", "DT-O04", false}, {"DT-S05", "DT-O05", false}, {"DT-S06", "DT-O06", false},
        {"DT-S07", "DT-O07", false}, {"DT-S08", "DT-O08", false}, {"DT-S09", "DT-O09", false},
        {"DT-S10", "DT-O10", false}, {"DT-S11", "DT-O11", false}, {"DT-S12", "DT-O12", false},
        {"DT-S13", "DT-O13", false}, {"DT-S14", "DT-O14", false},
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL_DERIVED", pairs)) return false;
    const auto derived = transcript_count(transcript, "SQLSEL: derived table ");
    const auto with_names = transcript_count(transcript, "SQLSEL: WITH ");
    const auto run_once = transcript_count(transcript, " run once -- ");
    if (run_once < 14) {
        std::cout << "SQLSEL_DERIVED: FAIL -- expected at least 14 relations run once (got " << run_once << ").\n";
        return false;
    }
    static constexpr std::array<const char*, 3> refusals{{
        "SQLSEL: WITH RECURSIVE is not supported; only non-recursive WITH names are.",
        "SQLSEL: LATERAL derived tables are not supported; a derived table cannot read the outer query.",
        "SQLSEL: a derived table needs an alias: (SELECT ...) AS <name>.",
    }};
    for (const char* refusal : refusals) {
        if (transcript_count(transcript, refusal) != 1) {
            std::cout << "SQLSEL_DERIVED: FAIL -- expected the refusal once: " << refusal << "\n";
            return false;
        }
    }
    const auto bucketed = transcript_count(transcript,
        "SQLSEL: LEFT JOIN inner rows read once (6 row(s)); scan offered only the ON-key bucket");
    if (bucketed != 3) {
        std::cout << "SQLSEL_DERIVED: FAIL -- expected the LEFT JOIN with ON a = b AND ... bucketed (got "
                  << bucketed << ").\n";
        return false;
    }
    std::cout << "SQLSEL_DERIVED: PASS -- 14/14 ordered row sets equal SQLite; " << derived
              << " derived-table line(s), " << with_names << " WITH line(s); 3 refusals.\n";
    return true;
}

// TPC-DS gaps round 1 (2026-12-11): comma joins and the early structural check.
bool validate_sqlsel_comma_join(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 12> pairs{{
        {"CJ-S01", "CJ-O01", false}, {"CJ-S02", "CJ-O02", false}, {"CJ-S03", "CJ-O03", false},
        {"CJ-S04", "CJ-O04", false}, {"CJ-S05", "CJ-O05", false}, {"CJ-S06", "CJ-O06", false},
        {"CJ-S07", "CJ-O07", false}, {"CJ-S08", "CJ-O08", false}, {"CJ-S09", "CJ-O09", false},
        {"CJ-S10", "CJ-O10", false}, {"CJ-S11", "CJ-O11", false}, {"CJ-S12", "CJ-O12", false},
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL_COMMA_JOIN", pairs)) return false;
    const auto rewrites = transcript_count(transcript, "SQLSEL: comma join -- ");
    if (rewrites != 12) {
        std::cout << "SQLSEL_COMMA_JOIN: FAIL -- expected 12 comma-join rewrites (got " << rewrites << ").\n";
        return false;
    }
    const auto crossed = transcript_count(transcript, "SQLSEL: comma join formed a cross product -- r (3 row(s)) "
        "has no WHERE equality with the other table(s); 12 row combination(s) before the WHERE.");
    if (crossed != 2) {
        std::cout << "SQLSEL_COMMA_JOIN: FAIL -- expected the cross-product line twice (got " << crossed << ").\n";
        return false;
    }
    // Arms 8 and 9 run their WITH body / derived table; refusal 1 must not.
    const auto run_once = transcript_count(transcript, " run once -- ");
    if (run_once != 2) {
        std::cout << "SQLSEL_COMMA_JOIN: FAIL -- expected exactly 2 relations run once; a refused WHERE must not "
                     "run its WITH body (got " << run_once << ").\n";
        return false;
    }
    static constexpr std::array<const char*, 3> refusals{{
        "SQLSEL: could not compile the WHERE predicate: c.CID = t.CID AND c.CID IN [1, 2]",
        "SQLSEL: GROUP BY CUBE is not supported; GROUP BY takes a list of columns or expressions.",
        "SQLSEL: comma join item 'CJ_C AS c RIGHT JOIN CJ_O AS o ON c.CID = o.CID': multi-join chains",
    }};
    for (const char* refusal : refusals) {
        if (transcript_count(transcript, refusal) != 1) {
            std::cout << "SQLSEL_COMMA_JOIN: FAIL -- expected the refusal once: " << refusal << "\n";
            return false;
        }
    }
    std::cout << "SQLSEL_COMMA_JOIN: PASS -- 12/12 ordered row sets equal SQLite; 12 comma-join rewrites, "
                 "2 cross products, 2 relations run once; 3 refusals.\n";
    return true;
}

// Re-profile round (2026-12-11): uncorrelated subquery answers as literals.
bool validate_sqlsel_subquery_filter(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 16> pairs{{
        {"SF-S01", "SF-O01", false}, {"SF-S02", "SF-O02", false}, {"SF-S03", "SF-O03", false},
        {"SF-S04", "SF-O04", false}, {"SF-S05", "SF-O05", false}, {"SF-S06", "SF-O06", false},
        {"SF-S07", "SF-O07", false}, {"SF-S08", "SF-O08", false}, {"SF-S09", "SF-O09", false},
        {"SF-S10", "SF-O10", false}, {"SF-S11", "SF-O11", false}, {"SF-S12", "SF-O12", false},
        {"SF-S13", "SF-O13", false}, {"SF-S14", "SF-O14", false}, {"SF-S15", "SF-O15", false},
        {"SF-S16", "SF-O16", false},
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL_SUBQUERY_FILTER", pairs)) return false;
    const auto before_join = transcript_count(transcript, "value(s), filtered before the join.");
    const auto as_list = transcript_count(transcript, "value(s), written into the WHERE as a list.");
    const auto scalars = transcript_count(transcript, "SQLSEL: scalar subquery run once -- ");
    const auto null_scalar = transcript_count(transcript,
        "SQLSEL: scalar subquery run once -- NULL; the WHERE term keeps no row.");
    if (before_join != 4 || as_list != 5 || scalars != 4 || null_scalar != 1) {
        std::cout << "SQLSEL_SUBQUERY_FILTER: FAIL -- expected 4 IN answers filtered before a join, 5 written as a "
                     "list, 4 scalar answers (1 NULL); got " << before_join << "/" << as_list << "/" << scalars
                  << "/" << null_scalar << ".\n";
        return false;
    }
    if (transcript_count(transcript, "SQLSEL: correlated aggregate subquery run once, grouped by 1 key(s)") != 2) {
        std::cout << "SQLSEL_SUBQUERY_FILTER: FAIL -- the two correlated arms must keep the grouped per-row plan.\n";
        return false;
    }
    static constexpr std::array<const char*, 2> refusals{{
        "SQLSEL: subquery predicate failed: scalar subquery must return exactly one row and one column (got 2 row(s), 1 column(s))",
        "SQLSEL: subquery predicate failed: IN subquery compares incompatible typed columns",
    }};
    for (const char* refusal : refusals) {
        if (transcript_count(transcript, refusal) != 1) {
            std::cout << "SQLSEL_SUBQUERY_FILTER: FAIL -- expected the refusal once: " << refusal << "\n";
            return false;
        }
    }
    std::cout << "SQLSEL_SUBQUERY_FILTER: PASS -- 16/16 ordered row sets equal SQLite; 9 IN answers and 4 scalar "
                 "answers written into the WHERE; correlated arms per row; 2 refusals.\n";
    return true;
}

// TPC-DS gaps round 2 (2026-12-11): CAST, ROLLUP, STDDEV, aliases, *, hidden ORDER BY keys.
bool validate_sqlsel_ds_round2(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 16> pairs{{
        {"R2-S01", "R2-O01", false}, {"R2-S02", "R2-O02", false}, {"R2-S03", "R2-O03", false},
        {"R2-S04", "R2-O04", false}, {"R2-S05", "R2-O05", false}, {"R2-S06", "R2-O06", false},
        {"R2-S07", "R2-O07", false}, {"R2-S08", "R2-O08", false}, {"R2-S09", "R2-O09", false},
        {"R2-S10", "R2-O10", false}, {"R2-S11", "R2-O11", false}, {"R2-S12", "R2-O12", false},
        {"R2-S13", "R2-O13", false}, {"R2-S14", "R2-O14", false}, {"R2-S15", "R2-O15", false},
        {"R2-S16", "R2-O16", false},
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL_DS_ROUND2", pairs)) return false;
    const auto rollups = transcript_count(transcript, "SQLSEL: GROUP BY ROLLUP -- ");
    const auto scalars = transcript_count(transcript,
        "SQLSEL: 3 scalar subquery(ies) in the select list run once, values written in.");
    if (rollups != 3 || scalars != 1) {
        std::cout << "SQLSEL_DS_ROUND2: FAIL -- expected 3 ROLLUP runs and 1 select-list scalar run; got "
                  << rollups << "/" << scalars << ".\n";
        return false;
    }
    static constexpr std::array<const char*, 3> refusals{{
        "SQLSEL: GROUP BY CUBE is not supported",
        "SQLSEL: GROUP BY GROUPING is not supported",
        "(CAST to BLOB is not supported)",
    }};
    for (const char* refusal : refusals) {
        if (transcript_count(transcript, refusal) != 1) {
            std::cout << "SQLSEL_DS_ROUND2: FAIL -- expected the refusal once: " << refusal << "\n";
            return false;
        }
    }
    std::cout << "SQLSEL_DS_ROUND2: PASS -- 16/16 ordered row sets equal SQLite; 3 ROLLUP runs, "
                 "1 select-list scalar run; 3 refusals.\n";
    return true;
}

// TPC-DS gaps round 3 (2026-12-12): window functions, FULL JOIN over relations.
bool validate_sqlsel_window(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 16> pairs{{
        {"WF-S01", "WF-O01", false}, {"WF-S02", "WF-O02", false}, {"WF-S03", "WF-O03", false},
        {"WF-S04", "WF-O04", false}, {"WF-S05", "WF-O05", false}, {"WF-S06", "WF-O06", false},
        {"WF-S07", "WF-O07", false}, {"WF-S08", "WF-O08", false}, {"WF-S09", "WF-O09", false},
        {"WF-S10", "WF-O10", false}, {"WF-S11", "WF-O11", false}, {"WF-S12", "WF-O12", false},
        {"WF-S13", "WF-O13", false}, {"WF-S14", "WF-O14", false}, {"WF-S15", "WF-O15", false},
        {"WF-S16", "WF-O16", false},
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL_WINDOW", pairs)) return false;
    const auto windows = transcript_count(transcript, "SQLSEL: window functions -- ");
    const auto rollups = transcript_count(transcript, "SQLSEL: GROUP BY ROLLUP -- ");
    if (windows != 12 || rollups != 1) {
        std::cout << "SQLSEL_WINDOW: FAIL -- expected 12 window runs and 1 ROLLUP run; got "
                  << windows << "/" << rollups << ".\n";
        return false;
    }
    static constexpr std::array<const char*, 3> refusals{{
        "SQLSEL: window function LAG is not supported",
        "SQLSEL: window frame 'ROWS BETWEEN 1 PRECEDING AND CURRENT ROW' is not supported",
        "SQLSEL: could not compile the WHERE predicate: RANK() OVER (ORDER BY QTY) = 1",
    }};
    for (const char* refusal : refusals) {
        if (transcript_count(transcript, refusal) != 1) {
            std::cout << "SQLSEL_WINDOW: FAIL -- expected the refusal once: " << refusal << "\n";
            return false;
        }
    }
    std::cout << "SQLSEL_WINDOW: PASS -- 16/16 ordered row sets equal SQLite; 12 window runs, "
                 "1 ROLLUP run; 3 refusals.\n";
    return true;
}

// TPC-DS-derived speed round (2026-12-12): hashed set operations and DISTINCT,
// ROLLUP source run once.
bool validate_sqlsel_set_hash(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 14> pairs{{
        {"SH-S01", "SH-O01", false}, {"SH-S02", "SH-O02", false}, {"SH-S03", "SH-O03", false},
        {"SH-S04", "SH-O04", false}, {"SH-S05", "SH-O05", false}, {"SH-S06", "SH-O06", false},
        {"SH-S07", "SH-O07", false}, {"SH-S08", "SH-O08", false}, {"SH-S09", "SH-O09", false},
        {"SH-S10", "SH-O10", false}, {"SH-S11", "SH-O11", false}, {"SH-S12", "SH-O12", false},
        {"SH-S13", "SH-O13", false}, {"SH-S14", "SH-O14", false},
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL_SET_HASH", pairs)) return false;
    const auto once = transcript_count(transcript, "SQLSEL: GROUP BY ROLLUP source run once -- ");
    const auto per_level = transcript_count(transcript, "SQLSEL: GROUP BY ROLLUP source runs per level");
    if (once != 4 || per_level != 1) {
        std::cout << "SQLSEL_SET_HASH: FAIL -- expected 4 run-once ROLLUP sources and 1 per-level fallback; got "
                  << once << "/" << per_level << ".\n";
        return false;
    }
    std::cout << "SQLSEL_SET_HASH: PASS -- 14/14 ordered row sets equal SQLite; 4 ROLLUP sources run once, "
                 "1 per-level fallback.\n";
    return true;
}

// OI-078 (2026-12-11): subquery predicates inside AND / OR / NOT.
bool validate_sqlsel_subquery_bool(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 11> pairs{{
        {"SB-S01", "SB-O01", false},  // EXISTS AND NOT EXISTS (pseudo-SAP Q06)
        {"SB-S02", "SB-O02", false},  // plain AND subquery
        {"SB-S03", "SB-O03", false},  // subquery AND plain
        {"SB-S04", "SB-O04", false},  // IN OR plain
        {"SB-S05", "SB-O05", false},  // NOT ( ... )
        {"SB-S06", "SB-O06", false},  // three-way AND
        {"SB-S07", "SB-O07", false},  // 'A AND B' in quotes
        {"SB-S08", "SB-O08", false},  // ( ... OR ... ) AND plain
        {"SB-S09", "SB-O09", false},  // NOT EXISTS OR NOT EXISTS
        {"SB-S10", "SB-O10", false},  // Q06 as COUNT(*)
        {"SB-S11", "SB-O11", false},  // hash semi-join on a C key, case folded
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL_SUBQUERY_BOOL", pairs)) return false;
    if (transcript_count(transcript, "SQLSEL: subquery predicate failed") != 0) {
        std::cout << "SQLSEL_SUBQUERY_BOOL: FAIL -- a subquery predicate was refused.\n";
        return false;
    }
    std::cout << "SQLSEL_SUBQUERY_BOOL: PASS -- 11/11 ordered row sets equal SQLite.\n";
    return true;
}

// Qualifier fix (2026-12-12): a column qualifier must name the FROM table.
bool validate_sqlsel_qualifier(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 6> pairs{{
        {"QL-S01", "QL-O01", false},  // alias without AS (SQL Server shape)
        {"QL-S02", "QL-O02", false},  // table name beside an alias
        {"QL-S03", "QL-O03", false},  // alias in an expression and a function
        {"QL-S04", "QL-O04", false},  // alias in GROUP BY / ORDER BY / SUM()
        {"QL-S05", "QL-O05", false},  // TPC-H Q04 shape
        {"QL-S06", "QL-O06", false},  // table name, no alias, aggregate
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL_QUALIFIER", pairs)) return false;
    struct Refusal { const char* begin; const char* end; const char* text; };
    static constexpr std::array<Refusal, 10> refusals{{
        {"QL-R01", "QL-R02", "SQLSEL: select qualifier 'zzz' does not name table alias 'Tbl1002'."},
        {"QL-R02", "QL-R03", "SQLSEL: column 'zzz.CUST_ID' was not found in the aggregate source."},
        {"QL-R03", "QL-R04", "SQLSEL: column 'zzz.CUST_ID' was not found in the aggregate source."},
        {"QL-R04", "QL-R05", "SQLSEL: column 'zzz.CUST_ID' was not found in the aggregate source."},
        {"QL-R05", "QL-R06", "SQLSEL: column 'zzz.NAME' was not found in the aggregate source."},
        {"QL-R06", "QL-R07", "SQLSEL: column 'zzz.CREDIT' was not found in the aggregate source."},
        {"QL-R07", "QL-R08", "SQLSEL: column 'zzz.NAME' was not found in the aggregate source."},
        {"QL-R08", "QL-R09", "SQLSEL: ORDER BY column 'zzz.NAME' was not found in the aggregate source."},
        {"QL-R09", "QL-R10", "SQLSEL: column 'zzz.NAME' was not found in the aggregate source."},
        {"QL-R10", "QL-REFUSALS-END", "SQLSEL: column 'zzz.CUST_ID' was not found in either joined table."},
    }};
    for (const Refusal& refusal : refusals) {
        std::vector<std::string> lines;
        std::string error;
        if (!transcript_block(transcript, refusal.begin, refusal.end, lines, error)) {
            std::cout << "SQLSEL_QUALIFIER: FAIL -- " << refusal.begin << ": " << error << "\n";
            return false;
        }
        bool refused = false;
        for (const std::string& line : lines) {
            if (line.find("row(s) selected") != std::string::npos) {
                std::cout << "SQLSEL_QUALIFIER: FAIL -- " << refusal.begin
                          << " returned rows; a wrong qualifier must be refused.\n";
                return false;
            }
            if (line.find(refusal.text) != std::string::npos) refused = true;
        }
        if (!refused) {
            std::cout << "SQLSEL_QUALIFIER: FAIL -- " << refusal.begin << " did not print: " << refusal.text << "\n";
            return false;
        }
    }
    std::cout << "SQLSEL_QUALIFIER: PASS -- 6/6 ordered row sets equal SQLite; 10/10 wrong qualifiers refused.\n";
    return true;
}

// Unknown-name fix (2026-12-12, owner card "A + B + C").
bool validate_expr_unknown_name(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 2> pairs{{
        {"UN-S01", "UN-O01", false},  // blank N + 1 reads as 0 + 1
        {"UN-S02", "UN-O02", false},  // CASE, a function and IN over real fields
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "EXPR_UNKNOWN_NAME", pairs)) return false;
    // kind: 'R' = refusal (text printed, no row printed); 'G' = the exact line.
    struct Block { const char* begin; const char* end; char kind; const char* text; };
    static constexpr std::array<Block, 20> blocks{{
        {"UN-R01", "UN-R02", 'R', "SQLSEL: column 'NOSUCH' was not found in UN_T."},
        {"UN-R02", "UN-R03", 'R', "SQLSEL: column 'NOSUCH' was not found in UN_T."},
        {"UN-R03", "UN-R04", 'R', "SQLSEL: column 'NOSUCH' was not found in UN_T."},
        {"UN-R04", "UN-R05", 'R', "SQLSEL: column 'NOSUCH' was not found in UN_T."},
        {"UN-R05", "UN-R06", 'R', "SQLSEL: column 'NOSUCH' was not found in UN_T."},
        {"UN-R06", "UN-R07", 'R', "SQLSEL: column 'NOSUCH' was not found in UN_E."},
        {"UN-R07", "UN-R08", 'R', "SQLSEL: column 'NOSUCH' was not found in UN_E."},
        {"UN-R08", "UN-R09", 'R', "SQLSEL: predicate evaluation failed: unknown field 'a.NOSUCH'"},
        {"UN-R09", "UN-R10", 'R', "Command error: unknown field 'NOSUCH'"},
        {"UN-R10", "UN-R11", 'R', "Command error: unknown field 'NOSUCH'"},
        {"UN-R11", "UN-R12", 'R', "Command error: unknown field 'NOSUCH'"},
        {"UN-R12", "UN-R13", 'R', "; LIST FOR error: unknown field 'NOSUCH' - refusing."},
        {"UN-R13", "UN-R14", 'R', "SUM error: unknown field 'NOSUCH'"},
        {"UN-R14", "UN-R15", 'R', "SUM error: unknown field 'NOSUCH'"},
        {"UN-R15", "UN-REFUSALS-END", 'R', "Command error: unknown field 'NOSUCH'"},
        {"UN-G01", "UN-G02", 'G', "2"},
        {"UN-G02", "UN-G03", 'G', "1"},
        {"UN-G03", "UN-G04", 'G', "4.5"},
        {"UN-G04", "UN-G05", 'G', "Located."},
        {"UN-G05", "UN-GOOD-END", 'G', "0"},
    }};
    const auto bare = [](std::string line) {
        while (line.rfind(". ", 0) == 0) line.erase(0, 2);
        while (!line.empty() && (line.back() == ' ' || line.back() == '\r')) line.pop_back();
        return line;
    };
    for (const Block& block : blocks) {
        std::vector<std::string> lines;
        std::string error;
        if (!transcript_block(transcript, block.begin, block.end, lines, error)) {
            std::cout << "EXPR_UNKNOWN_NAME: FAIL -- " << block.begin << ": " << error << "\n";
            return false;
        }
        bool seen = false;
        for (const std::string& raw : lines) {
            const std::string line = bare(raw);
            if (block.kind == 'R') {
                if (line.find("row(s) selected") != std::string::npos ||
                    line.find("record(s) listed") != std::string::npos ||
                    line.find("deleted") != std::string::npos) {
                    std::cout << "EXPR_UNKNOWN_NAME: FAIL -- " << block.begin
                              << " ran: an unknown name must be refused (" << line << ").\n";
                    return false;
                }
                if (line.find(block.text) != std::string::npos) seen = true;
            } else if (line == block.text) {
                seen = true;
            }
        }
        if (!seen) {
            std::cout << "EXPR_UNKNOWN_NAME: FAIL -- " << block.begin << " did not print: " << block.text << "\n";
            return false;
        }
    }
    std::cout << "EXPR_UNKNOWN_NAME: PASS -- 2/2 ordered row sets equal SQLite; 15/15 unknown names refused; 5/5 real-name answers exact.\n";
    return true;
}

// AIF-169 P3b: SQLSEL INSERT/UPDATE write NULL (owner 2026-11-29, "approved").
bool validate_sqlsel_dml_null(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 6> pairs{{
        {"DN-S01", "DN-O01", false},   // x64 after the DML, before any reopen
        {"DN-S02", "DN-O02", false},   // VFP after the DML
        {"DN-S03", "DN-O03", false},   // x64 again after CLOSE ALL + USE: on disk
        {"DN-S04", "DN-O04", false},   // IS NULL over the written bits
        {"DN-S05", "DN-O05", false},
        {"DN-S06", "DN-O06", false}    // VFP again after the reopen
    }};
    static constexpr std::array<const char*, 2> refusals{{
        "SQLSEL: INSERT refused -- CODE: NULL cannot be stored in a field not declared NULL.",
        "SQLSEL: UPDATE refused -- CODE: NULL cannot be stored in a field not declared NULL."
    }};
    static constexpr std::array<const char*, 4> markers{{
        "DN_W1_commit_wal_closed:.T.",
        "DN_N1_native_first_null_name_is_id3:.T.",
        "DN_N2_native_first_null_qty_is_id2:.T.",
        "DN_N3_native_blank_name_is_not_null:.T."
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL_DML_NULL", pairs) ||
        // Fragments, not an exact block: an implicit-scope refusal also prints
        // its "transaction rolled back -- <reason>" line.
        !require_transcript_fragments(transcript, "SQLSEL_DML_NULL", refusals) ||
        !require_transcript_fragments(transcript, "SQLSEL_DML_NULL", markers)) {
        return false;
    }
    std::cout << "SQLSEL_DML_NULL: PASS -- 6/6 row sets equal SQLite (4 after a reopen); "
                 "native ISNULL markers 3/3; WAL closed; refusals 2/2.\n";
    return true;
}

// AIF-169 Q-D1: typed date arithmetic (owner 2026-11-28). Blank-date arithmetic
// refuses per the owner's card; both the operator and DATEDIFF say so.
bool validate_sqlsel_date_arith(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 8> pairs{{
        {"DA-S01", "DA-O01", true},
        {"DA-S02", "DA-O02", true},
        {"DA-S03", "DA-O03", true},
        {"DA-S04", "DA-O04", true},
        {"DA-S05", "DA-O05", true},
        {"DA-S06", "DA-O06", true},
        {"DA-S07", "DA-O07", true},
        {"DA-S08", "DA-O08", true}
    }};
    struct Refusal { const char* fragment; std::size_t count; };
    static constexpr std::array<Refusal, 5> refusals{{
        {"a blank date has no day number", 2},
        {"a date moves by whole days", 1},
        {"wrap ISO text in CTOD()", 1},
        {"two dates cannot be added", 1},
        {"DATEDIFF(): blank date", 1}
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL_DATE_ARITH", pairs)) return false;
    for (const auto& refusal : refusals) {
        const std::size_t got = transcript_count(transcript, refusal.fragment);
        if (got != refusal.count) {
            std::cout << "SQLSEL_DATE_ARITH: FAIL -- expected " << refusal.count
                      << " refusal(s) containing '" << refusal.fragment << "'; got " << got << ".\n";
            return false;
        }
    }
    std::cout << "SQLSEL_DATE_ARITH: PASS -- 8/8 row multisets equal SQLite; refusals 5/5.\n";
    return true;
}

bool validate_sqlsel_aggregates(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 7> pairs{{
        {"SQLSEL-GA-GLOBAL", "SQLSEL-GA-O1"},
        {"SQLSEL-GA-GROUPED", "SQLSEL-GA-O2"},
        {"SQLSEL-GA-HAVING-COUNT", "SQLSEL-GA-O3"},
        {"SQLSEL-GA-HAVING-AVG", "SQLSEL-GA-O4"},
        {"SQLSEL-GA-WHERE", "SQLSEL-GA-O5"},
        {"SQLSEL-GA-DATE", "SQLSEL-GA-O6"},
        {"SQLSEL-GA-JOIN", "SQLSEL-GA-O7"}
    }};
    static constexpr std::array<const char*, 2> cursors{{
        "GA_C1_fact_cursor_restored:.T.",
        "GA_C2_dimension_cursor_restored:.T."
    }};
    static constexpr std::array<const char*, 5> refusals{{
        "SQLSEL: SUM(DEPT) requires a numeric column (got type 'C').",
        "SQLSEL: selected column 'SCORE' must appear in GROUP BY.",
        "SQLSEL: column 'NOSUCH' was not found in the aggregate source.",
        "SQLSEL: aggregate argument 'SALARY,SCORE' must be one column or expression.",
        "SQLSEL: AVG(*) is not supported; only COUNT(*) accepts '*'."
    }};
    static constexpr std::array<const char*, 10> required{{
        "SQLSEL: COUNT(SALARY) aggregate -- 3 of 6 row(s) carried a value; 3 blank.",
        "SQLSEL: SUM(SALARY) aggregate -- 3 of 6 row(s) carried a value; 3 blank.",
        "SQLSEL: AVG(SALARY) aggregate -- 3 of 6 row(s) carried a value; 3 blank.",
        "SQLSEL: MIN(SALARY) aggregate -- 3 of 6 row(s) carried a value; 3 blank.",
        "SQLSEL: MAX(SALARY) aggregate -- 3 of 6 row(s) carried a value; 3 blank.",
        "SQLSEL: COUNT(SALARY) aggregate -- 2 of 5 row(s) carried a value; 3 blank.",
        "SQLSEL: aggregation produced 2 group row(s) from 6 source row(s).",
        "SQLSEL: aggregation produced 1 group row(s) from 6 source row(s).",
        "SQLSEL: INNER JOIN read transaction -- table fence (SQLAGG -> SQLDEPT).",
        "SQLSEL: INNER JOIN access path -- nested-loop scan (outer=7 row(s), inner=4 row(s))."
    }};

    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL AGGREGATE ORACLE", pairs) ||
        !require_exact_transcript_block(transcript, "SQLSEL AGGREGATE ORACLE",
                                        "SQLSEL-GA-REFUSALS", refusals) ||
        !require_transcript_fragments(transcript, "SQLSEL AGGREGATE ORACLE", cursors) ||
        !require_transcript_fragments(transcript, "SQLSEL AGGREGATE ORACLE", required)) {
        return false;
    }
    const std::size_t aggregate_reports = transcript_count(
        transcript, "SQLSEL: aggregation produced ");
    const std::size_t join_fences = transcript_count(
        transcript, "SQLSEL: INNER JOIN read transaction -- table fence (SQLAGG -> SQLDEPT).");
    if (aggregate_reports != pairs.size() || join_fences != 1) {
        std::cout << "SQLSEL AGGREGATE ORACLE: FAIL -- expected 7 aggregation reports and "
                     "one joined-source read fence; got "
                  << aggregate_reports << " and " << join_fences << ".\n";
        return false;
    }

    std::cout << "SQLSEL AGGREGATE ORACLE: PASS -- " << pairs.size() << '/'
              << pairs.size() << " ordered row sets equal SQLite; GROUP BY/HAVING, aliases, and six "
                 "aggregates proven; R28 blank split reported; typed date and joined TupleRow "
                 "sources proven; cursors 2/2; refusals 5/5.\n";
    return true;
}

bool validate_sqlsel_subqueries(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 7> pairs{{
        {"SQLSEL-SQ-IN", "SQLSEL-SQ-O1"},
        {"SQLSEL-SQ-NOT-IN", "SQLSEL-SQ-O2"},
        {"SQLSEL-SQ-SCALAR", "SQLSEL-SQ-O3"},
        {"SQLSEL-SQ-EXISTS", "SQLSEL-SQ-O4"},
        {"SQLSEL-SQ-NOT-EXISTS", "SQLSEL-SQ-O5"},
        {"SQLSEL-SQ-DIVISION", "SQLSEL-SQ-O6"},
        {"SQLSEL-SQ-SCALAR-AGG", "SQLSEL-SQ-O7"}
    }};
    static constexpr std::array<const char*, 3> cursors{{
        "SQ_C1_student_cursor_restored:.T.",
        "SQ_C2_enrollment_cursor_restored:.T.",
        "SQ_C3_requirement_cursor_restored:.T."
    }};
    static constexpr std::array<const char*, 3> refusals{{
        "SQLSEL: subquery predicate failed: IN subquery compares incompatible typed columns",
        "SQLSEL: subquery predicate failed: scalar subquery must return exactly one row and one column (got 5 row(s), 1 column(s))",
        "SQLSEL: subquery predicate failed: correlated aggregate subquery: 'E.SID < S.SID' refers to the outer query; only <inner column> = <outer column> can"
    }};

    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL SUBQUERY ORACLE", pairs) ||
        !require_exact_transcript_block(transcript, "SQLSEL SUBQUERY ORACLE",
                                        "SQLSEL-SQ-REFUSALS", refusals) ||
        !require_transcript_fragments(transcript, "SQLSEL SUBQUERY ORACLE", cursors)) {
        return false;
    }
    const std::size_t cached_once = transcript_count(
        transcript, "SQLSEL: subquery evaluation count -- correlated=0, uncorrelated=1.");
    const std::size_t correlated_four = transcript_count(
        transcript, "SQLSEL: subquery evaluation count -- correlated=4, uncorrelated=0.");
    // Relational division: 10 since the semi/anti-join round (2026-12-13),
    // was 12 -- the outer NOT EXISTS now stops at the first course with no
    // enrolment instead of evaluating the inner NOT EXISTS for every course.
    const std::size_t division_twelve = transcript_count(
        transcript, "SQLSEL: subquery evaluation count -- correlated=10, uncorrelated=0.");
    if (cached_once != 4 || correlated_four != 2 || division_twelve != 1) {
        std::cout << "SQLSEL SUBQUERY ORACLE: FAIL -- expected evaluation reports "
                     "uncorrelated-once=4, correlated-four=2, division-ten=1; got "
                  << cached_once << '/' << correlated_four << '/' << division_twelve << ".\n";
        return false;
    }

    std::cout << "SQLSEL SUBQUERY ORACLE: PASS -- " << pairs.size() << '/'
              << pairs.size() << " ordered row sets equal SQLite; scalar/IN/EXISTS and "
                 "relational division proven; uncorrelated cache and correlated cost counts "
                 "pinned; cursors 3/3; refusals 3/3.\n";
    return true;
}

// AIF-168 PERF-2: the registered G-P2 gate. The OFF leg of each pair IS the
// oracle -- both legs are pinned as EXACT blocks, so a parallel answer that
// differs from serial in count, rows, order, or report composition cannot
// read as green. The fixture is shaped so deleted rows sit in BOTH 2-worker
// partitions and in a band that STRADDLES the seam (recno 1200/1201 of
// 2400); the clamp (request 6, carry 2) and both declines are pinned with
// their exact serial answers.
bool validate_sqlsel_parallel(const std::string& transcript)
{
    static constexpr const char* kParLine =
        "SQLSEL: single-table scan access path -- parallel (workers=2, rows=2400, recno-range partitions).";
    static constexpr const char* kSmallDecline =
        "SQLSEL: parallel declined -- table too small to partition (< 2000 rows); scanning serial.";
    static constexpr const char* kSubqDecline =
        "SQLSEL: parallel declined -- subquery predicate (shared subquery runtime); scanning serial.";

    static constexpr std::array<const char*, 3> t1_off{{
        "COUNT(*)", "2370", "1 row(s) selected."}};
    static constexpr std::array<const char*, 4> t1_on{{
        kParLine, "COUNT(*)", "2370", "1 row(s) selected."}};
    static constexpr std::array<const char*, 3> t2_off{{
        "COUNT(*)", "90", "1 row(s) selected."}};
    static constexpr std::array<const char*, 4> t2_on{{
        kParLine, "COUNT(*)", "90", "1 row(s) selected."}};
    static constexpr std::array<const char*, 3> t3_off{{
        "COUNT(*)", "190", "1 row(s) selected."}};
    static constexpr std::array<const char*, 4> t3_on{{
        kParLine, "COUNT(*)", "190", "1 row(s) selected."}};
    static constexpr std::array<const char*, 10> t4_off{{
        "ID", "1214", "1213", "1212", "1211", "1210", "1209",
        "6 row(s) selected.",
        "SQLSEL: LIMIT reached; 4 more row(s) available.",
        "SQLSEL: ORDER BY ID DESC -- materialized sort over 10 matching row(s)."}};
    static constexpr std::array<const char*, 11> t4_on{{
        kParLine,
        "ID", "1214", "1213", "1212", "1211", "1210", "1209",
        "6 row(s) selected.",
        "SQLSEL: LIMIT reached; 4 more row(s) available.",
        "SQLSEL: ORDER BY ID DESC -- materialized sort over 10 matching row(s)."}};
    static constexpr std::array<const char*, 4> t5_clamp{{
        kParLine, "COUNT(*)", "2370", "1 row(s) selected."}};
    static constexpr std::array<const char*, 4> t6_small{{
        kSmallDecline, "COUNT(*)", "5", "1 row(s) selected."}};
    // The plan line since the semi/anti-join round (2026-12-13).
    static constexpr std::array<const char*, 7> t7_subq{{
        kSubqDecline, kSmallDecline,
        "SQLSEL: correlated subquery read once -- 5 row(s), 1 column(s), hashed on 1 key(s), first match.",
        "SQLSEL: subquery evaluation count -- correlated=2370, uncorrelated=0.",
        "COUNT(*)", "5", "1 row(s) selected."}};

    static constexpr std::array<const char*, 8> required{{
        "SQLSEL: UPDATE affected 100 row(s); committed through table buffer + WAL.",
        "SQLSEL: DELETE affected 10 row(s); committed through table buffer + WAL.",
        "PAR_C1_parll_cursor_restored:.T.",
        "PAR_C2_parsm_cursor_restored:.T.",
        "SET PARALLEL: 2 worker(s)",
        "SET PARALLEL: 6 worker(s)",
        "SET PARALLEL: OFF",
        "SQLSEL-PAR-END"}};

    if (!require_exact_transcript_block(transcript, "SQLSEL PARALLEL", "PAR-T1-OFF", t1_off) ||
        !require_exact_transcript_block(transcript, "SQLSEL PARALLEL", "PAR-T1-ON", t1_on) ||
        !require_exact_transcript_block(transcript, "SQLSEL PARALLEL", "PAR-T2-OFF", t2_off) ||
        !require_exact_transcript_block(transcript, "SQLSEL PARALLEL", "PAR-T2-ON", t2_on) ||
        !require_exact_transcript_block(transcript, "SQLSEL PARALLEL", "PAR-T2F-OFF", t2_off) ||
        !require_exact_transcript_block(transcript, "SQLSEL PARALLEL", "PAR-T2F-ON", t2_on) ||
        !require_exact_transcript_block(transcript, "SQLSEL PARALLEL", "PAR-T3-OFF", t3_off) ||
        !require_exact_transcript_block(transcript, "SQLSEL PARALLEL", "PAR-T3-ON", t3_on) ||
        !require_exact_transcript_block(transcript, "SQLSEL PARALLEL", "PAR-T4-OFF", t4_off) ||
        !require_exact_transcript_block(transcript, "SQLSEL PARALLEL", "PAR-T4-ON", t4_on) ||
        !require_exact_transcript_block(transcript, "SQLSEL PARALLEL", "PAR-T5", t5_clamp) ||
        !require_exact_transcript_block(transcript, "SQLSEL PARALLEL", "PAR-T6", t6_small) ||
        !require_exact_transcript_block(transcript, "SQLSEL PARALLEL", "PAR-T7", t7_subq) ||
        !require_transcript_fragments(transcript, "SQLSEL PARALLEL", required)) {
        return false;
    }

    const std::size_t par_lines = transcript_count(transcript, kParLine);
    const std::size_t small_declines = transcript_count(transcript, kSmallDecline);
    const std::size_t subq_declines = transcript_count(transcript, kSubqDecline);
    const std::size_t delete_tens = transcript_count(
        transcript, "SQLSEL: DELETE affected 10 row(s); committed through table buffer + WAL.");
    if (par_lines != 6 || small_declines != 2 || subq_declines != 1 || delete_tens != 3) {
        std::cout << "SQLSEL PARALLEL: FAIL -- expected workers=2 lines 6, small declines 2, "
                     "subquery declines 1, 10-row deletes 3; got "
                  << par_lines << '/' << small_declines << '/' << subq_declines << '/'
                  << delete_tens << ".\n";
        return false;
    }

    std::cout << "SQLSEL PARALLEL DIFFERENTIAL: PASS -- 5/5 OFF==ON pairs exact "
                 "(count, char, function, seam band, ORDER BY+LIMIT); deleted rows "
                 "excluded in both partitions and ACROSS the seam; clamp 6->2 pinned "
                 "in the path line; declines 3/3 with exact serial answers; cursors "
                 "2/2; PARALLEL left OFF.\n";
    return true;
}

bool validate_sqlsel_advanced_join(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 8> pairs{{
        {"SQLSEL-AJ-SELF", "SQLSEL-AJ-O1"},
        {"SQLSEL-AJ-COMPOSITE", "SQLSEL-AJ-O2"},
        {"SQLSEL-AJ-CHAIN", "SQLSEL-AJ-O3"},
        {"SQLSEL-AJ-LEFT-CHAIN", "SQLSEL-AJ-O4"},
        {"SQLSEL-AJ-EXPRESSION", "SQLSEL-AJ-O5"},
        {"SQLSEL-AJ-MULTIORDER", "SQLSEL-AJ-O6"},
        {"SQLSEL-AJ-COUNT", "SQLSEL-AJ-O7"},
        {"SQLSEL-AJ-EMPTY-RIGHT", "SQLSEL-AJ-O8"}
    }};
    static constexpr std::array<const char*, 3> cursors{{
        "AJ_C1_employee_cursor_restored:.T.",
        "AJ_C2_bonus_cursor_restored:.T.",
        "AJ_C3_category_cursor_restored:.T."
    }};
    static constexpr std::array<const char*, 5> required{{
        "SQLSEL: multi-join read transaction -- table fence (SQLADV -> SQLBON -> SQLCAT).",
        "SQLSEL: INNER JOIN stage 1 access path -- nested-loop scan",
        "SQLSEL: INNER JOIN stage 2 access path -- nested-loop scan",
        "SQLSEL: LEFT JOIN stage 1 access path -- nested-loop scan",
        "SQLSEL: LEFT JOIN stage 2 access path -- nested-loop scan"
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL ADVANCED JOIN ORACLE", pairs) ||
        !require_transcript_fragments(transcript, "SQLSEL ADVANCED JOIN ORACLE", cursors) ||
        !require_transcript_fragments(transcript, "SQLSEL ADVANCED JOIN ORACLE", required)) {
        return false;
    }
    const std::size_t multi_fences = transcript_count(
        transcript, "SQLSEL: multi-join read transaction -- table fence");
    const std::size_t expression_reports = transcript_count(
        transcript, "SQLSEL: expression projection evaluated");
    const std::size_t multi_order_reports = transcript_count(
        transcript, "result column(s) -- materialized sort");
    if (multi_fences != 4 || expression_reports != 2 || multi_order_reports != 2) {
        std::cout << "SQLSEL ADVANCED JOIN ORACLE: FAIL -- expected multi fences 4, "
                     "TupleRow projection reports 2, multi-order reports 2; got "
                  << multi_fences << '/' << expression_reports << '/'
                  << multi_order_reports << ".\n";
        return false;
    }
    std::cout << "SQLSEL ADVANCED JOIN ORACLE: PASS -- " << pairs.size() << '/'
              << pairs.size() << " ordered row sets equal SQLite; self/composite/chain JOIN, "
                 "typed expression projection, empty-right typed schema, multi-order, cursors 3/3, and canonical "
                 "multi-table fences proven.\n";
    return true;
}

bool validate_sqlsel_dml_transaction(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 6> pairs{{
        {"SQLSEL-DML-S1", "SQLSEL-DML-O1"},
        {"SQLSEL-DML-S2", "SQLSEL-DML-O2"},
        {"SQLSEL-DML-S3", "SQLSEL-DML-O3"},
        {"SQLSEL-DML-S4", "SQLSEL-DML-O4"},
        {"SQLSEL-DML-S5", "SQLSEL-DML-O5"},
        {"SQLSEL-DML-S6", "SQLSEL-DML-O6"}
    }};
    static constexpr std::array<const char*, 12> required{{
        "DML_C1_autocommit_cursor_restored:.T.",
        "DML_C2_final_cursor_restored:.T.",
        "DML_W1_autocommit_wal_closed:.T.",
        "DML_W2_rollback_wal_closed:.T.",
        "DML_W3_commit_wal_closed:.T.",
        "DML_L1_caller_table_lock_preserved:.T.",
        // AIF-160, 2026-09-11. THIS SLOT HELD THE REFUSAL and the gate did its
        // job: pinning that sentence is what made the refusal unable to
        // disappear quietly, and it fired the day cross-table commit shipped.
        //
        // THE OBVIOUS REPOINTING WOULD HAVE BEEN USELESS. Inside a transaction
        // the second table's statement prints "staged N row(s) in the active
        // transaction" -- word for word what the FIRST table prints -- so an arm
        // pinned there reads green whether cross-table works or silently
        // collapses back to a single table. Nothing else in the transcript says
        // how many tables a transaction holds.
        //
        // So the engine grew a line only a GROUP can produce, and this is it.
        // It goes red if commit_sql_transaction ever stops routing through
        // commit_group, or routes through it with one member.
        "SQLSEL: 2 tables committed as ONE decision (group commit).",
        "SQLSEL: UPDATE refused -- ACTIVE: invalid logical for field.",
        // AIF-169 P3b: NULL is storable now, in a field declared NULL; SQLDML.NAME
        // is not, so the refusal stays and names the field.
        "SQLSEL: INSERT refused -- NAME: NULL cannot be stored in a field not declared NULL.",
        "SQLSEL: UPDATE refused -- value for 'NAME' exceeds its declared width 12.",
        "SQLSEL: UPDATE column 'NOSUCH' was not found.",
        "SQLSEL: DELETE without WHERE is refused."
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL DML ORACLE", pairs) ||
        !require_transcript_fragments(transcript, "SQLSEL DML ORACLE", required)) {
        return false;
    }
    const std::size_t begun = transcript_count(
        transcript, "SQLSEL: transaction begun; the first DML statement will take its table fence.");
    const std::size_t committed = transcript_count(transcript, "SQLSEL: transaction committed.");
    const std::size_t rolled_back = transcript_count(transcript, "SQLSEL: transaction rolled back.");
    const std::size_t autocommitted = transcript_count(
        transcript, "committed through table buffer + WAL.");
    // AIF-160, 2026-09-11: begin 3 -> 4 and commit 1 -> 2, because D5b added a
    // second explicit transaction -- the CROSS-TABLE COMMIT half. Rollback stays
    // 2 (D3 and D5) and autocommit stays 4; D5b commits explicitly and D6's
    // refusals print "transaction rolled back -- <reason>", which is a different
    // string and does not match the exact-text count above.
    //
    // THIS RATCHET EARNED ITS KEEP ON THE FIRST RUN. Every fragment check and
    // all six oracle pairs passed, and this line still reported FAIL -- got
    // 4/2/2/4 -- because a spec that grows a transaction must say so. A spec
    // whose statement mix can change without a number moving is a spec that can
    // quietly stop exercising what it claims to.
    if (begun != 4 || committed != 2 || rolled_back != 2 || autocommitted != 4) {
        std::cout << "SQLSEL DML ORACLE: FAIL -- expected transaction reports "
                     "begin=4, commit=2, rollback=2, autocommit=4; got "
                  << begun << '/' << committed << '/' << rolled_back << '/'
                  << autocommitted << ".\n";
        return false;
    }
    std::cout << "SQLSEL DML ORACLE: PASS -- " << pairs.size() << '/'
              << pairs.size() << " committed row sets equal SQLite; typed DML, "
                 "read-your-writes, rollback/commit, WAL cleanup, cursor/lock preservation, "
                 "and fail-closed boundaries proven.\n";
    return true;
}

bool validate_sqlsel_workspace_scope(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 4> pairs{{
        {"SQLSEL-WS-S1", "SQLSEL-WS-O1"},
        {"SQLSEL-WS-S2", "SQLSEL-WS-O2"},
        {"SQLSEL-WS-S3", "SQLSEL-WS-O3"},
        {"SQLSEL-WS-S4", "SQLSEL-WS-O4"}
    }};
    static constexpr std::array<const char*, 5> required{{
        "SQLWS_C1_A_parent_cursor_restored:.T.",
        "SQLWS_C2_A_child_cursor_restored:.T.",
        "SQLWS_C3_B_child_cursor_restored:.T.",
        "SQLWS_C4_B_parent_cursor_restored:.T.",
        "SQLSEL: UPDATE affected 1 row(s); committed through table buffer + WAL."
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLSEL WORKSPACE ORACLE", pairs) ||
        !require_transcript_fragments(transcript, "SQLSEL WORKSPACE ORACLE", required)) {
        return false;
    }
    const std::size_t fences = transcript_count(
        transcript, "SQLSEL: INNER JOIN read transaction -- table fence");
    if (fences != 2) {
        std::cout << "SQLSEL WORKSPACE ORACLE: FAIL -- expected 2 JOIN table fences, got "
                  << fences << ".\n";
        return false;
    }
    std::cout << "SQLSEL WORKSPACE ORACLE: PASS -- " << pairs.size() << '/'
              << pairs.size() << " row sets equal SQLite; duplicate table names resolve "
                 "inside the current workspace; JOIN/DML and cursors 4/4 proven.\n";
    return true;
}

bool validate_sqlmode_smoke(const std::string& transcript)
{
    static constexpr std::array<SqlselOraclePair, 2> pairs{{
        {"SQLMODE-SELECT-ALIAS", "SQLMODE-O1"},
        {"SQLMODE-CANONICAL", "SQLMODE-O2"}
    }};
    static constexpr std::array<const char*, 4> cursors{{
        "SQLMODE_C0_native_default_select:.T.",
        "SQLMODE_C1_sql_query_cursor_restored:.T.",
        "SQLMODE_C2_other_keeps_native_select:.T.",
        "SQLMODE_C3_native_select_restored:.T."
    }};
    static constexpr std::array<const char*, 2> refusals{{
        "SQL MODE: REL and SET RELATION are unavailable; use SQLSEL JOIN or SET MODE NATIVE.",
        "SQL MODE: REL and SET RELATION are unavailable; use SQLSEL JOIN or SET MODE NATIVE."
    }};
    static constexpr std::array<const char*, 1> expression_refusal{{
        "SQL MODE: expected a SQL command; native expression fallback is disabled. Use SQLSEL or SET MODE NATIVE."
    }};
    if (!validate_sqlsel_oracle_rows(transcript, "SQLMODE SMOKE", pairs) ||
        !require_exact_transcript_block(transcript, "SQLMODE SMOKE",
                                        "SQLMODE-REFUSALS", refusals) ||
        !require_exact_transcript_block(transcript, "SQLMODE SMOKE",
                                        "SQLMODE-EXPR-REFUSAL", expression_refusal) ||
        !require_transcript_fragments(transcript, "SQLMODE SMOKE", cursors)) {
        return false;
    }
    std::cout << "SQLMODE SMOKE: PASS -- SELECT alias and canonical SQLSEL 2/2 equal "
                 "SQLite; mode transitions, relation/expression blocks 3/3, and cursors 4/4 proven.\n";
    return true;
}

std::string evaldiff_predicate_from_line(const std::string& line)
{
    static const std::string marker = " predicate=\"";
    const std::size_t begin = line.find(marker);
    if (begin == std::string::npos || line.empty() || line.back() != '"') {
        return {};
    }

    const std::size_t first = begin + marker.size();
    const std::string encoded = line.substr(first, line.size() - first - 1);
    std::string predicate;
    predicate.reserve(encoded.size());
    for (std::size_t i = 0; i < encoded.size(); ++i) {
        if (encoded[i] == '\\' && i + 1 < encoded.size() &&
            (encoded[i + 1] == '\\' || encoded[i + 1] == '"')) {
            predicate.push_back(encoded[++i]);
        } else {
            predicate.push_back(encoded[i]);
        }
    }
    return predicate;
}

bool validate_evaldiff(const std::string& transcript)
{
    struct Expected {
        const char* predicate;
        const char* counts;
        bool failure;
    };
    static constexpr std::array<Expected, 22> expected{{
        {"CVAL = \"ALPHA\"", "1/3/0", false},
        {"CVAL = \"ALPHA       \"", "1/3/0", false},
        {"NVAL = 12.5", "1/3/0", false},
        {"LVAL = .T.", "2/2/0", false},
        {"EMPTY(CVAL)", "1/3/0", false},
        {"EMPTY(NVAL)", "2/2/0", false},
        {"NVAL >= 0 AND NVAL < 13", "2/2/0", false},
        {"NOT (NVAL < 0) AND (LVAL = .T. OR EMPTY(CVAL))", "2/2/0", false},
        {"DVAL = \"20240115\"", "1/3/0", false},
        {"DTOS(DVAL) = \"20240115\"", "1/3/0", false},
        {"DVAL = CTOD(\"01/15/2024\")", "1/3/0", false},
        {"ALLTRIM(CVAL) = \"ALPHA\"", "1/3/0", false},
        {"UPPER(CVAL) = \"ALPHA\"", "1/3/0", false},
        {"SUBSTR(CVAL, 1, 2) = \"AL\"", "1/3/0", false},
        {"ALLTRIM(CVAL) = \"ZZZZZ\"", "0/4/0", false},
        {"UPPER(\"ALPHA\") = \"ALPHA\"", "4/0/0", false},
        {"DELETED()", "1/3/0", false},
        {"NOSUCH = \"X\"", "0/0/4", true},
        {"NVAL = \"NOTNUM\"", "0/0/4", true},
        {"(CVAL = \"ALPHA\"", "0/0/4", true},
        {"NVAL = 12.5 GARBAGE", "0/0/4", true},
        {"NVAL = 12.5 AND", "0/0/4", true}
    }};

    std::vector<std::string> block;
    std::string error;
    if (!transcript_block(transcript, "EVALDIFF-P4.0A-BEGIN",
                          "EVALDIFF-P4.0A-END", block, error)) {
        std::cout << "EVALDIFF ORACLE: FAIL -- " << error << "\n";
        return false;
    }

    std::vector<std::string> results;
    for (const std::string& line : block) {
        if (line.rfind("EVALDIFF VERDICT-PARITY ", 0) == 0 ||
            line.rfind("EVALDIFF PARITY-ON-FAILURE ", 0) == 0 ||
            line.rfind("EVALDIFF DIFFERENCES ", 0) == 0) {
            results.push_back(line);
        }
    }
    if (results.size() != expected.size()) {
        std::cout << "EVALDIFF ORACLE: FAIL -- expected " << expected.size()
                  << " result lines, got " << results.size() << "\n";
        return false;
    }

    std::size_t verdicts = 0;
    std::size_t failures = 0;
    for (std::size_t i = 0; i < expected.size(); ++i) {
        const Expected& want = expected[i];
        const std::string& line = results[i];
        const std::string status = want.failure
            ? "EVALDIFF PARITY-ON-FAILURE "
            : "EVALDIFF VERDICT-PARITY ";
        const std::string agreement = want.failure
            ? "verdict_agreements=0 failure_parities=4"
            : "verdict_agreements=4 failure_parities=0";
        const std::string classic = std::string("classic[T/F/E]=") + want.counts;
        const std::string tuple = std::string("tuple[T/F/E]=") + want.counts;
        const std::string actual_predicate = evaldiff_predicate_from_line(line);

        if (line.rfind(status, 0) != 0 ||
            line.find("rows=4") == std::string::npos ||
            line.find(agreement) == std::string::npos ||
            line.find("divergences=0") == std::string::npos ||
            line.find(classic) == std::string::npos ||
            line.find(tuple) == std::string::npos ||
            actual_predicate != want.predicate) {
            std::cout << "EVALDIFF ORACLE: FAIL -- case " << (i + 1)
                      << " did not match the expected result\n"
                      << "  expected predicate: " << want.predicate << "\n"
                      << "  expected counts   : " << want.counts << "\n"
                      << "  actual             : " << line << "\n";
            return false;
        }
        if (want.failure) {
            ++failures;
        } else {
            ++verdicts;
        }
    }

    static constexpr std::array<const char*, 3> required{{
        "EVALDIFF_cursor_before:.T.",
        "EVALDIFF_cursor_after:.T.",
        "EVALDIFF FOR <predicate>"
    }};
    if (!require_transcript_fragments(transcript, "EVALDIFF ORACLE", required)) {
        return false;
    }

    std::cout << "EVALDIFF ORACLE: PASS -- " << expected.size() << '/'
              << expected.size() << " exact cases; verdict parity " << verdicts
              << "; failure parity " << failures << "; cursors 2/2.\n";
    return true;
}

// AIF-156 -- PRIMARY KEY POLICY.
//
// Nineteen graded markers, derived not declared: nine guards PKP_G1..G9 and
// ten arms PKP_T1..T10, contiguous. COUNT THEM. An errored marker in this
// language PRINTS NOTHING rather than going red, so a transcript with
// eighteen is a spec that lost a claim, not a spec that passed. (This block
// read fifteen/seven/eight until 2026-09-23, when G8, T9 and T10 arrived with
// the IMPORTSQL FILE gating; G9 followed the same day from the extended
// spec's first, red run -- its CREATEs had closed T9's fixture and the
// ratchet caught the blind arm pre-commit.)
//
// THE SPEC IS WRITTEN IN TWO HALVES AND THEY ARE GRADED DIFFERENTLY.
//
// PART A -- PKP_G1..G4 and PKP_T1..T3 -- is what x64base ALREADY DOES and it
// must be green: declaration, generation into a blank key under the writer's
// table lock, the reservation of a deleted row's key until PACK, the recall
// that proves the reservation mattered, and VALIDATE UNIQUE finding a duplicate
// in data that arrived dirty. If Part A reds, the policy work broke something
// that already worked.
//
// PART B -- PKP_T4..T10 -- is the ACCEPTANCE CRITERION for write-time refusal
// on the native REPLACE path, on SQLSEL INSERT and SQLSEL UPDATE, on the
// LEGACY bare INSERT and UPDATE verbs, and (2026-09-23) on IMPORTSQL FILE,
// whose pair also proves imported rows come out minted. Asserted as separate
// arms rather than one because each reaches the table by its own path and a
// fix wired into one is not evidence about the other.
// MEASURED 2026-09-06 ON BUILD Sep 05 2026 21:18:51: all three RED. A native
// REPLACE wrote a duplicate over a PRIMARY key and it survived a close and
// reopen; SQLSEL INSERT committed a second duplicate through the buffer and WAL.
//
// THIS VALIDATOR IS A RATCHET AND IT FAILS IN BOTH DIRECTIONS, which is the
// whole reason a permanently-red half is admissible at all. kPkAcceptanceExpected
// records how many Part B arms were green on the build this spec was last
// reviewed against. If the count RISES, enforcement arrived and somebody must
// bump the constant DELIBERATELY -- an acknowledgement, not an accident. If it
// FALLS, enforcement regressed and the suite says so. A spec that can only fail
// one way is half a spec; a red half that can never fail is DEF_FAMILY's mistake
// repeated -- markers with no grader, permanently green by construction.
//
// RE-MEASURED 2026-09-07 ON BUILD Sep 07 2026 08:41:32 (AIF-156, first
// enforcement increment): TWO of the three arms turned green and the ratchet
// fired exactly as designed -- the suite reported FAIL on a count of 2 against
// an expected 0, and that bump was the deliberate human acknowledgement it was
// asking for. PKP_T5 and PKP_T6 went green because SQLSEL INSERT and SQLSEL
// UPDATE both reach the table buffer through evaluate_store_expression, which
// calls validate_field_constraint_for_store.
//
// RE-MEASURED AGAIN 2026-09-07 ON BUILD Sep 07 2026 09:20:18: PKP_T4 green,
// 3 of 3, ratchet fired a second time in one day. Native REPLACE now writes
// through xbase::cli::replaceFieldStored(), the field-write funnel that was
// DECLARED IN include/xbase_cli.hpp ON 2026-07-30 AND NEVER DEFINED -- flagged
// that day as "a link error waiting for its first caller", found again by the
// header reachability gate on 2026-09-06 as an unreachable header, and built
// out here. REPLACE ... WITH NULL got a sibling entry point in the same funnel,
// because a null is intercepted before the value pipeline and a gate on the
// value path alone never saw it.
//
// FIVE OF FIVE IS NOT A PRIMARY KEY THAT IS ENFORCED, AND THIS IS THE MOST
// IMPORTANT SENTENCE NEXT TO THIS CONSTANT. Part B names five arms because five
// paths were measured in September 2026. It does not name CALCWRITE, BROWSE
// editing, RECORDVIEW editing, COPY, SORT or IMPORTSQL. REPLACE_MULTI was gated
// on 2026-09-07 and IS STILL UNASSERTED HERE: multirep_buffering_regression.dts
// was retired to _to_delete/ on 2026-09-04 and nothing replaced it, so that one
// is a fix with no arm and is named as such rather than counted -- all of which reach a field write by their own
// route, none of which this spec has ever asked about, and a crude count of
// which found roughly 86 candidate direct-write call sites across 21 files -- CORRECTED 2026-09-07 TO 28 SITES IN 19 FILES, 27 after CALCWRITE was routed. The 86 was a crude grep that counted comments, counted these very registry summaries (which discuss replaceFieldStored at length inside string literals), and counted name-keyed wrapper calls like w.set(\"ID\", ...) that are not field writes. tools/staging/check_field_write_callers.py is the measurement.
// This constant measures the arms that exist. The gap between "the arms are
// green" and "the key is enforced" is closed by a STATIC gate over the callers,
// not by another marker, because no runtime marker can enumerate call sites.
//
// RAISED 3 -> 5 ON 2026-09-07 (AIF-156, second increment), AND THE ARMS CAME
// WITH THE FIX RATHER THAN AFTER IT. PKP_T7 and PKP_T8 measure the LEGACY bare
// INSERT and UPDATE verbs -- cmd_sql_insert.cpp and cmd_sql_update.cpp,
// registered at shell_commands.cpp:458-459, a SECOND door onto the same tables
// that PKP_T5 and PKP_T6 never touched because those two measure SQLSEL, which
// is different files reached by a different registration. Three of three had
// read as an enforced key for a day and was not one.
//
// PKP_G6 AND PKP_G7 ARE PART OF THAT CHANGE AND ARE THE MORE INTERESTING HALF.
// T7 and T8 both read "refused" from a write NOT HAPPENING, and a verb that did
// nothing at all -- unregistered, unparsed, or a WHERE that matched no row --
// produces exactly the same reading. G6 proves the INSERT verb appends; G7
// proves the UPDATE verb's WHERE reaches record 3. Both write a NON-KEY field,
// so neither is a second measurement of the policy. This is PKP_G5's lesson
// arriving for the sixth recorded time in this tree, and the first time it was
// designed in rather than discovered afterwards.
//
// T7 ALSO ASKS WHETHER THE REFUSAL LEFT A BLANK ROW BEHIND, not merely whether
// the duplicate landed. The legacy INSERT appends first and writes second, so a
// gate placed before the field write rather than before appendBlank() would
// refuse the duplicate and still grow the table by one. That is why the arm
// reads LNAME = "EPS" (the row G6 left) instead of LNAME <> "DUP7": the weaker
// spelling calls a blank-row refusal a pass.
// BUMPED 5 -> 7 ON 2026-09-23, WITH THE ARMS IT COUNTS, IN THE SAME COMMIT.
// T9 and T10 are the IMPORTSQL FILE pair (owner ruling: identity is
// house-owned, meaning is data -- a source key is demoted to a data column,
// never imported into the house key, and the house key is minted at append).
// They are born green because the enforcement and the arms land together;
// the ratchet's job from here is to notice either of them going red.
constexpr int kPkAcceptanceExpected = 7;

// ---------------------------------------------------------------------------
// ODBC_DRIVER (AIF-177, 2026-12-07) -- A SECOND VALIDATOR THAT READS A FILE,
// on PKDURABLE's shape (below). The driver regression runs in a child
// PowerShell, tools/odbc_inspect/Invoke-OdbcRegression.ps1, whose stdout never
// passes through the routed capture; it writes a summary file instead, at the
// path clear_odbc_driver_summary() put in X64BASE_ODBC_REGRESSION_SUMMARY.
//
// Graded, in order: the spec reached and returned from the shell-out (G0/G1),
// the pre-clear sentinel (so the file was written by THIS run), then the file:
// a PASS line for EACH flavor and the final verdict line. A flavor line that is
// absent is a FAIL, never a skip -- one flavor quietly not running must not
// read green. The summary is echoed so the transcript carries the evidence.
std::filesystem::path odbc_driver_summary_path()
{
    return dottalk::paths::get_slot(dottalk::paths::Slot::TMP) / "odbc_regression_summary.txt";
}

bool validate_odbc_driver(const std::string& transcript)
{
    if (transcript.find("ODBCREG_G0_reached_the_shellout:.T.") == std::string::npos) {
        std::cout << "ODBC DRIVER: FAIL -- the spec did not reach the shell-out line.\n";
        return false;
    }
    if (transcript.find("ODBCREG_G1_shellout_returned:.T.") == std::string::npos) {
        std::cout << "ODBC DRIVER: FAIL -- the shell-out did not return. PowerShell or the "
                     "execution policy is the suspect, NOT the driver.\n";
        return false;
    }
    if (transcript.find("ODBC_DRIVER pre-clear -- the old summary is gone") == std::string::npos) {
        std::cout << "ODBC DRIVER: FAIL -- the pre-clear sentinel is absent, so a summary on "
                     "disk cannot be attributed to THIS run and is not graded.\n";
        return false;
    }
    const std::filesystem::path path = odbc_driver_summary_path();
    std::ifstream in(path);
    if (!in) {
        std::cout << "ODBC DRIVER: FAIL -- no summary at " << path.string() << ". The child "
                     "could not start (DOTTALK_ALLOW_HOST_COMMANDS=1? 64-bit PowerShell 7?) or "
                     "did not finish; nothing about the driver is claimed.\n";
        return false;
    }
    bool nolmdb = false, lmdb = false, verdict_seen = false, verdict_pass = false;
    std::string line;
    std::cout << "ODBC DRIVER: summary " << path.string() << "\n";
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("\xEF\xBB\xBF", 0) == 0) line.erase(0, 3);
        std::cout << "  " << line << "\n";
        if (line.rfind("FLAVOR nolmdb: PASS", 0) == 0) nolmdb = true;
        if (line.rfind("FLAVOR lmdb: PASS", 0) == 0) lmdb = true;
        if (line.rfind("ODBC_REGRESSION_VERDICT: ", 0) == 0) {
            verdict_seen = true;
            verdict_pass = (line == "ODBC_REGRESSION_VERDICT: PASS");
        }
    }
    if (!verdict_seen) {
        std::cout << "ODBC DRIVER: FAIL -- the summary has no verdict line (truncated).\n";
        return false;
    }
    if (!nolmdb || !lmdb) {
        std::cout << "ODBC DRIVER: FAIL -- " << (!nolmdb ? "nolmdb" : "lmdb")
                  << " did not pass or did not run; read its REPORT line above.\n";
        return false;
    }
    if (!verdict_pass) {
        std::cout << "ODBC DRIVER: FAIL -- the verdict line is not PASS.\n";
        return false;
    }
    std::cout << "ODBC DRIVER: PASS -- both flavors' gates passed.\n";
    return true;
}

// ---------------------------------------------------------------------------
// MOODLERO (AIF-197, 2026-12-12) -- the MOODLE read-only regression.
//
// The runner (lms_unmeasured_reason / LmsTestSiteBracket below) decides
// whether the spec can be measured at all and prepares the run; this grades the
// transcript. Graded, in order: the pre-clear sentinel (the tables were deleted
// before THIS run), the three no-network refusals, PROBE and PULL 5 of 5, then
// every MDLRO_ marker -- missing counted apart from red.
constexpr const char* kMoodleRoMarkers[] = {
    "MDLRO_G0_reached",
    "MDLRO_T1_site_one_row",
    "MDLRO_T2_site_user",
    "MDLRO_T3_site_funcs",
    "MDLRO_T4_course_lti101",
    "MDLRO_T5_assign_lab1",
    "MDLRO_T6_assign_max100",
    "MDLRO_T7_grade_row",
    "MDLRO_T8_grade_87",
    "MDLRO_T9_grade_site",
    "MDLRO_G1_finished",
};

bool validate_moodle_readonly(const std::string& transcript)
{
    if (transcript.find("MOODLERO pre-clear -- the old MDL tables are gone") == std::string::npos) {
        std::cout << "MOODLERO: FAIL -- the pre-clear sentinel is absent, so tables on disk "
                     "cannot be attributed to THIS run and are not graded.\n";
        return false;
    }
    struct Want { const char* text; const char* what; };
    const Want wants[] = {
        {"CALL: refused 'core_course_view_course'", "the _view_ CALL refusal"},
        {"SITE: only https sites are accepted", "the plain-http non-loopback SITE refusal"},
        {"TOKEN SET: refused -- a token typed on the command line", "the inline TOKEN SET refusal"},
        {"function(s) allowed", "a PROBE answer from the site"},
        {"PULL: 5 of 5 step(s) done", "PULL finishing all 5 steps"},
    };
    int failed = 0;
    for (const auto& w : wants) {
        if (transcript.find(w.text) == std::string::npos) {
            std::cout << "MOODLERO: FAIL -- no line for " << w.what << " (wanted: " << w.text << ")\n";
            ++failed;
        }
    }
    int green = 0, red = 0, missing = 0;
    for (const char* m : kMoodleRoMarkers) {
        const std::string t = std::string(m) + ":.T.";
        const std::string f = std::string(m) + ":.F.";
        if (transcript.find(t) != std::string::npos) { ++green; continue; }
        if (transcript.find(f) != std::string::npos) {
            ++red;
            std::cout << "MOODLERO: RED     " << m << "\n";
        } else {
            ++missing;
            std::cout << "MOODLERO: MISSING " << m << " (an error printed nothing)\n";
        }
    }
    const int total = static_cast<int>(sizeof(kMoodleRoMarkers) / sizeof(kMoodleRoMarkers[0]));
    std::cout << "MOODLERO: markers " << green << " of " << total << " green, " << red
              << " red, " << missing << " missing; " << failed << " required line(s) absent.\n";
    if (failed || red || missing) {
        std::cout << "MOODLERO: FAIL\n";
        return false;
    }
    std::cout << "MOODLERO: PASS -- refusals, PROBE, PULL and the table read-back all held.\n";
    return true;
}

// CANVASRO (AIF-198, 2026-12-13) -- the CANVAS read-only regression. Same shape
// as MOODLERO: pre-clear sentinel, three no-network refusals, PROBE and PULL 6
// of 6, then every CNVRO_ marker, missing counted apart from red. Only values
// the fixture server and the seeded canvas-lms sandbox share are graded.
constexpr const char* kCanvasRoMarkers[] = {
    "CNVRO_G0_reached",
    "CNVRO_T1_site_one_row",
    "CNVRO_T2_site_user",
    "CNVRO_T3_course_cnv101",
    "CNVRO_T4_course_score",
    "CNVRO_T5_assign_lab1",
    "CNVRO_T6_assign_points100",
    "CNVRO_T7_grade_lab1",
    "CNVRO_T8_grade_875",
    "CNVRO_T9_grade_site",
    "CNVRO_G1_finished",
};

bool validate_canvas_readonly(const std::string& transcript)
{
    if (transcript.find("CANVASRO pre-clear -- the old CNV tables are gone") == std::string::npos) {
        std::cout << "CANVASRO: FAIL -- the pre-clear sentinel is absent, so tables on disk "
                     "cannot be attributed to THIS run and are not graded.\n";
        return false;
    }
    struct Want { const char* text; const char* what; };
    const Want wants[] = {
        {"CALL: refused 'access_token'", "the access_token CALL refusal"},
        {"SITE: only https sites are accepted", "the plain-http non-loopback SITE refusal"},
        {"TOKEN SET: refused -- a token typed on the command line", "the inline TOKEN SET refusal"},
        {"PROBE: signed in as", "a PROBE answer from the site"},
        {"PULL: 6 of 6 step(s) done", "PULL finishing all 6 steps"},
    };
    int failed = 0;
    for (const auto& w : wants) {
        if (transcript.find(w.text) == std::string::npos) {
            std::cout << "CANVASRO: FAIL -- no line for " << w.what << " (wanted: " << w.text << ")\n";
            ++failed;
        }
    }
    int green = 0, red = 0, missing = 0;
    for (const char* m : kCanvasRoMarkers) {
        const std::string t = std::string(m) + ":.T.";
        const std::string f = std::string(m) + ":.F.";
        if (transcript.find(t) != std::string::npos) { ++green; continue; }
        if (transcript.find(f) != std::string::npos) {
            ++red;
            std::cout << "CANVASRO: RED     " << m << "\n";
        } else {
            ++missing;
            std::cout << "CANVASRO: MISSING " << m << " (an error printed nothing)\n";
        }
    }
    const int total = static_cast<int>(sizeof(kCanvasRoMarkers) / sizeof(kCanvasRoMarkers[0]));
    std::cout << "CANVASRO: markers " << green << " of " << total << " green, " << red
              << " red, " << missing << " missing; " << failed << " required line(s) absent.\n";
    if (failed || red || missing) {
        std::cout << "CANVASRO: FAIL\n";
        return false;
    }
    std::cout << "CANVASRO: PASS -- refusals, PROBE, PULL and the table read-back all held.\n";
    return true;
}

// PKDURABLE -- THE ONLY VALIDATOR IN THIS FILE THAT READS A FILE.
//
// Every other one grades a transcript, because every other spec's evidence is
// produced by the process doing the grading. This one cannot: the measurement
// happens in TWO CHILD PROCESSES launched by `!`, which is std::system(), so
// their stdout never passes through the stream the routed capture swaps. The
// children write their markers through SET ALTERNATE and this reads those
// captures off disk.
//
// A VALIDATOR CAN OPEN A FILE AND A MARKER CANNOT, and that asymmetry is the
// only reason a cross-process claim is assertable here at all.
//
// MISSING IS NOT RED AND BOTH ARE REPORTED SEPARATELY. An errored marker in
// this language PRINTS NOTHING rather than going red, so seven of eight green
// is a lost claim wearing a clean face -- the house COUNT THE MARKERS rule,
// applied to a file instead of a transcript.
//
// A GUARD FAILURE IS "UNPROVEN", NOT "FAIL". PKD_W3 proves the refusal fires
// in the DECLARING process; if it reds, enforcement is broken on this build
// entirely and run 2 says nothing about durability. Those are different
// findings with different fixes and must not be collapsed.
bool validate_pk_durability(const std::string& transcript)
{
    // The spec's own two markers. They claim only that the shell-out was
    // reached and returned; without them, absent captures cannot be told apart
    // from children that ran and wrote nothing.
    if (transcript.find("PKDUR_G0_reached_the_shellout:.T.") == std::string::npos) {
        std::cout << "PK DURABILITY: FAIL -- the spec did not reach the shell-out line.\n";
        return false;
    }
    if (transcript.find("PKDUR_G1_shellout_returned:.T.") == std::string::npos) {
        std::cout << "PK DURABILITY: FAIL -- the shell-out did not return. PowerShell, the "
                     "execution policy or the built runtime is the suspect, NOT the primary "
                     "key -- no durability claim is made either way.\n";
        return false;
    }

    // THE PRE-CLEAR MUST HAVE RUN *THIS TIME*, AND THIS CHECK EXISTS BECAUSE
    // ITS ABSENCE PRODUCED A FALSE GREEN AND ITS FIRST REPLACEMENT PRODUCED A
    // PERMANENT RED. See the note on clear_pk_durability_child_captures() for
    // both measurements.
    //
    // What makes this line usable where the launcher's own completion line was
    // not: it is printed by the PARENT process -- the one whose stdout the
    // routed capture swaps -- so it reaches this transcript. A child's stdout
    // never can.
    //
    // Its presence means both captures were confirmed ABSENT immediately before
    // the shell-out, so any capture read below was written by THIS run. Its
    // absence means either a stale capture could not be deleted, or this
    // validator was reached without the runner's pre-clear step; in both cases
    // the files on disk are unattributable and must not be graded.
    if (transcript.find("PKDURABLE pre-clear -- both child captures removed") ==
        std::string::npos) {
        std::cout << "PK DURABILITY: FAIL -- the pre-clear sentinel is absent, so the "
                     "captures on disk cannot be attributed to THIS run. Grading them "
                     "would risk reporting a measurement that did not happen.\n"
                     "  Either a stale capture could not be deleted -- a message above "
                     "names the file -- or this validator was reached without the "
                     "runner's pre-clear step.\n";
        return false;
    }

    // THE TMP SLOT, NOT A RELATIVE PATH. The first cut wrote "data/tmp/..."
    // and the children's captures were never found: the shell's working
    // directory IS the runtime data root, so that resolved to data/data/tmp.
    // The bug printed the SAME message a genuinely unrun measurement prints,
    // which is why it took a run to see -- and it is the reason the routed
    // capture a few lines up asks the slot rather than assuming a cwd. One
    // authority for where TMP is; this now shares it.
    const std::filesystem::path tmp_dir =
        dottalk::paths::get_slot(dottalk::paths::Slot::TMP);
    const std::filesystem::path run1_path = tmp_dir / "pkdur_run1.alt";
    const std::filesystem::path run2_path = tmp_dir / "pkdur_run2.alt";

    // AN EXPECTED VALUE, NOT "GREEN", AND THE DIFFERENCE IS LOAD-BEARING.
    // Two arms are SUPPOSED to print .F., so a validator that equates green
    // with correct would have to be lied to about them -- or, worse, would go
    // green on the day they flip.
    //   PKD_T3B is the complementary half of PKD_T3: both read EMPNO, one asks
    //   "= 3" and the other "= 0", and at most one can be right. It exists so
    //   the arm cannot be made unfalsifiable by writing down only the outcome
    //   its author expected. MEASURED 2026-09-08: a BLANK numeric field is not
    //   zero, so T3B reads .F. whether or not the key was minted.
    //   PKD_T4 tries to overwrite a minted primary key by hand. The refusal IS
    //   the policy -- a key is minted at creation and never edited -- so .F. is
    //   correct here and a green T4 would mean enforcement had been lost.
    //
    // PKD_G5 IS A CONTROL AND IT IS GRADED AS A GUARD. Nothing declares SID,
    // and generate/plan_sid_if_needed mints any field with that spelling. It
    // rides in the SAME ROW as PKD_T3, written by the SAME APPEND, so if it
    // contradicts, generation did not run at all in that process and T3 says
    // nothing. An earlier cut of this measurement had no such control, read
    // green, and proved only that the fixture's key field was named SID.
    struct Expect { int run; const char* name; bool guard; bool expect_true; };
    static constexpr std::array<Expect, 15> kExpect{{
        {1, "PKD_W1_first_key_is_1",                           true,  true},
        {1, "PKD_W5_undeclared_SID_minted_by_name",            true,  true},
        {1, "PKD_W2_second_key_is_2",                          true,  true},
        {1, "PKD_W3_refused_in_declaring_process",             true,  true},
        {1, "PKD_W4_row1_is_ALPHA",                            true,  true},
        {2, "PKD_G1_fixture_reopened",                         true,  true},
        {2, "PKD_G2_key_survived_as_1",                        true,  true},
        {2, "PKD_T1_primary_survived_restart",                 false, true},
        {2, "PKD_T2_still_1_after_reopen",                     false, true},
        {2, "PKD_G3_undeclared_append_parked_on_a_blank_row",  true,  true},
        {2, "PKD_G5_undeclared_SID_minted_by_name",            true,  true},
        {2, "PKD_T3_stamped_key_minted_without_a_declaration", false, true},
        {2, "PKD_T3B_stamped_key_left_at_zero",                false, false},
        {2, "PKD_T4_the_key_could_be_filled_by_hand",          false, false},
        {2, "PKD_G4_the_new_row_accepts_a_non_key_write",      true,  true}
    }};

    // A LOCAL READER, not slurp_capture_file. That helper is defined some three
    // hundred lines BELOW this function and C++ will not look forward for it --
    // the same declared-after-use error this session already made once, in
    // cmd_workspace.cpp. Kept local rather than hoisting the shared one,
    // because moving a function to satisfy a caller reorders a file for a
    // reason a later reader cannot see.
    const auto slurp = [](const std::filesystem::path& path) -> std::string {
        std::ifstream in(path, std::ios::binary);
        if (!in) return {};
        std::ostringstream ss;
        ss << in.rdbuf();
        return ss.str();
    };

    const std::string run1 = slurp(run1_path);
    const std::string run2 = slurp(run2_path);
    if (run1.empty() || run2.empty()) {
        std::cout << "  looked for: " << run1_path.string() << "\n"
                  << "  looked for: " << run2_path.string() << "\n";
        std::cout << "PK DURABILITY: FAIL -- a child capture is missing. The pre-clear "
                     "ran, so this is not a stale-evidence problem: the shell-out returned "
                     "but wrote no evidence. Treat it as an unrun measurement, not as a "
                     "passing one.\n"
                     "  MOST LIKELY: the host-command policy refused the shell-out. Look "
                     "for a BANG refusal above. `!` RETURNS NORMALLY AFTER A REFUSAL, so "
                     "PKDUR_G0 and PKDUR_G1 are both honestly green on a run where nothing "
                     "was launched -- absent captures are the only signal.\n"
                     "  DOTTALK_ALLOW_HOST_COMMANDS=1 must be set in the ENVIRONMENT before "
                     "the process starts. The identity grant alone is not enough, and the "
                     "env var does not travel with the repo.\n";
        return false;
    }

    int agreed = 0;
    int contradicted = 0;
    int missing = 0;
    bool guard_failed = false;

    for (const Expect& e : kExpect) {
        const std::string& text = (e.run == 1) ? run1 : run2;
        const std::string t = std::string(e.name) + ":.T.";
        const std::string f = std::string(e.name) + ":.F.";

        bool actual = false;
        if (text.find(t) != std::string::npos) {
            actual = true;
        } else if (text.find(f) != std::string::npos) {
            actual = false;
        } else {
            ++missing;
            std::cout << "  MISSING (printed nothing, which is not a pass): "
                      << e.name << "\n";
            continue;
        }

        if (actual == e.expect_true) {
            ++agreed;
        } else {
            ++contradicted;
            if (e.guard) guard_failed = true;
            std::cout << "  CONTRADICTED: " << e.name << " printed ."
                      << (actual ? 'T' : 'F') << ". and this spec expects ."
                      << (e.expect_true ? 'T' : 'F') << ".\n";
        }
    }

    if (missing > 0) {
        std::cout << "PK DURABILITY: FAIL -- " << missing
                  << " marker(s) did not print. An errored marker prints nothing rather "
                     "than going red; that is a lost claim, not a pass.\n";
        return false;
    }

    if (guard_failed) {
        std::cout << "PK DURABILITY: UNPROVEN -- a guard failed, so the arms say nothing "
                     "about durability. A contradicted PKD_W3 means enforcement is broken "
                     "on this build ENTIRELY, which is a different finding from a lost "
                     "declaration; a contradicted PKD_G5 means the undeclared SID "
                     "generator did not fire, so PKD_T3 is measuring the wrong thing.\n";
        return false;
    }

    if (contradicted > 0) {
        std::cout << "PK DURABILITY: FAIL -- an arm printed the opposite of what this spec "
                     "expects. Read the CONTRADICTED line above rather than assuming which "
                     "half broke:\n"
                     "  PKD_T1/T2 contradicted -- the declaration did NOT survive the "
                     "restart. A fresh process reopened the table, did not redeclare, and a "
                     "REPLACE overwrote the primary key (AIF-156).\n"
                     "  PKD_T3 contradicted -- a fresh process ENFORCES a key it will not "
                     "MINT. The appended row takes a blank primary key that the write funnel "
                     "then refuses to let anyone fill. That is generation reading the "
                     "process map while enforcement reads the stamped header.\n"
                     "  PKD_T4 contradicted -- a minted primary key was OVERWRITTEN by hand. "
                     "The refusal is the policy, so a green T4 is lost enforcement.\n";
        return false;
    }

    std::cout << "PK DURABILITY: PASS -- " << agreed
              << " of " << kExpect.size()
              << " markers agree with this spec across TWO PROCESSES (13 green and 2 "
                 "deliberately red). The designation was written by one process and both "
                 "HONOURED and ACTED ON by another -- refused on a write it must refuse, "
                 "and minted on an APPEND that declared nothing -- which is the one thing "
                 "a .dts cannot assert on its own.\n";
    return true;
}

bool validate_pk_policy(const std::string& transcript)
{
    static constexpr std::array<const char*, 12> partA{{
        "PKP_G1_declared_and_generated:.T.",
        "PKP_G2_second_key_is_2:.T.",
        "PKP_G3_third_key_is_3:.T.",
        "PKP_G4_parked_on_GAMMA:.T.",
        "PKP_T1_deleted_key_not_reused:.T.",
        "PKP_T2_recalled_row_keeps_its_key:.T.",
        "PKP_T3_dirty_duplicate_is_present:.T.",
        "PKP_G5_partB_fixture_is_open:.T.",
        // AIF-156 2026-09-07: the two verb guards. They are Part A because they
        // assert what the LEGACY INSERT and UPDATE verbs already do -- append a
        // row, reach a row through a WHERE -- and neither writes a key, so
        // neither is a second measurement of the policy. They exist because
        // T7 and T8 read "refused" from a write NOT HAPPENING, and a verb that
        // did nothing at all produces the same reading. That is PKP_G5's
        // lesson arriving for the sixth recorded time in this tree.
        "PKP_G6_legacy_insert_verb_appends:.T.",
        "PKP_G7_legacy_update_verb_reaches_the_row:.T.",
        // AIF-156 2026-09-23: the IMPORTSQL verb guard, G6's reason a third
        // time -- T9 reads "refused" from rows not appearing, and a verb that
        // failed to parse (or a missing fixture file) also appends nothing.
        "PKP_G8_import_verb_appends_unkeyed:.T.",
        // AIF-156 2026-09-23, SAME DAY, FROM A RED RUN: T9's fixture-open
        // guard. The first cut had none; its CREATEs closed PKPOL out of
        // area 1 (CREATE closes the current area before writing), the import
        // refused for the WRONG reason, T9 read .F., and this ratchet fired
        // pre-commit. PKP_G5's lesson, seventh recorded arrival.
        "PKP_G9_t9_fixture_is_open:.T."
    }};
    static constexpr std::array<const char*, 7> partBNames{{
        "PKP_T4_native_replace_refused:",
        "PKP_T5_sqlsel_insert_refused:",
        "PKP_T6_sqlsel_update_refused:",
        "PKP_T7_legacy_insert_refused:",
        "PKP_T8_legacy_update_refused:",
        // AIF-156 2026-09-23: the IMPORTSQL FILE pair. T9 -- an import whose
        // positional columns would land on the stamped key refuses BEFORE the
        // first row. T10 -- rows imported past the key come out MINTED, on a
        // key deliberately not named SID so the magic-name planner cannot
        // mint it by spelling alone.
        "PKP_T9_import_covering_key_refused:",
        "PKP_T10_import_rows_minted:"
    }};

    bool ok = true;

    for (const char* marker : partA) {
        if (transcript.find(marker) == std::string::npos) {
            std::cout << "PK POLICY: FAIL -- Part A marker missing or red: "
                      << marker << "\n";
            ok = false;
        }
    }

    // PKP_G5 IS A HARD GATE ON THE ACCEPTANCE COUNT, not just another guard.
    // The first run of this spec had no G5: Part A had closed PKPOL, `SELECT 1`
    // selected an area with no file, and T4/T5/T6 printed .F. because NOTHING
    // RAN. That is the value this spec expects today, so it passed -- the right
    // answer for the wrong reason, and a ratchet that could never fire. If the
    // Part B fixture is not open, the count is not evidence of anything.
    if (transcript.find("PKP_G5_partB_fixture_is_open:.T.") == std::string::npos) {
        std::cout << "PK POLICY: FAIL -- the Part B fixture was not open, so the "
                     "acceptance arms did not run. Their verdicts are UNPROVEN, not "
                     "red. A CLOSE followed by a SELECT is not an open.\n";
        return false;
    }

    int green = 0;
    for (const char* name : partBNames) {
        const std::string t = std::string(name) + ".T.";
        const std::string f = std::string(name) + ".F.";
        const bool sawT = transcript.find(t) != std::string::npos;
        const bool sawF = transcript.find(f) != std::string::npos;
        if (!sawT && !sawF) {
            std::cout << "PK POLICY: FAIL -- acceptance marker did not print at all: "
                      << name << " (an errored arm prints nothing; it did not pass)\n";
            ok = false;
            continue;
        }
        if (sawT) ++green;
    }

    if (green != kPkAcceptanceExpected) {
        std::cout << "PK POLICY: FAIL -- acceptance count changed: "
                  << green << " of 7 Part B arms green, expected "
                  << kPkAcceptanceExpected << ".\n";
        if (green > kPkAcceptanceExpected) {
            std::cout << "  Write-time enforcement APPEARS TO HAVE ARRIVED. That is the "
                         "good direction, and it is still a failure until a human bumps "
                         "kPkAcceptanceExpected to " << green
                      << " and says so in the commit. See AIF-156.\n";
        } else {
            std::cout << "  Write-time enforcement REGRESSED. A duplicate primary key can "
                         "now be written on a path that previously refused it.\n";
        }
        ok = false;
    }

    if (!ok) return false;

    // THREE STATES, NOT TWO. This line was binary until 2026-09-07 and it read
    // "write-time enforcement is NOT built yet" on a run whose own transcript,
    // four lines above, showed two refusals firing with a named reason. The
    // constant, the comment block and the registry summary had all been
    // updated; this string had not, and it is the one line a person actually
    // reads. A partial state needs its own sentence or it gets reported as the
    // state it left.
    const char* posture =
        (green == 7)
            ? "the six write paths THIS SPEC ASKS ABOUT refuse a write to a "
              "declared PRIMARY key -- native REPLACE, SQLSEL INSERT, SQLSEL "
              "UPDATE, the LEGACY bare INSERT and UPDATE verbs, and (as of "
              "2026-09-23) IMPORTSQL FILE, whose pair of arms also proves "
              "imported rows come out MINTED rather than blank. It still does "
              "not ask about COPY, SORT or the workspace writer, each of which "
              "reaches a field write by its own route (COPY and SORT carry the "
              "designation through carryPrimaryKey, asserted elsewhere); "
              "REPLACE_MULTI is gated as of 2026-09-07 and is UNASSERTED HERE "
              "because the multirep spec was retired on 2026-09-04 and nothing "
              "replaced it. Seven of seven is the arms that exist, NOT a key "
              "that is enforced; the static gate over the callers is what "
              "closes that gap."
        : (green == 0)
            ? "write-time enforcement is NOT built; this spec is the acceptance "
              "criterion for it, not a claim that it works."
            : "write-time enforcement is PARTIAL. The arms above name which "
              "paths refuse and which still write. Do not read this PASS as a "
              "working primary key -- it means the count matches what a human "
              "last acknowledged, no more.";

    std::cout << "PK POLICY: PASS -- Part A green (12 markers), acceptance "
              << green << " of 7 as expected. AIF-156: " << posture << "\n";
    return true;
}

// VARCHARRESET (2026-09-08). A ratchet over a defect that shipped SILENTLY and
// was found by a SECOND-ORDER symptom rather than by any arm: REGRESSION CURATED SUITE
// followed by an explicit REGRESSION PKPOLICY went red on four markers while
// PKPOLICY alone read 15 of 15. Nothing in the corpus asserted that closing a
// varchar table leaves its area clean, so nothing could see it.
//
// EVERY MARKER MUST BE GREEN, which is unusual in this file. PKPOLICY grades two
// halves differently because its Part B is an acceptance criterion still being
// built; there is no half of THIS that is allowed to be red. The engine either
// clears _null_layout in lockstep with _fields or it does not.
//
// THE GUARDS ARE CHECKED FIRST AND A FAILED GUARD RETURNS UNPROVEN, NOT FAIL.
// An arm reads "the write landed" from a field value, and a case that never
// executed reads IDENTICALLY to a case that executed and lost the write. That is
// PKP_G5's lesson, and it is designed in here rather than discovered later.
//
// EACH ARM CARRIES WHAT ITS RED MEANS, because the four cases differ by one
// property each and a future red should say WHICH property came back.
// INDEX_X64 v3 -- GRADED, AND THE GRADING IS HALF THE FIX.
//
// v2 was in_default_suite and RegressionValidator::None, and on the published
// tree it opened NOTHING: its fixture was DBF/SANDBOX/students.dbf and
// dbf/sandbox is a declared non-publish lane. Making the spec self-bootstrap
// stops it being hollow; making it GRADED stops it being silent. Both were
// needed and neither is sufficient.
//
// GUARDS AND ARMS ARE READ DIFFERENTLY, the VARCHARRESET shape: a red guard
// means the fixture or the attach broke and the arms beside it are measuring
// something other than what they name, so the result is UNPROVEN rather than
// FAIL. Only an arm can refute the index rule.
bool validate_index_x64_smoke(const std::string& transcript)
{
    static constexpr std::array<const char*, 3> guards{{
        "IX_G0_physical_first_row_is_ROW1:.T.",
        "IX_G1_physical_last_row_is_ROW6:.T.",
        "IX_G2_attached_with_no_tag_walks_physical:.T."
    }};

    struct Arm { const char* marker; const char* means; };
    static constexpr std::array<Arm, 7> arms{{
        {"IX_T1_tag_top_is_the_physically_last_row:.T.",
         "TOP under an active CDX tag did not follow the tag. This is the "
         "discriminator: the fixture's LNAME order is the exact REVERSE of its "
         "physical order, so a build that walks physical reads ROW1 here."},
        {"IX_T2_tag_bottom_is_the_physically_first_row:.T.",
         "BOTTOM under the tag did not follow it. Paired with T1 on purpose -- "
         "one end can be right by accident, both cannot."},
        {"IX_T3_seek_lands_on_the_row_the_key_names:.T.",
         "SEEK under the tag did not reach the row its key names. If T1 and T2 "
         "are green the ORDER is live and the LOOKUP is not, which is a "
         "narrower defect than either of them alone."},
        {"IX_T4_the_replace_landed_in_the_record:.T.",
         "a REPLACE of an indexed field did not reach the record AT ALL. This "
         "arm cannot fail for index reasons, so a red here is a write defect "
         "and voids T5 -- read them as a pair and in that order."},
        {"IX_T5_and_the_index_found_it_by_the_new_key:.T.",
         "THE WRITE LANDED (T4 green) AND THE INDEX DID NOT LEARN IT. Live CDX "
         "maintenance on a direct write is the claim under test, and DELETE's "
         "own contract hedges it as best-effort. A red HERE with T4 GREEN is a "
         "MEASUREMENT and is a finding about index maintenance -- it is NOT a "
         "broken fixture and must not be tuned away."},
        {"IX_T6_cleared_order_walks_physical_from_the_top:.T.",
         "SET ORDER TO 0 did not put the walk back on physical. The container "
         "is still steering after it was cleared, which is AIF-148's shape."},
        {"IX_T7_cleared_order_walks_physical_to_the_end:.T.",
         "the far end of the cleared order is wrong. Paired with T6 for the "
         "same reason T1 is paired with T2."}
    }};

    bool guards_ok = true;
    for (const char* g : guards) {
        if (transcript.find(g) == std::string::npos) {
            std::cout << "INDEX X64 SMOKE: guard missing or red: " << g << "\n";
            guards_ok = false;
        }
    }
    if (!guards_ok) {
        std::cout << "INDEX X64 SMOKE: UNPROVEN -- a guard failed, so the arms say\n"
                     "  NOTHING about the v64 index rule. A red IX_G0/G1 means the\n"
                     "  fixture was never written in the order this spec assumes; a red\n"
                     "  IX_G2 means attaching the container broke plain addressing, and\n"
                     "  every tag reading after it is about a cursor nobody trusts.\n";
        return false;
    }

    bool ok = true;
    for (const Arm& a : arms) {
        if (transcript.find(a.marker) == std::string::npos) {
            std::cout << "INDEX X64 SMOKE: FAIL -- " << a.marker << "\n"
                      << "  " << a.means << "\n";
            ok = false;
        }
    }
    if (!ok) return false;

    // COUNT THEM. An errored marker in this language PRINTS NOTHING rather than
    // going red, so ten present-and-true is a different claim from "no red was
    // seen" -- which is the whole reason this file keeps saying so.
    std::size_t printed = 0;
    std::size_t pos = 0;
    while ((pos = transcript.find("IX_", pos)) != std::string::npos) {
        ++printed;
        pos += 3;
    }
    if (printed < 10) {
        std::cout << "INDEX X64 SMOKE: FAIL -- only " << printed << " IX_ marker(s)\n"
                     "  reached the transcript and ten were declared. A marker that\n"
                     "  ERRORS prints nothing at all, so the missing ones are lost\n"
                     "  claims rather than silent passes.\n";
        return false;
    }

    std::cout << "INDEX X64 SMOKE: PASS -- 10 of 10. The fixture is self-built, so\n"
                 "  this reads the same on a fresh clone of main as it does here.\n"
                 "  Attached with no tag the walk is PHYSICAL; under the tag both ends\n"
                 "  invert; SEEK reaches the named row; a direct write to an indexed\n"
                 "  field is found again by its new key; and SET ORDER TO 0 puts the\n"
                 "  walk back.\n";
    return true;
}

bool validate_varchar_area_reset(const std::string& transcript)
{
    static constexpr std::array<const char*, 9> guards{{
        "VAR_G0_control_key_minted:.T.",
        "VAR_GA_intervening_live:.T.",
        "VAR_GA_arm_key_minted:.T.",
        "VAR_GB_intervening_live:.T.",
        "VAR_GB_arm_key_minted:.T.",
        "VAR_GC_intervening_live:.T.",
        "VAR_GC_arm_key_minted:.T.",
        "VAR_GD_intervening_live:.T.",
        "VAR_GD_arm_key_minted:.T."
    }};

    struct Arm { const char* marker; const char* means; };
    static constexpr std::array<Arm, 6> arms{{
        {"VAR_T0_control_write_landed:.T.",
         "the CONTROL is red, so this fixture is broken BEFORE any VFP table "
         "exists and no other marker here means anything. Read the spec, not "
         "the engine."},
        {"VAR_TA_shape_change_alone:.T.",
         "a MERE SHAPE CHANGE in a reused area loses a write. That is LARGER "
         "than the 2026-09-08 defect, which needed a varchar, and has nothing "
         "to do with VFP or with nulls."},
        {"VAR_TB_vfp_alone:.T.",
         "opening a VFP table poisons its area with NO varchar and NO null. "
         "Also wider than the original defect."},
        {"VAR_TC_varchar_alone:.T.",
         "THE 2026-09-08 DEFECT IS BACK. A closed VFP varchar table left its "
         "bit layout in the area, isVarlengthField_() answered from it, and "
         "storeFieldsToBuffer() wrote a length byte into the last byte of a "
         "plain C() field. Check that clearFields() AND DbArea::close() still "
         "reset _null_layout -- there are two teardown lists and the original "
         "bug was both of them skipping the same member."},
        {"VAR_TD_caught_shape:.T.",
         "the caught shape is broken again. If VAR_TC is GREEN and this is RED "
         "the difference is the NULL COLUMN DECLARATION and its hidden "
         "_NullFlags column, which is a NARROWER defect than the original."},
        {"VAR_TD_survived_reopen:.T.",
         "the write was correct in memory and WRONG ON DISK. That is the "
         "durable half of the corruption, and the reason this arm closes and "
         "reopens rather than trusting the buffer."}
    }};

    bool guards_ok = true;
    for (const char* g : guards) {
        if (transcript.find(g) == std::string::npos) {
            std::cout << "VARCHAR AREA RESET: guard missing or red: " << g << "\n";
            guards_ok = false;
        }
    }
    if (!guards_ok) {
        std::cout << "VARCHAR AREA RESET: UNPROVEN -- a guard failed, so the arms say "
                     "NOTHING about the defect. A red intervening_live means the "
                     "contaminating table never existed; a red arm_key_minted means the "
                     "arm's APPEND never ran. Either way the arms beside it are measuring "
                     "a case that did not happen, which is not the same as a case that "
                     "lost its write.\n";
        return false;
    }

    bool ok = true;
    for (const Arm& a : arms) {
        if (transcript.find(a.marker) == std::string::npos) {
            std::cout << "VARCHAR AREA RESET: FAIL -- " << a.marker << "\n    " 
                      << a.means << "\n";
            ok = false;
        }
    }
    if (!ok) return false;

    std::cout << "VARCHAR AREA RESET: PASS -- 15 of 15. Closing a VFP table with a "
                 "VARCHAR field leaves its area clean, measured in FOUR areas that differ "
                 "by ONE property each (shape, VFP-ness, the varchar, the null "
                 "declaration), plus a close-and-reopen proving the bytes on disk. THIS "
                 "IS NOT A CLAIM THAT _extras AND _null_flags ARE CLEARED ON CLOSE -- as "
                 "of 2026-09-08 they are NOT, and no marker here can see them.\n";
    return true;
}

// METAREPORT -- the reports that NAME a container, an env or an order.
//
// NOT ONE ASSERTION IN HERE IS A LITERAL PATH, and that is the design rather
// than a convenience. Absolute paths are machine-specific -- this tree already
// carries that debt in the PKDURABLE child scripts and it is recorded as a
// debt, not as a pattern to copy. Every path claim below is either an EQUALITY
// BETWEEN TWO VERBS' ANSWERS or a claim about an EXTENSION, so a clone on a
// different drive letter grades identically and a rename of the fixture does
// not touch this function.
//
// A MISSING BLOCK IS A FAILURE, never a skipped check. That is the house COUNT
// THE MARKERS rule applied to fences: a spec that quietly stops printing one of
// its eight blocks would otherwise pass while asserting seven things, which is
// exactly the shape an errored marker takes in the .dts language.
//
// PATHS ARE COMPARED CASE-INSENSITIVELY. These are Windows paths, two verbs may
// spell the same file with different case, and a case-only difference is not a
// defect. The ORIGINALS are printed on failure so a reader sees what actually
// came back rather than the folded form the comparison used.
bool metareport_block(const std::string& transcript,
                      const char* tag,
                      std::vector<std::string>& lines)
{
    std::string error;
    if (!transcript_block(transcript, std::string(tag) + "-BEGIN",
                          std::string(tag) + "-END", lines, error)) {
        std::cout << "METADATA REPORTS: FAIL -- " << error
                  << "\n  A MISSING BLOCK IS A LOST CLAIM, not a skipped check.\n";
        return false;
    }
    if (lines.empty()) {
        std::cout << "METADATA REPORTS: FAIL -- " << tag
                  << " fenced an EMPTY block: the verb inside it printed nothing.\n"
                     "  That is a different finding from a wrong answer and must not "
                     "be reported as one.\n";
        return false;
    }
    return true;
}

std::string metareport_line_with(const std::vector<std::string>& lines,
                                 const char* needle)
{
    for (const std::string& l : lines) {
        if (l.find(needle) != std::string::npos) return l;
    }
    return std::string();
}

// Everything after the FIRST colon, trimmed. Lifts the path out of
// "CDX file : <p>", "  LMDB env : <p>" and "  envdir: <p>" without this
// function caring which of the three spellings produced it. The drive letter's
// own colon is safe because only the first is consumed.
std::string metareport_value_after_colon(const std::string& line)
{
    const std::size_t c = line.find(':');
    if (c == std::string::npos) return std::string();
    return trim_copy(line.substr(c + 1));
}

bool metareport_paths_agree(const std::string& a, const std::string& b)
{
    return lower_copy(a) == lower_copy(b);
}

bool validate_metadata_reports(const std::string& transcript)
{
    std::vector<std::string> p1, p2, p3, p4, p5, p6, p7, p8;
    if (!metareport_block(transcript, "MR-P1", p1)) return false;
    if (!metareport_block(transcript, "MR-P2", p2)) return false;
    if (!metareport_block(transcript, "MR-P3", p3)) return false;
    if (!metareport_block(transcript, "MR-P4", p4)) return false;
    if (!metareport_block(transcript, "MR-P5", p5)) return false;
    if (!metareport_block(transcript, "MR-P6", p6)) return false;
    if (!metareport_block(transcript, "MR-P7", p7)) return false;
    if (!metareport_block(transcript, "MR-P8", p8)) return false;

    // ---- P1 / P2 -- CDX INFO names the ATTACHED container ------------------
    //
    // P1 IS A CONTROL AND IS NOT EVIDENCE. Both a fixed and a broken build
    // answer the same thing while the INDEXES slot still agrees with the
    // attachment; its only job is to supply the value P2 is measured against.
    const std::string ref_cdx =
        metareport_value_after_colon(metareport_line_with(p1, "CDX file"));
    const std::string moved_cdx =
        metareport_value_after_colon(metareport_line_with(p2, "CDX file"));

    if (ref_cdx.empty()) {
        std::cout << "METADATA REPORTS: UNPROVEN -- P1 control named no container, so "
                     "P2 has nothing to be measured against.\n"
                     "  Treat every arm below as unproven rather than failing.\n";
        return false;
    }
    if (moved_cdx.empty()) {
        std::cout << "METADATA REPORTS: FAIL -- P2 CDX INFO named no container at all "
                     "after the INDEXES slot moved.\n"
                     "  attached (P1 control): " << ref_cdx << "\n";
        return false;
    }
    if (!metareport_paths_agree(ref_cdx, moved_cdx)) {
        std::cout << "METADATA REPORTS: FAIL -- P2 CDX INFO followed the INDEXES SLOT "
                     "instead of the ATTACHED container.\n"
                     "  attached (P1 control): " << ref_cdx << "\n"
                     "  after the slot moved : " << moved_cdx << "\n"
                     "  default_cdx_path() in cmd_cdx.cpp is testing the wrong "
                     "container predicate, so the reuse branch never fires and the "
                     "verb re-resolves the STEM through whatever the session slot "
                     "now points at. Under R131 that is a report about one "
                     "workspace's tree for a table opened from another's.\n";
        return false;
    }

    // ---- P3 -- a CDX verb must never be handed a CNX -----------------------
    //
    // READ THE EXTENSION, NOT THE VERDICT. "file not found" is the CORRECT
    // answer in this block: the x32 tree has no .cdx. What is graded is that
    // the path the verb reasoned about ends .cdx and that no .cnx appears at
    // all. The old predicate fired on an attached .cnx and handed it back, so
    // the verb reported not-found on a file that exists.
    bool saw_cdx = false;
    bool saw_cnx = false;
    for (const std::string& l : p3) {
        const std::string low = lower_copy(l);
        if (low.find(".cdx") != std::string::npos) saw_cdx = true;
        if (low.find(".cnx") != std::string::npos) saw_cnx = true;
    }
    if (saw_cnx) {
        std::cout << "METADATA REPORTS: FAIL -- P3 a CDX verb was handed the attached "
                     "CNX.\n  block line(s) mentioning a .cnx:\n";
        for (const std::string& l : p3) {
            if (lower_copy(l).find(".cnx") != std::string::npos) {
                std::cout << "    " << l << "\n";
            }
        }
        std::cout << "  This is the MIRROR of the P2 defect and the half that bit "
                     "hardest: the verb reports not-found on a file that exists.\n";
        return false;
    }
    if (!saw_cdx) {
        std::cout << "METADATA REPORTS: FAIL -- P3 named neither a .cdx nor a .cnx, so "
                     "the block proves nothing in either direction.\n";
        return false;
    }

    // ---- P4 / P5 -- the echoed envdir is the env the BACKEND opens ---------
    //
    // P4 comes from SET INDEX, which nobody changed, and that is exactly what
    // makes it usable as the oracle. The two slots are different roots in this
    // run, so gluing ".d" onto the container path lands under INDEXES while the
    // backend opens what resolve_lmdb_env_for_cdx() returns, rooted at LMDB.
    const std::string ref_env =
        metareport_value_after_colon(metareport_line_with(p4, "LMDB env"));
    const std::string echoed_env =
        metareport_value_after_colon(metareport_line_with(p5, "envdir"));

    if (ref_env.empty()) {
        std::cout << "METADATA REPORTS: UNPROVEN -- P4 oracle printed no 'LMDB env' "
                     "line, so P5 has no reference value.\n";
        return false;
    }
    if (echoed_env.empty()) {
        std::cout << "METADATA REPORTS: FAIL -- P5 SET LMDB echoed no envdir at all.\n"
                     "  backend env (P4 oracle): " << ref_env << "\n";
        return false;
    }
    if (!metareport_paths_agree(ref_env, echoed_env)) {
        std::cout << "METADATA REPORTS: FAIL -- P5 SET LMDB echoed a directory the "
                     "engine never opens.\n"
                     "  backend env (P4 oracle): " << ref_env << "\n"
                     "  echoed by SET LMDB     : " << echoed_env << "\n"
                     "  The echoed path cannot be used to find, inspect or delete the "
                     "env that was just opened.\n";
        return false;
    }

    // ---- P6 / P7 -- AIF-148: an attached container is not an active order --
    const std::string lmdb_line = metareport_line_with(p6, "SET LMDB:");
    if (lmdb_line.empty()) {
        std::cout << "METADATA REPORTS: FAIL -- P6 bare SET LMDB printed no status "
                     "line.\n";
        return false;
    }
    if (lmdb_line.find("TAG '(none)'") == std::string::npos ||
        lmdb_line.find("(PHYSICAL)") == std::string::npos) {
        std::cout << "METADATA REPORTS: FAIL -- P6 bare SET LMDB reported an order over "
                     "a container with no tag selected.\n"
                     "  got: " << lmdb_line << "\n"
                     "  want TAG '(none)' and (PHYSICAL). hasOrder() answers IS A "
                     "CONTAINER ATTACHED; isNaturalOrder() answers WHICH ORDER THE "
                     "CURSOR FOLLOWS, and only the second belongs in that "
                     "parenthetical.\n";
        return false;
    }

    const std::string order_line = metareport_line_with(p7, "SET ORDER:");
    if (order_line.empty()) {
        std::cout << "METADATA REPORTS: FAIL -- P7 bare SET ORDER printed no status "
                     "line.\n";
        return false;
    }
    if (order_line.find("(PHYSICAL)") == std::string::npos) {
        std::cout << "METADATA REPORTS: FAIL -- P7 bare SET ORDER claimed a direction "
                     "for a table the navigation verbs walk in record order.\n"
                     "  got: " << order_line << "\n"
                     "  WORKSPACE OPEN attaches a .cdx and selects NO TAG, so this is "
                     "the state a great many sessions are actually in.\n";
        return false;
    }
    if (order_line.find("TAG") != std::string::npos) {
        std::cout << "METADATA REPORTS: FAIL -- P7 named a TAG where none was chosen.\n"
                     "  got: " << order_line << "\n";
        return false;
    }

    // ---- P8 -- the counterweight ------------------------------------------
    //
    // A change that forced PHYSICAL unconditionally would pass P6 and P7 and be
    // EXACTLY as wrong as the defect. This arm is the reason the fix cannot
    // overshoot, and it is asserted in the same run so the two readings cannot
    // both be accidents.
    const std::string tagged_line = metareport_line_with(p8, "SET ORDER:");
    if (tagged_line.empty()) {
        std::cout << "METADATA REPORTS: FAIL -- P8 counterweight printed no status "
                     "line.\n";
        return false;
    }
    if (tagged_line.find("TAG 'LNAME'") == std::string::npos ||
        tagged_line.find("(ASC)") == std::string::npos ||
        tagged_line.find("PHYSICAL") != std::string::npos) {
        std::cout << "METADATA REPORTS: FAIL -- P8 counterweight: a CHOSEN tag did not "
                     "bring a real direction back.\n"
                     "  got: " << tagged_line << "\n"
                     "  want TAG 'LNAME' and (ASC) and no PHYSICAL. If this arm reads "
                     "PHYSICAL beside P6 and P7, the repair overshot into "
                     "always-physical and is as wrong as the defect was.\n";
        return false;
    }

    std::cout << "METADATA REPORTS: PASS -- 8 of 8 blocks. CDX INFO names the ATTACHED "
                 "container and not the session INDEXES slot (P2, measured against the "
                 "P1 control after the slot MOVED); a CDX verb is never handed an "
                 "attached CNX (P3, graded on the EXTENSION -- not-found is the correct "
                 "answer there); SET LMDB echoes the env the backend opens, equal to "
                 "the one SET INDEX reports from code nobody changed (P5 against the P4 "
                 "oracle); and an attached container with no tag reads PHYSICAL on both "
                 "SET LMDB and SET ORDER (P6, P7) while a chosen tag still reads ASC "
                 "(P8, the counterweight against overshoot). NO LITERAL PATH IS "
                 "ASSERTED ANYWHERE -- every path claim is an equality between two "
                 "verbs or a claim about an extension. NOT CLAIMED: CDX INFO's per-tag "
                 "counts, which print root_off=0 recs=0 for every tag over a 200-row "
                 "table -- RESOLVED BY SOURCE 2026-09-22: honestly zero on disk (only "
                 "the NATIVE rebuild writes them; BUILDLMDB never writes the tag "
                 "directory back), and CDX INFO now says so with a pathless note this "
                 "validator deliberately never reads.\n";
    return true;
}

// ---------------------------------------------------------------------------
// THE ONE MESSAGE THAT MEANS "THE FILE IS NOT THERE", AND WHY IT IS ANCHORED
// TO THE START OF A LINE.
//
// MEASURED 2026-09-13 ON THE PUBLISHED TREE. INDEX_X64 is in the default suite
// and is ungraded, and on staging it opened NOTHING: its fixture
// DBF/SANDBOX/students.dbf lives in the development tree, dbf/sandbox is a
// declared non-publish lane, and the spec printed a page of refusals while the
// suite reported PASS. Staging's SANDBOX holds NINE entries against dev's ~120.
//
// MWXSHAKE PRINTS THE SAME WORDS ON PURPOSE, and that is the trap. Its
// shortfall arm proves WORKSPACE LOAD ... PARTIAL restores what survives, and
// its evidence reads:
//
//   ! AREA 0 (slot 1): open failed (DbArea: file does not exist: ...)
//
// A substring search for "file does not exist" turns that deliberate
// measurement red. THAT IS A CHECKER THAT CANNOT TELL AN INSTANCE OF A FAILURE
// FROM A CITATION OF ONE, which this tree has already recorded once as a
// finding and which would have been introduced here by the obvious
// implementation. The engine's own open failure BEGINS A LINE and capitalises
// the O; MWXSHAKE's sits mid-line and does not.
//
// IT IS A PHRASE MATCH ON AN ENGINE MESSAGE AND WOULD OTHERWISE GO STALE IN
// SILENCE -- reword the message and this reads green forever. FIXTUREDET is
// what stops that, and only because its positive case asks the ENGINE rather
// than a copy of the string kept in this file.
constexpr const char* kFixtureAbsentLine = "Open failed: file does not exist:";

bool transcript_has_absent_fixture(const std::string& transcript)
{
    const std::string needle(kFixtureAbsentLine);
    std::size_t pos = 0;
    while ((pos = transcript.find(needle, pos)) != std::string::npos) {
        if (pos == 0 || transcript[pos - 1] == '\n') return true;
        pos += needle.size();
    }
    return false;
}

// AIF-165. Marker-bearing specs used to print assertions the harness never read.
// The shared contract is intentionally exact: every declared marker must appear
// once, in order, and true. A missing marker, a duplicate, a renamed or unexpected
// marker, a false marker, or a reordered block is a failure.
template <std::size_t N>
bool validate_true_marker_contract(const std::string& transcript,
                                   const char* spec_name,
                                   const char* prefix,
                                   const std::array<const char*, N>& expected)
{
    std::vector<std::string> actual;
    std::istringstream in(transcript);
    std::string line;
    while (std::getline(in, line)) {
        line = clean_transcript_line(std::move(line));
        if (line.rfind(prefix, 0) != 0) continue;
        if (line.size() < 4) continue;
        const bool truth_marker =
            line.compare(line.size() - 4, 4, ":.T.") == 0 ||
            line.compare(line.size() - 4, 4, ":.F.") == 0;
        if (truth_marker) actual.push_back(std::move(line));
    }

    const std::string label = std::string("TRUE MARKERS ") + spec_name;
    if (actual.size() != expected.size()) {
        std::cout << label << ": FAIL -- expected " << expected.size()
                  << " marker line(s), got " << actual.size() << "\n";
        return false;
    }

    for (std::size_t i = 0; i < expected.size(); ++i) {
        const std::string wanted = std::string(expected[i]) + ":.T.";
        if (actual[i] != wanted) {
            std::cout << label << ": FAIL -- marker " << (i + 1)
                      << " mismatch\n"
                      << "  expected: " << wanted << "\n"
                      << "  actual  : " << actual[i] << "\n";
            return false;
        }
    }

    std::cout << label << ": PASS -- " << expected.size()
              << " exact marker(s), all true and in order.\n";
    return true;
}

bool validate_workspace_markers(const RegressionSpec& spec,
                                const std::string& transcript)
{
    const std::string name(spec.name);

    if (name == "WORKSPACE_SCOPE") {
        static constexpr std::array<const char*, 8> kExpected = {{
            "WS_G0_default_sentinel_written",
            "WS_G1_parent_sentinel_written",
            "WS_G2_child_sentinel_written",
            "WS_T1_scoped_close_spared_default",
            "WS_G3_child_reopened",
            "WS_T2_recursion_off_kept_child_open",
            "WS_T3_default_untouched_under_off",
            "WS_T4_close_all_released_the_file"
        }};
        return validate_true_marker_contract(transcript, spec.name, "WS_", kExpected);
    }
    if (name == "DTSCHEMA_READ") {
        static constexpr std::array<const char*, 10> kExpected = {{
            "DTR_T1_legacy_v1_loads",
            "DTR_T2_legacy_v2_loads",
            "DTR_T3_legacy_v3_loads",
            "DTR_T4_spelled_v2_loads",
            "DTR_T5_v4_definition_loads",
            "DTR_T6_v4_session_loads_unknown_field_ignored",
            "DTR_T7_legacy_v4_refused",
            "DTR_T8_v5_refused",
            "DTR_T9_v4_without_kind_refused",
            "DTR_T10_v4_unknown_kind_refused"
        }};
        return validate_true_marker_contract(transcript, spec.name, "DTR_", kExpected);
    }
    if (name == "WSMULTI") {
        static constexpr std::array<const char*, 11> kExpected = {{
            "WSM_G0_default_sentinel",
            "WSM_G1_alpha_sentinel",
            "WSM_G2_beta_sentinel",
            "WSM_G3_gamma_sentinel",
            "WSM_G4_share_open_in_alpha",
            "WSM_G5_share_open_in_beta",
            "WSM_T1_peer_survived_sibling_close",
            "WSM_T2_shared_file_survived_in_peer",
            "WSM_T3_default_untouched",
            "WSM_T4_child_file_released_and_reopenable",
            "WSM_T5_default_readable_after_switch_back"
        }};
        return validate_true_marker_contract(transcript, spec.name, "WSM_", kExpected);
    }
    if (name == "WSLADDER") {
        static constexpr std::array<const char*, 13> kExpected = {{
            "WSL_G4_default_sentinel_written",
            "WSL_G5_occupant_sentinel_written",
            "WSL_G0_live_row_located_by_name",
            "WSL_G1_located_row_is_live",
            "WSL_T1_birth_row_is_self_describing",
            "WSL_T2_birth_row_carries_no_payload",
            "WSL_T3_birth_row_is_the_chain_root",
            "WSL_G2_live_row_located_after_recreate",
            "WSL_T4_destroy_then_new_minted_a_fresh_id",
            "WSL_G3_retired_row_still_present",
            "WSL_T5_retired_row_is_superseded",
            "WSL_T6_default_survived_the_refusal",
            "WSL_T7_occupied_workspace_kept_its_area"
        }};
        return validate_true_marker_contract(transcript, spec.name, "WSL_", kExpected);
    }
    if (name == "RELSCOPE2") {
        static constexpr std::array<const char*, 5> kExpected = {{
            "RS_G0_child_fixture_written",
            "RS_G1_relation_live_before_the_act",
            "RS_T1_clear_all_spared_the_other_workspace",
            "RS_G2_other_workspace_relation_rebuilt",
            "RS_T2_scoped_close_spared_the_other_workspace"
        }};
        return validate_true_marker_contract(transcript, spec.name, "RS_", kExpected);
    }
    if (name == "MWXSHAKE") {
        static constexpr std::array<const char*, 48> kExpected = {{
            "MWX_G0a_fixture_A_parent_written",
            "MWX_G0b_fixture_A_shared_written",
            "MWX_G0c_fixture_B_parent_written",
            "MWX_G0d_fixture_B_shared_written",
            "MWX_G0e_child_table_written",
            "MWX_G1a_one_holds_its_area",
            "MWX_G1b_two_holds_its_area",
            "MWX_G1c_child_holds_its_area",
            "MWX_T1_open_as_named_the_workspace",
            "MWX_T2_reentry_left_the_open_table_alone",
            "MWX_T3_sibling_workspace_survived_a_scoped_close",
            "MWX_T4_recursion_off_left_the_nested_workspace_open",
            "MWX_T5_second_copy_opened_beside_the_first",
            "MWX_T6_destroy_refused_and_the_area_survived",
            "MWX_T7_default_refused_destruction_and_still_works",
            "MWX_T8_parent_with_a_child_refused_and_disk_intact",
            "MWX_G2_first_mint_wrote_a_birth_row",
            "MWX_T9_remint_after_destroy_is_a_fresh_identity",
            "MWX_T10_deleted_rows_are_still_on_disk",
            "MWX_T11_delete_did_not_lower_the_high_water_mark",
            "MWX_T12_purge_alias_still_reaches_the_verb",
            "MWX_T13_declared_workspace_kept_its_live_row",
            "MWX_G3_container_source_has_its_memo",
            "MWX_T14_session_survived_the_minidb_refusal",
            "MWX_T15_row_one_hydrated_from_the_memo",
            "MWX_T16_memo_value_survived_the_container",
            "MWX_T17_hydrated_table_is_writable",
            "MWX_T18_writeback_reached_the_real_disk",
            "MWX_T19_writeback_carried_the_post_hydration_write",
            "MWX_G4a_member_really_removed",
            "MWX_G4b_survivor_still_on_disk",
            "MWX_G5_healthy_session_standing",
            "MWX_T20_session_survived_the_shortfall_refusal",
            "MWX_T21_partial_restored_the_survivor",
            "MWX_T22_missing_index_did_not_refuse_the_load",
            "MWX_G6_order_is_live_before_the_save",
            "MWX_T25_set_order_survived_the_round_trip",
            "MWX_T26_and_the_far_end_of_the_order_too",
            "MWX_G7a_physical_first_is_ZULU_before_any_index",
            "MWX_G7b_physical_last_is_TANGO_before_any_index",
            "MWX_T27_self_built_cdx_orders_the_walk",
            "MWX_T28_and_the_far_end_of_the_built_order",
            "MWX_T31_addtag_refused_a_dead_tag_and_changed_nothing",
            "MWX_G7c_built_order_is_live_before_the_save",
            "MWX_T29_built_tag_survived_the_round_trip",
            "MWX_T30_far_end_after_the_built_round_trip",
            "MWX_T23_container_row_is_flagged_minidb",
            "MWX_T24_posture_row_is_flagged_dtshema"
        }};
        return validate_true_marker_contract(transcript, spec.name, "MWX_", kExpected);
    }
    if (name == "OPENJOIN") {
        static constexpr std::array<const char*, 7> kExpected = {{
            "OJC_G0_fixture_a_reads_AAA",
            "OJC_G1_fixture_b_reads_BBB",
            "OJC_G2_fixture_c_reads_CCC",
            "OJC_G3_the_open_landed_somewhere",
            "OJC_T1_opened_table_was_in_the_current_workspace",
            "OJC_T2_third_table_landed_past_both",
            "OJC_T3_AS_kept_the_open_out_of_the_current_workspace"
        }};
        return validate_true_marker_contract(transcript, spec.name, "OJC_", kExpected);
    }
    if (name == "WSENV") {
        static constexpr std::array<const char*, 9> kExpected = {{
            "RSE_G0_fixture_a_reads_AAA",
            "RSE_G1_fixture_b_reads_BBB",
            "RSE_G2_workspace_a_opened_its_own_table",
            "RSE_G3_workspace_b_opened_its_own_table",
            "RSE_T1_switch_restored_this_workspace_environment",
            "RSE_T2_switch_restores_the_other_way_too",
            "RSE_T3_in_clause_left_the_session_alone",
            "RSE_T4_in_clause_bound_the_named_workspace",
            "RSE_T5_explicit_binding_survived_the_switch"
        }};
        return validate_true_marker_contract(transcript, spec.name, "RSE_", kExpected);
    }

    std::cout << "WORKSPACE MARKERS " << spec.name
              << ": FAIL -- no marker contract registered for this spec.\n";
    return false;
}

bool transcript_has_clean_line_prefix(const std::string& transcript,
                                      const std::string& prefix)
{
    std::istringstream in(transcript);
    std::string line;
    while (std::getline(in, line)) {
        line = clean_transcript_line(std::move(line));
        if (line.rfind(prefix, 0) == 0) return true;
    }
    return false;
}

bool validate_nondestructive_smoke(const std::string& transcript)
{
    static constexpr std::array<const char*, 19> kRequired = {{
        "NONDESTRUCTIVE-SMOKE-BEGIN",
        "NONDESTRUCTIVE-S00", "NONDESTRUCTIVE-S01", "NONDESTRUCTIVE-S02",
        "NONDESTRUCTIVE-S03", "NONDESTRUCTIVE-S04", "NONDESTRUCTIVE-S05",
        "NONDESTRUCTIVE-S06", "NONDESTRUCTIVE-S07", "NONDESTRUCTIVE-S08",
        "NONDESTRUCTIVE-S09", "NONDESTRUCTIVE-S10", "NONDESTRUCTIVE-S11",
        "NONDESTRUCTIVE-S12", "NONDESTRUCTIVE-S13", "NONDESTRUCTIVE-S14",
        "NONDESTRUCTIVE-S15", "NONDESTRUCTIVE-S16",
        "NONDESTRUCTIVE-SMOKE-END"
    }};
    if (!require_transcript_fragments(transcript, "NONDESTRUCTIVE", kRequired)) {
        return false;
    }
    if (transcript_has_clean_line_prefix(transcript, "Unknown command:")) {
        std::cout << "NONDESTRUCTIVE: FAIL -- an exercised command was unknown.\n";
        return false;
    }
    std::cout << "NONDESTRUCTIVE: PASS -- all 17 sections reached completion and "
                 "no exercised command was unknown.\n";
    return true;
}

bool require_localized_usage_block(const std::string& transcript,
                                   const char* marker,
                                   const char* usage_label)
{
    std::vector<std::string> lines;
    std::string error;
    if (!transcript_block(transcript, std::string(marker) + "-BEGIN",
                          std::string(marker) + "-END", lines, error)) {
        std::cout << "LANGUAGE: FAIL -- " << error << "\n";
        return false;
    }
    const std::size_t count = static_cast<std::size_t>(std::count(
        lines.begin(), lines.end(), std::string(usage_label)));
    if (count != 18) {
        std::cout << "LANGUAGE: FAIL -- " << marker << " expected 18 exact '"
                  << usage_label << "' labels, got " << count << "\n";
        return false;
    }
    return true;
}

bool validate_language_shakedown(const std::string& transcript)
{
    static constexpr std::array<const char*, 1> kResult = {{"INDEXSEEK(): 0"}};
    static constexpr std::array<const char*, 3> kRequired = {{
        "Message catalog validation: green",
        "Message locale is en-US",
        "=== LANGUAGE SHAKEDOWN CANARY DONE ==="
    }};
    if (!require_localized_usage_block(transcript, "LANG-EN", "Usage:") ||
        !require_localized_usage_block(transcript, "LANG-ES", "Uso:") ||
        !require_localized_usage_block(transcript, "LANG-FR", "Utilisation :") ||
        !require_localized_usage_block(transcript, "LANG-DE", "Verwendung:") ||
        !require_localized_usage_block(transcript, "LANG-IT", "Uso:") ||
        !require_exact_transcript_block(transcript, "LANGUAGE", "LANG-RESULT", kResult) ||
        !require_transcript_fragments(transcript, "LANGUAGE", kRequired)) {
        return false;
    }
    if (transcript_has_clean_line_prefix(transcript, "Unknown command:")) {
        std::cout << "LANGUAGE: FAIL -- a localized USAGE command was unknown.\n";
        return false;
    }
    std::cout << "LANGUAGE: PASS -- 90 localized USAGE blocks, catalog green, "
                 "locale restored, and result payload stable.\n";
    return true;
}

bool validate_reljoin(const std::string& transcript)
{
    static constexpr std::array<const char*, 2> kT6 = {{
        "50000010 | W26ENGL170 | ENGL170 | Gonzalez", "OK"
    }};
    static constexpr std::array<const char*, 6> kT7 = {{
        "50000010 | W26ENGL170 | ENGL170 | Gonzalez",
        "50000010 | W26ENGL170 | ENGL170 | White",
        "50000010 | W26ENGL170 | ENGL170 | Gonzalez",
        "50000010 | W26ENGL170 | ENGL170 | White",
        "50000010 | W26ENGL290 | ENGL290 | Wilson", "OK"
    }};
    static constexpr std::array<const char*, 4> kT9 = {{
        "50000010 | W26ENGL170 | ENGL170 | Gonzalez",
        "50000010 | W26ENGL170 | ENGL170 | White",
        "50000010 | W26ENGL290 | ENGL290 | Wilson", "OK"
    }};
    // SEC is N(2,0), stored right-justified (" 6"). Since 2026-12-08 the
    // numeric codec reads N trimmed, so the projection shows "6", not " 6".
    static constexpr std::array<const char*, 6> kT10 = {{
        "50000010 | W26ENGL170 | ENGL170 | 6 | Gonzalez",
        "50000010 | W26ENGL170 | ENGL170 | 6 | White",
        "50000010 | W26ENGL170 | ENGL170 | 10 | Gonzalez",
        "50000010 | W26ENGL170 | ENGL170 | 10 | White",
        "50000010 | W26ENGL290 | ENGL290 | 5 | Wilson", "OK"
    }};
    static constexpr std::array<const char*, 3> kT11 = {{
        "50000010 | W26ENGL170 | ENGL170 | Gonzalez",
        "50000010 | W26ENGL170 | ENGL170 | White", "OK"
    }};
    static constexpr std::array<const char*, 6> kT12A = {{
        "50000010 | Clark | W26ENGL170 | 6 | Gonzalez",
        "50000010 | Clark | W26ENGL170 | 6 | White",
        "50000010 | Clark | W26ENGL170 | 10 | Gonzalez",
        "50000010 | Clark | W26ENGL170 | 10 | White",
        "50000010 | Clark | W26ENGL290 | 5 | Wilson", "OK"
    }};
    static constexpr std::array<const char*, 6> kT12B = {{
        "Relations (tree) rooted at: STUDENTS", "STUDENTS",
        "-> ENROLL ON SID  (matches: 2)",
        "-> CLASSES ON CLS_ID  (matches: 3)",
        "-> TASSIGN ON CLS_ID  (matches: 3)",
        "-> TEACHERS ON TID  (matches: 3)"
    }};
    static constexpr std::array<const char*, 2> kRequired = {{
        "Relations for parent: STUDENTS", "-> ENROLL  (matches: 2)"
    }};

    if (!require_exact_transcript_block(transcript, "RELJOIN", "RELJOIN-T6", kT6) ||
        !require_exact_transcript_block(transcript, "RELJOIN", "RELJOIN-T7", kT7) ||
        !require_exact_transcript_block(transcript, "RELJOIN", "RELJOIN-T8", kT7) ||
        !require_exact_transcript_block(transcript, "RELJOIN", "RELJOIN-T9", kT9) ||
        !require_exact_transcript_block(transcript, "RELJOIN", "RELJOIN-T10A", kT10) ||
        !require_exact_transcript_block(transcript, "RELJOIN", "RELJOIN-T10B", kT10) ||
        !require_exact_transcript_block(transcript, "RELJOIN", "RELJOIN-T11", kT11) ||
        !require_exact_transcript_block(transcript, "RELJOIN", "RELJOIN-T12A", kT12A) ||
        !require_exact_transcript_block(transcript, "RELJOIN", "RELJOIN-T12B", kT12B) ||
        !require_transcript_fragments(transcript, "RELJOIN", kRequired)) {
        return false;
    }
    std::cout << "RELJOIN: PASS -- nine exact result blocks cover ONE, JOIN/ENUM "
                 "parity, DISTINCT, LIMIT, projection, and relation-tree shape.\n";
    return true;
}

bool validate_remaining_default(const RegressionSpec& spec,
                                const std::string& transcript)
{
    const std::string name(spec.name);
    if (name == "NONDESTRUCTIVE") return validate_nondestructive_smoke(transcript);
    if (name == "LANGUAGE") return validate_language_shakedown(transcript);
    if (name == "RELJOIN") return validate_reljoin(transcript);

    if (name == "INDEX_X32") {
        static constexpr std::array<const char*, 14> kExpected = {{
            "IX32_G0_source_fixture_top_is_Taylor",
            "IX32_T1_physical_top_is_Taylor",
            "IX32_T2_physical_second_is_Martin",
            "IX32_T3_physical_bottom_is_Davis",
            "IX32_T4_lname_top_is_Anderson",
            "IX32_T5_seek_white_found_White",
            "IX32_T6_find_martin_found_Martin",
            "IX32_T7_major_top_is_ACCT",
            "IX32_G1_copy_preserved_physical_top",
            "IX32_T8_inx_top_is_Anderson",
            "IX32_T9_inx_skip_ten_is_Brown",
            "IX32_T10_ascending_top_is_Anderson",
            "IX32_T11_descending_top_is_Wilson",
            "IX32_T12_cleared_order_top_is_Taylor"
        }};
        return validate_true_marker_contract(transcript, spec.name, "IX32_", kExpected);
    }
    if (name == "X64_METRICS") {
        static constexpr std::array<const char*, 8> kExpected = {{
            "X64M_G0_mid_write_reached_first_field",
            "X64M_G1_mid_write_reached_last_field",
            "X64M_T1_mid_first_field_survived_reopen",
            "X64M_T2_mid_last_field_survived_reopen",
            "X64M_G2_high_write_reached_first_field",
            "X64M_G3_high_write_reached_last_field",
            "X64M_T3_high_first_field_survived_reopen",
            "X64M_T4_high_last_field_survived_reopen"
        }};
        return validate_true_marker_contract(transcript, spec.name, "X64M_", kExpected);
    }
    if (name == "DOTSCRIPT_EXPR") {
        static constexpr std::array<const char*, 16> kExpected = {{
            "VAR stored: n", "R1_var_scalar:.T.",
            "VAR stored: label", "R2_var_string_fn:.T.",
            "VAR stored: a", "R3_array_subscript:.T.",
            "R4_array_subscript_arith:.T.", "R5_var_case_insensitive:.T.",
            "VAR stored: m", "R6_array_nested_chained:.T.",
            "R7_array_display_expect_{array:3}:", "{array:3}",
            "R8_out_of_range_expect_error:",
            "FORMULA error: scalar evaluation failed -- in: $a[9]",
            "B1_if_true_literal:PASS", "B2_if_false_literal:PASS"
        }};
        std::vector<std::string> actual;
        std::string error;
        if (!transcript_block(transcript, "DOTSCRIPT-EXPR-REGRESSION-BEGIN",
                              "DOTSCRIPT-EXPR-REGRESSION-END", actual, error)) {
            std::cout << "DOTSCRIPT_EXPR: FAIL -- " << error << "\n";
            return false;
        }
        if (actual.size() != kExpected.size()) {
            std::cout << "DOTSCRIPT_EXPR: FAIL -- expected " << kExpected.size()
                      << " exact line(s), got " << actual.size() << "\n";
            return false;
        }
        for (std::size_t i = 0; i < kExpected.size(); ++i) {
            const bool measured_error_variant =
                i == 13 &&
                (actual[i] == "FORMULA error: scalar evaluation failed -- in: $a[9]" ||
                 actual[i] == "FORMULA error: unable to evaluate expression -- in: $a[9]");
            if (actual[i] != kExpected[i] && !measured_error_variant) {
                std::cout << "DOTSCRIPT_EXPR: FAIL -- line " << (i + 1)
                          << " mismatch\n"
                          << "  expected: " << kExpected[i] << "\n"
                          << "  actual  : " << actual[i] << "\n";
                return false;
            }
        }
        std::cout << "DOTSCRIPT_EXPR: PASS -- 16 lines exact; the out-of-range "
                     "arm emitted one of its two measured evaluator errors.\n";
        return true;
    }
    if (name == "DOTSCRIPT_PARITY") {
        static constexpr std::array<const char*, 5> kExpected = {{
            "VAR stored: pv", "PARITY_display_memvar_should_be_T:.T.",
            "PARITY_predicate_memvar:PASS", "VAR stored: pa",
            "PARITY_predicate_array_subscript:PASS"
        }};
        const bool ok = require_exact_transcript_block(
            transcript, "DOTSCRIPT_PARITY", "PREDICATE-MEMVAR-PARITY", kExpected);
        if (ok) {
            std::cout << "DOTSCRIPT_PARITY: PASS -- 5 exact lines.\n";
        }
        return ok;
    }
    if (name == "LEXING") {
        static constexpr std::array<const char*, 1> kExpected = {{"AFTER-COMMENT-LINES"}};
        const bool ok = require_exact_transcript_block(
            transcript, "LEXING", "COMMENT-REGRESSION", kExpected);
        if (ok) {
            std::cout << "LEXING: PASS -- the exact comment-handling block survived.\n";
        }
        return ok;
    }
    if (name == "USE_ARGS") {
        static constexpr std::array<const char*, 8> kExpected = {{
            "U_G0_sentinel_in_area_0",
            "U_T1_in_n_placed_elsewhere_and_did_not_move_me",
            "U_T2_table_is_in_the_named_area",
            "U_T3_in_free_did_not_move_me",
            "U_T4_in_free_grew_this_workspace_run",
            "U_T5_unknown_token_opened_nothing",
            "U_T6_out_of_range_in_opened_nothing",
            "U_T7_malformed_in_opened_nothing"
        }};
        return validate_true_marker_contract(transcript, spec.name, "U_", kExpected);
    }
    if (name == "NAME_AMBIG") {
        static constexpr std::array<const char*, 3> kExpected = {{
            "N_G0_first_instance_parked_on_record_2",
            "N_T1_first_name_still_reaches_the_first_holder",
            "N_T2_renamed_second_instance_is_addressable"
        }};
        static constexpr std::array<const char*, 2> kRequired = {{
            "USE: alias 'students' is held by area 0 in this workspace; this instance is named 'students2'.",
            "name ambiguity : 0 resolution(s)"
        }};
        const bool ok =
            validate_true_marker_contract(transcript, spec.name, "N_", kExpected) &&
            require_transcript_fragments(transcript, "NAME_AMBIG", kRequired);
        if (ok) {
            std::cout << "NAME_AMBIG: PASS -- markers, rename announcement, and "
                         "zero-resolution ledger all present.\n";
        }
        return ok;
    }
    if (name == "NAV_NATURAL") {
        static constexpr std::array<const char*, 12> kExpected = {{
            "NAV_G0_fixture_row1_written", "NAV_G1_park_moved_off_row1",
            "NAV_G2_park_reaches_last_row", "NAV_G3_addressing_survives_attach",
            "NAV_T1_top_reaches_first_physical", "NAV_T2_bottom_reaches_last_physical",
            "NAV_T3_skip_forward_moved_one_row", "NAV_T4_skip_backward_moved_one_row",
            "NAV_T5_go_top_reaches_first_physical", "NAV_T6_go_bottom_reaches_last_physical",
            "NAV_T7_tag_top_follows_the_tag", "NAV_T8_tag_bottom_follows_the_tag"
        }};
        return validate_true_marker_contract(transcript, spec.name, "NAV_", kExpected);
    }
    if (name == "NULLASSERT") {
        static constexpr std::array<const char*, 22> kExpected = {{
            "NL_G0_row1_is_the_untouched_control",
            "NL_G1_row2_is_blank_before_any_null_exists",
            "NL_G2_row3_holds_a_value_before_it_is_nulled",
            "NL_G3_row4_holds_a_value_before_it_is_nulled",
            "NL_G4_row5_holds_a_value_before_it_is_nulled",
            "NL_T1_isnull_finds_the_nulled_row_and_not_the_blank_one",
            "NL_T2_isnull_on_the_numeric_finds_the_row_whose_number_was_nulled",
            "NL_T3_nulling_id_left_vname_readable_in_the_same_row",
            "NL_T4_nulling_vname_left_the_neighbour_row_readable",
            "NL_T5_the_nulled_cell_reads_empty_by_value",
            "NL_T6_the_blank_cell_reads_empty_by_value_too",
            "NL_T7_nulling_vname_left_id_readable_in_the_same_row",
            "NL_T8_the_varchar_null_survived_close_and_reopen",
            "NL_T9_the_numeric_null_survived_close_and_reopen",
            "NL_T10_a_written_value_replaced_the_null",
            "NL_T11_with_row3_cleared_isnull_finds_row5_nulled_by_the_dotted_spelling",
            "NL_T12_the_cleared_bit_survived_close_and_reopen",
            "NL_T13_a_refused_null_left_the_non_nullable_value_intact",
            "NL_T14_a_refused_null_left_the_rest_of_the_bitmap_intact",
            "NL_T15_a_buffered_null_left_the_record_alone_until_commit",
            "NL_T16_commit_wrote_the_buffered_null_so_rec_1_is_the_first_null",
            "NL_P2_concatenated_isnull_probe"
        }};
        return validate_true_marker_contract(transcript, spec.name, "NL_", kExpected);
    }
    if (name == "X64NULLASSERT") {
        static constexpr std::array<const char*, 22> kExpected = {{
            "XN_G0_row1_is_the_untouched_control",
            "XN_G1_row2_name_is_blank_before_any_null_exists",
            "XN_G2_row3_holds_a_name_before_it_is_nulled",
            "XN_G3_row4_holds_an_id_before_it_is_nulled",
            "XN_G4_row5_holds_a_date_before_it_is_nulled",
            "XN_G5_row6_holds_f9_before_it_is_nulled",
            "XN_T1_isnull_finds_the_nulled_name_and_not_the_blank_one",
            "XN_T2_isnull_on_the_numeric_finds_the_row_whose_id_was_nulled",
            "XN_T3_isnull_on_the_date_finds_the_nulled_date_and_not_the_blank_one",
            "XN_T4_isnull_on_f9_finds_the_bit_in_the_second_byte",
            "XN_T5_nulling_f9_left_name_readable_in_the_same_row",
            "XN_T6_nulling_id_left_name_readable_in_the_same_row",
            "XN_T7_the_control_row_kept_its_values",
            "XN_T8_the_nulled_cell_reads_empty_by_value",
            "XN_T9_the_name_null_survived_close_and_reopen",
            "XN_T10_the_second_byte_null_survived_close_and_reopen",
            "XN_T11_a_written_value_replaced_the_null_and_survived_reopen",
            "XN_T12_the_cleared_bit_reads_not_null",
            "XN_T13_an_appended_row_is_blank_not_null",
            "XN_T14_refused_primary_on_a_null_field_generated_no_key",
            "XN_T15_primary_on_a_not_null_field_generates_the_next_key",
            "XN_T16_the_bitmap_survived_both_primary_requests"
        }};
        return validate_true_marker_contract(transcript, spec.name, "XN_", kExpected);
    }

    std::cout << "REMAINING DEFAULT " << spec.name
              << ": FAIL -- no validator contract registered for this spec.\n";
    return false;
}

// AIF-169: NULL in an INX key (owner 2026-11-29, after the marker line).
bool validate_null_inx(const RegressionSpec& spec, const std::string& transcript)
{
    static constexpr std::array<const char*, 19> kExpected = {{
        "NI_A1_2inx_top_is_the_first_null",
        "NI_A2_2inx_second_is_the_other_null",
        "NI_A3_2inx_blank_is_the_lowest_value_after_the_nulls",
        "NI_A4_2inx_alpha_follows_the_blank",
        "NI_A5_2inx_bottom_is_bravo",
        "NI_D1_desc_top_is_bravo",
        "NI_D2_desc_bottom_is_a_null",
        "NI_D3_desc_next_to_bottom_is_the_other_null",
        "NI_D4_desc_then_the_blank",
        "NI_B1_1inx_top_is_the_first_null",
        "NI_B2_1inx_second_is_the_other_null",
        "NI_B3_1inx_blank_is_the_lowest_value_after_the_nulls",
        "NI_B4_1inx_bottom_is_bravo",
        "NI_A6_reindex_top_is_still_rec2",
        "NI_A7_reindex_moved_the_new_null_to_second",
        "NI_A8_reindex_third_is_the_last_null",
        "NI_A9_reindex_first_value_is_alpha",
        "NI_O1_rebuilt_old_file_attaches_and_puts_a_null_first",
        "NI_O2_rebuilt_old_file_bottom_is_bravo"
    }};
    if (!validate_true_marker_contract(transcript, spec.name, "NI_", kExpected)) {
        return false;
    }
    // INDEXSEEK prints a number, not a marker: read the first INDEXSEEK()
    // line after each label.
    struct SeekCheck { const char* label; const char* want; };
    static constexpr std::array<SeekCheck, 4> kSeeks = {{
        {"NI_SEEK_2INX_BLANK", "INDEXSEEK(): 3"},
        {"NI_SEEK_2INX_ALPHA", "INDEXSEEK(): 4"},
        {"NI_SEEK_1INX_BLANK", "INDEXSEEK(): 3"},
        {"NI_SEEK_OLD", "INDEXSEEK(): 0"}
    }};
    for (const auto& c : kSeeks) {
        const std::size_t at = transcript.find(c.label);
        const std::size_t hit = (at == std::string::npos) ? at : transcript.find("INDEXSEEK(): ", at);
        const std::size_t eol = (hit == std::string::npos) ? hit : transcript.find_first_of("\r\n", hit);
        const std::string got = (hit == std::string::npos) ? std::string("(none)")
                              : transcript.substr(hit, (eol == std::string::npos ? transcript.size() : eol) - hit);
        if (got != c.want) {
            std::cout << "NULL_INX: FAIL -- after " << c.label << " expected '" << c.want
                      << "', got '" << got << "'\n";
            return false;
        }
    }
    static constexpr std::array<const char*, 3> kRefusals = {{
        "SET INDEX: refused -- ",
        "INDEXSEEK: refused -- ",
        "indexes nullable field NAME in the format before NULL keys; rebuild it with REINDEX or INDEX ON."
    }};
    if (!require_transcript_fragments(transcript, "NULL_INX", kRefusals)) {
        return false;
    }
    std::cout << "NULL_INX: PASS -- 19/19 markers, 3 INDEXSEEK results, both refusals.\n";
    return true;
}

// AIF-169 marker line (owner 2026-11-29): what a '?' marker can say.
bool validate_formula_markers(const RegressionSpec& spec, const std::string& transcript)
{
    static constexpr std::array<const char*, 12> kExpected = {{
        "FM_1_dotted_and",
        "FM_2_dotted_or",
        "FM_3_dotted_not",
        "FM_4_recno",
        "FM_5_reccount",
        "FM_6_isnull_on_the_null_row",
        "FM_7_isnull_on_the_blank_row_is_false",
        "FM_8_eof_on_an_empty_table",
        "FM_9_bof_on_an_empty_table",
        "FM_10_deleted_after_delete",
        "FM_11_logical_field",
        "FM_12_predicate_path_joins_text_and_logical"
    }};
    if (!validate_true_marker_contract(transcript, spec.name, "FM_", kExpected)) {
        return false;
    }
    static constexpr std::array<const char*, 1> kRefusal = {{
        "operator/operand type mismatch"
    }};
    if (!require_transcript_fragments(transcript, "FORMULA_MARKERS", kRefusal)) {
        return false;
    }
    std::cout << "FORMULA_MARKERS: PASS -- 12/12 markers, and text + number refused.\n";
    return true;
}

// AIF-169 P4: NULL in an index key (owner "go" 2026-11-29).
bool validate_null_index(const RegressionSpec& spec, const std::string& transcript)
{
    static constexpr std::array<const char*, 31> kExpected = {{
        "NX_L1_lmdb_top_is_the_first_null",
        "NX_L2_lmdb_top_reads_null",
        "NX_L3_lmdb_second_is_the_other_null",
        "NX_L4_lmdb_blank_is_the_lowest_value_after_the_nulls",
        "NX_L5_lmdb_bottom_is_bravo",
        "NX_L6_lmdb_desc_top_is_bravo",
        "NX_L7_lmdb_desc_bottom_is_a_null",
        "NX_L8_lmdb_seek_lands_on_alpha",
        "NX_L9_lmdb_blank_to_null_moved_the_row",
        "NX_L10_lmdb_null_to_value_is_found_by_seek",
        "NX_L11_lmdb_top_after_edits_is_rec3",
        "NX_L12_lmdb_rebuild_agrees_top",
        "NX_L13_lmdb_rebuild_agrees_second",
        "NX_C1_cnx_top_is_the_first_null",
        "NX_C2_cnx_top_reads_null",
        "NX_C3_cnx_second_is_the_other_null",
        "NX_C4_cnx_blank_follows_the_nulls",
        "NX_C5_cnx_bottom_is_bravo",
        "NX_C6_cnx_desc_bottom_is_a_null",
        "NX_C7_cnx_seek_lands_on_alpha",
        "NX_C8_cnx_blank_to_null_moved_the_row",
        "NX_C9_cnx_null_to_value_is_found_by_seek",
        "NX_C10_cnx_top_after_edits_is_rec3",
        "NX_C11_cnx_rebuild_agrees_top",
        "NX_C12_cnx_rebuild_agrees_second",
        "NX_N1_native_top_is_the_first_null",
        "NX_N2_native_second_is_the_other_null",
        "NX_N3_native_blank_follows_the_nulls",
        "NX_N4_native_bottom_is_bravo",
        "NX_N5_native_desc_bottom_is_a_null",
        "NX_N6_native_rebuild_keys_the_new_null"
    }};
    if (!validate_true_marker_contract(transcript, spec.name, "NX_", kExpected)) {
        return false;
    }
    std::cout << "NULL_INDEX: PASS -- 31/31 markers: LMDB CDX 13, CNX 12, native CDX 6.\n";
    return true;
}

// AIF-169 P2: NULL through every conversion (owner 2026-11-29).
bool validate_null_convert(const RegressionSpec& spec, const std::string& transcript)
{
    static constexpr std::array<const char*, 30> kExpected = {{
        "NC_T1_x64_to_x64_values_travel",
        "NC_T2_x64_to_x64_first_null_name_is_id2",
        "NC_T3_x64_to_x64_null_qty_on_id4",
        "NC_T4_x64_to_x64_blank_and_zero_stay_not_null",
        "NC_T5_x64_to_vfp_first_null_name_is_id2",
        "NC_T6_x64_to_vfp_null_qty_on_id4",
        "NC_T7_x64_to_vfp_blank_and_zero_stay_not_null",
        "NC_T8_vfp_to_x64_first_null_note_is_id2",
        "NC_T9_vfp_to_x64_blank_stays_not_null",
        "NC_T10_vfp_to_vfp_first_null_note_is_id2",
        "NC_T11_vfp_to_vfp_blank_stays_not_null",
        "NC_T12_fox26_copy_of_a_null_was_refused_and_wrote_nothing",
        "NC_T13_fox26_copy_without_null_was_allowed",
        "NC_T14_fieldmgr_rewrite_kept_null_name_on_id2",
        "NC_T15_fieldmgr_rewrite_kept_null_qty_on_id4",
        "NC_T16_fieldmgr_rewrite_blank_stays_not_null",
        "NC_T17_sort_of_x64_wrote_sorted_rows",
        "NC_T17B_sort_of_x64_kept_the_null_name_on_id2",
        "NC_T17C_sort_of_x64_first_null_qty_is_id4",
        "NC_T17D_sort_of_x64_blank_and_zero_stay_not_null",
        "NC_T17E_sort_of_vfp_wrote_sorted_rows",
        "NC_T17F_sort_of_vfp_kept_the_null_note_on_id2",
        "NC_T17G_plain_copy_kept_the_null_name_on_id2",
        "NC_T17H_plain_copy_kept_the_null_qty_on_id4",
        "NC_T17I_ddl_x64_declared_note_nullable_and_the_null_survived",
        "NC_T18_sort_without_the_null_fields_ran",
        "NC_T19_import_wrote_three_rows",
        "NC_T20_import_token_became_null_on_id2",
        "NC_T21_import_empty_cell_stays_blank",
        "NC_T22_import_of_a_null_into_a_not_null_field_wrote_nothing"
    }};
    // Each refusal names field and count (owner card 2026-11-29). Fragments,
    // not exact lines: the COPY and DDL prefixes are their commands' own.
    // 2026-11-29: SORT keeps a VFP or X64 source's format and carries NULL,
    // so its refusal is no longer reachable from this spec (NC_T17..T17F).
    static constexpr std::array<const char*, 4> kSaid = {{
        "NAME (1 NULL cell), QTY (2 NULL cells): a FOXPRO 2.6 table cannot store NULL. Nothing was written.",
        "the source declares NULL fields but holds no NULL; the target cannot declare NULL, so the declaration is dropped.",
        "NAME (1 NULL cell): NULL cannot be stored in a field not declared NULL. Nothing was imported.",
        "field 'NOTE' is declared nullable, but a MSDOS/DBASE table cannot store NULL"
    }};
    if (!validate_true_marker_contract(transcript, spec.name, "NC_", kExpected) ||
        !require_transcript_fragments(transcript, spec.name, kSaid)) {
        return false;
    }
    std::cout << "NULL_CONVERT: PASS -- 30/30 markers read from disk after a reopen; "
                 "refusals and the dropped-declaration note 4/4.\n";
    return true;
}

// ---------------------------------------------------------------------------
// OI-051: the two owner-session identity specs. The harness only reaches these
// with an authenticated owner principal (requires_owner_session), so an owner-
// gate refusal here is a FAILURE, not an unrun measurement: the precheck said
// the owner was present and the engine refused them anyway.
// ---------------------------------------------------------------------------

// Each fragment must appear, in this order, each after the previous one.
template <std::size_t N>
bool require_ordered_fragments(const std::string& transcript,
                               const char* label,
                               const std::array<const char*, N>& ordered)
{
    std::size_t from = 0;
    for (std::size_t i = 0; i < N; ++i) {
        const std::size_t at = transcript.find(ordered[i], from);
        if (at == std::string::npos) {
            std::cout << label << ": FAIL -- step " << (i + 1) << " of " << N
                      << " missing (or out of order): " << ordered[i] << "\n";
            return false;
        }
        from = at + std::char_traits<char>::length(ordered[i]);
    }
    return true;
}

bool identity_owner_gate_refused(const std::string& transcript, const char* label)
{
    if (transcript.find("requires an authenticated owner") == std::string::npos) return false;
    std::cout << label << ": FAIL -- an owner-only verb refused with the owner gate although\n"
                 "  the harness confirmed an authenticated owner principal before the run.\n";
    return true;
}

bool validate_identity_persist(const std::string& transcript)
{
    static constexpr const char* kLabel = "IDENTITY_PERSIST";
    if (identity_owner_gate_refused(transcript, kLabel)) return false;
    static constexpr std::array<const char*, 4> kOrdered = {{
        "USER SAVE: wrote identity catalog to",
        "USER SAVE: refused: takes no path",
        "USER VERIFY: PASS",
        "USER VERIFY: refused: takes no path"
    }};
    if (!require_ordered_fragments(transcript, kLabel, kOrdered)) return false;

    // "decisions A/B agree": all of them, and more than none. A round-trip that
    // compared zero decisions proved nothing about authorize().
    const std::string key = "decisions ";
    const std::size_t at = transcript.find(key, transcript.find("USER VERIFY: PASS"));
    long agree = -1, total = -1;
    if (at != std::string::npos) {
        std::istringstream in(transcript.substr(at + key.size()));
        char slash = 0;
        in >> agree >> slash >> total;
        if (!in || slash != '/') { agree = -1; total = -1; }
    }
    if (total <= 0 || agree != total) {
        std::cout << kLabel << ": FAIL -- USER VERIFY did not report N/N agreeing decisions "
                     "with N > 0 (read " << agree << "/" << total << ").\n";
        return false;
    }
    std::cout << kLabel << ": PASS -- owner SAVE wrote the catalog home, VERIFY round-tripped "
              << agree << "/" << total << " decisions, and both path arguments were refused.\n";
    return true;
}

bool validate_identity_accept(const std::string& transcript)
{
    static constexpr const char* kLabel = "IDENTITY_ACCEPT";
    if (identity_owner_gate_refused(transcript, kLabel)) return false;
    static constexpr std::array<const char*, 4> kOrdered = {{
        "USER CAN git.commit FOR member.ai.regbot : DENY",
        "USER CAN git.commit FOR member.ai.regbot : ALLOW",
        "USER CAN git.commit FOR member.ai.regbot : DENY",
        "USER DELETE: removed member 'member.ai.regbot'"
    }};
    if (!require_ordered_fragments(transcript, kLabel, kOrdered)) return false;
    std::cout << kLabel << ": PASS -- DENY, owner GRANT -> ALLOW, UNGRANT -> DENY, and the "
                 "throwaway member was removed.\n";
    return true;
}

// SCOPE_NAV (2026-12-06): LOCATE / CONTINUE / LIST NEXT / INDEX ON on x64.
bool validate_scope_nav(const RegressionSpec& spec, const std::string& transcript)
{
    static constexpr std::array<const char*, 9> kExpected = {{
        "SN_C1_locate_lands_on_rec1",
        "SN_C2_plain_continue_reaches_rec3",
        "SN_C3_plain_continue_reaches_rec4",
        "SN_C4_continue_for_unquoted_literal",
        "SN_X1_index_on_set_the_lname_order",
        "SN_O1_locate_first_in_lname_order_is_baker",
        "SN_O2_continue_in_order_is_martin",
        "SN_O3_continue_in_order_is_zeke",
        "SN_X2_second_tag_desc_top_is_martin"
    }};
    if (!validate_true_marker_contract(transcript, spec.name, "SN_", kExpected)) {
        return false;
    }
    static constexpr std::array<const char*, 8> kText = {{
        "SN_T.cdx' TAG 'LNAME' (ASC)",
        "2 record(s) listed (NEXT 2).",
        "2 record(s) listed (NEXT 3).",
        "(tag=LNAME) listed (NEXT 2).",
        "LIST: NEXT needs a record count",
        "INDEX: on an x64 table the index is a CDX tag",
        "2INX is an INX file format",
        "INDEX: written: sn_v_name.inx"
    }};
    if (!require_transcript_fragments(transcript, "SCOPE_NAV", kText)) {
        return false;
    }
    // INDEX STATUS used to print the INDEX ON usage block; no arm here may.
    if (transcript.find("Usage: INDEX ON") != std::string::npos) {
        std::cout << "SCOPE_NAV: FAIL -- an INDEX line printed the INDEX ON usage block.\n";
        return false;
    }
    // A .inx must never be written for the x64 table: the refusal arms would
    // still pass if INDEX ON printed its refusal AND wrote the file anyway.
    if (transcript.find("INDEX: written: LNAME.inx") != std::string::npos ||
        transcript.find("INDEX: written: NAMES.inx") != std::string::npos ||
        transcript.find("INDEX: written: GPA.inx") != std::string::npos) {
        std::cout << "SCOPE_NAV: FAIL -- INDEX ON wrote an .inx for the x64 table.\n";
        return false;
    }
    std::cout << "SCOPE_NAV: PASS -- 9/9 markers, three LIST NEXT summaries, the\n"
                 "  NEXT refusal, both x64 INDEX ON refusals, INDEX STATUS, no x64 .inx, and the\n"
                 "  classic table still writing its .inx.\n";
    return true;
}

// FOR_DOLLAR_LIST (2026-12-15 PT): the $ operator, unknown characters refuse,
// LIST FIELDS and LIST's refusal of words it does not know.
//
// A LIST block ends with the `Cursor:` status line, which names the work area
// and is not what this spec is about, so it is set aside before the exact
// comparison; every other line, the header included, must match. The header
// is what proves the projection: rows alone cannot tell one column from two.
template <std::size_t N>
bool require_list_block(const std::string& transcript,
                        const char* marker,
                        const std::array<const char*, N>& expected)
{
    std::vector<std::string> raw;
    std::string error;
    if (!transcript_block(transcript, std::string(marker) + "-BEGIN",
                          std::string(marker) + "-END", raw, error)) {
        std::cout << "FOR_DOLLAR_LIST: FAIL -- " << error << "\n";
        return false;
    }
    std::vector<std::string> actual;
    for (auto& l : raw) {
        if (l.rfind("Cursor:", 0) != 0) actual.push_back(std::move(l));
    }
    if (actual.size() != expected.size()) {
        std::cout << "FOR_DOLLAR_LIST: FAIL -- " << marker << " expected "
                  << expected.size() << " line(s), got " << actual.size() << "\n";
        for (const auto& l : actual) std::cout << "  got: " << l << "\n";
        return false;
    }
    for (std::size_t i = 0; i < N; ++i) {
        if (actual[i] != expected[i]) {
            std::cout << "FOR_DOLLAR_LIST: FAIL -- " << marker << " line " << (i + 1)
                      << " mismatch\n  expected: " << expected[i]
                      << "\n  actual  : " << actual[i] << "\n";
            return false;
        }
    }
    return true;
}

bool validate_for_dollar_list(const RegressionSpec& spec, const std::string& transcript)
{
    const char* L = "FOR_DOLLAR_LIST";
    static constexpr std::array<const char*, 1> c1{{"1"}};
    static constexpr std::array<const char*, 1> c2{{"2"}};
    static constexpr std::array<const char*, 1> c3{{"0"}};
    static constexpr std::array<const char*, 1> c4{{"3"}};
    static constexpr std::array<const char*, 1> c5{{"1"}};
    static constexpr std::array<const char*, 1> c6{{
        "COUNT FOR error: unexpected character '@' in expression - refusing."}};
    if (!require_exact_transcript_block(transcript, L, "FDL-C1", c1) ||
        !require_exact_transcript_block(transcript, L, "FDL-C2", c2) ||
        !require_exact_transcript_block(transcript, L, "FDL-C3", c3) ||
        !require_exact_transcript_block(transcript, L, "FDL-C4", c4) ||
        !require_exact_transcript_block(transcript, L, "FDL-C5", c5) ||
        !require_exact_transcript_block(transcript, L, "FDL-C6", c6)) {
        return false;
    }

    static constexpr std::array<const char*, 4> kMarkers = {{
        "FDL_M1_locate_dollar_is_case_sensitive",
        "FDL_M2_dollar_in_print",
        "FDL_M3_dollar_absent",
        "FDL_M4_at_empty_is_zero"
    }};
    if (!validate_true_marker_contract(transcript, spec.name, "FDL_", kMarkers)) {
        return false;
    }

    static constexpr std::array<const char*, 3> l0{{
        "TOPICKEY     TXT",
        "1 DOT|PACK     PACK is implemented here",
        "1 record(s) listed."}};
    static constexpr std::array<const char*, 4> l1{{
        "TOPICKEY",
        "1 DOT|PACK",
        "3 DOT|PACK",
        "2 record(s) listed."}};
    static constexpr std::array<const char*, 3> l2{{
        "TXT                            TOPICKEY",
        "4 not yet                        DOT|COUNT",
        "1 record(s) listed."}};
    static constexpr std::array<const char*, 1> l3{{
        "LIST: unrecognized word: 'NOSUCH' (not a LIST clause or a field of this table) - refusing. See LIST USAGE."}};
    static constexpr std::array<const char*, 1> l4{{
        "LIST FIELDS: unknown field 'NOSUCH' - refusing."}};
    static constexpr std::array<const char*, 1> l5{{
        "LIST: WHILE is not supported yet; use FOR: 'WHILE' - refusing. See LIST USAGE."}};
    static constexpr std::array<const char*, 1> l6{{
        "; LIST FOR error: unexpected character '@' in expression - refusing."}};
    if (!require_list_block(transcript, "FDL-L0", l0) ||
        !require_list_block(transcript, "FDL-L1", l1) ||
        !require_list_block(transcript, "FDL-L2", l2) ||
        !require_list_block(transcript, "FDL-L3", l3) ||
        !require_list_block(transcript, "FDL-L4", l4) ||
        !require_list_block(transcript, "FDL-L5", l5) ||
        !require_list_block(transcript, "FDL-L6", l6)) {
        return false;
    }

    std::cout << "FOR_DOLLAR_LIST: PASS -- $ counts and lists the VFP way (6/6 COUNT\n"
                 "  blocks, 4/4 markers), an unknown character refuses, LIST FIELDS and\n"
                 "  LIST <f1>, <f2> project with FOR applied, and LIST refuses unknown words.\n";
    return true;
}

// COUNT_EVAL_REFUSE (2026-12-15 PT): a predicate COUNT cannot evaluate refuses.
bool validate_count_eval_refuse(const std::string& transcript)
{
    const char* L = "COUNT_EVAL_REFUSE";
    static constexpr std::array<const char*, 1> e1{{
        "COUNT FOR error: unknown function 'NOSUCHFN' (3 row(s) could not be evaluated) - refusing."}};
    static constexpr std::array<const char*, 1> e2{{
        "COUNT FOR error: LEFT() received the wrong number of arguments (3 row(s) could not be evaluated) - refusing."}};
    static constexpr std::array<const char*, 1> e3{{
        "COUNT FOR error: FOR/WHILE must evaluate to logical/boolean (or numeric truthy); got a character value (3 row(s) could not be evaluated) - refusing."}};
    static constexpr std::array<const char*, 1> e4{{"1"}};
    if (!require_exact_transcript_block(transcript, L, "CER-E1", e1) ||
        !require_exact_transcript_block(transcript, L, "CER-E2", e2) ||
        !require_exact_transcript_block(transcript, L, "CER-E3", e3) ||
        !require_exact_transcript_block(transcript, L, "CER-E4", e4) ||
        !require_exact_transcript_block(transcript, L, "CER-E6", e1)) {
        return false;
    }

    // E5: COUNT LIST over a working function predicate. The row lines name
    // the fields the predicate mentions, and that rendering is not what this
    // spec is about, so only the record numbers and the count are graded.
    std::vector<std::string> e5;
    std::string error;
    if (!transcript_block(transcript, "CER-E5-BEGIN", "CER-E5-END", e5, error)) {
        std::cout << L << ": FAIL -- " << error << "\n";
        return false;
    }
    if (e5.size() != 3 || e5[0].rfind("[rec 1]", 0) != 0 ||
        e5[1].rfind("[rec 3]", 0) != 0 || e5[2] != "2") {
        std::cout << L << ": FAIL -- CER-E5 expected rows [rec 1], [rec 3] and the count 2, got "
                  << e5.size() << " line(s)\n";
        for (const auto& l : e5) std::cout << "  got: " << l << "\n";
        return false;
    }

    std::cout << "COUNT_EVAL_REFUSE: PASS -- an unknown function, a wrong argument count and a\n"
                 "  character-valued predicate each refuse with their own message; a working\n"
                 "  function predicate still counts, alone and with LIST.\n";
    return true;
}

// WRITE_FOR_REFUSE (2026-12-15 PT): DELETE/RECALL/REPLACE refuse a FOR they
// cannot use, before any row changes.
bool validate_write_for_refuse(const RegressionSpec& spec, const std::string& transcript)
{
    const char* L = "WRITE_FOR_REFUSE";
    static constexpr std::array<const char*, 2> w1{{
        "DELETE FOR error: unknown function 'NOSUCHFN' (3 row(s) could not be evaluated) - refusing; nothing was deleted.",
        "0"}};
    static constexpr std::array<const char*, 2> w2{{"1 deleted", "1"}};
    static constexpr std::array<const char*, 2> w3{{
        "RECALL FOR error: unknown function 'NOSUCHFN' (1 row(s) could not be evaluated) - refusing; nothing was recalled.",
        "1"}};
    static constexpr std::array<const char*, 2> w4{{"1 recalled", "0"}};
    static constexpr std::array<const char*, 1> w5{{
        "REPLACE: FOR is not supported in REPLACE yet - refusing; nothing was written."}};
    static constexpr std::array<const char*, 1> w7{{
        "REPLACE: WHILE is not supported in REPLACE yet - refusing; nothing was written."}};
    if (!require_exact_transcript_block(transcript, L, "WFR-W1", w1) ||
        !require_exact_transcript_block(transcript, L, "WFR-W2", w2) ||
        !require_exact_transcript_block(transcript, L, "WFR-W3", w3) ||
        !require_exact_transcript_block(transcript, L, "WFR-W4", w4) ||
        !require_exact_transcript_block(transcript, L, "WFR-W5", w5) ||
        !require_exact_transcript_block(transcript, L, "WFR-W7", w7)) {
        return false;
    }
    static constexpr std::array<const char*, 3> kMarkers = {{
        "WFR_M1_replace_for_wrote_nothing",
        "WFR_M2_quoted_for_is_a_value",
        "WFR_M3_replace_while_wrote_nothing"
    }};
    if (!validate_true_marker_contract(transcript, spec.name, "WFR_", kMarkers)) {
        return false;
    }
    std::cout << "WRITE_FOR_REFUSE: PASS -- DELETE FOR and RECALL FOR refuse an unevaluable\n"
                 "  predicate and change nothing, working FORs still write, REPLACE refuses FOR\n"
                 "  and WHILE without writing, and a quoted FOR is still a value.\n";
    return true;
}

// DOTSCRIPT_OUT (2026-12-06): OUT writes both channels, in order.
std::string slurp_capture_file(const std::filesystem::path& path);

// 2026-12-08 CLI health check: TUPTALK and REL SAVE/LOAD had no spec at all.
// A written file is graded line by line and EXACTLY -- no trimming -- because
// the delimiters, quoting and tabs are the thing an export gets wrong.
template <std::size_t N>
bool require_exact_file_lines(const std::filesystem::path& path,
                              const char* label,
                              const std::array<const char*, N>& expected)
{
    const std::string file = slurp_capture_file(path);
    if (file.empty()) {
        std::cout << label << ": FAIL -- file empty or missing: " << path.string() << "\n";
        return false;
    }
    std::vector<std::string> actual;
    std::istringstream in(file);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        actual.push_back(line);
    }
    while (!actual.empty() && actual.back().empty()) actual.pop_back();
    if (actual.size() != expected.size()) {
        std::cout << label << ": FAIL -- " << path.filename().string() << " expected "
                  << expected.size() << " line(s), got " << actual.size() << "\n";
        return false;
    }
    for (std::size_t i = 0; i < expected.size(); ++i) {
        if (actual[i] != expected[i]) {
            std::cout << label << ": FAIL -- " << path.filename().string() << " line "
                      << (i + 1) << " mismatch\n"
                      << "  expected: " << expected[i] << "\n"
                      << "  actual  : " << actual[i] << "\n";
            return false;
        }
    }
    return true;
}

bool validate_tuptalk(const std::string& transcript)
{
    static constexpr std::array<const char*, 15> kT1 = {{
        "TUPTALK: added entry #0 (type=C len=12 dec=0).",
        "TUPTALK: added entry #1 (type=N len=10 dec=2).",
        "TUPTALK: added entry #2 (type=N len=5 dec=0).",
        "TUPTALK: added entry #3 (type=D len=8 dec=0).",
        "TUPTALK: added entry #4 (type=D len=8 dec=0).",
        "TUPTALK: added entry #5 (type=L len=1 dec=0).",
        "TUPTALK: added entry #6 (type=L len=1 dec=0).",
        "TUPTALK LIST (7 entries):",
        "[0] type=C len=12 dec=0 raw=[\"hello world\"]",
        "[1] type=N len=10 dec=2 raw=[1,234.50]",
        "[2] type=N len=5 dec=0 raw=[12ABC]",
        "[3] type=D len=8 dec=0 raw=[03/04/2020]",
        "[4] type=D len=8 dec=0 raw=[2020-03-04]",
        "[5] type=L len=1 dec=0 raw=[yes]",
        "[6] type=L len=1 dec=0 raw=[maybe]"
    }};
    static constexpr std::array<const char*, 22> kT2 = {{
        "TUPTALK NORMALIZE:",
        "[0] type=C len=12 dec=0", "raw : [\"hello world\"]", "norm: [hello world]",
        "[1] type=N len=10 dec=2", "raw : [1,234.50]", "norm: [1234.5]",
        "[2] type=N len=5 dec=0", "raw : [12ABC]", "norm: <invalid input for this field type>",
        "[3] type=D len=8 dec=0", "raw : [03/04/2020]", "norm: [20200304]",
        "[4] type=D len=8 dec=0", "raw : [2020-03-04]", "norm: [20200304]",
        "[5] type=L len=1 dec=0", "raw : [yes]", "norm: [T]",
        "[6] type=L len=1 dec=0", "raw : [maybe]", "norm: <invalid input for this field type>"
    }};
    // Three states, told apart (the invalid one read "not normalized yet"
    // before 2026-12-08).
    static constexpr std::array<const char*, 13> kT3 = {{
        "TUPTALK DUMP:",
        "[0] type=N len=10 dec=2", "raw : [1,234.50]", "norm: [1234.5]",
        "[1] type=N len=5 dec=0", "raw : [12ABC]", "norm: <invalid input for this field type>",
        "[2] type=D len=8 dec=0", "raw : [03/04/2020]", "norm: [20200304]",
        "[3] type=L len=1 dec=0", "raw : [no]", "norm: <not normalized yet>"
    }};
    static constexpr std::array<const char*, 8> kT4 = {{
        "TUPTALK: pushed #0 from field 2 (PLBL, type=C len=10 dec=0).",
        "TUPTALK: pushed #1 from field 3 (QTY, type=N len=6 dec=0).",
        "TUPTALK: pushed #2 from field 4 (BORN, type=D len=8 dec=0).",
        "TUPTALK PUSH: field \"NOSUCH\" not found (use name or 1-based index; matching is exact, then unique prefix, then unique substring).",
        "TUPTALK LIST (3 entries):",
        "[0] type=C len=10 dec=0 raw=[P_ALPHA]",
        "[1] type=N len=6 dec=0 raw=[42]",
        "[2] type=D len=8 dec=0 raw=[20200304]"
    }};
    static constexpr std::array<const char*, 9> kT5 = {{
        "TUPTALK: pushed #0 from field 4 (BORN, type=D len=8 dec=0).",
        "TUPTALK: pushed #1 from field 5 (OK, type=L len=1 dec=0).",
        "TUPTALK PUSH ALL FILTER DL: added 2 entries.",
        "TUPTALK: pushed #2 from field 3 (QTY, type=N len=6 dec=0).",
        "TUPTALK PUSH ALL FILTER N: added 1 entry.",
        "TUPTALK LIST (3 entries):",
        "[0] type=D len=8 dec=0 raw=[20200304]",
        "[1] type=L len=1 dec=0 raw=[T]",
        "[2] type=N len=6 dec=0 raw=[42]"
    }};
    // C left-aligned, N right-aligned, blank D and L keep their width.
    static constexpr std::array<const char*, 5> kT6 = {{
        "TUPTALK: pushed ROW as #0 (len=29, fields=5).",
        "TUPTALK: pushed ROW as #1 (len=29, fields=5).",
        "TUPTALK LIST (2 entries):",
        "[0] type=C len=29 dec=0 raw=[A   P_ALPHA       4220200304T]",
        "[1] type=C len=29 dec=0 raw=[B   P_BETA        -7         ]"
    }};
    static constexpr std::array<const char*, 2> kT7 = {{
        "TUPTALK EXPORT: wrote 2 rows to \"tmp/tuptalk_regression.csv\".",
        "TUPTALK EXPORT: wrote 2 rows to \"tmp/tuptalk_regression.tsv\"."
    }};
    static constexpr std::array<const char*, 7> kT8 = {{
        "TUPTALK ADD: invalid type 'X' (must be C, N, D, or L).",
        "TUPTALK ADD: length must be > 0.",
        "TUPTALK EXPORT: expected format CSV|TSV.",
        "TUPTALK: unknown subcommand \"BOGUS\" (expected RESET, ADD, LIST, NORMALIZE, DUMP, EXPORT, PUSH, HELP).",
        "TUPTALK LIST (2 entries):",
        "[0] type=C len=12 dec=0 raw=[\"a,b\"]",
        "[1] type=L len=1 dec=0 raw=[no]"
    }};
    static constexpr std::array<const char*, 1> kT9 = {{
        "TUPTALK PUSH: no area open. Use USE <table> first."
    }};
    // Decimal N, stored the dBASE way (fixed 2026-12-08): PUSH reads the
    // trimmed value, PUSH ROW the field's own right-justified bytes. The
    // overflow REPLACE is refused; TT_N0 proves the field kept -7.00.
    static constexpr std::array<const char*, 8> kT10 = {{
        "REPLACE: invalid numeric for field.",
        "TUPTALK: pushed #0 from field 1 (AMT, type=N len=8 dec=2).",
        "TUPTALK: pushed ROW as #1 (len=8, fields=1).",
        "TUPTALK: pushed ROW as #2 (len=8, fields=1).",
        "TUPTALK LIST (3 entries):",
        "[0] type=N len=8 dec=2 raw=[12.50]",
        "[1] type=C len=8 dec=0 raw=[    3.33]",
        "[2] type=C len=8 dec=0 raw=[   -7.00]"
    }};
    static constexpr std::array<const char*, 4> kMarkers = {{
        "TT_G0_fixture_row1", "TT_G1_fixture_row2",
        "TT_N0_overflow_left_field_unchanged", "TT_N1_third_rounds_to_scale"
    }};
    // CSV quotes text and doubles an embedded quote; TSV does neither.
    static constexpr std::array<const char*, 3> kCsv = {{
        "index,type,len,dec,raw,norm",
        "0,\"C\",12,0,\"\"\"a,b\"\"\",\"a,b\"",
        "1,\"L\",1,0,\"no\",\"F\""
    }};
    static constexpr std::array<const char*, 3> kTsv = {{
        "index\ttype\tlen\tdec\traw\tnorm",
        "0\tC\t12\t0\t\"a,b\"\ta,b",
        "1\tL\t1\t0\tno\tF"
    }};

    const std::filesystem::path tmp =
        dottalk::paths::get_slot(dottalk::paths::Slot::DATA) / "tmp";
    if (!validate_true_marker_contract(transcript, "TUPTALK", "TT_", kMarkers) ||
        !require_exact_transcript_block(transcript, "TUPTALK", "TT-T1", kT1) ||
        !require_exact_transcript_block(transcript, "TUPTALK", "TT-T2", kT2) ||
        !require_exact_transcript_block(transcript, "TUPTALK", "TT-T3", kT3) ||
        !require_exact_transcript_block(transcript, "TUPTALK", "TT-T4", kT4) ||
        !require_exact_transcript_block(transcript, "TUPTALK", "TT-T5", kT5) ||
        !require_exact_transcript_block(transcript, "TUPTALK", "TT-T6", kT6) ||
        !require_exact_transcript_block(transcript, "TUPTALK", "TT-T7", kT7) ||
        !require_exact_transcript_block(transcript, "TUPTALK", "TT-T8", kT8) ||
        !require_exact_transcript_block(transcript, "TUPTALK", "TT-T9", kT9) ||
        !require_exact_transcript_block(transcript, "TUPTALK", "TT-T10", kT10) ||
        !require_exact_file_lines(tmp / "tuptalk_regression.csv", "TUPTALK", kCsv) ||
        !require_exact_file_lines(tmp / "tuptalk_regression.tsv", "TUPTALK", kTsv)) {
        return false;
    }
    std::cout << "TUPTALK: PASS -- ten exact blocks (ADD/LIST, NORMALIZE, DUMP, PUSH "
                 "name/number/prefix, PUSH ALL FILTER, PUSH ROW, EXPORT, refusals, no "
                 "open area, decimal N), 4 markers, and both export files read back exactly.\n";
    return true;
}

// DEV-43 F7: a CNX index built, maintained and saved entirely on the vdisk.
bool validate_cnx_vdisk(const std::string& transcript)
{
    static constexpr std::array<const char*, 6> kExpected = {{
        "CV_T1_rebuild_on_vdisk_top_is_ANDERSON",
        "CV_T2_realtime_top_is_AAAAA",
        "CV_T3_second_is_ANDERSON",
        "CV_T4_bottom_is_ZEBRA",
        "CV_T5_rebuild_agrees_top_is_AAAAA",
        "CV_T6_reopen_in_ram_second_is_AAAAB"
    }};
    return validate_true_marker_contract(transcript, "CNX_VDISK", "CV_", kExpected);
}

// DEV-43 F8: growing the tag directory must not overwrite a built tag's block.
bool validate_cnx_addtag(const std::string& transcript)
{
    static constexpr std::array<const char*, 7> kExpected = {{
        "CA_T1_lname_survives_addtag_top_is_ANDERSON",
        "CA_T2_lname_survives_addtag_bottom_is_ZEBRA",
        "CA_T3_new_sid_tag_builds_top_is_10",
        "CA_T4_lname_after_rebuild_top_is_ANDERSON",
        "CA_T5_second_growth_lname_top_is_ANDERSON",
        "CA_T6_second_growth_sid_top_is_10",
        "CA_T7_third_tag_builds_top_is_AUSTIN"
    }};
    return validate_true_marker_contract(transcript, "CNX_ADDTAG", "CA_", kExpected);
}

// 2026-12-13, B+tree reuse step 3: SET INDEXENGINE SORTED and BPTREE must give
// ONE order, edit for edit, and the tree must agree with a REBUILD. The walk
// lines are CE|<table>|<phase>|<L|A>|<RID>; the oracle is the engine itself
// (REBUILD, and the other engine), so nothing here restates the sort rules.
bool validate_cnx_engine(const std::string& transcript)
{
    using Walk = std::vector<long>;
    std::map<std::string, Walk> walks;   // "CEXS|P1|L" -> RIDs in order
    bool saw_sorted = false;
    bool saw_bptree = false;

    std::istringstream in(transcript);
    std::string line;
    while (std::getline(in, line)) {
        line = clean_transcript_line(std::move(line));
        if (line.find("INDEXENGINE: SORTED") != std::string::npos) saw_sorted = true;
        if (line.find("INDEXENGINE: BPTREE") != std::string::npos) saw_bptree = true;
        if (line.rfind("CE|", 0) != 0) continue;
        const std::size_t last = line.rfind('|');
        if (last == std::string::npos || last < 3) continue;
        const std::string key = line.substr(3, last - 3);
        try {
            walks[key].push_back(std::stol(line.substr(last + 1)));
        } catch (...) {
            std::cout << "CNXENGINE: unreadable walk line: " << line << "\n";
            return false;
        }
    }

    bool ok = true;
    auto fail = [&](const std::string& why) {
        std::cout << "CNXENGINE: " << why << "\n";
        ok = false;
    };
    auto get = [&](const std::string& k) -> const Walk* {
        auto it = walks.find(k);
        return it == walks.end() ? nullptr : &it->second;
    };

    if (!saw_sorted) fail("no INDEXENGINE: SORTED line");
    if (!saw_bptree) fail("no INDEXENGINE: BPTREE line");

    // Rows walked per phase: 24 built, 6 appended, 4 deleted.
    const std::array<std::pair<const char*, std::size_t>, 6> phases = {{
        {"P0", 24}, {"P1", 24}, {"P2", 30}, {"P3", 30}, {"P4", 30}, {"P5", 26}
    }};
    for (const char* tag : {"L", "A"}) {
        for (const auto& ph : phases) {
            const std::string ks = std::string("CEXS|") + ph.first + "|" + tag;
            const std::string kb = std::string("CEXB|") + ph.first + "|" + tag;
            const Walk* ws = get(ks);
            const Walk* wb = get(kb);
            if (!ws || ws->size() != ph.second) { fail(ks + " did not walk " + std::to_string(ph.second) + " rows"); continue; }
            if (!wb || wb->size() != ph.second) { fail(kb + " did not walk " + std::to_string(ph.second) + " rows"); continue; }
            if (*ws != *wb) fail(std::string(ph.first) + " " + tag + ": SORTED and BPTREE disagree");
        }
        for (const char* t : {"CEXS", "CEXB"}) {
            const std::string b = std::string(t) + "|";
            const Walk* p0 = get(b + "P0|" + tag);
            const Walk* p1 = get(b + "P1|" + tag);
            const Walk* p2 = get(b + "P2|" + tag);
            const Walk* p3 = get(b + "P3|" + tag);
            const Walk* p4 = get(b + "P4|" + tag);
            if (!p0 || !p1 || !p2 || !p3 || !p4) continue;   // reported above
            if (*p0 == *p1) fail(b + tag + ": P1 equals P0, the edits moved nothing");
            if (*p2 != *p3) fail(b + tag + ": the order did not survive CLOSE and reopen");
            if (*p3 != *p4) fail(b + tag + ": a REBUILD disagrees with the maintained order");
        }
        const Walk* b5 = get(std::string("CEXB|P5|") + tag);
        const Walk* b6 = get(std::string("CEXB|P6|") + tag);
        if (!b6) fail(std::string("CEXB|P6|") + tag + " missing");
        else if (b5 && *b5 != *b6) fail(std::string("CEXB ") + tag + ": leaving BPTREE changed the order");
    }

    static constexpr std::array<const char*, 4> kExpected = {{
        "CE_SORTED_T1_seek_after_edits_finds_AAAAA",
        "CE_SORTED_T2_seek_miss_not_found",
        "CE_BPTREE_T1_seek_after_edits_finds_AAAAA",
        "CE_BPTREE_T2_seek_miss_not_found"
    }};
    if (!validate_true_marker_contract(transcript, "CNXENGINE", "CE_", kExpected)) ok = false;
    return ok;
}

// 2026-12-13, ruling B-k: INDEXBENCH logs its rows. Timings are not graded.
// 2026-12-15, BUILDLMDB speed round: the bulk builder must write exactly the
// bytes the row-by-row builder writes. The script dumps each DBI twice between
// "BLB-DUMP <TABLE>.<TAG> BULK|ROWWISE" and "BLB-DUMP-END"; only the key/value
// lines and the record count are compared (the env path differs on purpose).
bool validate_buildlmdb_bulk(const std::string& transcript)
{
    static const std::array<const char*, 11> kExpected = {{
        "BLBA.ID", "BLBA.NAME", "BLBA.AMT", "BLBA.QTY", "BLBA.BORN", "BLBA.PRICE",
        "BLBA.RATE", "BLBA.CODE", "BLBM.K", "BLBM.S", "BLBE.ID"
    }};
    std::map<std::string, std::vector<std::string>> dumps;   // "BLBA.ID BULK" -> lines
    bool saw_grown = false, saw_grown_done = false, saw_incomplete = false, saw_refusal = false;
    std::istringstream in(transcript);
    std::string line, open_key;
    while (std::getline(in, line)) {
        line = clean_transcript_line(std::move(line));
        if (line.find("map grown to") != std::string::npos) saw_grown = true;
        if (saw_grown && line.find("done OK=1 of 1 tags rebuilt.") != std::string::npos) saw_grown_done = true;
        if (line.find("INCOMPLETE: OK=0 of 1 tags; not built: BIG") != std::string::npos) saw_incomplete = true;
        if (saw_incomplete && line.find("needs a rebuild") != std::string::npos) saw_refusal = true;
        if (line.rfind("BLB-DUMP-END", 0) == 0) { open_key.clear(); continue; }
        if (line.rfind("BLB-DUMP ", 0) == 0) { open_key = line.substr(9); dumps[open_key]; continue; }
        if (open_key.empty()) continue;
        if (line.rfind("key.", 0) == 0 || line.rfind("val.", 0) == 0 || line.rfind("Scanned:", 0) == 0)
            dumps[open_key].push_back(line);
    }
    bool ok = true;
    auto fail = [&](const std::string& why) { std::cout << "BUILDLMDB_BULK: " << why << "\n"; ok = false; };
    for (const char* k : kExpected) {
        const std::string b = std::string(k) + " BULK", r = std::string(k) + " ROWWISE";
        auto ib = dumps.find(b), ir = dumps.find(r);
        if (ib == dumps.end() || ir == dumps.end()) { fail(std::string(k) + " was not dumped both ways"); continue; }
        if (ib->second.empty() || ib->second.back().rfind("Scanned:", 0) != 0) { fail(b + " has no record count"); continue; }
        if (ib->second != ir->second) {
            std::size_t i = 0;
            while (i < ib->second.size() && i < ir->second.size() && ib->second[i] == ir->second[i]) ++i;
            fail(std::string(k) + ": bulk and row-by-row differ at line " + std::to_string(i + 1) + ": '" +
                 (i < ib->second.size() ? ib->second[i] : "<end>") + "' vs '" +
                 (i < ir->second.size() ? ir->second[i] : "<end>") + "'");
        }
    }
    if (!saw_grown) fail("no 'map grown' line for BLBG at MAPSIZE 8M");
    if (!saw_grown_done) fail("BLBG did not finish 'done OK=1 of 1 tags rebuilt.' after growing");
    if (!saw_incomplete) fail("the row-by-row BLBG build at 8M did not report INCOMPLETE");
    if (!saw_refusal) fail("after the INCOMPLETE build SET ORDER did not refuse with the needs-rebuild message");
    static constexpr std::array<const char*, 3> kMarkers = {{
        "BLB_A1_deleted_rows_not_indexed", "BLB_M1_bulk_order_top_is_lowest_k", "BLB_G1_rebuild_clears_the_mark"
    }};
    if (!validate_true_marker_contract(transcript, "BUILDLMDB_BULK", "BLB_", kMarkers)) ok = false;
    if (ok) std::cout << "BUILDLMDB_BULK: " << kExpected.size() << " DBIs identical both ways; growth, INCOMPLETE and the mark read back\n";
    return ok;
}

// 2026-12-15 PT, OI-076: a full index map grows on the write path. The 80%
// warning must appear once and BEFORE the growth line (it warns ahead of the
// full map, not after it); the growth line exactly once. The "Appended" lines
// go to the routed channel, so this std::cout capture orders by the LMDB lines.
bool validate_lmdb_map_growth(const std::string& transcript)
{
    int warn80 = 0, grown = 0;
    bool warned_before_growth = false;
    std::istringstream in(transcript);
    std::string line;
    while (std::getline(in, line)) {
        line = clean_transcript_line(std::move(line));
        if (line.find("LMDB: index map 80% used (") != std::string::npos) {
            if (grown == 0) warned_before_growth = true;
            ++warn80;
        }
        if (line.find("LMDB: index map full during index write (") != std::string::npos &&
            line.find("grown 8 MiB -> 16 MiB.") != std::string::npos) ++grown;
    }
    bool ok = true;
    auto fail = [&](const std::string& why) { std::cout << "LMDB_MAP_GROWTH: " << why << "\n"; ok = false; };
    if (warn80 != 1) fail("expected one 80% warning, saw " + std::to_string(warn80));
    else if (!warned_before_growth) fail("the 80% warning came after the map was already full");
    if (grown != 1) fail("expected one 'grown 8 MiB -> 16 MiB' line, saw " + std::to_string(grown));
    static constexpr std::array<const char*, 5> kMarkers = {{
        "LMG_T1_every_row_landed",
        "LMG_T2_ordered_walk_starts_at_1",
        "LMG_T3_ordered_walk_ends_at_40200",
        "LMG_T4_seek_after_reopen_finds_40200",
        "LMG_T5_replaced_key_sorts_last"
    }};
    if (!validate_true_marker_contract(transcript, "LMDB_MAP_GROWTH", "LMG_", kMarkers)) ok = false;
    if (ok) std::cout << "LMDB_MAP_GROWTH: 80% warned once, map grown 8 -> 16 MiB once, 40,200 rows indexed, tag current after reopen\n";
    return ok;
}

// RELSEEK (2026-12-15 PT): the keyed relation hop gives the scan's answer.
bool validate_rel_seek(const std::string& transcript)
{
    bool ok = true;
    auto fail = [&](const std::string& why) { std::cout << "RELSEEK: FAIL -- " << why << "\n"; ok = false; };

    std::vector<std::string> on_block, off_block, status;
    int in_block = 0;   // 1 ON, 2 OFF
    std::istringstream in(transcript);
    std::string line;
    while (std::getline(in, line)) {
        line = clean_transcript_line(std::move(line));
        if (line == "RSK-ENUM-ON-BEGIN") { in_block = 1; continue; }
        if (line == "RSK-ENUM-OFF-BEGIN") { in_block = 2; continue; }
        if (line == "RSK-ENUM-ON-END" || line == "RSK-ENUM-OFF-END") { in_block = 0; continue; }
        if (in_block == 1) on_block.push_back(line);
        else if (in_block == 2) off_block.push_back(line);
        if (line.rfind("REL: hops since REL SEEK ON|OFF: seeked ", 0) == 0) status.push_back(line);
    }
    if (on_block.empty()) fail("the REL ENUM block under SEEK ON is empty");
    if (on_block != off_block) {
        fail("REL ENUM under SEEK ON differs from SEEK OFF (" + std::to_string(on_block.size())
             + " vs " + std::to_string(off_block.size()) + " line(s))");
        const std::size_t n = std::max(on_block.size(), off_block.size());
        for (std::size_t i = 0; i < n; ++i) {
            const std::string a = i < on_block.size() ? on_block[i] : "(none)";
            const std::string b = i < off_block.size() ? off_block[i] : "(none)";
            if (a != b) { std::cout << "  line " << (i + 1) << " ON : " << a << "\n            OFF: " << b << "\n"; break; }
        }
    }

    // STATUS order in the script: lookups ON, lookups OFF, enum ON, two-field ON,
    // character key ON (seeks since the 2026-12-15 ruling), a character tag with
    // a leading-blank value ON (must scan), below-MIN ON.
    auto parse = [](const std::string& s, unsigned long long& seeked, unsigned long long& fallbacks) {
        seeked = fallbacks = 0;
        const auto a = s.find("seeked ");
        const auto b = s.find("after a seek ");
        if (a == std::string::npos || b == std::string::npos) return false;
        seeked = std::strtoull(s.c_str() + a + 7, nullptr, 10);
        fallbacks = std::strtoull(s.c_str() + b + 13, nullptr, 10);
        return true;
    };
    static constexpr std::array<int, 7> kWantSeek = {{1, 0, 1, 1, 1, 0, 0}};  // 1 = seeked > 0, 0 = none
    static constexpr std::array<const char*, 7> kArm = {{"lookups ON", "lookups OFF", "REL ENUM ON",
                                                         "two-field ON", "character key ON",
                                                         "leading-blank character tag ON", "below MIN"}};
    if (status.size() != kWantSeek.size()) {
        fail("expected " + std::to_string(kWantSeek.size()) + " REL SEEK STATUS line(s), saw "
             + std::to_string(status.size()));
    } else {
        for (std::size_t i = 0; i < status.size(); ++i) {
            unsigned long long s = 0, f = 0;
            if (!parse(status[i], s, f)) { fail(std::string("unreadable STATUS line for ") + kArm[i]); continue; }
            if (f != 0) fail(std::string(kArm[i]) + ": " + std::to_string(f) + " seek(s) fell back to the scan");
            if (kWantSeek[i] == 1 && s == 0) fail(std::string(kArm[i]) + ": no hop seeked");
            if (kWantSeek[i] == 0 && s != 0) fail(std::string(kArm[i]) + ": " + std::to_string(s) + " hop(s) seeked, expected none");
        }
    }

    static constexpr std::array<const char*, 11> kMarkers = {{
        "RSK_T1_lookup_skips_deleted_copy",
        "RSK_T2_lookup_all_deleted_goes_top",
        "RSK_T3_lookup_absent_goes_top",
        "RSK_T4_lookup_first_copy_by_record",
        "RSK_T5_blank_key_same_answer",
        "RSK_T6_char_parent_numeric_child",
        "RSK_T7_two_field_relation",
        "RSK_T8_char_key_seeked_same_answer",
        "RSK_T8B_leading_blank_tag_scanned_same_answer",
        "RSK_T9_below_min_scanned_same_answer",
        "RSK_T10_child_erased_after_keyed_hops"
    }};
    if (!validate_true_marker_contract(transcript, "RELSEEK", "RSK_", kMarkers)) ok = false;
    if (ok) {
        std::cout << "RELSEEK: PASS -- eleven markers, REL ENUM identical under SEEK ON and OFF ("
                  << on_block.size() << " line(s)), keyed arms seeked with no fallback, scan arms seeked nothing\n";
    }
    return ok;
}

bool validate_index_bench(const std::string& transcript)
{
    static constexpr std::array<const char*, 6> kExpected = {{
        "IB_T1_36_rows_landed",
        "IB_T2_bptree_row_has_height",
        "IB_T3_sorted_row_has_no_tree",
        "IB_T4_a_losing_row_has_a_note",
        "IB_T5_scan_row_at_2_workers",
        "IB_T6_storage_is_RAM"
    }};
    bool ok = validate_true_marker_contract(transcript, "INDEXBENCH", "IB_", kExpected);
    if (transcript.find("INDEXBENCH: 36 row(s) written") == std::string::npos) {
        std::cout << "INDEXBENCH: the run did not report 36 rows written\n";
        ok = false;
    }
    if (transcript.find("INDEXBENCH: stopped") != std::string::npos) {
        std::cout << "INDEXBENCH: the run stopped early\n";
        ok = false;
    }
    const std::size_t end = transcript.find("INDEXBENCH-REGRESSION-END");
    const std::size_t restored = transcript.rfind("INDEXENGINE: SORTED", end);
    if (end == std::string::npos || restored == std::string::npos ||
        restored < transcript.find("row(s) written")) {
        std::cout << "INDEXBENCH: SET INDEXENGINE was not shown restored to SORTED\n";
        ok = false;
    }
    return ok;
}

// AIF-184: field rules per database. One grader, one marker list per spec.
bool validate_rules_db(const RegressionSpec& spec, const std::string& transcript)
{
    const std::string name(spec.name);
    if (name == "RULES_DB") {
        static constexpr std::array<const char*, 12> kExpected = {{
            "RD_T1_file_rule_refuses_17",
            "RD_T2_file_rule_takes_20",
            "RD_T3_free_text_frees_state",
            "RD_T4_file_enum_refuses_q",
            "RD_T5_file_enum_takes_y",
            "RD_T6_unbound_status_takes_q",
            "RD_T7_unbound_price_takes_negative",
            "RD_T8_no_rules_file_state_takes_dublin",
            "RD_T9_no_rules_file_takes_wa",
            "RD_T10_sql_update_obeys_file_rule",
            "RD_T11_enroll_status_refuses_q",
            "RD_T12_enroll_status_takes_i"
        }};
        return validate_true_marker_contract(transcript, "RULES_DB", "RD_", kExpected);
    }
    if (name == "RULES_CATALOG") {
        static constexpr std::array<const char*, 12> kExpected = {{
            "RC_T1_imported_rule_refuses_17",
            "RC_T2_override_min21_refuses_20",
            "RC_T3_override_takes_21",
            "RC_T4_dash_clears_min",
            "RC_T5_defined_rule_refuses_150",
            "RC_T6_binding_beats_hidden",
            "RC_T7_unbind_frees_price",
            "RC_T8_sql_obeys_override",
            "RC_T9_child_inherits_parent_rule",
            "RC_T10_child_shadows_parent_rule",
            "RC_T11_history_kept",
            "RC_T12_export_wrote_table_file"
        }};
        return validate_true_marker_contract(transcript, "RULES_CATALOG", "RC_", kExpected);
    }
    if (name == "RULES_MINIDB") {
        static constexpr std::array<const char*, 6> kExpected = {{
            "RM_T1_carried_override_refuses_20",
            "RM_T2_carried_override_takes_21",
            "RM_T4_sealed_disk_change_not_seen",
            "RM_T5_ram_bind_writes_ram_catalog",
            "RM_T3_inherited_rule_flattened",
            "RM_T6_disk_hydration_carries_rules"
        }};
        return validate_true_marker_contract(transcript, "RULES_MINIDB", "RM_", kExpected);
    }
    if (name == "EOF_SEMANTICS") {
        static constexpr std::array<const char*, 18> kExpected = {{
            "EO_T1_skip_past_last_is_eof",
            "EO_T2_recno_is_reccount_plus_one",
            "EO_T3_fields_blank_at_eof",
            "EO_T4_replace_at_eof_wrote_nothing",
            "EO_T5_delete_at_eof_deleted_nothing",
            "EO_T6_skip_back_from_eof_is_last",
            "EO_T7_skip_before_first_is_bof_on_row1",
            "EO_T8_overshoot_is_eof",
            "EO_T9_locate_miss_eof_not_found",
            "EO_T10_locate_hit_found",
            "EO_T11_continue_miss_eof_not_found",
            "EO_T12_replace_after_miss_left_start_row",
            "EO_T13_ordered_skip_past_last_is_eof",
            "EO_T14_ordered_skip_back_is_last_in_order",
            "EO_T15_seek_miss_eof_not_found",
            "EO_T16_seek_hit_found",
            "EO_T17_go_top_leaves_eof",
            "EO_T18_append_from_eof_adds_row4"
        }};
        return validate_true_marker_contract(transcript, "EOF_SEMANTICS", "EO_", kExpected);
    }
    if (name == "RULES_UNIQUE_COPY") {
        static constexpr std::array<const char*, 11> kExpected = {{
            "RU_T1_set_unique_writes_flag",
            "RU_T2_unique_off_retires_flag_only_binding",
            "RU_T3_unbind_keeps_unique",
            "RU_T4_copy_carried_override_refuses_20",
            "RU_T5_copy_takes_21",
            "RU_T6_copy_carried_unique",
            "RU_T7_sort_carried_override_refuses_20",
            "RU_T8_copy_into_other_database_refuses_17",
            "RU_T11_unseen_rule_flattened_in",
            "RU_T9_no_database_copy_refused",
            "RU_T10_without_rules_writes"
        }};
        return validate_true_marker_contract(transcript, "RULES_UNIQUE_COPY", "RU_", kExpected);
    }
    std::cout << "RULES grader: FAIL -- no marker list for spec " << name << "\n";
    return false;
}

// Chinook 2026-12-08: IMPORT/IMPORTSQL keep the attached index; OVERWRITE retires it.
bool validate_import_index(const std::string& transcript)
{
    static constexpr std::array<const char*, 8> kExpected = {{
        "II_T1_import_top_is_1",
        "II_T2_import_seek_finds_11",
        "II_T3_importsql_seek_finds_21",
        "II_T4_importsql_second_in_order_is_3",
        "II_T5_bottom_is_21",
        "II_T6_overwrite_removed_old_cdx",
        "II_T7_recreated_table_is_empty",
        "II_T8_new_row_is_top"
    }};
    return validate_true_marker_contract(transcript, "IMPORT_INDEX", "II_", kExpected);
}

// Chinook 2026-12-08: IMPORTSQL ISO D/T values and all-or-nothing refusal.
bool validate_importsql_iso(const std::string& transcript)
{
    static constexpr std::array<const char*, 7> kExpected = {{
        "IS_T1_iso_date_into_d",
        "IS_T2_compact_date_into_d",
        "IS_T3_iso_z_datetime_into_t",
        "IS_T4_offset_converted_to_utc",
        "IS_T5_empty_blank_compact_kept",
        "IS_T6_bad_file_refused_whole",
        "IS_T7_good_row_before_bad_not_appended"
    }};
    return validate_true_marker_contract(transcript, "IMPORTSQL_ISO", "IS_", kExpected);
}

// 2026-12-09 AIF-145 script side: one search order, SCRIPTS held per workspace.
bool validate_script_lookup(const std::string& transcript)
{
    static constexpr std::array<const char*, 8> kExpected = {{
        "SL_T1_sibling_beats_default",
        "SL_T2_nested_reaches_default_scripts",
        "SL_T3_nested_reaches_scripts_slot",
        "SL_T4_default_after_scripts_slot",
        "SL_T5_sibling_beats_scripts_slot",
        "SL_T6_qualified_means_data",
        "SL_T7_scripts_slot_held_by_workspace",
        "SL_T8_dotdot_is_caller_relative"
    }};
    return validate_true_marker_contract(transcript, "SCRIPT_LOOKUP", "SL_", kExpected);
}

// 2026-12-09 SET VERBOSE: SQLSEL's 01S07 rounding note is quiet unless ON.
bool validate_set_verbose_sqlsel(const std::string& transcript)
{
    static constexpr std::array<const char*, 1> kT0 = {{
        "SET VERBOSE: OFF"
    }};
    static constexpr std::array<const char*, 1> kT1 = {{
        "SQLSEL: UPDATE affected 1 row(s); committed through table buffer + WAL."
    }};
    static constexpr std::array<const char*, 3> kT2 = {{
        "SQLSEL: UPDATE affected 2 row(s); committed through table buffer + WAL.",
        "SQLSEL: warning 01S07: Fractional truncation: AMT rounded to 2 decimal place(s)",
        "SQLSEL: warning 01S07: Fractional truncation: FEE rounded to 2 decimal place(s)"
    }};
    static constexpr std::array<const char*, 1> kT3 = {{
        "SQLSEL: UPDATE affected 1 row(s); committed through table buffer + WAL."
    }};
    static constexpr std::array<const char*, 2> kT4 = {{
        "SQLSEL: INSERT affected 1 row(s); committed through table buffer + WAL.",
        "SQLSEL: warning 01S07: Fractional truncation: AMT rounded to 2 decimal place(s)"
    }};
    static constexpr std::array<const char*, 1> kT5 = {{
        "SQLSEL: UPDATE affected 1 row(s); committed through table buffer + WAL."
    }};
    static constexpr std::array<const char*, 1> kUsage = {{
        "  SET VERBOSE ON|OFF"
    }};
    static constexpr std::array<const char*, 6> kMarkers = {{
        "SV_T1_stores_1_26",
        "SV_T2_amt_rounds_half_away",
        "SV_T2_fee_rounds_half_away",
        "SV_T3_stores_1_25",
        "SV_T4_insert_stores_10_00",
        "SV_T5_stores_4_44"
    }};
    if (!validate_true_marker_contract(transcript, "SET_VERBOSE_SQLSEL", "SV_", kMarkers) ||
        !require_exact_transcript_block(transcript, "SET_VERBOSE_SQLSEL", "SV-T0", kT0) ||
        !require_exact_transcript_block(transcript, "SET_VERBOSE_SQLSEL", "SV-T1", kT1) ||
        !require_exact_transcript_block(transcript, "SET_VERBOSE_SQLSEL", "SV-T2", kT2) ||
        !require_exact_transcript_block(transcript, "SET_VERBOSE_SQLSEL", "SV-T3", kT3) ||
        !require_exact_transcript_block(transcript, "SET_VERBOSE_SQLSEL", "SV-T4", kT4) ||
        !require_exact_transcript_block(transcript, "SET_VERBOSE_SQLSEL", "SV-T5", kT5) ||
        !require_transcript_fragments(transcript, "SET_VERBOSE_SQLSEL", kUsage)) {
        return false;
    }
    std::cout << "SET_VERBOSE_SQLSEL: PASS -- six exact blocks (default OFF, quiet "
                 "UPDATE, one note per rounded column, exact decimals silent, INSERT "
                 "notes, OFF quiet again), SET USAGE lists the switch, 6 markers.\n";
    return true;
}

// 2026-12-08 table file set: ERASE family ownership; the memo store travels.
bool validate_table_file_set(const std::string& transcript)
{
    static constexpr std::array<const char*, 10> kExpected = {{
        "FS_T4_copy_to_keeps_memo",
        "FS_T5_copy_with_sidecars_keeps_memo",
        "FS_T6_copy_as_x64_keeps_memo",
        "FS_T7_sort_bare_name_beside_source",
        "FS_T8_sort_keeps_memo_in_order",
        "FS_T1_erase_keeps_neighbour_without_separator",
        "FS_T2_erase_keeps_longer_table_family",
        "FS_T9_erase_removed_own_cdx",
        "FS_T3_erase_deletes_own_tag_family",
        "FS_T10_neighbour_still_opens"
    }};
    return validate_true_marker_contract(transcript, "TABLE_FILE_SET", "FS_", kExpected);
}

// DEV-43 section 9: SEEK and INDEXSEEK under a CNX order are keyed lookups.
bool validate_cnx_seek(const std::string& transcript)
{
    static constexpr std::array<const char*, 12> kExpected = {{
        "CS_T1_dup_lands_lowest_recno_AUSTIN",
        "CS_T2_case_blind_AUSTIN",
        "CS_T3_first_in_order_SEATTLE",
        "CS_T4_miss_parks_at_eof",
        "CS_T5_near_next_value_AUSTIN",
        "CS_T6_deleted_dup_skipped_CHICAGO",
        "CS_T7_realtime_edit_found_ELPASO",
        "CS_T8_replaced_value_misses_eof",
        "CS_T9_numeric_tag_BOSTON",
        "CS_T10_numeric_by_value_BOSTON",
        "CS_T11_off_tag_field_scans_SMITH",
        "CS_T12_desc_near_MILLER"
    }};
    if (!validate_true_marker_contract(transcript, "CNX_SEEK", "CS_", kExpected)) return false;

    // INDEXSEEK prints its answer rather than setting a value a ? marker can
    // read, so its three lines are graded exactly and in order.
    static constexpr std::array<const char*, 3> kIndexSeek = {{
        "INDEXSEEK(): 4",
        "INDEXSEEK(): 0",
        "INDEXSEEK(): 2"
    }};
    std::vector<std::string> actual;
    std::istringstream in(transcript);
    std::string line;
    while (std::getline(in, line)) {
        line = clean_transcript_line(std::move(line));
        if (line.rfind("INDEXSEEK(): ", 0) == 0) actual.push_back(line);
    }
    if (actual.size() != kIndexSeek.size()) {
        std::cout << "INDEXSEEK LINES CNX_SEEK: FAIL -- expected " << kIndexSeek.size()
                  << " line(s), got " << actual.size() << "\n";
        return false;
    }
    for (std::size_t i = 0; i < kIndexSeek.size(); ++i) {
        if (actual[i] != kIndexSeek[i]) {
            std::cout << "INDEXSEEK LINES CNX_SEEK: FAIL -- line " << (i + 1) << "\n"
                      << "  expected: " << kIndexSeek[i] << "\n"
                      << "  actual  : " << actual[i] << "\n";
            return false;
        }
    }
    std::cout << "INDEXSEEK LINES CNX_SEEK: PASS -- 3 exact line(s), in order.\n";
    return true;
}

bool validate_importsql_csv_quoted(const std::string& transcript)
{
    static constexpr std::array<const char*, 9> kT8 = {{
        "IMPORTSQL command invoked",
        "Mode: SCHEMA",
        "File: importsql_csv_quoted.csv",
        "Delimiter: COMMA",
        "Proposed DBF Schema",
        "ID  N(1,0)",
        "CUSTOMER_NAME  C(13)",
        "NOTES  M",
        "SCHEMA: OK"
    }};
    static constexpr std::array<const char*, 7> kMarkers = {{
        "IQ_T1_three_rows",
        "IQ_T2_embedded_comma",
        "IQ_T3_line_break_memo",
        "IQ_T4_doubled_quote",
        "IQ_T5_plain_memo_stored",
        "IQ_T6_empty_quoted_blank",
        "IQ_T7_pipe_quote_is_data"
    }};
    if (!validate_true_marker_contract(transcript, "IMPORTSQL_CSV", "IQ_", kMarkers) ||
        !require_exact_transcript_block(transcript, "IMPORTSQL_CSV", "IQ-T8", kT8)) {
        return false;
    }
    std::cout << "IMPORTSQL_CSV: PASS -- DELIM COMMA reads quoted cells, doubled quotes, "
                 "embedded commas and line breaks; memo cells are stored as memo text; PIPE "
                 "keeps a quote as data; SCHEMA proposes M for a line-break column "
                 "(1 exact block, 7 markers).\n";
    return true;
}

// Every expected line must appear in the block, in any order. Used where the
// block also holds machine-specific paths that an exact block cannot pin.
template <std::size_t N>
bool require_lines_in_transcript_block(const std::string& transcript,
                                       const char* label,
                                       const char* marker,
                                       const std::array<const char*, N>& required)
{
    std::vector<std::string> actual;
    std::string error;
    if (!transcript_block(transcript, std::string(marker) + "-BEGIN",
                          std::string(marker) + "-END", actual, error)) {
        std::cout << label << ": FAIL -- " << error << "\n";
        return false;
    }
    for (const char* want : required) {
        if (std::find(actual.begin(), actual.end(), std::string(want)) == actual.end()) {
            std::cout << label << ": FAIL -- " << marker << " is missing the line\n"
                      << "  expected: " << want << "\n";
            return false;
        }
    }
    return true;
}

bool validate_ddl_seed_csv(const std::string& transcript)
{
    static constexpr std::array<const char*, 5> kT1 = {{
        "IMPORT: OK",
        "DDL CREATE DBF: OK",
        "seeded_rows = 2",
        "source_bytes = 84",
        "source_sha256 = a20e2bd12738f640568a5ec65f4b089021ec11e46fcf527a77837f53e9e43df8"
    }};
    static constexpr std::array<const char*, 2> kT6 = {{
        "IMPORT: REFUSED",
        "DDL CREATE DBF: SEED CSV import did not finish (IMPORT: OK not reached); the new table was removed."
    }};
    static constexpr std::array<const char*, 4> kT8 = {{
        "DDL VALIDATE: FAILED",
        "errors    = 2",
        "- $.fields[0].source_name: expected string, got integer",
        "- $.fields[1].source_name: must not be empty when supplied"
    }};
    static constexpr std::array<const char*, 2> kT9 = {{
        "DDL VALIDATE: OK",
        "contract  = schema_json_v1"
    }};
    static constexpr std::array<const char*, 5> kMarkers = {{
        "DS_T7_failed_seed_left_nothing",
        "DS_T5_sidecars_written",
        "DS_T2_two_rows",
        "DS_T3_line_break_memo",
        "DS_T4_plain_memo_stored"
    }};
    if (!validate_true_marker_contract(transcript, "DDL_SEED_CSV", "DS_", kMarkers) ||
        !require_lines_in_transcript_block(transcript, "DDL_SEED_CSV", "DS-T1", kT1) ||
        !require_lines_in_transcript_block(transcript, "DDL_SEED_CSV", "DS-T6", kT6) ||
        !require_lines_in_transcript_block(transcript, "DDL_SEED_CSV", "DS-T8", kT8) ||
        !require_lines_in_transcript_block(transcript, "DDL_SEED_CSV", "DS-T9", kT9)) {
        return false;
    }
    std::cout << "DDL_SEED_CSV: PASS -- SEED CSV loads memo columns, records source_bytes "
                 "and source_sha256, fails and removes the table on a refused import; "
                 "VALIDATE checks source_name (4 blocks, 5 markers).\n";
    return true;
}

bool validate_json_rows(const std::string& transcript)
{
    static constexpr std::array<const char*, 4> kT1 = {{
        "IMPORT: OK",
        "seeded_rows = 3",
        "source_bytes = 262",
        "source_sha256 = 2a485130c92ed8715072a158348cbccd2637545af45d6c089d48e5cc674754ea"
    }};
    static constexpr std::array<const char*, 4> kT11 = {{
        "IMPORT: OK",
        "seeded_rows = 3",
        "source_bytes = 253",
        "source_sha256 = 40a96c5a43714fc91df1f8053738900d595cf9aa8195ca9e057f0d00b2ab61e7"
    }};
    static constexpr std::array<const char*, 4> kT12 = {{
        "IMPORT: OK",
        "seeded_rows = 3",
        "source_bytes = 259",
        "source_sha256 = 54a7efbb2ff93215a317ac46076468fa91ff3a6b4a951e009d2ce7325e23a639"
    }};
    static constexpr std::array<const char*, 5> kT13 = {{
        "line 1: key 'Nope' matches no field of the table. Nothing was imported.",
        "line 1: key 'Customer ID' holds a string, which a N field (CUSTOMER_ID) does not take. Nothing was imported.",
        "line 1: a nested object is not supported (flat records only). Nothing was imported.",
        "BORN (1 NULL cell): NULL cannot be stored in a field not declared NULL. Nothing was imported.",
        "DDL CREATE DBF: SEED NDJSON import did not finish (IMPORT: OK not reached); the new table was removed."
    }};
    static constexpr std::array<const char*, 10> kMarkers = {{
        "JR_T2_three_rows",
        "JR_T3_key_to_field",
        "JR_T4_escaped_line_break",
        "JR_T5_decimal_kept",
        "JR_T8_iso_date",
        "JR_T6_null_is_null",
        "JR_T7_booleans",
        "JR_T10_unicode_and_quote",
        "JR_T9_missing_keys_blank",
        "JR_T14_refused_left_nothing"
    }};
    if (!validate_true_marker_contract(transcript, "JSON_ROWS", "JR_", kMarkers) ||
        !require_lines_in_transcript_block(transcript, "JSON_ROWS", "JR-T1", kT1) ||
        !require_lines_in_transcript_block(transcript, "JSON_ROWS", "JR-T11", kT11) ||
        !require_lines_in_transcript_block(transcript, "JSON_ROWS", "JR-T12", kT12) ||
        !require_lines_in_transcript_block(transcript, "JSON_ROWS", "JR-T13", kT13)) {
        return false;
    }
    std::cout << "JSON_ROWS: PASS -- SEED NDJSON/JSON load flat objects through IMPORTSQL's "
                 "gates, EXPORT NDJSON/JSON writes byte-exact output that re-seeds, and four "
                 "kinds of bad input are refused (4 blocks, 10 markers).\n";
    return true;
}

bool validate_sqlite_schema(const std::string& transcript)
{
    static constexpr std::array<const char*, 16> kT1 = {{
        "DDL SCHEMA: OK",
        "object        = table people -> people",
        "fields        = 11",
        "PERSON_ID I  <- Person ID INTEGER",
        "FIRST_NAME C(20)  <- first name VARCHAR(20)",
        "notes M  <- notes TEXT",
        "amt N(12,2)  <- amt NUMERIC(10,2)",
        "big N(20,0)  <- big BIGINT",
        "ratio B  <- ratio REAL",
        "born D  <- born DATE",
        "seen T  <- seen DATETIME",
        "ok L  <- ok BOOLEAN",
        "wide C(300)  <- wide NVARCHAR(300)",
        "indexes       = 2",
        "relations     = 1",
        "skipped       = 1 (listed in x-sqlite.skipped)"
    }};
    static constexpr std::array<const char*, 2> kT2 = {{
        "DDL VALIDATE: OK",
        "contract  = schema_json_v1"
    }};
    static constexpr std::array<const char*, 2> kT3 = {{
        "DDL CREATE DBF: OK",
        "flavor = X64"
    }};
    static constexpr std::array<const char*, 4> kT6 = {{
        "DDL SCHEMA: OK",
        "object        = view v_people -> v_people",
        "PERSON_ID I  <- Person ID INTEGER",
        "amt N(12,2)  <- amt NUMERIC(10,2)"
    }};
    static constexpr std::array<const char*, 6> kT7 = {{
        "column pic: BLOB columns are refused (ruling S-b)",
        "column x: no declared type (ruling S-b: no type guessing; declare one or pass a schema)",
        "column n: declared type 'NUMERIC' has no (precision, scale); the rule needs them",
        "columns 'a b' and 'A_B' both become field A_B",
        "no table or view named 'nope' in fx.sqlite",
        "Nothing was written."
    }};
    // The missing-file and existing-output refusals carry machine paths, so
    // they are counted instead of matched whole.
    std::vector<std::string> t7;
    std::string error;
    if (!transcript_block(transcript, "SS-T7-BEGIN", "SS-T7-END", t7, error)) {
        std::cout << "SQLITE_SCHEMA: FAIL -- " << error << "\n";
        return false;
    }
    const auto count_prefix = [&](const char* prefix) {
        return std::count_if(t7.begin(), t7.end(), [&](const std::string& l) {
            return l.rfind(prefix, 0) == 0;
        });
    };
    if (count_prefix("DDL SCHEMA: REFUSED") != 7 || count_prefix("Nothing was written.") != 7 ||
        count_prefix("SQLite file not found: ") != 1 || count_prefix("output exists (add OVERWRITE): ") != 1) {
        std::cout << "SQLITE_SCHEMA: FAIL -- SS-T7 wants 7 refusals (one missing file, one existing output), "
                     "each ending 'Nothing was written.'\n";
        return false;
    }
    static constexpr std::array<const char*, 3> kMarkers = {{
        "SS_T4_schema_and_table",
        "SS_T5_fields_by_name",
        "SS_T8_nothing_written"
    }};
    if (!validate_true_marker_contract(transcript, "SQLITE_SCHEMA", "SS_", kMarkers) ||
        !require_lines_in_transcript_block(transcript, "SQLITE_SCHEMA", "SS-T1", kT1) ||
        !require_lines_in_transcript_block(transcript, "SQLITE_SCHEMA", "SS-T2", kT2) ||
        !require_lines_in_transcript_block(transcript, "SQLITE_SCHEMA", "SS-T3", kT3) ||
        !require_lines_in_transcript_block(transcript, "SQLITE_SCHEMA", "SS-T6", kT6) ||
        !require_lines_in_transcript_block(transcript, "SQLITE_SCHEMA", "SS-T7", kT7)) {
        return false;
    }
    std::cout << "SQLITE_SCHEMA: PASS -- DDL SCHEMA FROM SQLITE maps every declared type, "
                 "the schema validates and builds a table, a view maps, and seven bad inputs "
                 "are refused with nothing written (5 blocks, 3 markers).\n";
    return true;
}

bool validate_sqlite_import(const std::string& transcript)
{
    static constexpr std::array<const char*, 5> kT1 = {{
        "DDL SCHEMA: OK",
        "Delimiter: SQLITE",
        "IMPORT: OK",
        "Rows imported: 3",
        "seeded_rows = 3"
    }};
    static constexpr std::array<const char*, 3> kT9 = {{
        "NULL stored as blank: 2 (fields not declared NULL; ruling S-c)",
        "IMPORT: OK",
        "Rows imported: 3"
    }};
    static constexpr std::array<const char*, 6> kT11 = {{
        "row 1, column 'notes': BLOB values are refused (ruling S-b). Nothing was imported.",
        "column 'shoe' matches no field of the table. Nothing was imported.",
        "DDL CREATE DBF: SEED SQLITE TABLE has_blob import did not finish (IMPORT: OK not reached); the new table was removed.",
        "DDL CREATE DBF: SEED SQLITE TABLE extra import did not finish (IMPORT: OK not reached); the new table was removed.",
        "DDL CREATE DBF: SEED SQLITE TABLE nope import did not finish (IMPORT: OK not reached); the new table was removed.",
        "NULL AS is for delimited text; SQLITE writes null itself. Nothing was imported."
    }};
    std::vector<std::string> t11;
    std::string error;
    if (!transcript_block(transcript, "SI-T11-BEGIN", "SI-T11-END", t11, error)) {
        std::cout << "SQLITE_IMPORT: FAIL -- " << error << "\n";
        return false;
    }
    const bool missing_ok = std::any_of(t11.begin(), t11.end(), [](const std::string& l) {
        static const std::string tail = "; the new table was removed.";
        return l.rfind("DDL CREATE DBF: SEED SQLITE TABLE people source not found: ", 0) == 0 &&
               l.size() > tail.size() && l.compare(l.size() - tail.size(), tail.size(), tail) == 0;
    });
    if (!missing_ok) {
        std::cout << "SQLITE_IMPORT: FAIL -- SI-T11 is missing the missing-database refusal "
                     "('... source not found: <path>; the new table was removed.')\n";
        return false;
    }
    static constexpr std::array<const char*, 11> kMarkers = {{
        "SI_T2_three_rows",
        "SI_T3_name_and_key",
        "SI_T4_decimal_kept",
        "SI_T5_dates_typed",
        "SI_T6_booleans",
        "SI_T7_null_is_null",
        "SI_T8_text_with_comma",
        "SI_T10_view_rows",
        "SI_T10B_null_stored_blank",
        "SI_T11B_null_as_refused",
        "SI_T12_refused_left_nothing"
    }};
    if (!validate_true_marker_contract(transcript, "SQLITE_IMPORT", "SI_", kMarkers) ||
        !require_lines_in_transcript_block(transcript, "SQLITE_IMPORT", "SI-T1", kT1) ||
        !require_lines_in_transcript_block(transcript, "SQLITE_IMPORT", "SI-T9", kT9) ||
        !require_lines_in_transcript_block(transcript, "SQLITE_IMPORT", "SI-T11", kT11)) {
        return false;
    }
    std::cout << "SQLITE_IMPORT: PASS -- SEED SQLITE and IMPORTSQL FORMAT SQLITE load a table "
                 "and a view through IMPORTSQL's gates, NULL into a non-NULL field is stored "
                 "blank and counted, and five bad inputs are refused (3 blocks, 11 markers).\n";
    return true;
}

bool validate_export_memo_text(const std::string& transcript)
{
    static constexpr std::array<const char*, 1> kT5 = {{
        "EXPORT: MEMO TEXT is for CSV and PIPE; SDF has fixed widths and cannot hold memo text. Nothing was exported."
    }};
    static constexpr std::array<const char*, 1> kT6 = {{
        "EXPORT: MEMO TEXT refused at row 1, field NOTES: memo object 1 could not be read. Nothing was exported."
    }};
    static constexpr std::array<const char*, 1> kT7 = {{
        "EXPORT: MEMO TEXT refused at row 1, field NOTES: non-numeric ASCII memo pointer 'f'. Nothing was exported."
    }};
    static constexpr std::array<const char*, 16> kMarkers = {{
        "EXM_T1_default_writes_object_id",
        "EXM_T1_default_row3_is_number",
        "EXM_T2_three_rows",
        "EXM_T2_row1_text_back",
        "EXM_T2_row2_blank_back",
        "EXM_T2_row3_text_back",
        "EXM_T3_pipe_written",
        "EXM_T3_named_written",
        "EXM_T4_ram_memo_readable",
        "EXM_T4_three_rows",
        "EXM_T4_row1_text_back",
        "EXM_T4_row3_text_back",
        "EXM_T5_no_file",
        "EXM_T6_no_side_file",
        "EXM_T6_existing_file_untouched",
        "EXM_T7_no_file"
    }};
    if (!validate_true_marker_contract(transcript, "EXPORTMEMO", "EXM_", kMarkers) ||
        !require_exact_transcript_block(transcript, "EXPORTMEMO", "EXM-T5", kT5) ||
        !require_exact_transcript_block(transcript, "EXPORTMEMO", "EXM-T6", kT6) ||
        !require_exact_transcript_block(transcript, "EXPORTMEMO", "EXM-T7", kT7)) {
        return false;
    }
    std::cout << "EXPORTMEMO: PASS -- default EXPORT still writes memo object ids; MEMO TEXT "
                 "writes memo text that IMPORT reads back unchanged, on disk and through a "
                 "MINIDB container hydrated in RAM; SDF, an unreadable x64 memo and a refused "
                 "FoxPro memo refuse with no file left (3 exact blocks, 16 markers).\n";
    return true;
}

bool validate_tblnamelen(const std::string& transcript)
{
    // The refused name is shown as its first 40 bytes and "...", so a long
    // name never floods the console.
#define TNL_B40 "TNLBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB..."
#define TNL_WHY " is 193 bytes; this build allows at most 192 (file names are limited to 255 bytes, " \
                "and the engine adds up to 63 bytes for the extension and lock files)"
    static constexpr std::array<const char*, 1> kT2 = {{
        "CREATE failed: table name \"" TNL_B40 "\"" TNL_WHY
    }};
    static constexpr std::array<const char*, 2> kT3 = {{
        "COPY TO failed: table name \"" TNL_B40 "\"" TNL_WHY,
        "COPY TO AS failed: table name \"" TNL_B40 "\"" TNL_WHY
    }};
    static constexpr std::array<const char*, 1> kT4 = {{
        "SORT: table name \"" TNL_B40 "\"" TNL_WHY
    }};
    static constexpr std::array<const char*, 1> kT5 = {{
        "DDL CREATE DBF: table name \"" TNL_B40 "\"" TNL_WHY
    }};
#undef TNL_B40
#undef TNL_WHY
    static constexpr std::array<const char*, 7> kMarkers = {{
        "TNL_T1_192_created",
        "TNL_T1_pack_kept_one",
        "TNL_T1_fieldmgr_added_note",
        "TNL_T2_no_file",
        "TNL_T3_no_file",
        "TNL_T4_no_file",
        "TNL_T5_no_file"
    }};
    if (!validate_true_marker_contract(transcript, "TBLNAMELEN", "TNL_", kMarkers) ||
        !require_exact_transcript_block(transcript, "TBLNAMELEN", "TNL-T2", kT2) ||
        !require_exact_transcript_block(transcript, "TBLNAMELEN", "TNL-T3", kT3) ||
        !require_exact_transcript_block(transcript, "TBLNAMELEN", "TNL-T4", kT4) ||
        !require_exact_transcript_block(transcript, "TBLNAMELEN", "TNL-T5", kT5)) {
        return false;
    }
    std::cout << "TBLNAMELEN: PASS -- a 120-byte name works through CREATE, SQLSEL, PACK "
                 "and FIELDMGR; a 193-byte name is refused by CREATE, COPY TO, COPY TO AS, "
                 "SORT TO and DDL CREATE with no file left (4 exact blocks, 7 markers).\n";
    return true;
}

bool validate_bulk_numeric(const std::string& transcript)
{
    static constexpr std::array<const char*, 1> kT1 = {{
        "Imported 4 records from tmp/bulknum_good.csv"
    }};
    static constexpr std::array<const char*, 1> kT2 = {{
        "IMPORT: refused -- data row 2, column 1 (AMT): value does not fit N(8,2): \"123456.7\". Nothing was imported."
    }};
    static constexpr std::array<const char*, 1> kT3 = {{
        "IMPORT: refused -- data row 2, column 1 (AMT): invalid numeric for field: \"abc\". Nothing was imported."
    }};
    // The stored bytes, right-justified at scale, after COPY TO AS MSDOS (row
    // 2) and SORT (first and last row of the sorted output).
    static constexpr std::array<const char*, 4> kT4 = {{
        "TUPTALK LIST (3 entries):",
        "[0] type=C len=16 dec=0 raw=[    3.33B       ]",
        "[1] type=C len=16 dec=0 raw=[   -7.00C       ]",
        "[2] type=C len=16 dec=0 raw=[   12.50A       ]"
    }};
    static constexpr std::array<const char*, 6> kMarkers = {{
        "BN_T1_row1_12_50",
        "BN_T1_row2_rounds_to_3_33",
        "BN_T1_row3_minus_7",
        "BN_T1_row4_empty_is_blank",
        "BN_T2_nothing_appended",
        "BN_T3_nothing_appended"
    }};
    if (!validate_true_marker_contract(transcript, "BULKNUM", "BN_", kMarkers) ||
        !require_exact_transcript_block(transcript, "BULKNUM", "BN-T1", kT1) ||
        !require_exact_transcript_block(transcript, "BULKNUM", "BN-T2", kT2) ||
        !require_exact_transcript_block(transcript, "BULKNUM", "BN-T3", kT3) ||
        !require_exact_transcript_block(transcript, "BULKNUM", "BN-T4", kT4)) {
        return false;
    }
    std::cout << "BULKNUM: PASS -- four exact blocks (IMPORT good, too-wide refused, "
                 "text refused, COPY/SORT bytes) and 6 markers (values, blank, and "
                 "nothing appended on either refusal).\n";
    return true;
}

// ---------------------------------------------------------------------------
// DTSCHEMA_WRITE (2026-12-13, DTSCHEMA 4 PR 2) -- the writer's headers, read
// from disk, then the round-trip markers. A header check from the transcript
// alone could not see the file; a marker alone could not see the header.
bool validate_dtschema_write(const std::string& transcript)
{
    namespace fs = std::filesystem;
    namespace d = dottalk::dtschema;
    const fs::path tmp = dottalk::paths::get_slot(dottalk::paths::Slot::TMP);
    struct Want { const char* file; const char* kind_line; d::Kind kind; };
    const Want wants[] = {
        {"dtw4_def.dtschema", "KIND DEFINITION", d::Kind::Definition},
        {"dtw4_v2.dtschema",  "KIND DEFINITION", d::Kind::Definition},
        {"dtw4_ses.dtschema", "KIND SESSION",    d::Kind::Session},
    };
    bool ok = true;
    const auto now = fs::file_time_type::clock::now();
    for (const auto& w : wants) {
        const fs::path p = tmp / w.file;
        std::error_code ec;
        const auto when = fs::last_write_time(p, ec);
        if (ec) {
            std::cout << "DTSCHEMA_WRITE: FAIL -- " << p.string() << " was not written.\n";
            ok = false; continue;
        }
        if (now - when > std::chrono::minutes(15)) {
            std::cout << "DTSCHEMA_WRITE: FAIL -- " << p.string()
                      << " is older than 15 minutes, so THIS run did not write it.\n";
            ok = false; continue;
        }
        std::ifstream in(p, std::ios::binary);
        std::ostringstream all; all << in.rdbuf();
        const std::string text = all.str();
        std::istringstream lines(text);
        std::string l1, l2, l3;
        std::getline(lines, l1); std::getline(lines, l2); std::getline(lines, l3);
        auto chomp = [](std::string& v) { if (!v.empty() && v.back() == '\r') v.pop_back(); };
        chomp(l1); chomp(l2); chomp(l3);
        const auto h = d::read_header(text);
        const bool good = l1 == "DTSCHEMA 4" && l2 == w.kind_line &&
                          l3.rfind("WSID F", 0) == 0 &&
                          h.version == 4 && h.kind == w.kind && !h.legacy_spelling;
        std::cout << "DTSCHEMA_WRITE: " << (good ? "ok   " : "FAIL ") << w.file
                  << " -- [" << l1 << "] [" << l2 << "] [" << l3.substr(0, 6) << "...]\n";
        ok = ok && good;
    }
    static constexpr std::array<const char*, 10> kExpected = {{
        "DTW_T1_definition_file_loads",
        "DTW_T2_v2_keyword_file_loads",
        "DTW_T3_session_file_loads",
        "DTW_T4_definition_memo_loads",
        "DTW_T5_session_memo_loads",
        "DTW_T6_session_memo_hydrates_to_ram",
        "DTW_T7_minidb_hydrates_to_ram",
        "DTW_T8_definition_row_fmt",
        "DTW_T9_session_row_fmt",
        "DTW_T10_container_row_fmt"
    }};
    const bool markers = validate_true_marker_contract(transcript, "DTSCHEMA_WRITE", "DTW_", kExpected);
    return ok && markers;
}

// 2026-12-14, ruling B-j: engine= on CNX AREA lines; WORKSPACE LOAD pins it.
bool validate_dtschema_engine(const std::string& transcript)
{
    namespace fs = std::filesystem;
    const fs::path tmp = dottalk::paths::get_slot(dottalk::paths::Slot::TMP);
    bool ok = true;

    struct FileWant { const char* file; const char* engine; };
    const FileWant files[] = {
        {"dte_tree.dtschema",   "BPTREE"},
        {"dte_pinned.dtschema", "BPTREE"},
        {"dte_sorted.dtschema", "SORTED"},
    };
    const auto now = fs::file_time_type::clock::now();
    for (const auto& w : files) {
        const fs::path p = tmp / w.file;
        std::error_code ec;
        const auto when = fs::last_write_time(p, ec);
        if (ec || now - when > std::chrono::minutes(15)) {
            std::cout << "DTSCHEMA_ENGINE: FAIL -- " << p.string()
                      << (ec ? " was not written." : " is older than 15 minutes, so THIS run did not write it.")
                      << "\n";
            ok = false; continue;
        }
        std::ifstream in(p, std::ios::binary);
        std::string line, area;
        int cnx_lines = 0;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.rfind("AREA ", 0) == 0 && line.find("indextype=CNX") != std::string::npos) {
                ++cnx_lines; area = line;
            }
        }
        const std::string want = std::string("| engine=") + w.engine;
        const bool good = cnx_lines == 1 && area.size() >= want.size() &&
                          area.compare(area.size() - want.size(), want.size(), want) == 0;
        std::cout << "DTSCHEMA_ENGINE: " << (good ? "ok   " : "FAIL ") << w.file
                  << " -- [" << area << "]\n";
        ok = ok && good;
    }

    // After each fence, the next two INDEXENGINE lines.
    struct Fence { const char* fence; const char* session; const char* area; };
    const Fence fences[] = {
        {"DTE-P1-LOADED",    "INDEXENGINE: SORTED", "INDEXENGINE AREA: BPTREE (pinned by WORKSPACE LOAD)"},
        {"DTE-P1-REORDERED", "INDEXENGINE: SORTED", "INDEXENGINE AREA: BPTREE (pinned by WORKSPACE LOAD)"},
        {"DTE-P3-LOADED",    "INDEXENGINE: BPTREE", "INDEXENGINE AREA: SORTED (pinned by WORKSPACE LOAD)"},
        {"DTE-P4-REOPENED",  "INDEXENGINE: BPTREE", "INDEXENGINE AREA: BPTREE"},
        {"DTE-P5-ABSENT",    "INDEXENGINE: BPTREE", "INDEXENGINE AREA: SORTED (pinned by WORKSPACE LOAD)"},
        {"DTE-P6-BADWORD",   "INDEXENGINE: BPTREE", "INDEXENGINE AREA: BPTREE"},
    };
    auto trim = [](std::string v) {
        while (!v.empty() && (v.back() == '\r' || v.back() == ' ')) v.pop_back();
        std::size_t i = 0;
        while (i < v.size() && (v[i] == '.' || v[i] == ' ')) ++i;   // prompt dots
        return v.substr(i);
    };
    std::vector<std::string> lines;
    {
        std::istringstream in(transcript);
        std::string l;
        while (std::getline(in, l)) lines.push_back(trim(l));
    }
    std::size_t from = 0;
    for (const auto& f : fences) {
        std::size_t i = from;
        while (i < lines.size() && lines[i] != f.fence) ++i;
        if (i == lines.size()) {
            std::cout << "DTSCHEMA_ENGINE: FAIL -- fence " << f.fence << " not found (in order).\n";
            ok = false; continue;
        }
        std::string got_s, got_a;
        for (std::size_t j = i + 1; j < lines.size(); ++j) {
            if (got_s.empty() && lines[j].rfind("INDEXENGINE: ", 0) == 0) { got_s = lines[j]; continue; }
            if (!got_s.empty() && lines[j].rfind("INDEXENGINE", 0) == 0) { got_a = lines[j]; break; }
        }
        const bool good = got_s == f.session && got_a == f.area;
        std::cout << "DTSCHEMA_ENGINE: " << (good ? "ok   " : "FAIL ") << f.fence
                  << " -- [" << got_s << "] [" << got_a << "]";
        if (!good) std::cout << " expected [" << f.session << "] [" << f.area << "]";
        std::cout << "\n";
        ok = ok && good;
        from = i + 1;
    }

    if (transcript.find("engine='QUICKSORT' is not SORTED or BPTREE; not pinned.") == std::string::npos) {
        std::cout << "DTSCHEMA_ENGINE: FAIL -- the unknown engine word was not reported.\n";
        ok = false;
    }

    static constexpr std::array<const char*, 2> kExpected = {{
        "DTE_T1_pinned_tree_keeps_rid_order",
        "DTE_T2_pinned_tree_keeps_lname_order"
    }};
    const bool markers = validate_true_marker_contract(transcript, "DTSCHEMA_ENGINE", "DTE_", kExpected);
    return ok && markers;
}

// 2026-12-14: tree-direct SEEK. Both engines must give these exact answers.
bool validate_cnx_seek_tree(const std::string& transcript)
{
    struct Want { const char* tag; const char* line; };
    static const Want kWant[] = {
        {"C1",  "Found at 1."},      {"C2",  "Found at 6."},
        {"C3",  "Found at 5."},      {"C4",  "Not found."},
        {"C5",  "Near match at 1."}, {"C6",  "Not found."},
        {"C7",  "Near match at 5."}, {"C8",  "Found at 7."},   // C7: DESC (section 15)
        {"C9",  "INDEXSEEK(): 7"},   {"C10", "INDEXSEEK(): 7"},
        {"C11", "INDEXSEEK(): 0"},
    };
    auto trim = [](std::string v) {
        while (!v.empty() && (v.back() == '\r' || v.back() == ' ')) v.pop_back();
        std::size_t i = 0;
        while (i < v.size() && (v[i] == '.' || v[i] == ' ')) ++i;   // prompt dots
        return v.substr(i);
    };
    std::vector<std::string> lines;
    {
        std::istringstream in(transcript);
        std::string l;
        while (std::getline(in, l)) lines.push_back(trim(l));
    }
    auto is_answer = [](const std::string& l) {
        return l.rfind("Found at ", 0) == 0 || l.rfind("Near match at ", 0) == 0 ||
               l == "Not found." || l.rfind("INDEXSEEK(): ", 0) == 0;
    };
    bool ok = true;
    std::size_t from = 0;
    for (const char* tbl : {"STS", "STT"}) {
        int good = 0;
        for (const auto& w : kWant) {
            const std::string fence = std::string("ST|") + tbl + "|" + w.tag;
            std::size_t i = from;
            while (i < lines.size() && lines[i] != fence) ++i;
            if (i == lines.size()) {
                std::cout << "CNXSEEKTREE: FAIL -- fence " << fence << " not found (in order).\n";
                ok = false; continue;
            }
            from = i + 1;
            std::string got;
            for (std::size_t j = i + 1; j < lines.size() && lines[j].rfind("ST|", 0) != 0; ++j)
                if (is_answer(lines[j])) { got = lines[j]; break; }
            if (got == w.line) { ++good; continue; }
            std::cout << "CNXSEEKTREE: FAIL -- " << fence << " answered [" << got
                      << "], expected [" << w.line << "]\n";
            ok = false;
        }
        std::cout << "CNXSEEKTREE: " << tbl << (std::string(tbl) == "STS" ? " (SORTED) " : " (BPTREE) ")
                  << good << "/" << (sizeof(kWant) / sizeof(kWant[0])) << " answers exact\n";
        const std::string end = std::string("ST|") + tbl + "|END";
        std::size_t i = from;
        while (i < lines.size() && lines[i] != end) ++i;
        const std::string want_eng = std::string("INDEXENGINE: ") + (std::string(tbl) == "STS" ? "SORTED" : "BPTREE");
        bool eng = false;
        for (std::size_t j = i + 1; j < lines.size() && j < i + 4; ++j) if (lines[j] == want_eng) eng = true;
        if (!eng) {
            std::cout << "CNXSEEKTREE: FAIL -- " << tbl << " did not run under " << want_eng << "\n";
            ok = false;
        }
        from = i;
    }
    std::cout << "CNXSEEKTREE: " << (ok ? "PASS" : "FAIL") << "\n";
    return ok;
}

// 2026-12-14 PT: SEEK / INDEXSEEK under CDX through IIndexBackend::walkValue.
// The answers were recorded on the binary before the change.
bool validate_cdx_seek(const std::string& transcript)
{
    struct Want { const char* tag; const char* line; };
    static const Want kWant[] = {
        {"C1",  "Found at 1."},      {"C2",  "Found at 2."},
        {"C3",  "Found at 4."},      {"C4",  "Not found."},
        {"C5",  "Near match at 5."}, {"C6",  "Not found."},
        {"C7",  "Near match at 5."}, {"C8",  "Found at 3."},
        {"C9",  "Found at 3."},      {"C10", "Found at 5."},
        {"C11", "Not found."},       {"C12", "Near match at 4."},
        {"C13", "Found at 3."},      {"C14", "INDEXSEEK(): 4"},
        {"C15", "INDEXSEEK(): 5"},   {"C16", "INDEXSEEK(): 0"},
        {"C17", "INDEXSEEK(): 3"},
    };
    auto trim = [](std::string v) {
        while (!v.empty() && (v.back() == '\r' || v.back() == ' ')) v.pop_back();
        std::size_t i = 0;
        while (i < v.size() && (v[i] == '.' || v[i] == ' ')) ++i;   // prompt dots
        return v.substr(i);
    };
    std::vector<std::string> lines;
    {
        std::istringstream in(transcript);
        std::string l;
        while (std::getline(in, l)) lines.push_back(trim(l));
    }
    auto is_answer = [](const std::string& l) {
        return l.rfind("Found at ", 0) == 0 || l.rfind("Near match at ", 0) == 0 ||
               l == "Not found." || l.rfind("INDEXSEEK(): ", 0) == 0;
    };
    bool ok = true;
    int good = 0;
    std::size_t from = 0;
    for (const auto& w : kWant) {
        const std::string fence = std::string("CS|") + w.tag;
        std::size_t i = from;
        while (i < lines.size() && lines[i] != fence) ++i;
        if (i == lines.size()) {
            std::cout << "CDXSEEK: FAIL -- fence " << fence << " not found (in order).\n";
            ok = false; continue;
        }
        from = i + 1;
        std::string got;
        for (std::size_t j = i + 1; j < lines.size() && lines[j].rfind("CS|", 0) != 0; ++j)
            if (is_answer(lines[j])) { got = lines[j]; break; }
        if (got == w.line) { ++good; continue; }
        std::cout << "CDXSEEK: FAIL -- " << fence << " answered [" << got
                  << "], expected [" << w.line << "]\n";
        ok = false;
    }
    std::cout << "CDXSEEK: " << good << "/" << (sizeof(kWant) / sizeof(kWant[0]))
              << " answers exact\n";
    std::cout << "CDXSEEK: " << (ok ? "PASS" : "FAIL") << "\n";
    return ok;
}

// 2026-12-14 PT: SKIP / ERSATZ under CNX walk the index's own order.
bool validate_cnx_skip_order(const std::string& transcript)
{
    struct Want { const char* tag; const char* seq; };
    static const Want kWant[] = {
        {"K1", "5 2 3 1 4 6 T."}, {"K2", "6 4 1 3 2 5"}, {"K3", "6 4 1 3 2 5"},
        {"K4", "6 5 2 3 1 4"},    {"K5", "6 4"},         {"K6", "4 6"},
        {"K8", "4"},              {"K9", "6"},   // DESCENDING / ASCENDING words
    };
    auto trim = [](std::string v) {
        while (!v.empty() && (v.back() == '\r' || v.back() == ' ')) v.pop_back();
        std::size_t i = 0;
        while (i < v.size() && (v[i] == '.' || v[i] == ' ')) ++i;   // prompt dots
        return v.substr(i);
    };
    auto is_value = [](const std::string& l) {
        if (l == "T." || l == "F.") return true;
        if (l.empty()) return false;
        std::size_t i = (l[0] == '-') ? 1 : 0;
        if (i == l.size()) return false;
        for (; i < l.size(); ++i) if (!std::isdigit(static_cast<unsigned char>(l[i]))) return false;
        return true;
    };
    std::vector<std::string> lines;
    {
        std::istringstream in(transcript);
        std::string l;
        while (std::getline(in, l)) lines.push_back(trim(l));
    }
    bool ok = true;
    std::size_t from = 0;
    for (const char* tbl : {"KSS", "KST"}) {
        int good = 0;
        for (const auto& w : kWant) {
            const std::string fence = std::string("KS|") + tbl + "|" + w.tag;
            std::size_t i = from;
            while (i < lines.size() && lines[i] != fence) ++i;
            if (i == lines.size()) {
                std::cout << "CNX_SKIPORDER: FAIL -- fence " << fence << " not found (in order).\n";
                ok = false; continue;
            }
            from = i + 1;
            std::string got;
            for (std::size_t j = i + 1; j < lines.size() && lines[j].rfind("KS|", 0) != 0; ++j)
                if (is_value(lines[j])) got += (got.empty() ? "" : " ") + lines[j];
            if (got == w.seq) { ++good; continue; }
            std::cout << "CNX_SKIPORDER: FAIL -- " << fence << " walked [" << got
                      << "], expected [" << w.seq << "]\n";
            ok = false;
        }
        std::cout << "CNX_SKIPORDER: " << tbl << (std::string(tbl) == "KSS" ? " (SORTED) " : " (BPTREE) ")
                  << good << "/" << (sizeof(kWant) / sizeof(kWant[0])) << " walks exact\n";
    }
    std::cout << "CNX_SKIPORDER: " << (ok ? "PASS" : "FAIL") << "\n";
    return ok;
}

// 2026-12-14 PT: SKIP / GO TOP under a BPTREE CNX order walk the session tree.
bool validate_cnx_tree_walk(const std::string& transcript)
{
    struct Want { const char* tag; const char* seq; };
    static const Want kWant[] = {
        {"W1", "5 2 3 1 4 6 T."}, {"W2", "6 4 1 3 2 5"},     {"W3", "1 2"},
        {"W4", "6 5 3 7 1 4 T."}, {"W5", "4 1 7 3 5 6"},     {"W6", "6 5 3 7 1 4"},
        {"W7", "4 1 7 3 5 6 6"},  {"W8", "4 1 7 3 5 6"},     {"W9", "6 5 3 7 1 4 4"},
    };
    auto trim = [](std::string v) {
        while (!v.empty() && (v.back() == '\r' || v.back() == ' ')) v.pop_back();
        std::size_t i = 0;
        while (i < v.size() && (v[i] == '.' || v[i] == ' ')) ++i;   // prompt dots
        return v.substr(i);
    };
    auto is_value = [](const std::string& l) {
        if (l == "T." || l == "F.") return true;
        if (l.empty()) return false;
        std::size_t i = (l[0] == '-') ? 1 : 0;
        if (i == l.size()) return false;
        for (; i < l.size(); ++i) if (!std::isdigit(static_cast<unsigned char>(l[i]))) return false;
        return true;
    };
    std::vector<std::string> lines;
    {
        std::istringstream in(transcript);
        std::string l;
        while (std::getline(in, l)) lines.push_back(trim(l));
    }
    bool ok = true;
    std::size_t from = 0;
    for (const char* tbl : {"TWS", "TWT"}) {
        int good = 0;
        for (const auto& w : kWant) {
            const std::string fence = std::string("TW|") + tbl + "|" + w.tag;
            std::size_t i = from;
            while (i < lines.size() && lines[i] != fence) ++i;
            if (i == lines.size()) {
                std::cout << "CNX_TREEWALK: FAIL -- fence " << fence << " not found (in order).\n";
                ok = false; continue;
            }
            from = i + 1;
            std::string got;
            for (std::size_t j = i + 1; j < lines.size() && lines[j].rfind("TW|", 0) != 0; ++j)
                if (is_value(lines[j])) got += (got.empty() ? "" : " ") + lines[j];
            if (got == w.seq) { ++good; continue; }
            std::cout << "CNX_TREEWALK: FAIL -- " << fence << " walked [" << got
                      << "], expected [" << w.seq << "]\n";
            ok = false;
        }
        std::cout << "CNX_TREEWALK: " << tbl << (std::string(tbl) == "TWS" ? " (SORTED) " : " (BPTREE) ")
                  << good << "/" << (sizeof(kWant) / sizeof(kWant[0])) << " walks exact\n";
    }
    std::cout << "CNX_TREEWALK: " << (ok ? "PASS" : "FAIL") << "\n";
    return ok;
}

// 2026-12-14 PT: one answer table across every index container/engine pair.
bool validate_index_contract(const std::string& transcript)
{
    // The common answer: every pair gives it unless a marked cell says otherwise.
    struct Row { const char* row; const char* seq; };
    static const Row kCommon[] = {
        {"R1.1", "5 2 3 1 4 6 T."}, {"R1.2", "6 4 1 3 2 5"},   {"R1.3", "1 2"},
        {"R2.1", "6 4 1 3 2 5 T."}, {"R2.2", "5 2 3 1 4 6"},
        {"R3.1", "1 T."},  {"R3.2", "2 6"},  {"R3.3", "F. T."}, {"R3.4", "F. 5"},
        {"R3.5", "F. T."}, {"R3.6", "3 1 4"},
        {"R8.1", "6 4 2 1 5 3 T."},
        {"R4.1", "6 5 3 7 1 4 T."}, {"R4.2", "4 1 7 3 5 6"},   {"R4.3", "T. 7"},
        {"R5.1", "6 5 3 7 1 4 T."}, {"R5.2", "4 1 7 3 5 6 6"},
        {"R6.1", "6 5 3 7 1 4 T."},
        {"R9.1", "6 5 3 7 1 4 T."}, {"R9.2", "T. 7"},
        {"R10.1", "1 3 4 5 6 7 T."}, {"R10.2", "6 5 3 7 1 4 T."},
    };
    // Marked cells: where a pair differs today, recorded as it is, with why.
    // Each is a known difference for the index object to close; a change
    // that closes one must update its cell here.
    struct Mark { const char* tbl; const char* row; const char* seq; const char* why; };
    static const Mark kMarked[] = {
        {"ICR", "R3.4", "F.",             "RAM CDX ignores SET NEAR ON (Not found, lands at EOF)"},
        {"ICR", "R4.1", "5 3 1 4 6 T.",   "RAM CDX does not maintain on edits (pre-edit order)"},
        {"ICR", "R4.2", "6 4 1 3 5 5",    "RAM CDX does not maintain on edits (pre-edit order)"},
        {"ICR", "R5.1", "5 2 3 1 4 6 T.", "RAM CDX does not maintain on edits (pre-edit order)"},
        {"ICR", "R5.2", "6 4 1 3 2 5 5",  "RAM CDX does not maintain on edits (pre-edit order)"},
        {"ICR", "R6.1", "5 3 1 4 6 T.",   "RAM CDX does not maintain on edits (pre-edit order)"},
    };
    struct Pair { const char* tbl; const char* label; };
    static const Pair kPairs[] = {
        {"ICS", "CNX SORTED"}, {"ICB", "CNX BPTREE"}, {"ICD", "CDX disk"}, {"ICR", "CDX RAM"},
    };
    auto trim = [](std::string v) {
        while (!v.empty() && (v.back() == '\r' || v.back() == ' ')) v.pop_back();
        std::size_t i = 0;
        while (i < v.size() && (v[i] == '.' || v[i] == ' ')) ++i;   // prompt dots
        return v.substr(i);
    };
    auto is_value = [](const std::string& l) {
        if (l == "T." || l == "F.") return true;
        if (l.empty()) return false;
        std::size_t i = (l[0] == '-') ? 1 : 0;
        if (i == l.size()) return false;
        for (; i < l.size(); ++i) if (!std::isdigit(static_cast<unsigned char>(l[i]))) return false;
        return true;
    };
    std::vector<std::string> lines;
    {
        std::istringstream in(transcript);
        std::string l;
        while (std::getline(in, l)) lines.push_back(trim(l));
    }
    bool ok = true;
    std::size_t from = 0;
    int marked_seen = 0;
    for (const auto& p : kPairs) {
        int good = 0;
        for (const auto& r : kCommon) {
            const char* want = r.seq;
            const char* why = nullptr;
            for (const auto& m : kMarked)
                if (std::string(m.tbl) == p.tbl && std::string(m.row) == r.row) { want = m.seq; why = m.why; }
            const std::string fence = std::string("IC|") + p.tbl + "|" + r.row;
            std::size_t i = from;
            while (i < lines.size() && lines[i] != fence) ++i;
            if (i == lines.size()) {
                std::cout << "INDEX_CONTRACT: FAIL -- fence " << fence << " not found (in order).\n";
                ok = false; continue;
            }
            from = i + 1;
            std::string got;
            for (std::size_t j = i + 1; j < lines.size() && lines[j].rfind("IC|", 0) != 0; ++j)
                if (is_value(lines[j])) got += (got.empty() ? "" : " ") + lines[j];
            if (got == want) {
                ++good;
                if (why) { ++marked_seen; std::cout << "INDEX_CONTRACT: marked " << p.label << " " << r.row << ": " << why << "\n"; }
                continue;
            }
            std::cout << "INDEX_CONTRACT: FAIL -- " << p.label << " " << r.row << " answered [" << got
                      << "], expected [" << want << "]" << (why ? " (marked cell)" : "") << "\n";
            ok = false;
        }
        std::cout << "INDEX_CONTRACT: " << p.label << " " << good << "/"
                  << (sizeof(kCommon) / sizeof(kCommon[0])) << " rows exact\n";
    }
    std::cout << "INDEX_CONTRACT: " << marked_seen << " marked cell(s) hold as recorded\n";
    std::cout << "INDEX_CONTRACT: " << (ok ? "PASS" : "FAIL") << "\n";
    return ok;
}

// 2026-12-14: a RAM (VDISK) posture LOAD reattaches its CNX order.
bool validate_cnx_ramload(const std::string& transcript)
{
    bool ok = true;
    const std::size_t at = transcript.find("RL-LOADED");
    if (at == std::string::npos ||
        transcript.find("INDEXENGINE AREA: BPTREE (pinned by WORKSPACE LOAD)", at) == std::string::npos) {
        std::cout << "CNX_RAMLOAD: FAIL -- after LOAD the area was not pinned BPTREE "
                     "(no CNX backend attached to pin).\n";
        ok = false;
    }
    if (transcript.find("index not attached") != std::string::npos) {
        std::cout << "CNX_RAMLOAD: FAIL -- LOAD reported an index that did not attach.\n";
        ok = false;
    }
    static constexpr std::array<const char*, 5> kExpected = {{
        "RL_G0_rows_loaded",
        "RL_T1_top_is_A_without_set_order",
        "RL_T2_bottom_is_C",
        "RL_T3_append_placed_by_live_index",
        "RL_T4_append_survived_reopen"
    }};
    const bool markers = validate_true_marker_contract(transcript, "CNX_RAMLOAD", "RL_", kExpected);
    return ok && markers;
}

// 2026-12-14 self-describing objects D1. The TEXT report and the refusals are
// graded line for line; the JSON document is PARSED and compared whole, so the
// grade is about the contract (keys, order, values) and not about indentation.
bool validate_describe(const std::string& transcript)
{
    static constexpr std::array<const char*, 12> kT1 = {{
        "DESCRIBE DSCFIX  (describe_v1)",
        "kind: table  file: DSCFIX.dbf  records: 1  fields: 7",
        "#  FIELD  TYPE   LEN DEC  NULL  KEY      WIDTH  ALIGN  CAPTION",
        "1  ID     N        6   0  no    PRIMARY      6  right  ID",
        "2  NAME   C       20   0  no    -           20  left   NAME",
        "3  GPA    N        4   2  yes   -            6  right  GPA",
        "4  BORN   D        8   0  no    -            8  left   BORN",
        "5  OK     L        1   0  no    -            1  left   OK",
        "6  STAMP  T        8   0  no    -           14  left   STAMP",
        "7  QTY    I        4   0  no    -           11  right  QTY",
        "hints from: derived:length derived:type_numeric default:name derived:type_text derived:nullable_marker derived:type_T_displays_14 derived:type_I_displays_11",
        "stored display properties: none (database data has no display catalog)"
    }};
    static constexpr std::array<const char*, 5> kT3 = {{
        "DESCRIBE: AS TABLE needs an output path: DESCRIBE [<alias>] AS TABLE <out.dbf>.",
        "DESCRIBE: FIT needs a screen size as <cols>x<rows>, for example FIT 80x25.",
        "DESCRIBE: FUNCTION objects are not described yet (phase D4); DESCRIBE describes open tables for now.",
        "DESCRIBE: no open table with alias 'NOSUCH'.",
        "DESCRIBE: unknown output form 'XML'; use AS JSON, AS TEXT or AS TABLE <out.dbf>."
    }};
    // The DateTime column is 14 wide and the value is whole. Before D1 this
    // path printed `20261214` under an 8-wide STAMP header.
    static constexpr std::array<const char*, 3> kT4 = {{
        "RECNO ID       STAMP",
        "1        1 20261214183000",
        "1 record(s) listed (limit 20). Use SMARTLIST ALL to show more."
    }};

    if (!require_exact_transcript_block(transcript, "DESCRIBE", "DS-T1", kT1) ||
        !require_exact_transcript_block(transcript, "DESCRIBE", "DS-T3", kT3) ||
        !require_exact_transcript_block(transcript, "DESCRIBE", "DS-T4", kT4)) {
        return false;
    }

    std::vector<std::string> lines;
    std::string error;
    if (!transcript_block(transcript, "DS-T2-BEGIN", "DS-T2-END", lines, error)) {
        std::cout << "DESCRIBE: FAIL -- " << error << "\n";
        return false;
    }
    std::string text;
    for (const auto& l : lines) text += l + "\n";

    // One field per row: name, type, length, decimals, nullable, primary,
    // width, width rule, align, align rule.
    struct F { const char* n; const char* t; int len; int dec; bool nul; bool pk;
               int w; const char* wp; const char* al; const char* ap; };
    static constexpr F kFields[] = {
        {"ID",    "N",  6, 0, false, true,   6, "derived:length",             "right", "derived:type_numeric"},
        {"NAME",  "C", 20, 0, false, false, 20, "derived:length",             "left",  "derived:type_text"},
        {"GPA",   "N",  4, 2, true,  false,  6, "derived:nullable_marker",    "right", "derived:type_numeric"},
        {"BORN",  "D",  8, 0, false, false,  8, "derived:length",             "left",  "derived:type_text"},
        {"OK",    "L",  1, 0, false, false,  1, "derived:length",             "left",  "derived:type_text"},
        {"STAMP", "T",  8, 0, false, false, 14, "derived:type_T_displays_14", "left",  "derived:type_text"},
        {"QTY",   "I",  4, 0, false, false, 11, "derived:type_I_displays_11", "right", "derived:type_numeric"}
    };
    using nlohmann::ordered_json;
    ordered_json expected;
    expected["describe"] = "describe_v1";
    expected["object"] = ordered_json{{"kind", "table"}, {"alias", "DSCFIX"},
                                      {"file", "DSCFIX.dbf"}, {"records", 1}};
    expected["stored"] = "none (database data has no display catalog)";
    expected["fields"] = ordered_json::array();
    int ordinal = 0;
    for (const F& f : kFields) {
        ordered_json o;
        o["ordinal"] = ++ordinal;
        o["name"] = f.n;
        o["type"] = f.t;
        o["length"] = f.len;
        o["decimals"] = f.dec;
        o["nullable"] = f.nul;
        o["primary"] = f.pk;
        o["display_width"] = ordered_json{{"value", f.w}, {"prov", f.wp}};
        o["align"] = ordered_json{{"value", f.al}, {"prov", f.ap}};
        o["caption"] = ordered_json{{"value", f.n}, {"prov", "default:name"}};
        o["format"] = ordered_json{{"value", ""}, {"prov", "none"}};
        o["hidden"] = ordered_json{{"value", false}, {"prov", "default:shown"}};
        o["help"] = ordered_json{{"value", ""}, {"prov", "none"}};
        expected["fields"].push_back(std::move(o));
    }

    ordered_json actual;
    try {
        actual = ordered_json::parse(text);
    } catch (const std::exception& e) {
        std::cout << "DESCRIBE: FAIL -- DS-T2 is not valid JSON: " << e.what() << "\n";
        return false;
    }
    // ordered_json compares objects as ordered sequences, so a key moved out of
    // contract order fails here as surely as a wrong value.
    if (actual != expected) {
        std::cout << "DESCRIBE: FAIL -- DS-T2 JSON differs from the describe_v1 document\n"
                  << "  expected: " << expected.dump() << "\n"
                  << "  actual:   " << actual.dump() << "\n";
        return false;
    }

    std::cout << "DESCRIBE: PASS -- text report, five refusals and the LIST projection exact; "
                 "the describe_v1 JSON parsed and equal to the expected document in contract order.\n";
    return true;
}

bool validate_describe_stored(const std::string& transcript)
{
    auto squeeze = [](const std::string& in) {
        std::string out;
        bool sp = false;
        for (char c : in) {
            if (c == ' ' || c == '\t') { sp = true; continue; }
            if (sp && !out.empty()) out += ' ';
            sp = false;
            out += c;
        }
        return out;
    };
    auto block_has = [&](const char* id, const std::vector<std::string>& want) {
        std::vector<std::string> lines;
        std::string error;
        if (!transcript_block(transcript, std::string(id) + "-BEGIN", std::string(id) + "-END", lines, error)) {
            std::cout << "DESCRIBE_STORED: FAIL -- " << error << "\n";
            return false;
        }
        for (auto& l : lines) l = squeeze(l);
        for (const auto& w : want) {
            if (std::find(lines.begin(), lines.end(), squeeze(w)) == lines.end()) {
                std::cout << "DESCRIBE_STORED: FAIL -- " << id << " has no line '" << w << "'\n";
                return false;
            }
        }
        return true;
    };

    static constexpr std::array<const char*, 9> kT2 = {{
        "DESCRIBE DSCDOM  (describe_v1)",
        "kind: table  file: DSCDOM.dbf  records: 0  fields: 4",
        "#  FIELD   TYPE   LEN DEC  NULL  KEY      WIDTH  ALIGN  CAPTION",
        "1  ID      N        6   0  no    -            6  right  ID",
        "2  NAME    C       20   0  no    -           20  left   Customer name",
        "3  PRICE   N        8   2  no    -           10  right  Price  [domain=MONEY format=999,999.99 help]",
        "4  SECRET  C       10   0  no    -           10  left   SECRET  [hidden]",
        "hints from: derived:length derived:type_numeric default:name derived:type_text stored domain:MONEY",
        "stored display properties: 3 field(s) from database describe_fixture"
    }};
    static constexpr std::array<const char*, 4> kT4 = {{
        "DDL DISPLAY: DSCDOM.dbf FROM DSCDOM.schema.json",
        "display = 0 field(s) written, 3 unchanged; 0 domain(s) written, 1 unchanged",
        "display: stored in database describe_fixture",
        "DDL DISPLAY: OK"
    }};
    static constexpr std::array<const char*, 7> kT5 = {{
        "DESCRIBE DSCKID  (describe_v1)",
        "kind: table  file: DSCKID.dbf  records: 0  fields: 2",
        "#  FIELD  TYPE   LEN DEC  NULL  KEY      WIDTH  ALIGN  CAPTION",
        "1  CODE   C        4   0  no    -            4  left   CODE",
        "2  COST   N        9   2  no    -           12  right  COST  [domain=MONEY format=999,999.99 help]",
        "hints from: derived:length derived:type_text default:name stored domain:MONEY",
        "stored display properties: 1 field(s) from database child"
    }};
    static constexpr std::array<const char*, 11> kT6 = {{
        "DDL DISPLAY: DSCDOM.dbf FROM DSCBAD.schema.json",
        "DDL DISPLAY: display properties NOT stored: DISPLAY: DSCDOM.NAME has unknown key 'captoin' (known: caption, msgid, format, align, width, hidden, help, domain)",
        "DESCRIBE DSCDOM  (describe_v1)",
        "kind: table  file: DSCDOM.dbf  records: 0  fields: 4",
        "#  FIELD   TYPE   LEN DEC  NULL  KEY      WIDTH  ALIGN  CAPTION",
        "1  ID      N        6   0  no    -            6  right  ID",
        "2  NAME    C       20   0  no    -           20  left   Customer name",
        "3  PRICE   N        8   2  no    -           10  right  Price  [domain=MONEY format=999,999.99 help]",
        "4  SECRET  C       10   0  no    -           10  left   SECRET  [hidden]",
        "hints from: derived:length derived:type_numeric default:name derived:type_text stored domain:MONEY",
        "stored display properties: 3 field(s) from database describe_fixture"
    }};

    static constexpr std::array<const char*, 6> kT9 = {{
        "# Name Type Len Dec Caption",
        "- ---- ---- --- ---",
        "1 ID     N      6   0 -",
        "2 NAME   C     20   0 Customer name",
        "3 PRICE  N      8   2 Price",
        "4 SECRET C     10   0 -"
    }};

    if (!block_has("DSS-T1", {
            "DDL CREATE DBF: OK",
            "display = 3 field(s) written, 0 unchanged; 1 domain(s) written, 0 unchanged",
            "display: stored in database describe_fixture"}) ||
        !require_exact_transcript_block(transcript, "DESCRIBE_STORED", "DSS-T2", kT2) ||
        !require_exact_transcript_block(transcript, "DESCRIBE_STORED", "DSS-T9", kT9) ||
        !require_exact_transcript_block(transcript, "DESCRIBE_STORED", "DSS-T4", kT4) ||
        !require_exact_transcript_block(transcript, "DESCRIBE_STORED", "DSS-T5", kT5) ||
        !require_exact_transcript_block(transcript, "DESCRIBE_STORED", "DSS-T6", kT6) ||
        !block_has("DSS-T7", {
            "DESCRIBE DSCDOM: 4 field row(s) written to DSCOUT.dbf",
            "DESCRIBE: DSCOUT.dbf already exists; erase it or pick another name.",
            "1 ID ID default:name none",
            "2 NAME Customer name stored none",
            "3 PRICE Price stored domain:MONEY MONEY",
            "4 SECRET SECRET default:name none",
            "4 record(s) listed (limit 20). Use SMARTLIST ALL to show more."}) ||
        !block_has("DSS-T8", {
            "DDL VALIDATE: OK",
            "DDL VALIDATE: FAILED",
            "errors = 1",
            "- DISPLAY: field NAME display has unknown key 'captoin' (known: caption, msgid, format, align, width, hidden, help, domain)"})) {
        return false;
    }

    std::vector<std::string> lines;
    std::string error;
    if (!transcript_block(transcript, "DSS-T3-BEGIN", "DSS-T3-END", lines, error)) {
        std::cout << "DESCRIBE_STORED: FAIL -- " << error << "\n";
        return false;
    }
    std::string text;
    for (const auto& l : lines) text += l + "\n";
    nlohmann::ordered_json j;
    try {
        j = nlohmann::ordered_json::parse(text);
    } catch (const std::exception& e) {
        std::cout << "DESCRIBE_STORED: FAIL -- DSS-T3 is not valid JSON: " << e.what() << "\n";
        return false;
    }
    auto fail = [](const std::string& why) {
        std::cout << "DESCRIBE_STORED: FAIL -- DSS-T3 " << why << "\n";
        return false;
    };
    try {
        if (j.at("stored") != "3 field(s) from database describe_fixture") return fail("stored source");
        const auto& f = j.at("fields");
        if (f.size() != 4) return fail("field count");
        const auto& name = f.at(1);
        if (name.at("caption") != nlohmann::ordered_json{{"value", "Customer name"}, {"prov", "stored"},
                                                         {"msgid", "dsc.customer_name"}})
            return fail("NAME caption: " + name.at("caption").dump());
        const auto& price = f.at(2);
        if (price.at("domain") != "MONEY") return fail("PRICE domain");
        if (price.at("format") != nlohmann::ordered_json{{"value", "999,999.99"}, {"prov", "domain:MONEY"}})
            return fail("PRICE format: " + price.at("format").dump());
        if (price.at("display_width") != nlohmann::ordered_json{{"value", 10}, {"prov", "domain:MONEY"}})
            return fail("PRICE width: " + price.at("display_width").dump());
        if (price.at("help") != nlohmann::ordered_json{{"value", "An amount in dollars"}, {"prov", "domain:MONEY"}})
            return fail("PRICE help: " + price.at("help").dump());
        if (price.at("length") != 8 || price.at("decimals") != 2) return fail("PRICE facts changed");
        const auto& secret = f.at(3);
        if (secret.at("hidden") != nlohmann::ordered_json{{"value", true}, {"prov", "stored"}})
            return fail("SECRET hidden: " + secret.at("hidden").dump());
    } catch (const std::exception& e) {
        return fail(std::string("missing key: ") + e.what());
    }

    std::cout << "DESCRIBE_STORED: PASS -- DDL stores display blocks and a domain; DESCRIBE text, JSON and "
                 "AS TABLE report them with provenance; a child database resolves the parent's domain; "
                 "a re-run writes nothing; a misspelled key is refused with nothing stored and fails DDL VALIDATE.\n";
    return true;
}

// 2026-12-15 self-describing objects phase D3a: DESCRIBE FIT <cols>x<rows>.
bool validate_describe_fit(const std::string& transcript)
{
    static constexpr std::array<const char*, 17> kDescribe = {{
        "DESCRIBE DSCFIT  (describe_v1)",
        "kind: table  file: DSCFIT.dbf  records: 0  fields: 12",
        "#  FIELD     TYPE   LEN DEC  NULL  KEY      WIDTH  ALIGN  CAPTION",
        "1  ID        N        6   0  no    -            6  right  Order number",
        "2  CUST      C       30   0  no    -           30  left   Customer",
        "3  ORDERED   D        8   0  no    -            8  left   Ordered on",
        "4  QTY       N        5   0  no    -            5  right  QTY",
        "5  PRICE     N        9   2  no    -            9  right  Unit price",
        "6  TOTAL     N       11   2  no    -           11  right  TOTAL",
        "7  STATUS    C        1   0  no    -            1  left   STATUS",
        "8  SHIPTO    C      100   0  no    -          100  left   Ship-to address",
        "9  INTERNAL  C       10   0  no    -           10  left   INTERNAL  [hidden]",
        "10  UPDATED   T        8   0  no    -           14  left   UPDATED",
        "11  NOTES     M        8   0  no    -            8  left   NOTES",
        "12  ACTIVE    L        1   0  no    -            1  left   ACTIVE",
        "hints from: derived:length derived:type_numeric stored derived:type_text default:name derived:type_T_displays_14",
        "stored display properties: 6 field(s) from database describe_fit_fixture"
    }};
    auto with_describe = [&](std::initializer_list<const char*> fit) {
        std::vector<std::string> v(kDescribe.begin(), kDescribe.end());
        for (const char* l : fit) v.emplace_back(l);
        return v;
    };
    const std::vector<std::string> kT2 = with_describe({
        "FIT 80x25  (derived:fit_v1; grid chrome 3 lines, form chrome 2 lines)",
        "grid: 22 data rows, 4 page(s) of columns",
        "page 1: ID(12) CUST(30) ORDERED(10) QTY(5) PRICE(10)  = 71 cells",
        "page 2: TOTAL(11) STATUS(6)  = 18 cells",
        "page 3: SHIPTO(80, cut)  = 80 cells",
        "page 4: UPDATED(14) NOTES(8) ACTIVE(6)  = 30 cells",
        "hidden, not shown: INTERNAL",
        "form: label 15, value 62, 23 fields per page, 1 page(s), two-up no",
        "cut in the form: SHIPTO (wider than value) NOTES (memo)"});
    const std::vector<std::string> kT3 = with_describe({
        "FIT 132x43  (derived:fit_v1; grid chrome 3 lines, form chrome 2 lines)",
        "grid: 40 data rows, 2 page(s) of columns",
        "page 1: ID(12) CUST(30) ORDERED(10) QTY(5) PRICE(10) TOTAL(11) STATUS(6)  = 90 cells",
        "page 2: SHIPTO(100) UPDATED(14) NOTES(8) ACTIVE(6)  = 131 cells",
        "hidden, not shown: INTERNAL",
        "form: label 15, value 114, 41 fields per page, 1 page(s), two-up no",
        "cut in the form: NOTES (memo)"});
    static constexpr std::array<const char*, 6> kT6 = {{
        "DESCRIBE: FIT needs a screen size as <cols>x<rows>, for example FIT 80x25.",
        "DESCRIBE: FIT needs a screen size as <cols>x<rows>, for example FIT 80x25; got '80by25'.",
        "DESCRIBE: FIT size 10x10 is out of range; columns 20..1000, rows 5..500.",
        "DESCRIBE: FIT is not written to a table; use FIT ... AS TEXT or AS JSON.",
        "DESCRIBE: FIT is for tables; an agent has no fields to lay out.",
        "DESCRIBE: FIT given twice."
    }};

    auto exact = [&](const char* id, const std::vector<std::string>& want) {
        std::vector<std::string> got;
        std::string error;
        if (!transcript_block(transcript, std::string(id) + "-BEGIN", std::string(id) + "-END", got, error)) {
            std::cout << "DESCRIBE_FIT: FAIL -- " << error << "\n";
            return false;
        }
        if (got.size() != want.size()) {
            std::cout << "DESCRIBE_FIT: FAIL -- " << id << " expected " << want.size()
                      << " line(s), got " << got.size() << "\n";
            return false;
        }
        for (std::size_t i = 0; i < want.size(); ++i) {
            if (got[i] != want[i]) {
                std::cout << "DESCRIBE_FIT: FAIL -- " << id << " line " << (i + 1) << " mismatch\n"
                          << "  expected: " << want[i] << "\n"
                          << "  actual  : " << got[i] << "\n";
                return false;
            }
        }
        return true;
    };
    auto fit_block = [&](const char* id, nlohmann::ordered_json& out) {
        std::vector<std::string> lines;
        std::string error;
        if (!transcript_block(transcript, std::string(id) + "-BEGIN", std::string(id) + "-END", lines, error)) {
            std::cout << "DESCRIBE_FIT: FAIL -- " << error << "\n";
            return false;
        }
        std::string text;
        for (const auto& l : lines) text += l + "\n";
        try {
            out = nlohmann::ordered_json::parse(text).at("fit");
        } catch (const std::exception& e) {
            std::cout << "DESCRIBE_FIT: FAIL -- " << id << " has no parsable fit block: " << e.what() << "\n";
            return false;
        }
        return true;
    };

    {
        std::vector<std::string> t1;
        std::string error;
        if (!transcript_block(transcript, "DSF-T1-BEGIN", "DSF-T1-END", t1, error)) {
            std::cout << "DESCRIBE_FIT: FAIL -- " << error << "\n";
            return false;
        }
        for (const char* w : {"DDL CREATE DBF: OK",
                              "display = 6 field(s) written, 0 unchanged; 0 domain(s) written, 0 unchanged"}) {
            if (std::find(t1.begin(), t1.end(), std::string(w)) == t1.end()) {
                std::cout << "DESCRIBE_FIT: FAIL -- DSF-T1 has no line '" << w << "'\n";
                return false;
            }
        }
    }
    if (!exact("DSF-T2", kT2) || !exact("DSF-T3", kT3) ||
        !require_exact_transcript_block(transcript, "DESCRIBE_FIT", "DSF-T6", kT6)) {
        return false;
    }

    // DSF-T4: the whole fit block, keys in contract order (ordered_json
    // compares order too).
    static const char* kFit80 = R"({
  "request": "80x25", "cols": 80, "rows": 25, "unit": "cell",
  "columns_shown": ["ID", "CUST", "ORDERED", "QTY", "PRICE"],
  "columns_paged": ["TOTAL", "STATUS", "SHIPTO", "UPDATED", "NOTES", "ACTIVE"],
  "skipped_hidden": ["INTERNAL"],
  "grid": {"chrome_lines": 3, "column_gap": 1, "rows_visible": 22, "row_height": 1, "pages": 4,
    "columns": [
      {"name": "ID", "header": "Order number", "width": 12, "page": 1, "truncated": false},
      {"name": "CUST", "header": "Customer", "width": 30, "page": 1, "truncated": false},
      {"name": "ORDERED", "header": "Ordered on", "width": 10, "page": 1, "truncated": false},
      {"name": "QTY", "header": "QTY", "width": 5, "page": 1, "truncated": false},
      {"name": "PRICE", "header": "Unit price", "width": 10, "page": 1, "truncated": false},
      {"name": "TOTAL", "header": "TOTAL", "width": 11, "page": 2, "truncated": false},
      {"name": "STATUS", "header": "STATUS", "width": 6, "page": 2, "truncated": false},
      {"name": "SHIPTO", "header": "Ship-to address", "width": 80, "page": 3, "truncated": true},
      {"name": "UPDATED", "header": "UPDATED", "width": 14, "page": 4, "truncated": false},
      {"name": "NOTES", "header": "NOTES", "width": 8, "page": 4, "truncated": false},
      {"name": "ACTIVE", "header": "ACTIVE", "width": 6, "page": 4, "truncated": false}]},
  "record_layout": {"chrome_lines": 2, "label_sep": 3, "label_width": 15, "value_width": 62,
    "fields_per_page": 23, "pages": 1, "two_up": false,
    "truncated": [{"name": "SHIPTO", "reason": "wider than value"}, {"name": "NOTES", "reason": "memo"}]},
  "prov": "derived:fit_v1"
})";
    nlohmann::ordered_json got;
    if (!fit_block("DSF-T4", got)) return false;
    const auto want = nlohmann::ordered_json::parse(kFit80);
    if (got != want) {
        std::cout << "DESCRIBE_FIT: FAIL -- DSF-T4 fit block differs\n  expected: " << want.dump()
                  << "\n  actual  : " << got.dump() << "\n";
        return false;
    }

    // DSF-T5: a very wide, very short screen.
    if (!fit_block("DSF-T5", got)) return false;
    try {
        const auto& g = got.at("grid");
        const auto& f = got.at("record_layout");
        if (got.at("request") != "1000x8" || got.at("columns_shown").size() != 11 ||
            !got.at("columns_paged").empty() || g.at("pages") != 1 || g.at("rows_visible") != 5 ||
            f.at("two_up") != true || f.at("fields_per_page") != 6 || f.at("pages") != 2 ||
            f.at("value_width") != 982) {
            std::cout << "DESCRIBE_FIT: FAIL -- DSF-T5 1000x8 layout: " << got.dump() << "\n";
            return false;
        }
    } catch (const std::exception& e) {
        std::cout << "DESCRIBE_FIT: FAIL -- DSF-T5 missing key: " << e.what() << "\n";
        return false;
    }

    std::cout << "DESCRIBE_FIT: PASS -- FIT 80x25 and 132x43 reports exact (stored captions as headers, "
                 "hidden skipped, wide field cut, memo flagged); the 80x25 JSON fit block equal in order; "
                 "1000x8 one page and two-up; six refusals exact.\n";
    return true;
}

// 2026-12-14 self-describing objects phase U2: TRANSFORM() pictures through
// cli::picture. Results are printed inside [ ] so the padding is graded.
bool validate_transform_picture(const std::string& transcript)
{
    static constexpr std::array<const char*, 13> kT1 = {{
        "[  1,234.50]",
        "[     12.50]",
        "[  0.50]",
        "[-12.50]",
        "[******]",
        "[**********]",
        "[2.68]",
        "[ -3]",
        "[***42]",
        "[      ]",
        "[12.50 ]",
        "[$12.50]",
        "[$1234.50]"
    }};
    static constexpr std::array<const char*, 6> kT2 = {{
        "[ABC]",
        "[ABc-ef]",
        "[ABc-de]",
        "[  ab]",
        "[ ab ]",
        "[hello]"
    }};
    // TP-T3: the four refusals exactly; then the DDL VALIDATE lines that do not
    // name a machine path (schema = / validator = are skipped).
    static constexpr std::array<const char*, 7> kT3 = {{
        "FORMULA error: function evaluation failed: TRANSFORM(): picture function @K is not supported; supported: function codes @! @Z @B @J @I @R @$; template 9 # * . , X ! A N L and literals -- in: TRANSFORM(1, \"@K 999\")",
        "FORMULA error: function evaluation failed: TRANSFORM(): picture function @^ is not supported; supported: function codes @! @Z @B @J @I @R @$; template 9 # * . , X ! A N L and literals -- in: TRANSFORM(1, \"@^\")",
        "FORMULA error: function evaluation failed: TRANSFORM(): picture template character '$' is not supported (use @$ for a currency sign); supported: function codes @! @Z @B @J @I @R @$; template 9 # * . , X ! A N L and literals -- in: TRANSFORM(1, \"$999.99\")",
        "FORMULA error: function evaluation failed: TRANSFORM(): picture template character 'Y' (Y/N logical) is not supported; supported: function codes @! @Z @B @J @I @R @$; template 9 # * . , X ! A N L and literals -- in: TRANSFORM(\"T\", \"Y\")",
        "DDL VALIDATE: FAILED",
        "errors    = 1",
        "- DISPLAY: field PRICE display format: picture template character '$' is not supported (use @$ for a currency sign); supported: function codes @! @Z @B @J @I @R @$; template 9 # * . , X ! A N L and literals"
    }};

    if (!require_exact_transcript_block(transcript, "TRANSFORM_PICTURE", "TP-T1", kT1) ||
        !require_exact_transcript_block(transcript, "TRANSFORM_PICTURE", "TP-T2", kT2)) {
        return false;
    }
    std::vector<std::string> lines;
    std::string error;
    if (!transcript_block(transcript, "TP-T3-BEGIN", "TP-T3-END", lines, error)) {
        std::cout << "TRANSFORM_PICTURE: FAIL -- " << error << "\n";
        return false;
    }
    std::vector<std::string> kept;
    for (const auto& l : lines) {
        if (l.rfind("schema ", 0) == 0 || l.rfind("validator ", 0) == 0) continue;
        kept.push_back(l);
    }
    if (kept.size() != kT3.size()) {
        std::cout << "TRANSFORM_PICTURE: FAIL -- TP-T3 expected " << kT3.size()
                  << " line(s), got " << kept.size() << "\n";
        return false;
    }
    for (std::size_t i = 0; i < kT3.size(); ++i) {
        if (kept[i] != kT3[i]) {
            std::cout << "TRANSFORM_PICTURE: FAIL -- TP-T3 line " << (i + 1) << " mismatch\n"
                      << "  expected: " << kT3[i] << "\n"
                      << "  actual  : " << kept[i] << "\n";
            return false;
        }
    }
    std::cout << "TRANSFORM_PICTURE: PASS -- 13 number pictures, 6 text pictures and 5 refusals exact.\n";
    return true;
}


// 2026-12-14 self-describing objects phase U (rulings U-a..U-h). Golden text of
// the field-list reports, recorded BEFORE they move onto describe_fields, so
// the move is graded against it (U-a: text unchanged). Compared RAW: only a
// carriage return and the CLI's ". " prompt prefix are removed, so a column
// that shifts by one space, a lost trailing pad or a new blank line goes red.
namespace {
bool field_reports_raw_block(const std::string& transcript, const char* marker,
                             std::vector<std::string>& out)
{
    const std::string b = std::string(marker) + "-BEGIN";
    const std::string e = std::string(marker) + "-END";
    const std::size_t at = transcript.find(b);
    if (at == std::string::npos) return false;
    const std::size_t body = transcript.find('\n', at);
    if (body == std::string::npos) return false;
    const std::size_t end = transcript.find(e, body + 1);
    if (end == std::string::npos) return false;
    std::istringstream in(transcript.substr(body + 1, end - body - 1));
    std::string l;
    while (std::getline(in, l)) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        while (l.size() >= 2 && l[0] == '.' && l[1] == ' ') l.erase(0, 2);
        out.push_back(l);
    }
    // The last line is the prompt that echoed the END marker's FORMULA.
    while (!out.empty() && (out.back().empty() || out.back() == ".")) out.pop_back();
    return true;
}

template <std::size_t N>
bool field_reports_compare(const std::string& transcript, const char* marker,
                           const char* anchor, const std::array<const char*, N>& want)
{
    std::vector<std::string> got;
    if (!field_reports_raw_block(transcript, marker, got)) {
        std::cout << "FIELD_REPORTS: FAIL -- markers " << marker << "-BEGIN/END not found\n";
        return false;
    }
    std::size_t from = 0;
    if (anchor) {
        while (from < got.size() && got[from] != anchor) ++from;
        if (from == got.size()) {
            std::cout << "FIELD_REPORTS: FAIL -- " << marker << " has no line '" << anchor << "'\n";
            return false;
        }
    }
    for (std::size_t i = 0; i < N; ++i) {
        const std::size_t j = from + i;
        const std::string have = j < got.size() ? got[j] : std::string("<missing>");
        if (have != want[i]) {
            std::cout << "FIELD_REPORTS: FAIL -- " << marker << " line " << (i + 1) << " differs\n"
                      << "  expected: [" << want[i] << "]\n"
                      << "  actual  : [" << have << "]\n";
            return false;
        }
    }
    return true;
}
} // namespace

// 2026-12-15 AIF-204 agent objects A1. Printed blocks are graded line for
// line; the two .mmd files MERMAID wrote are read back and compared byte for
// byte, so the indentation Mermaid needs is graded too.
bool validate_agent_mermaid(const std::string& transcript)
{
    static constexpr std::array<const char*, 5> kT1 = {{
        "AGENT LIST  (agent_v1)",
        "AGENT     CLASSES             EFFECT   ENGINE     STATUS    PHASE",
        "MERMAID   INLINE              PRODUCE  CODE       active    A1",
        "CLEANUP   -                   CHANGE   CODE       proposed  A3",
        "2 agent(s). DESCRIBE AGENT <name> for one agent's contract."
    }};
    static constexpr std::array<const char*, 10> kT2 = {{
        "DESCRIBE AGENT MERMAID  (agent_v1)",
        "summary:    Draws a Mermaid ER diagram of open tables: fields, primary keys and the relations between them.",
        "classes:    INLINE",
        "effect:     PRODUCE",
        "engine:     CODE",
        "permission: none of its own: reads only tables the caller has open, writes only under TMP/agents",
        "call:       AGENT MERMAID <alias> | ALL  [TO <file.mmd>]",
        "output:     file (.mmd Mermaid text), also printed",
        "scope:      TMP/agents (write)",
        "status:     active  (phase A1 (ER diagram); A2 adds charts from data, interactive mode and SVG)"
    }};
    static const char* const kHead =
        "%% AGENT MERMAID (agent objects A1): ER diagram of open tables; facts from the table headers and live relations\n"
        "erDiagram\n";
    static const char* const kPar =
        "    AGMPAR {\n"
        "        N(6) ID PK\n"
        "        C(20) NAME\n"
        "    }\n";
    static const char* const kChd3 =
        "    AGMCHD {\n"
        "        N(6) LINE\n"
        "        N(6) PAR_ID FK\n"
        "        N(6) KID\n"
        "        N(8,2) AMT\n"
        "        D WHEN\n"
        "        L PAID\n"
        "    }\n";
    // Under ALL the lookup AGMLKP is drawn too, so KID becomes a foreign key.
    static const char* const kChd4 =
        "    AGMCHD {\n"
        "        N(6) LINE\n"
        "        N(6) PAR_ID FK\n"
        "        N(6) KID FK\n"
        "        N(8,2) AMT\n"
        "        D WHEN\n"
        "        L PAID\n"
        "    }\n";
    static const char* const kRest4 =
        "    AGMSOLO {\n"
        "        C(4) CODE\n"
        "    }\n"
        "    AGMLKP {\n"
        "        N(6) KID PK\n"
        "        C(10) LABEL\n"
        "    }\n"
        "    AGMNOTE {\n"
        "        N(6) LINE\n"
        "        C(10) TXT\n"
        "    }\n";
    static const char* const kRel = "    AGMPAR ||--o{ AGMCHD : \"ID = PAR_ID\"\n";
    // Sorted by parent then child: AGMCHD->AGMLKP, AGMCHD->AGMNOTE, AGMPAR->AGMCHD.
    // The first is a lookup (the child side is AGMLKP's PRIMARY), so the one
    // side is AGMLKP; the second has no declared key and is drawn dotted.
    static const char* const kRels4 =
        "    AGMLKP ||--o{ AGMCHD : \"KID\"\n"
        "    AGMCHD }o..o{ AGMNOTE : \"LINE (no declared key)\"\n"
        "    AGMPAR ||--o{ AGMCHD : \"ID = PAR_ID\"\n";
    const std::string file3 = std::string(kHead) + kPar + kChd3 + kRel;
    const std::string file4 = std::string(kHead) + kPar + kChd4 + kRest4 + kRels4;

    // The printed form is the file's lines, trimmed by the transcript reader,
    // plus the agent's summary line.
    auto printed = [](const std::string& file, const char* tail) {
        std::vector<std::string> out;
        std::istringstream in(file);
        std::string l;
        while (std::getline(in, l)) {
            const auto a = l.find_first_not_of(' ');
            out.push_back(a == std::string::npos ? std::string() : l.substr(a));
        }
        out.push_back(tail);
        return out;
    };
    static constexpr std::array<const char*, 7> kT5 = {{
        "AGENT MERMAID: MERMAID has no interactive mode yet (phase A2); give its arguments: AGENT MERMAID <alias> | ALL  [TO <file.mmd>].",
        "AGENT MERMAID: no open table with alias 'NOSUCH'.",
        "AGENT MERMAID: charts of table data are phase A2; A1 draws the ER diagram.",
        "AGENT MERMAID: APPLY is for agents that change things; MERMAID only produces output.",
        "AGENT MERMAID: TO needs a file name: AGENT MERMAID <alias> | ALL TO <file.mmd>.",
        "AGENT CLEANUP: CLEANUP is proposed, not built yet (phase A3).",
        "AGENT NOSUCH: no agent named 'NOSUCH'; AGENT LIST shows them."
    }};
    static constexpr std::array<const char*, 1> kT6 = {{
        "AGENT LIST: 2 agent row(s) written to SYSAGENT.dbf"
    }};
    static constexpr std::array<const char*, 5> kT7 = {{
        "AGENT_ID | CLASSES | EFFECT | STATUS",
        "CLEANUP | - | CHANGE | proposed",
        "MERMAID | INLINE | PRODUCE | active",
        "2 row(s) selected.",
        "SQLSEL: ORDER BY AGENT_ID ASC -- materialized sort over 2 matching row(s)."
    }};
    static constexpr std::array<const char*, 9> kT8 = {{
        "MERMAID INLINE F OK 2",
        "MERMAID INLINE F OK 5",
        "MERMAID INTERACTIVE F REFUSED 0",
        "MERMAID INLINE F REFUSED 0",
        "MERMAID INLINE F REFUSED 0",
        "MERMAID INLINE T REFUSED 0",
        "MERMAID INLINE F REFUSED 0",
        "CLEANUP INLINE F REFUSED 0",
        "NOSUCH INLINE F REFUSED 0"
    }};

    if (!require_exact_transcript_block(transcript, "AGENT_MERMAID", "AGM-T1", kT1) ||
        !require_exact_transcript_block(transcript, "AGENT_MERMAID", "AGM-T2", kT2) ||
        !require_exact_transcript_block(transcript, "AGENT_MERMAID", "AGM-T5", kT5) ||
        !require_exact_transcript_block(transcript, "AGENT_MERMAID", "AGM-T6", kT6) ||
        !require_exact_transcript_block(transcript, "AGENT_MERMAID", "AGM-T7", kT7) ||
        !require_exact_transcript_block(transcript, "AGENT_MERMAID", "AGM-T8", kT8)) {
        return false;
    }

    struct Diagram { const char* marker; const std::string* file; const char* name; const char* tail; };
    const Diagram diagrams[] = {
        {"AGM-T3", &file3, "AGMPAR_er.mmd", "AGENT MERMAID: 2 table(s), 1 relation(s) written to AGMPAR_er.mmd"},
        {"AGM-T4", &file4, "ALL_er.mmd",    "AGENT MERMAID: 5 table(s), 3 relation(s) written to ALL_er.mmd"},
    };
    for (const auto& d : diagrams) {
        std::vector<std::string> actual;
        std::string error;
        if (!transcript_block(transcript, std::string(d.marker) + "-BEGIN",
                              std::string(d.marker) + "-END", actual, error)) {
            std::cout << "AGENT_MERMAID: FAIL -- " << error << "\n";
            return false;
        }
        const std::vector<std::string> want = printed(*d.file, d.tail);
        if (actual != want) {
            std::cout << "AGENT_MERMAID: FAIL -- " << d.marker << " printed diagram differs (expected "
                      << want.size() << " line(s), got " << actual.size() << ")\n";
            for (std::size_t i = 0; i < want.size() && i < actual.size(); ++i) {
                if (want[i] != actual[i]) {
                    std::cout << "  expected: " << want[i] << "\n  actual  : " << actual[i] << "\n";
                    break;
                }
            }
            return false;
        }
        const std::filesystem::path p = cli::agents::home() / d.name;
        std::ifstream f(p, std::ios::binary);
        std::ostringstream body;
        body << f.rdbuf();
        if (!f || body.str() != *d.file) {
            std::cout << "AGENT_MERMAID: FAIL -- " << d.marker << " file " << p.filename().string()
                      << (f ? " differs from the expected Mermaid text byte for byte" : " was not written") << "\n";
            return false;
        }
    }
    std::cout << "AGENT_MERMAID: PASS -- registry, DESCRIBE AGENT, 2 diagrams (text and file), 7 refusals, SYSAGENT, 9 run-log rows\n";
    return true;
}

bool validate_field_reports(const std::string& transcript)
{
    // FIELDS: header, divider, one row per field.
    static constexpr std::array<const char*, 13> kT1 = {{
        "# Name Type Len Dec",
        "- ---- ---- --- ---",
        " 1 ID            N      6   0",
        " 2 CUSTOMER_NAME C     20   0",
        " 3 GPA           N      4   2",
        " 4 BORN          D      8   0",
        " 5 OK            L      1   0",
        " 6 STAMP         T      8   0",
        " 7 QTY           I      4   0",
        " 8 NOTES         M      8   0",
        " 9 PRICE         Y      8   4",
        "10 RATE          B      8   0",
        "11 F2            F     10   3"
    }};
    // STRUCT: title, column header, rows. CUSTOMER_NAME (13) is longer than
    // the 12-cell name column, so it prints as its x64 descriptor token
    // CUSTOMER_N and the row stays aligned (owner 2026-12-15; until then it
    // overran the column).
    static constexpr std::array<const char*, 13> kT2 = {{
        "Fields (11)",
        "  #  Name          Type   Len   Dec",
        "   1  ID            N        6     0",
        "   2  CUSTOMER_N    C       20     0",
        "   3  GPA           N        4     2",
        "   4  BORN          D        8     0",
        "   5  OK            L        1     0",
        "   6  STAMP         T        8     0",
        "   7  QTY           I        4     0",
        "   8  NOTES         M        8     0",
        "   9  PRICE         Y        8     4",
        "  10  RATE          B        8     0",
        "  11  F2            F       10     3"
    }};
    // DBAREA, Fields section only (the rest names paths and workspace handles).
    // Type names come from the house type registry (owner 2026-12-15; T I Y B
    // F used to print as "Other"). Rows keep their trailing pad (recorded).
    static constexpr std::array<const char*, 16> kT3 = {{
        "Fields",
        "-------------",
        "#    Name              Type      Len     Dec",
        "-------------------------------------------------",
        "1    ID                Numeric   6       0       ",
        "2    CUSTOMER_NAME     Character 20      0       ",
        "3    GPA               Numeric   4       2       ",
        "4    BORN              Date      8       0       ",
        "5    OK                Logical   1       0       ",
        "6    STAMP             DateTime  8       0       ",
        "7    QTY               Integer   4       0       ",
        "8    NOTES             Memo      8       0       ",
        "9    PRICE             Currency  8       4       ",
        "10   RATE              Double    8       0       ",
        "11   F2                Float     10      3       ",
        "============================================================"
    }};

    const bool t1 = field_reports_compare(transcript, "FR-T1", nullptr, kT1);
    const bool t2 = field_reports_compare(transcript, "FR-T2", nullptr, kT2);
    const bool t3 = field_reports_compare(transcript, "FR-T3", "Fields", kT3);
    const bool ok = t1 && t2 && t3;
    std::cout << "FIELD_REPORTS: FIELDS " << (t1 ? "exact" : "DIFFERS")
              << ", STRUCT " << (t2 ? "exact" : "DIFFERS")
              << ", DBAREA " << (t3 ? "exact" : "DIFFERS") << "\n";
    std::cout << "FIELD_REPORTS: " << (ok ? "PASS" : "FAIL") << "\n";
    return ok;
}


bool validate_rel_save_load(const std::string& transcript)
{
    static constexpr std::array<const char*, 8> kT1 = {{
        "REL: cleared all", "OK",
        "OK (0 relation(s) saved to .relations/relsave_regression.json)",
        "REL: RSLPAR -> RSLSIB ON PK", "OK",
        "REL LOAD: no relations found in file",
        "Relations for parent: RSLPAR",
        "-> RSLSIB  (matches: 1)"
    }};
    static constexpr std::array<const char*, 7> kT2 = {{
        "REL: RSLPAR -> RSLCHD ON PK TO CK", "OK",
        "REL: RSLPAR -> RSLSIB ON PK", "OK",
        "Relations for parent: RSLPAR",
        "-> RSLCHD  (matches: 1)",
        "-> RSLSIB  (matches: 1)"
    }};
    static constexpr std::array<const char*, 5> kT3 = {{
        "OK (2 relation(s) saved to .relations/relsave_regression.json)",
        "REL: cleared all", "OK",
        "Relations for parent: RSLPAR",
        "(none)"
    }};
    static constexpr std::array<const char*, 2> kT4A = {{
        "Relations for parent: RSLCHD",
        "-> RSLSIB  (matches: 1)"
    }};
    static constexpr std::array<const char*, 6> kT4 = {{
        "REL: RSLPAR -> RSLCHD ON PK TO CK",
        "REL: RSLPAR -> RSLSIB ON PK",
        "OK (2 relation(s) loaded from .relations/relsave_regression.json)",
        "Relations for parent: RSLPAR",
        "-> RSLCHD  (matches: 1)",
        "-> RSLSIB  (matches: 1)"
    }};
    static constexpr std::array<const char*, 2> kT5 = {{
        "Relations for parent: RSLCHD",
        "(none)"
    }};
    static constexpr std::array<const char*, 4> kT6 = {{
        "REL LOAD: cannot read file or file empty: .relations/relsave_regression_missing.json",
        "Relations for parent: RSLPAR",
        "-> RSLCHD  (matches: 1)",
        "-> RSLSIB  (matches: 1)"
    }};
    // AS is the dataset form (fixed 2026-12-08): each form reads what the
    // other wrote.
    static constexpr std::array<const char*, 14> kT7 = {{
        "OK (2 relation(s) saved to .relations/relsave_regression_as.json)",
        "REL: cleared all", "OK",
        "REL: RSLPAR -> RSLCHD ON PK TO CK",
        "REL: RSLPAR -> RSLSIB ON PK",
        "OK (2 relation(s) loaded from .relations/relsave_regression_as.json)",
        "REL: cleared all", "OK",
        "REL: RSLPAR -> RSLCHD ON PK TO CK",
        "REL: RSLPAR -> RSLSIB ON PK",
        "OK (2 relation(s) loaded from .relations/relsave_regression.json)",
        "Relations for parent: RSLPAR",
        "-> RSLCHD  (matches: 1)",
        "-> RSLSIB  (matches: 1)"
    }};
    // An explicit path keeps its case (it was uppercased before 2026-12-08).
    static constexpr std::array<const char*, 9> kT8 = {{
        "OK (2 relation(s) saved to tmp/relsave_regression_path.json)",
        "REL: cleared all", "OK",
        "REL: RSLPAR -> RSLCHD ON PK TO CK",
        "REL: RSLPAR -> RSLSIB ON PK",
        "OK (2 relation(s) loaded from tmp/relsave_regression_path.json)",
        "Relations for parent: RSLPAR",
        "-> RSLCHD  (matches: 1)",
        "-> RSLSIB  (matches: 1)"
    }};
    static constexpr std::array<const char*, 7> kMarkers = {{
        "RSL_G0_child_row1_is_beta",
        "RSL_G1_sibling_row1_is_beta",
        "RSL_C0_cleared_child_did_not_follow",
        "RSL_T1_loaded_child_follows_row_A",
        "RSL_T2_loaded_sibling_follows_row_A",
        "RSL_T3_loaded_child_follows_row_B",
        "RSL_T4_loaded_sibling_follows_row_B"
    }};
    // Both key shapes: a renamed key writes parent_fields/child_fields only; a
    // same-name key writes fields AND the two explicit lists.
    static constexpr std::array<const char*, 4> kJson = {{
        "[",
        "  {\"parent\":\"RSLPAR\",\"child\":\"RSLCHD\",\"parent_fields\":[\"PK\"],\"child_fields\":[\"CK\"]},",
        "  {\"parent\":\"RSLPAR\",\"child\":\"RSLSIB\",\"fields\":[\"PK\"],\"parent_fields\":[\"PK\"],\"child_fields\":[\"PK\"]}",
        "]"
    }};

    const std::filesystem::path json =
        dottalk::paths::get_slot(dottalk::paths::Slot::DATA) / ".relations" / "relsave_regression.json";
    if (!validate_true_marker_contract(transcript, "RELSAVE", "RSL_", kMarkers) ||
        !require_exact_transcript_block(transcript, "RELSAVE", "RS-T1", kT1) ||
        !require_exact_transcript_block(transcript, "RELSAVE", "RS-T2", kT2) ||
        !require_exact_transcript_block(transcript, "RELSAVE", "RS-T3", kT3) ||
        !require_exact_transcript_block(transcript, "RELSAVE", "RS-T4A", kT4A) ||
        !require_exact_transcript_block(transcript, "RELSAVE", "RS-T4", kT4) ||
        !require_exact_transcript_block(transcript, "RELSAVE", "RS-T5", kT5) ||
        !require_exact_transcript_block(transcript, "RELSAVE", "RS-T6", kT6) ||
        !require_exact_transcript_block(transcript, "RELSAVE", "RS-T7", kT7) ||
        !require_exact_transcript_block(transcript, "RELSAVE", "RS-T8", kT8) ||
        !require_exact_file_lines(json, "RELSAVE", kJson) ||
        !require_exact_file_lines(json.parent_path() / "relsave_regression_as.json",
                                  "RELSAVE", kJson) ||
        !require_exact_file_lines(dottalk::paths::get_slot(dottalk::paths::Slot::DATA) /
                                      "tmp" / "relsave_regression_path.json",
                                  "RELSAVE", kJson)) {
        return false;
    }
    std::cout << "RELSAVE: PASS -- nine exact blocks (AS and a lowercase path included), "
                 "7 markers (control plus both relations on both rows after LOAD), and all "
                 "three saved JSON files read back exactly.\n";
    return true;
}


bool validate_dotscript_out(const std::string& transcript)
{
    static constexpr std::array<const char*, 2> kRun = {{
        "DOTSCRIPT OUT: tmp/dotscript_out_regression.txt (write)",
        "DOTSCRIPT-OUT-REGRESSION-END"
    }};
    if (!require_transcript_fragments(transcript, "DOTSCRIPT_OUT", kRun)) {
        std::cout << "  The OUT line prints only after the transcript file opened, so\n"
                     "  without it the file read below could be a previous run's.\n";
        return false;
    }
    const std::filesystem::path p =
        dottalk::paths::get_slot(dottalk::paths::Slot::DATA) / "tmp" / "dotscript_out_regression.txt";
    const std::string file = slurp_capture_file(p);
    if (file.empty()) {
        std::cout << "DOTSCRIPT_OUT: FAIL -- transcript file empty or missing: " << p.string() << "\n";
        return false;
    }
    // Routed, cout, routed, routed -- in that order.
    static constexpr std::array<const char*, 4> kOrder = {{
        "Located.", "DO_COUT_MARKER", "PACK complete.", "ERASE complete."
    }};
    std::size_t at = 0;
    for (const char* frag : kOrder) {
        const std::size_t hit = file.find(frag, at);
        if (hit == std::string::npos) {
            std::cout << "DOTSCRIPT_OUT: FAIL -- the OUT transcript lacks '" << frag
                      << "' (in order) -- " << p.string() << "\n";
            return false;
        }
        at = hit + std::char_traits<char>::length(frag);
    }
    std::cout << "DOTSCRIPT_OUT: PASS -- the OUT file holds routed command messages\n"
                 "  and std::cout output, in run order.\n";
    return true;
}

bool validate_regression_transcript(const RegressionSpec& spec,
                                    const std::string& transcript)
{
    switch (spec.validator) {
        case RegressionValidator::None:
            return true;
        case RegressionValidator::IdentityPersistV1:
            return validate_identity_persist(transcript);
        case RegressionValidator::IdentityAcceptV1:
            return validate_identity_accept(transcript);
        case RegressionValidator::SqlselSelectOracleV1:
            return validate_sqlsel_select_oracle(transcript);
        case RegressionValidator::SqlselJoinOracleV1:
            return validate_sqlsel_join_oracle(transcript);
        case RegressionValidator::SqlselJoinEdgesV1:
            return validate_sqlsel_join_edges(transcript);
        case RegressionValidator::SqlselLeftJoinOracleV1:
            return validate_sqlsel_left_join(transcript);
        case RegressionValidator::SqlselJoinFamilyV1:
            return validate_sqlsel_join_family(transcript);
        case RegressionValidator::SqlselSetOperationsV1:
            return validate_sqlsel_set_operations(transcript);
        case RegressionValidator::SqlselAggregatesV1:
            return validate_sqlsel_aggregates(transcript);
        case RegressionValidator::SqlselCascadeOracleV1:
            return validate_sqlsel_cascade_oracle(transcript);
        case RegressionValidator::SqlselNullCaseV1:
            return validate_sqlsel_null_case(transcript);
        case RegressionValidator::SqlselStoredNullV1:
            return validate_sqlsel_stored_null(transcript);
        case RegressionValidator::SqlselOrderByV1:
            return validate_sqlsel_orderby(transcript);
        case RegressionValidator::SqlselWhereSeekV1:
            return validate_sqlsel_where_seek(transcript);
        case RegressionValidator::SqlselRangeSeekV1:
            return validate_sqlsel_range_seek(transcript);
        case RegressionValidator::SqlselTextSeekV1:
            return validate_sqlsel_text_seek(transcript);
        case RegressionValidator::SqlselSemiAntiV1:
            return validate_sqlsel_semi_anti(transcript);
        case RegressionValidator::SqlselJoinKeyreadV1:
            return validate_sqlsel_join_keyread(transcript);
        case RegressionValidator::SqlselPredicatesV1:
            return validate_sqlsel_predicates(transcript);
        case RegressionValidator::SqlselStandardSqlV1:
            return validate_sqlsel_standard_sql(transcript);
        case RegressionValidator::SqlselJoinStreamV1:
            return validate_sqlsel_join_stream(transcript);
        case RegressionValidator::SqlselJoinSubqueryV1:
            return validate_sqlsel_join_subquery(transcript);
        case RegressionValidator::SqlselDerivedV1:
            return validate_sqlsel_derived(transcript);
        case RegressionValidator::SqlselCommaJoinV1:
            return validate_sqlsel_comma_join(transcript);
        case RegressionValidator::SqlselSubqueryFilterV1:
            return validate_sqlsel_subquery_filter(transcript);
        case RegressionValidator::SqlselDsRound2V1:
            return validate_sqlsel_ds_round2(transcript);
        case RegressionValidator::SqlselWindowV1:
            return validate_sqlsel_window(transcript);
        case RegressionValidator::SqlselQualifierV1:
            return validate_sqlsel_qualifier(transcript);
        case RegressionValidator::ExprUnknownNameV1:
            return validate_expr_unknown_name(transcript);
        case RegressionValidator::SqlselSetHashV1:
            return validate_sqlsel_set_hash(transcript);
        case RegressionValidator::SqlselSubqueryBoolV1:
            return validate_sqlsel_subquery_bool(transcript);
        case RegressionValidator::SqlselDmlNullV1:
            return validate_sqlsel_dml_null(transcript);
        case RegressionValidator::NullConvertV1:
            return validate_null_convert(spec, transcript);
        case RegressionValidator::NullIndexV1:
            return validate_null_index(spec, transcript);
        case RegressionValidator::FormulaMarkersV1:
            return validate_formula_markers(spec, transcript);
        case RegressionValidator::NullInxV1:
            return validate_null_inx(spec, transcript);
        case RegressionValidator::SqlselDateArithV1:
            return validate_sqlsel_date_arith(transcript);
        case RegressionValidator::SqlselSubqueriesV1:
            return validate_sqlsel_subqueries(transcript);
        case RegressionValidator::SqlselAdvancedJoinV1:
            return validate_sqlsel_advanced_join(transcript);
        case RegressionValidator::SqlselDmlTransactionV1:
            return validate_sqlsel_dml_transaction(transcript);
        case RegressionValidator::SqlselWorkspaceScopeV1:
            return validate_sqlsel_workspace_scope(transcript);
        case RegressionValidator::SqlselParallelV1:
            return validate_sqlsel_parallel(transcript);
        case RegressionValidator::SqlmodeSmokeV1:
            return validate_sqlmode_smoke(transcript);
        case RegressionValidator::SqlselBufferVisibilityV1:
            return validate_sqlsel_buffer_visibility(transcript);
        case RegressionValidator::EvaldiffV1:
            return validate_evaldiff(transcript);
        case RegressionValidator::CountListVerboseV1:
            return validate_count_list_verbose(transcript);
        case RegressionValidator::PkPolicyV1:
            return validate_pk_policy(transcript);
        case RegressionValidator::PkDurabilityV1:
            return validate_pk_durability(transcript);
        case RegressionValidator::OdbcDriverV1:
            return validate_odbc_driver(transcript);
        case RegressionValidator::MoodleReadOnlyV1:
            return validate_moodle_readonly(transcript);
        case RegressionValidator::CanvasReadOnlyV1:
            return validate_canvas_readonly(transcript);
        case RegressionValidator::DefFamilyV1:
            return validate_def_family(transcript);
        case RegressionValidator::VarcharAreaResetV1:
            return validate_varchar_area_reset(transcript);
        case RegressionValidator::WorkdeskV1:
            return validate_workdesk(transcript);
        case RegressionValidator::MetadataReportV1:
            return validate_metadata_reports(transcript);
        case RegressionValidator::IndexX64SmokeV1:
            return validate_index_x64_smoke(transcript);
        case RegressionValidator::WorkspaceMarkersV1:
            return validate_workspace_markers(spec, transcript);
        case RegressionValidator::WorkspacePersistenceV1: {
            std::string reason;
            const bool ok = cli::workspace_persistence::validate(spec.name, transcript, reason);
            std::cout << "WORKSPACE PERSISTENCE " << spec.name << ": "
                      << (ok ? "PASS -- " : "FAIL -- ") << reason << "\n";
            return ok;
        }
        case RegressionValidator::RemainingDefaultV1:
            return validate_remaining_default(spec, transcript);
        case RegressionValidator::ScopeNavV1:
            return validate_scope_nav(spec, transcript);
        case RegressionValidator::ForDollarListV1:
            return validate_for_dollar_list(spec, transcript);
        case RegressionValidator::CountEvalRefuseV1:
            return validate_count_eval_refuse(transcript);
        case RegressionValidator::WriteForRefuseV1:
            return validate_write_for_refuse(spec, transcript);
        case RegressionValidator::DotscriptOutV1:
            return validate_dotscript_out(transcript);
        case RegressionValidator::TuptalkV1:
            return validate_tuptalk(transcript);
        case RegressionValidator::RelSaveLoadV1:
            return validate_rel_save_load(transcript);
        case RegressionValidator::DescribeV1:
            return validate_describe(transcript);
        case RegressionValidator::DescribeStoredV1:
            return validate_describe_stored(transcript);
        case RegressionValidator::DescribeFitV1:
            return validate_describe_fit(transcript);
        case RegressionValidator::TransformPictureV1:
            return validate_transform_picture(transcript);
        case RegressionValidator::FieldReportsV1:
            return validate_field_reports(transcript);
        case RegressionValidator::AgentMermaidV1:
            return validate_agent_mermaid(transcript);
        case RegressionValidator::DtschemaWriteV1:
            return validate_dtschema_write(transcript);
        case RegressionValidator::DtschemaEngineV1:
            return validate_dtschema_engine(transcript);
        case RegressionValidator::CnxSeekTreeV1:
            return validate_cnx_seek_tree(transcript);
        case RegressionValidator::CnxRamLoadV1:
            return validate_cnx_ramload(transcript);
        case RegressionValidator::CdxSeekV1:
            return validate_cdx_seek(transcript);
        case RegressionValidator::CnxSkipOrderV1:
            return validate_cnx_skip_order(transcript);
        case RegressionValidator::CnxTreeWalkV1:
            return validate_cnx_tree_walk(transcript);
        case RegressionValidator::IndexContractV1:
            return validate_index_contract(transcript);
        case RegressionValidator::BulkNumericV1:
            return validate_bulk_numeric(transcript);
        case RegressionValidator::TblNameLenV1:
            return validate_tblnamelen(transcript);
        case RegressionValidator::ExportMemoTextV1:
            return validate_export_memo_text(transcript);
        case RegressionValidator::ImportsqlCsvQuotedV1:
            return validate_importsql_csv_quoted(transcript);
        case RegressionValidator::DdlSeedCsvV1:
            return validate_ddl_seed_csv(transcript);
        case RegressionValidator::JsonRowsV1:
            return validate_json_rows(transcript);
        case RegressionValidator::SqliteSchemaV1:
            return validate_sqlite_schema(transcript);
        case RegressionValidator::SqliteImportV1:
            return validate_sqlite_import(transcript);
        case RegressionValidator::CnxVdiskV1:
            return validate_cnx_vdisk(transcript);
        case RegressionValidator::CnxAddtagV1:
            return validate_cnx_addtag(transcript);
        case RegressionValidator::CnxSeekV1:
            return validate_cnx_seek(transcript);
        case RegressionValidator::CnxEngineV1:
            return validate_cnx_engine(transcript);
        case RegressionValidator::IndexBenchV1:
            return validate_index_bench(transcript);
        case RegressionValidator::BuildLmdbBulkV1:
            return validate_buildlmdb_bulk(transcript);
        case RegressionValidator::LmdbMapGrowthV1:
            return validate_lmdb_map_growth(transcript);
        case RegressionValidator::RelSeekV1:
            return validate_rel_seek(transcript);
        case RegressionValidator::IdxOracleV1:
            return cli::idx_regression::validate_oracle(transcript);
        case RegressionValidator::IdxAlgoV1:
            return cli::idx_regression::validate_algo(spec.name, transcript);
        case RegressionValidator::IdxRunLogV1:
            return cli::idx_regression::validate_runlog(transcript);
        case RegressionValidator::RulesDbV1:
            return validate_rules_db(spec, transcript);
        case RegressionValidator::ImportIndexV1:
            return validate_import_index(transcript);
        case RegressionValidator::ImportsqlIsoV1:
            return validate_importsql_iso(transcript);
        case RegressionValidator::TableFileSetV1:
            return validate_table_file_set(transcript);
        case RegressionValidator::SetVerboseSqlselV1:
            return validate_set_verbose_sqlsel(transcript);
        case RegressionValidator::ScriptLookupV1:
            return validate_script_lookup(transcript);
    }
    return false;
}

// Echo a routed-channel capture into std::cout. Not decoration: these lines are
// INVISIBLE to std::cout, to a PowerShell transcript, and to every existing
// validator in this file, because cli::cmdout writes to the console through
// OutputRouter's own stream. Folding them into cout is what lets ONE proof file
// hold both channels -- and it is ONE function because two arms now do it, and
// a second copy would be a second declaration of what a folded proof looks like.
void fold_routed_into_cout(const std::string& routed)
{
    std::cout << "  ---- routed-channel capture (" << routed.size()
              << " bytes; std::cout cannot see these) ----\n";
    std::istringstream rin(routed);
    std::string rline;
    while (std::getline(rin, rline)) {
        while (!rline.empty() && (rline.back() == '\r')) rline.pop_back();
        std::cout << "  | " << rline << "\n";
    }
    std::cout << "  ---- end routed capture ----\n";
}

// CATALOG MESSAGES DO NOT GO THROUGH std::cout, and the AIF-087 veto arm is
// where that was found. cli::cmdout writes to cli::OutputRouter::out(), which
// returns `impl_->routed_stream`, whose sink pointer is captured ONCE at router
// construction (output_router.cpp:372) and is the real console buffer forever
// after. Swapping std::cout's rdbuf, which is how every other validator here
// captures a transcript, CANNOT SEE IT. That is not a bug in the router; it is
// why SET ALTERNATE exists as the sanctioned capture (AIF-081).
//
// SECOND INSTANCE, 2026-09-04, and the reason this is no longer the veto arm's
// private workaround: COUNT_LIST_VERBOSE asserts on COUNT's own output, which is
// entirely on that channel (cmd_count.cpp:159-161 -- the count, the row lines
// and the scanned/matched summary all go through one local print_line whose sink
// is OutputRouter::out()). It failed with "CLV-T0 expected 1 line(s), got 0"
// while the operator watched the line print. The FORMULA fences were found and
// the body was not, because the fences are on std::cout and the body is not.
// That is the instrument reporting accurately on a channel it cannot see.
//
// THE ALTERNATE FILE IS A SUPERSET, NOT A SECOND PARTIAL CAPTURE, and the reason
// is worth stating because it is not obvious: shell.cpp:574 wraps every shell
// command in push_cout_redirect(), so during a command std::cout ALSO flows
// through the router's MultiBuf, and MultiBuf writes to alt_file regardless of
// destination. Both channels, one stream, correct interleaving. That holds
// BECAUSE the spec runs under the shell guard -- run outside it and the FORMULA
// markers never reach the file, which fails as "missing marker". Loud, and right.
//
// NOT THE GENERAL FIX. The general fix is to capture at the SINK -- a scoped
// swap of the router's console_buf -- which would let every validator in this
// file see the channel. It is one pointer swap and a full-suite soak, because
// every existing transcript would suddenly contain the catalog channel too, and
// every exact-block and transcript_count assertion here would have to be
// re-measured against it. That is a lane with a number, not a patch.
//
// The capture OWNS the path rather than agreeing on a filename with the script:
// one fact, one declaration.
class AlternateCapture {
public:
    AlternateCapture(std::filesystem::path path, std::string label)
        : path_(std::move(path)), label_(std::move(label))
    {
        auto& router = cli::OutputRouter::instance();

        // REFUSE RATHER THAN CLOBBER. If the operator already has SET ALTERNATE
        // running -- capturing this very run -- taking the channel would end
        // their capture, and set_alternate_to TRUNCATES (AIF-081), so it cannot
        // be handed back afterwards without destroying what they collected.
        // There is no safe save/restore here, so the caller declines and says why.
        existing_ = router.alternate_to_path();
        if (!existing_.empty()) {
            std::cout << label_ << ": NOT RUN -- SET ALTERNATE is already active on\n"
                      << "  " << existing_ << "\n"
                         "  This run needs that channel to read output std::cout cannot\n"
                         "  see, and taking it would TRUNCATE your capture. Close it\n"
                         "  (SET ALTERNATE TO) and re-run.\n"
                         "  START-TRANSCRIPT IS NOT AN ALTERNATIVE, measured 2026-09-04:\n"
                         "  it captured its own headers and NOTHING from the engine,\n"
                         "  because the engine writes to the console directly. The\n"
                         "  capture has to be inside the process.\n"
                         "  THIS IS NOT A PASS AND NOT A FAILURE: the claim is UNMEASURED.\n";
            return;
        }

        ok_ = router.set_alternate_to(path_.string());
        if (ok_) router.set_alternate(true);
    }
    ~AlternateCapture()
    {
        if (!ok_) return;              // never took the channel; leave it alone
        auto& router = cli::OutputRouter::instance();
        router.set_alternate(false);
        router.close_alternate_to();   // closes and flushes; read the file after
    }
    bool ok() const noexcept { return ok_; }
    const std::filesystem::path& path() const noexcept { return path_; }

    AlternateCapture(const AlternateCapture&)            = delete;
    AlternateCapture& operator=(const AlternateCapture&) = delete;

private:
    std::filesystem::path path_;
    std::string           label_;
    std::string           existing_;
    bool                  ok_ = false;
};

std::string slurp_capture_file(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// PKDURABLE'S STALE-EVIDENCE GUARD, AND IT LIVES HERE BECAUSE HERE IS WHERE THE
// RUN CANNOT SKIP IT.
//
// This spec's evidence is two .alt files written by CHILD PROCESSES. Nothing a
// validator can read tells this run's file from last run's, so something must
// delete them first. TWO EARLIER PLACEMENTS WERE WRONG, both measured:
//
//   1. THE CHILD LAUNCHER deleted them -- correct, and useless. The launcher is
//      DOWNSTREAM of the host-command policy that refuses to start it. MEASURED
//      2026-09-07: a session started without DOTTALK_ALLOW_HOST_COMMANDS=1
//      printed "BANG: refused for member.ai.regression", the children never
//      ran, and the validator graded the PREVIOUS run's captures and reported
//      "PASS -- 8 of 8 markers green across TWO PROCESSES".
//
//   2. A TRANSCRIPT CHECK for the launcher's own completion line. Structurally
//      unsatisfiable: `!` is std::system(), so a child's stdout goes to the
//      console handle and never passes through the C++ stream the routed
//      capture swaps. MEASURED 2026-09-07: a run in which the children
//      demonstrably executed -- their lines were on the operator's screen --
//      produced a routed capture holding only the parent's output, and the spec
//      went red on a passing measurement. pk_durability_child.ps1's own header
//      states this; the check was written past it.
//
// So the PARENT deletes and the PARENT prints. A transcript check can only rely
// on a line written by the process being captured. The sentinel is emitted ONLY
// when both files are confirmed GONE afterwards -- a delete that failed must
// never read like a delete that worked.
//
// This is the transferable shape, not a detail of this spec: A GUARD AGAINST
// EVIDENCE SURVIVING A RUN HAS TO SIT WHERE THE RUN CANNOT SKIP IT, AND IT HAS
// TO ANNOUNCE ITSELF ON A CHANNEL THE GRADER ACTUALLY READS.
bool clear_pk_durability_child_captures()
{
    const std::filesystem::path tmp_dir =
        dottalk::paths::get_slot(dottalk::paths::Slot::TMP);

    bool cleared = true;
    for (const char* name : {"pkdur_run1.alt", "pkdur_run2.alt"}) {
        const std::filesystem::path target = tmp_dir / name;
        std::error_code ec;
        std::filesystem::remove(target, ec);
        // remove() reports "it was not there" as success, and reports a locked
        // file as failure -- but the only question that matters is whether the
        // file is gone NOW. Ask the filesystem instead of reading the verdict.
        if (std::filesystem::exists(target)) {
            std::cout << "REGRESSION: PKDURABLE pre-clear could NOT remove a stale child "
                         "capture: " << target.string() << "\n";
            cleared = false;
        }
    }

    if (!cleared) {
        std::cout << "REGRESSION: PKDURABLE pre-clear FAILED. The sentinel is deliberately "
                     "NOT printed, so the validator will refuse to grade rather than read "
                     "a file it cannot date.\n";
        return false;
    }

    std::cout << "REGRESSION: PKDURABLE pre-clear -- both child captures removed BEFORE the "
                 "shell-out.\n"
                 "  Any pkdur_run*.alt found after this line was written by THIS run. If "
                 "the host-command policy refuses the shell-out, no capture appears at all "
                 "and the validator reports an unrun measurement -- which is what it should "
                 "have reported the day it graded last run's evidence instead.\n";
    return true;
}

// ODBC_DRIVER's stale-evidence guard, PKDURABLE's rule applied to one file:
// delete the summary BEFORE anything the host-command policy can refuse, ask
// the filesystem whether it is gone, and only then print the sentinel the
// validator requires. Also names the file for the child in
// X64BASE_ODBC_REGRESSION_SUMMARY, so the TMP slot is the one authority for
// where it lands (a relative path in the .dts would assume a working folder).
bool clear_odbc_driver_summary()
{
    const std::filesystem::path target = odbc_driver_summary_path();
    std::error_code ec;
    std::filesystem::remove(target, ec);
    if (std::filesystem::exists(target)) {
        std::cout << "REGRESSION: ODBC_DRIVER pre-clear could NOT remove a stale summary: "
                  << target.string() << "\n";
        return false;
    }
#ifdef _WIN32
    _putenv_s("X64BASE_ODBC_REGRESSION_SUMMARY", target.string().c_str());
#else
    setenv("X64BASE_ODBC_REGRESSION_SUMMARY", target.string().c_str(), 1);
#endif
    std::cout << "REGRESSION: ODBC_DRIVER pre-clear -- the old summary is gone BEFORE the "
                 "shell-out; the child writes " << target.string() << "\n";
    return true;
}

// LMS read-only specs (MOODLERO AIF-197, CANVASRO AIF-198): the per-command
// facts the runner needs. One runner serves both so the two cannot drift.
using LmsDirFn = bool (*)(const std::string&, std::filesystem::path&, std::string&);
struct LmsSpecSite {
    const char* spec;      // MOODLERO
    const char* command;   // MOODLE
    const char* test_env;  // DOTTALK_MOODLE_TEST_SITE
    const char* site_env;  // X64BASE_MOODLE_SITE
    const char* prefix;    // MDL
    const char* example;   // what to point test_env at
    LmsDirFn dir_fn;       // table directory for a site URL (nullptr: no command)
};

const LmsSpecSite* lms_spec_site(RegressionValidator v)
{
#if DOTTALK_COMPONENT_EXTERNAL
    static const LmsSpecSite moodle{"MOODLERO", "MOODLE", "DOTTALK_MOODLE_TEST_SITE", "X64BASE_MOODLE_SITE",
        "MDL", "the seeded sandbox, e.g. http://localhost:8000", &cli::moodle::table_dir_for_site};
    static const LmsSpecSite canvas{"CANVASRO", "CANVAS", "DOTTALK_CANVAS_TEST_SITE", "X64BASE_CANVAS_SITE",
        "CNV", "the fixture server, e.g. http://127.0.0.1:8790, or the seeded sandbox, http://localhost:8791",
        &cli::canvas::table_dir_for_site};
#else
    static const LmsSpecSite moodle{"MOODLERO", "MOODLE", "DOTTALK_MOODLE_TEST_SITE", "X64BASE_MOODLE_SITE",
        "MDL", "the seeded sandbox, e.g. http://localhost:8000", nullptr};
    static const LmsSpecSite canvas{"CANVASRO", "CANVAS", "DOTTALK_CANVAS_TEST_SITE", "X64BASE_CANVAS_SITE",
        "CNV", "the fixture server, e.g. http://127.0.0.1:8790, or the seeded sandbox, http://localhost:8791",
        nullptr};
#endif
    if (v == RegressionValidator::MoodleReadOnlyV1) return &moodle;
    if (v == RegressionValidator::CanvasReadOnlyV1) return &canvas;
    return nullptr;
}

// UNMEASURED, not FAIL, when the spec cannot be measured here: each of these
// is the command refusing correctly.
std::string lms_unmeasured_reason(const LmsSpecSite& L)
{
    const std::string cmd = L.command;
    const char* site = std::getenv(L.test_env);
    if (!site || !*site)
        return std::string(L.test_env) + " is not set (opt-in; point it at " + L.example + ")";
#if !DOTTALK_COMPONENT_EXTERNAL
    return "this build has no " + cmd + " command (DOTTALK_PRODUCT=DEVELOPMENT builds it)";
#else
    if (!cli::security::env_truthy("DOTTALK_ALLOW_HOST_COMMANDS") ||
        !cli::security::env_truthy("DOTTALK_ALLOW_NETWORK"))
        return "the network switches are off (DOTTALK_ALLOW_HOST_COMMANDS=1 and DOTTALK_ALLOW_NETWORK=1)";
    const auto d = dottalk::identity::agent_permitted("host.shell");
    if (!d.allowed())
        return "the acting member " + dottalk::identity::acting_member_key() +
               " may not use " + cmd + "'s network verbs (" + d.reason + "); log in as the owner";
    std::filesystem::path dir;
    std::string err;
    if (!L.dir_fn(site, dir, err))
        return std::string(L.test_env) + " is not a site " + cmd + " accepts: " + err;
    return {};
#endif
}

void set_env_or_unset(const char* name, const std::optional<std::string>& value)
{
#ifdef _WIN32
    _putenv_s(name, value ? value->c_str() : "");
#else
    if (value) setenv(name, value->c_str(), 1); else unsetenv(name);
#endif
}

// Sets <site_env> for the run and puts the old value back; deletes the test
// site's <prefix>* files and proves they are gone; points the DBF slot at the
// table directory, and puts the slot back itself, so PathSlotBracket (declared
// before this, destroyed after it) sees no leak and stays the backstop.
class LmsTestSiteBracket {
public:
    explicit LmsTestSiteBracket(const LmsSpecSite& L) : L_(L)
    {
        if (const char* old = std::getenv(L_.site_env); old && *old) prev_ = old;
        const char* site = std::getenv(L_.test_env);
        if (!site || !*site) return;
        set_env_or_unset(L_.site_env, std::string(site));
#if DOTTALK_COMPONENT_EXTERNAL
        std::filesystem::path dir;
        std::string err;
        if (!L_.dir_fn(site, dir, err)) {
            std::cout << "REGRESSION: " << L_.spec << " site refused: " << err << "\n";
            return;
        }
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        int left = 0;
        for (int pass = 0; pass < 2; ++pass) {
            left = 0;
            for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
                const std::string n = e.path().filename().string();
                if (!e.is_regular_file() || n.rfind(L_.prefix, 0) != 0) continue;
                if (pass == 0) { std::error_code rc; std::filesystem::remove(e.path(), rc); }
                else ++left;
            }
        }
        if (left) {
            std::cout << "REGRESSION: " << L_.spec << " pre-clear could NOT remove " << left
                      << " old " << L_.prefix << " file(s) in " << dir.string() << "\n";
            return;
        }
        dbf_ = dottalk::paths::get_slot(dottalk::paths::Slot::DBF);
        dottalk::paths::set_slot(dottalk::paths::Slot::DBF, dir);
        std::cout << "REGRESSION: " << L_.spec << " pre-clear -- the old " << L_.prefix
                  << " tables are gone; site " << site << ", tables in " << dir.string() << "\n";
#endif
    }

    ~LmsTestSiteBracket()
    {
        if (dbf_) dottalk::paths::set_slot(dottalk::paths::Slot::DBF, *dbf_);
        set_env_or_unset(L_.site_env, prev_);
    }

    LmsTestSiteBracket(const LmsTestSiteBracket&) = delete;
    LmsTestSiteBracket& operator=(const LmsTestSiteBracket&) = delete;

private:
    const LmsSpecSite& L_;
    std::optional<std::string> prev_;
    std::optional<std::filesystem::path> dbf_;
};

// ---------------------------------------------------------------------------
// WHAT A SPEC ACTUALLY REPORTED, 2026-09-13.
//
// REGRESSION CURATED SUITE could not say. It ran every spec and then set its exit status
// from the two isolation arms ALONE; each spec's verdict reached the operator
// as text on a screen and reached the command's status as nothing at all.
//
// Worse, a verdict was actively ERASED. A passing validator ends this function
// with clear_last_error(), and validate_regression_transcript returns TRUE for
// RegressionValidator::None -- so a spec that asserts NOTHING cleared the
// recorded failure of the spec before it. Measured on the 2026-09-12 staging
// run: 29 specs ran, 9 printed a verdict, and VARCHARRESET -- last in
// declaration order, passing -- was the whole basis of the final status.
//
// NotGraded is a first-class outcome and it is NOT a pass. It is the honest
// name for RegressionValidator::None: the spec ran and nothing checked it.
// Reporting it separately is the point. Twenty of the twenty-nine are in that
// state and the suite has never said so out loud.
enum class RegressionOutcome {
    Passed,      // a validator ran and returned true
    Failed,      // a validator ran and returned false
    NotGraded,   // RegressionValidator::None -- nothing checked this run
    Unmeasured   // the instrument failed: NOT a pass and NOT a failure
};

struct RegressionResult {
    const char*       name;
    RegressionOutcome outcome;
};

// DECLARATION ORDER IS PART OF THE CODE. This arm sat ABOVE the enum it
// returns until 2026-09-13, and the compile-harness that proved it could not
// see that: the harness DECLARED RegressionOutcome before including the block,
// so it verified the function in ISOLATION and never IN PLACE. MSVC caught it
// in one line -- C4430, missing type specifier -- and the lesson is the same
// one this file keeps recording in other costumes: a test whose setup differs
// from the real thing measures the setup. It lives here now, below the enum
// and RegressionResult and above the first caller, where a reader can check
// the order by looking rather than by building.
// PROVE THE DETECTOR BEFORE CREDITING WHAT IT LETS THROUGH. This is the L3
// arm's rule -- never credit G1 without D1 -- applied to a checker whose
// NEGATIVE result is what twenty specs' "not graded" now rests on.
//
// THE POSITIVE HALF IS A LIVE ORACLE AND NOT A CANNED STRING, and that is the
// whole design. The first cut of this arm fed the detector four hand-written
// transcripts and was MEASURED WRONG before it shipped: a mutation that
// reworded the engine's message left the detector blind AND the selftest green,
// because both the constant and the canned cases live in this file and go stale
// together. A guard whose reference copy drifts with the thing it guards is not
// a guard. So the positive case ASKS THE ENGINE: open a table that cannot
// exist, capture what the engine actually prints on THIS BUILD, and require the
// detector to fire on it. Reword the message in cmd_use.cpp and this goes red
// on the next run.
//
// THE NEGATIVE HALF STAYS CANNED, deliberately, because it guards against
// OVER-matching and nothing in the engine has to agree with it.
//
// IF THIS ARM REDS ON A FRESH BUILD, read which half. An empty capture means
// the message travels the ROUTED channel and never reaches the tee, which is an
// instrument problem and is reported as UNMEASURED rather than as a verdict.
RegressionOutcome run_fixture_detector_selftest(DbArea& area)
{
    namespace fs = std::filesystem;

    std::cout << "\nREGRESSION: FIXTURE DETECTOR SELFTEST\n"
                 "  READ RULE: ONE LIVE case that must FIRE and TWO canned cases\n"
                 "  that must stay SILENT. The live one proves the detector still\n"
                 "  matches what THIS BUILD prints; the silent pair proves it does\n"
                 "  not redden MWXSHAKE, which quotes the same words on purpose.\n";

    std::size_t wrong = 0;

    // ---- FD_D0: the live oracle, read on BOTH CHANNELS. -------------------
    // A scratch root nothing has ever written to, so the name cannot resolve by
    // accident, and the slot bracket puts DBF back whatever happens. The root is
    // discarded at once: nothing is ever created inside it, and the TMP slot
    // already carries hundreds of unswept wscat_run_* roots.
    //
    // THE TEE ALONE WAS BLIND, AND THIS ARM IS THE THING THAT FOUND IT.
    // Measured 2026-09-13 on the first real run: FIXTUREDET came back UNMEASURED
    // in an otherwise green suite because cmd_USE prints its open failure with
    // cli::cmdout::print_message and NOT with std::cout -- thirty-three routed
    // calls in cmd_use.cpp and zero std::cout. The reason no rdbuf swap can see
    // it is one line in output_router.cpp: OutputRouter::Impl captures
    // std::cout.rdbuf() ONCE, at singleton construction, and writes to that
    // saved pointer forever after. Swapping std::cout's buffer later changes
    // where std::cout goes and changes NOTHING about where the router goes.
    //
    // So the capture is the ALTERNATE file, which MultiBuf copies every routed
    // byte into regardless of destination -- and the tee is kept BESIDE it
    // rather than replaced, because a `?` marker in a .dts does reach std::cout
    // (the L3 isolation arm reads its six markers that way) and the detector
    // must not become blind in the other direction to cure this one.
    std::string live_cout;
    std::string live_routed;
    bool        alt_declined = false;
    {
        PathSlotBracket slots("FIXTUREDET");
        const fs::path scratch = claim_scratch_root();
        ScratchRootKeeper keeper(scratch);
        keeper.discard();
        dottalk::paths::set_slot(dottalk::paths::Slot::DBF, scratch);

        // NOT inside the scratch root: that root is discarded above, and a
        // capture file deleted before it is read is a fifth way to measure
        // nothing.
        const fs::path alt_path =
            dottalk::paths::get_slot(dottalk::paths::Slot::TMP) /
            "regression_FIXTUREDET.alt";
        std::error_code ec;
        fs::create_directories(alt_path.parent_path(), ec);

        std::ostringstream captured;
        {
            // The ALTERNATE is taken FIRST and the tee installed INSIDE it, so
            // AlternateCapture's own refusal message goes to the screen rather
            // than into the buffer that is about to be searched for a refusal.
            AlternateCapture alt(alt_path, "FIXTURE DETECTOR");
            if (!alt.ok()) {
                alt_declined = true;
            } else {
                std::streambuf* const original = std::cout.rdbuf();
                TeeStreamBuf tee(original, captured.rdbuf());
                std::cout.rdbuf(&tee);
                try {
                    std::istringstream use_args("FIXTUREDET_NO_SUCH_TABLE");
                    cmd_USE(area, use_args);
                } catch (...) {
                    std::cout.rdbuf(original);
                    throw;
                }
                std::cout.flush();
                std::cout.rdbuf(original);
            }
        }   // the capture closes and FLUSHES here; the file is complete after

        if (!alt_declined) {
            live_cout   = captured.str();
            live_routed = slurp_capture_file(alt_path);
        }
    }

    if (alt_declined) {
        std::cout << "FIXTURE DETECTOR: UNMEASURED -- the ALTERNATE channel was not\n"
                     "  taken, and the engine's open-failure message travels on it.\n"
                     "  The detector was never asked anything. The refusal above says\n"
                     "  whose capture is holding the channel.\n"
                     "  THIS IS NOT A PASS AND NOT A FAILURE.\n";
        return RegressionOutcome::Unmeasured;
    }

    const std::string live = live_cout + live_routed;

    if (live.empty()) {
        std::cout << "  FD_D0_engine_open_failure_is_visible:.F.\n"
                     "FIXTURE DETECTOR: UNMEASURED -- USE on a table that cannot exist\n"
                     "  printed NOTHING ON EITHER CHANNEL: not the std::cout tee and\n"
                     "  not the ALTERNATE capture, both of which were live. That is a\n"
                     "  THIRD thing, not the routed-channel case this arm was widened\n"
                     "  for on 2026-09-13 -- either the refusal did not happen at all,\n"
                     "  or it goes somewhere neither instrument reads.\n"
                     "  THIS IS NOT A PASS AND NOT A FAILURE.\n";
        return RegressionOutcome::Unmeasured;
    }

    const bool fired = transcript_has_absent_fixture(live);
    std::cout << "  FD_D0_detector_fires_on_a_real_open_failure:"
              << (fired ? ".T." : ".F.") << "\n";
    if (!fired) ++wrong;

    // ---- FD_C0: an OBSERVATION, and it can never be the red one. ----------
    // Which channel carried the message is not an arm, because either answer is
    // acceptable and a detector that reads both is correct either way. It is
    // PRINTED because the answer was ROUTED on 2026-09-13, which is precisely
    // why a std::cout-only detector reported UNMEASURED and why the ungraded
    // path below reads both. A word is used rather than .T./.F. so that nobody
    // greps this line for a failure it cannot express.
    const bool on_routed = transcript_has_absent_fixture(live_routed);
    const bool on_cout   = transcript_has_absent_fixture(live_cout);
    const char* const carrier = on_routed ? (on_cout ? "BOTH" : "ROUTED")
                                          : (on_cout ? "COUT" : "NEITHER");
    std::cout << "  FD_C0_channel_that_carried_it:" << carrier << "\n"
                 "    (observation, not an arm. If this ever reads COUT the ungraded\n"
                 "     read could be narrowed back to the tee; while it reads ROUTED\n"
                 "     the tee alone is a blind instrument and must not be trusted.)\n";

    // ---- FD_G0/G1: the over-match guards, canned on purpose. -------------
    struct DetCase { const char* name; const char* text; };
    static const DetCase silent[] = {
        { "FD_G0_mwxshake_citation_is_not_an_instance",
          "  ! AREA 0 (slot 1): open failed (DbArea: file does not exist: /y.dbf)\n" },
        { "FD_G1_ordinary_setup_noise_is_not_a_failure",
          "ERASE: Table not found: students_cdx_smoke.dbf\n"
          "USE: refused -- unrecognized argument 'BOGUS'.\n"
          "  Nothing was opened. USE used to ignore what it did not understand.\n" }
    };
    for (const DetCase& c : silent) {
        const bool got = transcript_has_absent_fixture(c.text);
        std::cout << "  " << c.name << ":" << (got ? ".F." : ".T.") << "\n";
        if (got) ++wrong;
    }

    if (wrong) {
        std::cout << "FIXTURE DETECTOR: FAIL -- " << wrong << " of 3 cases read wrong.\n"
                     "  If FD_D0 is the red one, the engine's open-failure message has\n"
                     "  been reworded and the detector no longer matches it. If a FD_G\n"
                     "  is red, it over-matches and would redden a spec that only\n"
                     "  QUOTES the words. UNTIL THIS IS GREEN EVERY 'not graded' IN\n"
                     "  THIS SUITE IS UNVERIFIED: a spec that could not open its\n"
                     "  fixture would be counted as one that merely asserts nothing.\n";
        return RegressionOutcome::Failed;
    }

    std::cout << "FIXTURE DETECTOR: PASS -- 3 of 3. It fires on an open failure this\n"
                 "  build actually produced, and stays silent on a citation of the\n"
                 "  same words.\n";
    return RegressionOutcome::Passed;
}

RegressionOutcome run_regression_script(DbArea& area, const RegressionSpec& spec)
{
    const std::filesystem::path resolved = resolve_regression_script_path(spec);

    std::cout << "REGRESSION: running " << spec.name << "\n"
              << "  Script: " << spec.script << "\n"
              << "  Resolved: " << resolved.string() << "\n";

    // OI-051: an owner-session spec is not RUN without an owner, because every
    // owner-only verb in it would correctly refuse and there is no honest bool
    // to return for that. Same test as identity_admin's require_owner. Nothing
    // is assumed or borrowed: the operator logs in at the prompt, or this spec
    // stays unmeasured.
    if (spec.requires_owner_session &&
        !(dottalk::identity::session_authenticated() &&
          dottalk::identity::is_owner_member(dottalk::identity::principal_key()))) {
        std::cout << "REGRESSION " << spec.name << ": UNMEASURED -- needs an owner session.\n"
                     "  Its verbs are owner-only, so without one they refuse and nothing is\n"
                     "  proved either way. THIS IS NOT A PASS AND NOT A FAILURE. The script\n"
                     "  was not run. Log in at the interactive prompt (USER LOGIN <owner>,\n"
                     "  secret at the no-echo prompt) and run it again. The session-free\n"
                     "  proof of the same gate is the identity_catalog_gate_smoke ctest.\n";
        xbase::error::set_last_error(xbase::error::e_invalid_argument());
        return RegressionOutcome::Unmeasured;
    }

    if (const LmsSpecSite* lms = lms_spec_site(spec.validator)) {
        const std::string why = lms_unmeasured_reason(*lms);
        if (!why.empty()) {
            std::cout << "REGRESSION " << spec.name << ": UNMEASURED -- " << why << ".\n"
                         "  THIS IS NOT A PASS AND NOT A FAILURE. The script was not run.\n";
            return RegressionOutcome::Unmeasured;
        }
    }

    std::ostringstream dotscript_line;
    dotscript_line << '"' << resolved.string() << '"';
    std::istringstream dotscript_args(dotscript_line.str());

    const auto run_script = [&]() {
        // BEFORE any bracket. Nothing here touches a path slot, and the
        // deletion has to precede everything the host-command policy is able to
        // refuse -- which is the whole point of it not living in the launcher.
        // Keyed on the validator, so the spec cannot be renamed out of its own
        // guard.
        if (spec.validator == RegressionValidator::PkDurabilityV1) {
            clear_pk_durability_child_captures();
        }
        if (spec.validator == RegressionValidator::OdbcDriverV1) {
            clear_odbc_driver_summary();
        }

        // The bracket lives in the ONE place a spec is run, so a new caller
        // cannot acquire a spec and forget it. Scoped to the DOTSCRIPT call and
        // nothing else -- resolve_regression_script_path above reads the
        // SCRIPTS slot, which this must not disturb.
        //
        // PathSlotBracket is declared FIRST so it is destroyed LAST: DBF,
        // INDEXES and LMDB go back after CatalogBracket has already returned
        // WORKSPACES, so neither restore can observe the other mid-flight. It
        // is unconditional because any spec can move a path slot -- see the
        // note on the class.
        PathSlotBracket paths(spec.name);

        // After `paths`: it restores the DBF slot it moves; `paths` is the backstop.
        std::optional<LmsTestSiteBracket> lms_site;
        if (const LmsSpecSite* lms = lms_spec_site(spec.validator)) lms_site.emplace(*lms);

        // Declared before the catalog bracket so it is destroyed after it: the
        // identity goes back last, once every path and catalog restore has run
        // under whatever identity performed them.
        std::optional<ActingIdentityBracket> identity;
        if (spec.requires_host_shell) identity.emplace(spec.name);

        if (spec.mints_catalog) {
            CatalogBracket bracket(spec.name);
            cmd_DOTSCRIPT(area, dotscript_args);
            return;
        }
        cmd_DOTSCRIPT(area, dotscript_args);
    };

    // NOT GRADED IS STILL READ. Until 2026-09-13 this branch ran the script
    // with NO CAPTURE AT ALL and returned NotGraded unconditionally, which is
    // how INDEX_X64 came to report "not graded" on the published tree while
    // having opened nothing whatsoever.
    //
    // AN UNGRADED SPEC THAT RAN AND ONE THAT COULD NOT START MUST NOT READ
    // ALIKE. The first is NotGraded, which is honest and is what twenty of
    // these are. The second is UNMEASURED, a name this enum already carried and
    // nothing could decide. The tee costs one rdbuf swap per ungraded spec.
    //
    // THE CHECK IS ON THIS PATH ONLY, stated rather than left implied: a GRADED
    // spec whose fixture is missing already goes red through its validator, and
    // a red is a result an operator can act on. An ungraded one produced
    // nothing at all, and that was the hole.
    if (spec.validator == RegressionValidator::None) {
        // BOTH CHANNELS, AND THE TEE ALONE WOULD NOT HAVE CAUGHT INDEX_X64.
        // Measured 2026-09-13, by the guard built to prove this detector: the
        // engine's open failure is cli::cmdout::print_message, the router holds
        // the console streambuf it captured at singleton construction, and a
        // later std::cout.rdbuf() swap cannot reach it. The check shipped that
        // morning read the tee only, so it was blind to the exact failure it
        // was written for -- a spec that opened nothing -- on its first run.
        //
        // THE ALTERNATE IS TAKEN FOR EVERY UNGRADED SPEC, and that is safe by
        // MEASUREMENT rather than by assumption: all nineteen ungraded scripts
        // in the default suite were scanned on 2026-09-13 for SET ALTERNATE,
        // SET PRINT, SET DEVICE and SET CONSOLE, and the count was ZERO. A spec
        // that later takes the channel itself would clobber this capture, so
        // that scan is a standing condition of this branch, not a one-off.
        //
        // AN OPERATOR'S OWN CAPTURE IS NOT INTERRUPTED AND NOT SHOUTED AT. The
        // router is asked directly instead of letting AlternateCapture refuse,
        // because its refusal is ten lines and would print nineteen times. The
        // spec still returns NotGraded -- it asserted nothing either way -- and
        // one line says the fixture read was degraded to the tee.
        const std::filesystem::path ungraded_alt =
            dottalk::paths::get_slot(dottalk::paths::Slot::TMP) /
            (std::string("regression_") + spec.name + "_ungraded.alt");
        std::error_code ungraded_ec;
        std::filesystem::create_directories(ungraded_alt.parent_path(), ungraded_ec);

        const bool operator_capture_active =
            !cli::OutputRouter::instance().alternate_to_path().empty();

        std::unique_ptr<AlternateCapture> ungraded_capture;
        if (!operator_capture_active) {
            ungraded_capture = std::make_unique<AlternateCapture>(
                ungraded_alt, std::string(spec.name) + " (ungraded fixture read)");
        }
        const bool routed_read = (ungraded_capture && ungraded_capture->ok());

        std::ostringstream ungraded;
        std::streambuf* const plain = std::cout.rdbuf();
        TeeStreamBuf ungraded_tee(plain, ungraded.rdbuf());
        std::cout.rdbuf(&ungraded_tee);
        try {
            run_script();
        } catch (...) {
            std::cout.rdbuf(plain);
            throw;
        }
        std::cout.flush();
        std::cout.rdbuf(plain);

        std::string ungraded_routed;
        if (routed_read) {
            ungraded_capture.reset();   // closes and flushes; only now readable
            ungraded_routed = slurp_capture_file(ungraded_alt);
        }

        if (transcript_has_absent_fixture(ungraded.str()) ||
            transcript_has_absent_fixture(ungraded_routed)) {
            std::cout << "REGRESSION " << spec.name << ": UNMEASURED -- a fixture this\n"
                         "  spec tried to open IS NOT ON THIS MACHINE, so the spec did\n"
                         "  not run. Find the 'Open failed: file does not exist:' line\n"
                         "  above; everything after it in this spec was refusals.\n"
                         "  THIS IS NOT A PASS AND NOT A FAILURE.\n";
            if (routed_read) {
                std::cout << "  Routed-channel capture: " << ungraded_alt.string() << "\n";
            }
            xbase::error::set_last_error(xbase::error::e_invalid_argument());
            return RegressionOutcome::Unmeasured;
        }

        if (!routed_read) {
            std::cout << "  NOTE: the fixture read saw std::cout ONLY this run, and the\n"
                         "    engine's open-failure line is on the ROUTED channel, so a\n"
                         "    missing fixture would NOT have been caught here.\n";
        }
        return RegressionOutcome::NotGraded;
    }

    // Oracle validators consume exactly what the operator sees. Tee stdout to
    // the visible stream and a capture buffer at the same time; capture-then-
    // replay would reorder cout lines around commands that use another output
    // channel, changing the evidence while trying to validate it.
    std::ostringstream captured;
    std::streambuf* const original = std::cout.rdbuf();
    TeeStreamBuf tee(original, captured.rdbuf());

    // A ROUTED-CHANNEL SPEC ALSO TAKES SET ALTERNATE, AND MUST NEVER FALL BACK
    // TO THE TEE IF IT CANNOT GET IT. The fallback is precisely the failure this
    // flag exists to end: the tee sees the FORMULA fences and not the body, so
    // it reports an EMPTY BLOCK -- an instrument failure wearing the exact shape
    // of a product failure. An unmeasured claim and a refuted one must not read
    // alike, so this returns without a verdict and says so.
    std::filesystem::path alt_path;
    std::unique_ptr<AlternateCapture> alt;
    if (spec.capture_routed_channel) {
        alt_path = dottalk::paths::get_slot(dottalk::paths::Slot::TMP) /
                   (std::string("regression_") + spec.name + ".alt");
        std::error_code ec;
        std::filesystem::create_directories(alt_path.parent_path(), ec);
        alt = std::make_unique<AlternateCapture>(alt_path, std::string(spec.name));
        if (!alt->ok()) {
            std::cout << "REGRESSION " << spec.name << ": UNMEASURED -- its evidence is on\n"
                         "  the routed channel and the ALTERNATE capture was not taken.\n"
                         "  Nothing was validated. THIS IS NOT A PASS AND NOT A FAILURE.\n";
            xbase::error::set_last_error(xbase::error::e_invalid_argument());
            return RegressionOutcome::Unmeasured;
        }
    }

    std::cout.rdbuf(&tee);
    try {
        run_script();
    } catch (...) {
        std::cout.rdbuf(original);
        throw;
    }
    std::cout.flush();
    std::cout.rdbuf(original);

    std::string transcript = captured.str();
    if (spec.capture_routed_channel) {
        alt.reset();   // closes and flushes; the file is only complete after this
        transcript = slurp_capture_file(alt_path);
        std::cout << "  Routed-channel capture: " << alt_path.string() << "\n";
        if (transcript.empty()) {
            std::cout << "REGRESSION " << spec.name << ": UNMEASURED -- the ALTERNATE\n"
                         "  capture is EMPTY. The channel was taken and nothing arrived,\n"
                         "  which is an instrument failure, not a verdict.\n";
            xbase::error::set_last_error(xbase::error::e_invalid_argument());
            return RegressionOutcome::Unmeasured;
        }
    }
    if (!validate_regression_transcript(spec, transcript)) {
        xbase::error::set_last_error(xbase::error::e_invalid_argument());
        return RegressionOutcome::Failed;
    }

    // Expected corrective-error arms inside a spec may have recorded an
    // error while proving the refusal. The regression command's final
    // status is the validator verdict, so a validated PASS ends clear.
    //
    // THE CLEAR STAYS PER-SPEC AND THE SUITE NO LONGER DEPENDS ON IT. It is
    // correct for a single REGRESSION RUN, and it is what stops a refusal arm
    // leaving a stale error behind it. What was wrong was the SUITE reading
    // this global afterwards and calling it a result: it now tallies the
    // RETURNED outcomes and sets its status once, at the end, from those.
    xbase::error::clear_last_error();
    return RegressionOutcome::Passed;
}

// ---------------------------------------------------------------------------
// AIF-078 L3 -- THE ISOLATION ARM, WIRED AROUND THE SUITE INSTEAD OF AROUND
// ITSELF.
//
// The arm has existed and been red-capable since 785eb9a5c, and as a .dts it
// could only bracket its OWN execution: run it and it measures the two seconds
// it was running for. The measurement condition 2 actually asks for is around
// the SUITE, and the only place that can be taken is here.
//
// THE ARM IS THE AUTHORITY AND THIS CODE IS NOT. The obvious alternative was
// to read the catalog high-water in C++ before and after the loop and compare
// two numbers. That would be a SECOND declaration of a measurement the arm
// already owns, in a different language, free to drift from it -- and the arm's
// instrument is not naive: it is the high-water WS_ID rather than a row count,
// because RECCOUNT()/RECNO()/FOUND() render EMPTY in a marker, and it proves
// its own detector in scratch before it reports on production. So this runs the
// arm and stays out of the way. It prints no number of its own.
//
// IT IS DELIBERATELY NOT A REGISTERED SPEC. Registered, it would run inside the
// loop like any other spec, bracket only itself, and pass trivially while
// measuring nothing -- the exact false green the plan warned about.
//
// A MISSING ARM IS REPORTED, LOUDLY. If the script is not on disk this says the
// run is UNMEASURED rather than saying nothing. "Nothing went wrong" and
// "nothing was checked" must never print the same way (AIF-118), and an absent
// instrument is the cheapest way to get a suite that reports peace forever.
//
// THE AFTER PASS IS NOT RAII, and that is a choice rather than an oversight.
// If a spec throws, the suite unwinds and no AFTER pass runs -- so an aborted
// suite yields NO isolation verdict instead of a verdict taken mid-unwind.
// Running a DotScript from a destructor during stack unwinding is how a second
// throw becomes std::terminate, and a measurement is not worth that.
static const char* const kIsolationArmScript = "l3_catalog_isolation_arm.dts";

bool run_isolation_arm(DbArea& area, const char* phase)
{
    namespace fs = std::filesystem;

    const fs::path resolved = resolve_script_token(kIsolationArmScript);

    std::cout << "\nREGRESSION: L3 CATALOG ISOLATION ARM -- " << phase
              << " the suite\n"
              << "  Script  : " << kIsolationArmScript << "\n"
              << "  Resolved: " << resolved.string() << "\n";

    std::error_code ec;
    if (!fs::exists(resolved, ec) || ec) {
        std::cout << "  NOT RUN -- the arm is not on disk at that path.\n"
                     "  THIS IS NOT A PASS. Catalog isolation is UNMEASURED for\n"
                     "  this run. A missing instrument and a green one must not\n"
                     "  read alike.\n";
        xbase::error::set_last_error(xbase::error::e_invalid_argument());
        return false;
    }

    std::cout << "  READ RULE: six markers must PRINT and all six read .T.\n"
                 "  An errored marker prints NOTHING rather than going red, so\n"
                 "  COUNT them. If L3_D1 is .F. the detector is blind and L3_G1\n"
                 "  means nothing -- never credit G1 without D1.\n";

    // The arm moves the WORKSPACES slot itself, in DotScript, and puts it back
    // by hand. This guard is the backstop: a script that aborts between its
    // redirect and its restore would otherwise hand the REST OF THE SUITE a
    // moved catalog slot, which is the failure L2 exists to prevent, arriving
    // through the instrument built to detect it.
    WorkspacesSlotGuard guard;

    std::ostringstream dotscript_line;
    dotscript_line << '"' << resolved.string() << '"';
    std::istringstream dotscript_args(dotscript_line.str());

    // The arm's own header says a missing or false marker voids the isolation
    // claim. Make that rule executable. A human read rule allowed the WSL path
    // separator defect to print D0/D1 false while REGRESSION still returned
    // success -- exactly the silent-green family this arm exists to prevent.
    std::ostringstream captured;
    std::streambuf* const original = std::cout.rdbuf();
    TeeStreamBuf tee(original, captured.rdbuf());
    std::cout.rdbuf(&tee);
    try {
        cmd_DOTSCRIPT(area, dotscript_args);
    } catch (...) {
        std::cout.rdbuf(original);
        throw;
    }
    std::cout.flush();
    std::cout.rdbuf(original);

    static constexpr std::array<const char*, 6> required{{
        "L3_L0_arm_started:.T.",
        "L3_L1_production_catalog_readable:.T.",
        "L3_D0_scratch_catalog_minted:.T.",
        "L3_D1_detector_sees_a_mint:.T.",
        "L3_G1_production_high_water_unchanged:.T.",
        "L3_G2_production_bottom_row_is_the_same_row:.T."
    }};
    if (!require_transcript_fragments(captured.str(), "L3 CATALOG ISOLATION", required)) {
        xbase::error::set_last_error(xbase::error::e_invalid_argument());
        return false;
    }
    std::cout << "L3 CATALOG ISOLATION: PASS -- 6/6 markers true.\n";
    return true;
}

// ---------------------------------------------------------------------------
// AIF-087 M2c -- THE BEFORE-TRIGGER VETO ARM, CONTROL PASS.
//
// Driven from C++ and DELIBERATELY NOT A REGISTERED SPEC, for the same reason
// the L3 arm is not: a registered spec runs inside the suite loop and could not
// install a C++ callback around its own execution. Nothing in the language can
// register a trigger yet -- that is M5 -- so the veto pass has no other way in.
//
// WHY A CONTROL PASS EXISTS AT ALL, which is the whole design:
// "nothing was written" is ALSO what you observe when the .dts had a typo, the
// table never opened, or the WHERE matched no row. Every one of those produces
// a perfect green on a naive veto test. The L3 arm already states the rule this
// obeys -- prove the detector before crediting the result, never credit G1
// without D1 -- and this is that rule applied to a refusal.
//
// SHIPPED HERE: the control only. The veto pass is deliberately absent rather
// than stubbed, so no reader can mistake a half-built arm for a proven veto.
// ---------------------------------------------------------------------------

static const char* const kTriggerVetoSetupScript = "trigger_veto_arm_setup.dts";
static const char* const kTriggerVetoWorkScript  = "trigger_veto_arm_work.dts";
static const char* const kTriggerVetoTeardownScript = "trigger_veto_arm_teardown.dts";
static const char* const kTriggerMultirepScript     = "trigger_veto_arm_multirep.dts";
static const char* const kTriggerRecoveryPoisonScript   = "trigger_recovery_poison.dts";
static const char* const kTriggerRecoveryReopenScript   = "trigger_recovery_reopen.dts";
static const char* const kTriggerRecoveryLivenessScript = "trigger_recovery_liveness.dts";

// Run one arm script through DOTSCRIPT, teeing stdout so the operator sees it
// and the arm can read it. Same capture shape as run_isolation_arm: tee rather
// than capture-then-replay, because replay reorders cout around commands that
// use another output channel -- changing the evidence while validating it.
bool trigger_veto_run_script(DbArea& area, const char* token, std::string& captured_out)
{
    namespace fs = std::filesystem;

    const fs::path resolved = resolve_script_token(token);
    std::cout << "  Script  : " << token << "\n"
              << "  Resolved: " << resolved.string() << "\n";

    std::error_code ec;
    if (!fs::exists(resolved, ec) || ec) {
        std::cout << "  NOT RUN -- the arm script is not on disk at that path.\n"
                     "  THIS IS NOT A PASS. A missing instrument and a green one\n"
                     "  must not read alike (AIF-118).\n";
        return false;
    }

    std::ostringstream dotscript_line;
    dotscript_line << '"' << resolved.string() << '"';
    std::istringstream dotscript_args(dotscript_line.str());

    std::ostringstream captured;
    std::streambuf* const original = std::cout.rdbuf();
    TeeStreamBuf tee(original, captured.rdbuf());
    std::cout.rdbuf(&tee);
    try {
        cmd_DOTSCRIPT(area, dotscript_args);
    } catch (...) {
        std::cout.rdbuf(original);
        throw;
    }
    std::cout.flush();
    std::cout.rdbuf(original);

    captured_out = captured.str();
    return true;
}

// The arm's refusing callback. Refuses EVERY write it is offered, which is the
// unambiguous form for a proof: any commit that survives this did not consult
// the Before phase at all.
constexpr xbase::trigger_hooks::RefusalCode kVetoReasonCode = 87087;

struct VetoProbe {
    int           calls             = 0;
    std::uint64_t first_recno       = 0;
    std::size_t   first_field_count = 0;
};

// THE MUTATION, AS A PERMANENT CONTROL RATHER THAN A ONE-OFF EDIT.
// A source mutation run by hand proves the arm could fail ON THE DAY SOMEBODY
// RAN IT. This one is registered the same way and simply ALLOWS the write, so
// `REGRESSION TRIGGERVETO SELFTEST` re-proves on every run that the arm's
// detectors actually fire. A green arm and an arm that cannot go red read
// identically, and this is the difference.
bool trigger_veto_allow(xbase::DbArea& /*area*/,
                        const xbase::trigger_hooks::WriteEvent& ev,
                        xbase::trigger_hooks::RefusalCode* /*reason*/,
                        void* user) noexcept
{
    auto* p = static_cast<VetoProbe*>(user);
    if (p) {
        if (p->calls == 0) {
            p->first_recno       = ev.recno;
            p->first_field_count = ev.field_count;
        }
        p->calls += 1;
    }
    return true;   // consulted, and permits the write
}

bool trigger_veto_refuse(xbase::DbArea& /*area*/,
                         const xbase::trigger_hooks::WriteEvent& ev,
                         xbase::trigger_hooks::RefusalCode* reason,
                         void* user) noexcept
{
    auto* p = static_cast<VetoProbe*>(user);
    if (p) {
        if (p->calls == 0) {
            p->first_recno       = ev.recno;
            p->first_field_count = ev.field_count;
        }
        p->calls += 1;
    }
    if (reason) *reason = kVetoReasonCode;
    return false;
}

// AIF-087 M3 -- the AFTER probe. Notification only; it cannot refuse.
struct AfterProbe {
    int           fires             = 0;
    std::uint64_t last_recno        = 0;
    std::size_t   last_field_count  = 0;
    std::string   last_kind;
};

void trigger_after_observe(xbase::DbArea& /*area*/,
                           const xbase::trigger_hooks::WriteEvent& ev,
                           void* user) noexcept
{
    auto* p = static_cast<AfterProbe*>(user);
    if (!p) return;
    p->fires += 1;
    p->last_recno = ev.recno;
    p->last_field_count = ev.field_count;
    try { p->last_kind = ev.event_kind ? ev.event_kind : ""; } catch (...) {}
}

class AfterRegistration {
public:
    // TAKES THE FUNCTION, NOT JUST THE USER POINTER, because M4 registers a
    // DIFFERENT observer through the same registration discipline. A second
    // registration class would be a second declaration of "register on every
    // area", and the reason for registering on every area (the work script
    // picks its own area; a guessed slot yields a NO-FIRE, which reads exactly
    // like a mechanism that did not fire) would then live in two places.
    AfterRegistration(xbase::trigger_hooks::AfterWriteFn fn, void* user) noexcept
    {
        if (auto* eng = shell_engine()) {
            for (int i = 0; i < xbase::MAX_AREA; ++i) {
                xbase::trigger_hooks::set_after_callback(eng->area(i), fn, user);
            }
        }
    }
    ~AfterRegistration() noexcept
    {
        if (auto* eng = shell_engine()) {
            for (int i = 0; i < xbase::MAX_AREA; ++i) {
                xbase::trigger_hooks::clear_after_callback(eng->area(i));
            }
        }
    }
    AfterRegistration(const AfterRegistration&)            = delete;
    AfterRegistration& operator=(const AfterRegistration&) = delete;
};

// REGISTERS ON EVERY AREA, and that is deliberate rather than lazy. The work
// script picks its own work area, and binding the callback to a slot guessed
// here would produce a NO-FIRE if the guess were wrong. A no-fire in this arm
// reads as "the veto did not work" -- safe, since it fails red rather than
// green, but it would be a red for the wrong reason and cost a run to diagnose.
// Registration is a map insert per area and this is not a hot path.
class VetoRegistration {
public:
    VetoRegistration(xbase::trigger_hooks::BeforeWriteFn fn, VetoProbe* probe) noexcept
    {
        if (auto* eng = shell_engine()) {
            for (int i = 0; i < xbase::MAX_AREA; ++i) {
                xbase::trigger_hooks::set_before_callback(eng->area(i), fn, probe);
            }
        }
    }
    ~VetoRegistration() noexcept
    {
        if (auto* eng = shell_engine()) {
            for (int i = 0; i < xbase::MAX_AREA; ++i) {
                xbase::trigger_hooks::clear_before_callback(eng->area(i));
            }
        }
    }
    VetoRegistration(const VetoRegistration&)            = delete;
    VetoRegistration& operator=(const VetoRegistration&) = delete;
};


// Read the write-ahead journal and answer the two questions that separate a
// refusal from a commit. The COMMIT-marker test is THE SAME TEST RECOVERY USES
// (table_state.cpp: first field "C"), on purpose -- a second, differently
// written test of the same condition is how the two drift.
bool trigger_veto_read_journal(const std::filesystem::path& path,
                               bool& has_redo, bool& has_commit)
{
    has_redo = false;
    has_commit = false;

    std::ifstream in(path, std::ios::binary);
    if (!in) return false;

    std::string line;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
        if (line.empty()) continue;
        if (line[0] == 'I' || line[0] == 'U' || line[0] == 'D') has_redo = true;
        if (line[0] == 'C' && (line.size() == 1 || line[1] == ' ')) has_commit = true;
    }
    return true;
}

// PASS 1 -- CONTROL. No trigger registered. Proves the work script drives a
// real buffered commit, so that a later refusal is distinguishable from a
// script that never committed anything.
bool run_trigger_veto_control(DbArea& area)
{
    std::cout << "\nREGRESSION: AIF-087 BEFORE-TRIGGER VETO ARM -- PASS 1, CONTROL\n"
                 "  Registers NO trigger.\n"
                 "  READ RULE: the veto pass may not be credited unless this is\n"
                 "  green. A red control makes a refusal UNMEASURABLE, not proven.\n";

    std::string setup_out;
    if (!trigger_veto_run_script(area, kTriggerVetoSetupScript, setup_out)) return false;
    static constexpr std::array<const char*, 2> setup_required{{
        "TRGVETO-SETUP-BEGIN", "TRGVETO-SETUP-END"
    }};
    if (!require_transcript_fragments(setup_out, "TRIGGER VETO SETUP", setup_required)) return false;

    std::string work_out;
    if (!trigger_veto_run_script(area, kTriggerVetoWorkScript, work_out)) return false;

    // W1 AND W2 TOGETHER are the control's proof, and the pair matters more than
    // either half. W1 says the record took the write. W2 says the journal is
    // GONE -- journal_note_commit deletes the log on success -- so the write went
    // through a COMPLETED transaction rather than around one.
    // W3 IS ASSERTED .F. HERE ON PURPOSE. With no transaction active the work
    // script's native COMMIT is a silent no-op and the row still reads VETOED
    // from its own successful commit. Asserting the .F. is what stops an
    // over-broad guard -- one that refused EVERY native COMMIT -- from passing
    // this arm unnoticed. See AIF-159 section 3.
    static constexpr std::array<const char*, 6> control_required{{
        "TRGVETO-WORK-END",
        "TRG_W0_fixture_row1_is_alpha:.T.",
        "TRG_W1_row1_took_the_write:.T.",
        "TRG_W2_journal_survived:.F.",
        "TRG_W3_native_commit_did_not_write:.F.",
        "TRG_W4_native_rollback_left_the_row:.F."
    }};
    if (!require_transcript_fragments(work_out, "TRIGGER VETO CONTROL", control_required)) {
        std::cout << "TRIGGER VETO CONTROL: FAIL -- no commit was observed.\n"
                     "  With the control red, a refusal and a script that never\n"
                     "  ran are THE SAME OBSERVATION.\n"
                     "  LOOK FIRST for \"staged N row(s) in the active transaction\"\n"
                     "  above. That means a SQLsel transaction was ALREADY OPEN when\n"
                     "  the arm started, so the work script never autocommitted and\n"
                     "  this red says nothing about triggers. Close it (SET MODE SQL,\n"
                     "  then COMMIT or ROLLBACK) and re-run.\n";
        return false;
    }
    std::string teardown_out;
    if (!trigger_veto_run_script(area, kTriggerVetoTeardownScript, teardown_out)) return false;
    static constexpr std::array<const char*, 2> teardown_required{{
        "TRGVETO-TEARDOWN-END",
        "TRG_T3_scope_released:.T."
    }};
    if (!require_transcript_fragments(teardown_out, "TRIGGER VETO CONTROL TEARDOWN",
                                      teardown_required)) return false;

    std::cout << "TRIGGER VETO CONTROL: PASS -- record took the write, journal deleted.\n";
    return true;
}

// PASS 2 -- VETO. Same work script, unchanged, with a refusing callback.
bool run_trigger_veto_refusal(DbArea& area, xbase::trigger_hooks::BeforeWriteFn fn)
{
    namespace fs = std::filesystem;

    std::cout << "\nREGRESSION: AIF-087 BEFORE-TRIGGER VETO ARM -- PASS 2, VETO\n"
                 "  Same work script, byte for byte. The ONLY difference is a\n"
                 "  registered BEFORE callback that refuses every write.\n";

    std::string setup_out;
    if (!trigger_veto_run_script(area, kTriggerVetoSetupScript, setup_out)) return false;
    static constexpr std::array<const char*, 2> setup_required{{
        "TRGVETO-SETUP-BEGIN", "TRGVETO-SETUP-END"
    }};
    if (!require_transcript_fragments(setup_out, "TRIGGER VETO SETUP", setup_required)) return false;

    const fs::path alt_path =
        dottalk::paths::get_slot(dottalk::paths::Slot::TMP) / "trigger_veto_arm.alt";

    VetoProbe probe;
    std::string work_out;
    std::string routed_out;
    {
        AlternateCapture alt(alt_path, "TRIGGER VETO");
        if (!alt.ok()) {
            std::cout << "TRIGGER VETO: FAIL -- could not open the ALTERNATE capture at "
                      << alt_path.string() << "\n"
                         "  The refusal message is on a channel std::cout cannot see,\n"
                         "  so without this capture it is UNMEASURED, not absent.\n";
            return false;
        }
        VetoRegistration registered(fn, &probe);
        if (!trigger_veto_run_script(area, kTriggerVetoWorkScript, work_out)) return false;
    }
    routed_out = slurp_capture_file(alt_path);

    fold_routed_into_cout(routed_out);

    bool ok = true;

    // 1. The callback was actually consulted. Without this, everything below is
    //    equally consistent with a commit that never reached the Before phase.
    if (probe.calls < 1) {
        std::cout << "TRIGGER VETO: FAIL -- the BEFORE callback was never called.\n"
                     "  Nothing below this line is evidence about a veto.\n";
        ok = false;
    } else {
        std::cout << "  Before callback consulted " << probe.calls
                  << " time(s); first event recno=" << probe.first_recno
                  << " changed-field count=" << probe.first_field_count << "\n";
    }

    // 2. The refusal was reported through the message catalog, carrying the
    //    arm's own reason code so the code round-tripped rather than being lost.
    static constexpr std::array<const char*, 1> cout_required{{
        "TRG_W0_fixture_row1_is_alpha:.T."
    }};
    if (!require_transcript_fragments(work_out, "TRIGGER VETO", cout_required)) ok = false;

    static constexpr std::array<const char*, 2> routed_required{{
        "refused by a BEFORE trigger at record 1",
        "(reason 87087)"
    }};
    if (!require_transcript_fragments(routed_out, "TRIGGER VETO (routed)", routed_required)) {
        std::cout << "  (routed capture was " << routed_out.size() << " bytes at "
                  << alt_path.string() << ")\n";
        ok = false;
    }

    // 3. The journal SURVIVED, which is the refusal's fingerprint: a completed
    //    commit deletes it.
    static constexpr std::array<const char*, 1> journal_marker{{
        "TRG_W2_journal_survived:.T."
    }};
    if (!require_transcript_fragments(work_out, "TRIGGER VETO", journal_marker)) ok = false;

    // 4. And it contains the staged redo WITHOUT a COMMIT marker -- the write
    //    was recorded as intended and never made true.
    const fs::path tbj =
        dottalk::paths::get_slot(dottalk::paths::Slot::DBF) / "TRGVETO.dbf.tbj";
    bool has_redo = false, has_commit = false;
    if (!trigger_veto_read_journal(tbj, has_redo, has_commit)) {
        std::cout << "TRIGGER VETO: FAIL -- could not read the journal at "
                  << tbj.string() << "\n";
        ok = false;
    } else {
        std::cout << "  Journal " << tbj.string() << ": redo=" << (has_redo ? "yes" : "no")
                  << " commit-marker=" << (has_commit ? "YES" : "no") << "\n";
        // has_redo IS NOT ASSERTED, and the reason is the veto working.
        // journal_note_change defers durability to journal_begin_commit's single
        // fsync (table_state.cpp), and the refusal returns BEFORE that call --
        // so the staged redo lines are still in the stdio buffer and the file on
        // disk is empty. Measured 2026-09-04: redo=no on a correct refusal.
        // Requiring redo here would demand that a refused transaction leave
        // durable evidence, which is the opposite of what a refusal is for.
        std::cout << "  (redo on disk is EXPECTED to be absent: the only fsync is\n"
                     "   the one the veto prevents.)\n";
        if (has_commit) {
            std::cout << "TRIGGER VETO: FAIL -- a COMMIT marker was written. The\n"
                         "  veto did not fire before journal_begin_commit.\n";
            ok = false;
        }
    }

    // MEASURED 2026-09-04, NOW ASSERTED. The open question was whether a native
    // read after a refused SQLsel UPDATE shows the committed value or the
    // still-buffered one. Observed: .F. -- the record still holds ALPHA, so the
    // read reports COMMITTED TRUTH and the retained buffer does not overlay it.
    // Asserted from here on, because a change to that behaviour would mean a
    // refused write had become visible to a reader.
    static constexpr std::array<const char*, 1> w1_required{{
        "TRG_W1_row1_took_the_write:.F."
    }};
    if (!require_transcript_fragments(work_out, "TRIGGER VETO", w1_required)) ok = false;

    // 4b. AIF-159 s3 -- THE NATIVE COMMIT DID NOT REACH AROUND THE SQL SCOPE.
    //
    // A refused autocommit leaves the transaction ACTIVE with the session still
    // in NATIVE mode. Before the guard, a bare COMMIT in that window committed
    // the very write the trigger had just refused and left the scope open, so
    // every later autocommit staged instead of committing -- success reported
    // at every step and nothing written. Both halves are required: the refusal
    // must be SAID, and the record must still hold ALPHA.
    //
    // This pair is what makes the guard measured rather than argued. On a
    // pre-guard binary the marker reads .F., so this arm goes red on the code
    // it was written against.
    // AIF-159 s7.6 adds the ROLLBACK twin to this same block. Note what proves
    // which: the COMMIT half is proven by TRG_W3 (the vetoed write did not
    // land), but the ROLLBACK half is proven by TRG_T1 IN THE TEARDOWN -- if
    // the native ROLLBACK had been obeyed, the buffer would be gone and the
    // retry would have nothing to commit. TRG_W4 is the control-side guard
    // against an over-broad refusal, not the discriminator for this half.
    static constexpr std::array<const char*, 4> native_guard_required{{
        "COMMIT: a SQL transaction is active; end it with COMMIT or ROLLBACK in SQL mode",
        "TRG_W3_native_commit_did_not_write:.T.",
        "ROLLBACK: a SQL transaction is active; end it with COMMIT or ROLLBACK in SQL mode",
        "TRG_W4_native_rollback_left_the_row:.T."
    }};
    if (!require_transcript_fragments(work_out, "TRIGGER VETO (native guard)",
                                      native_guard_required)) {
        std::cout << "TRIGGER VETO: FAIL -- a native COMMIT or ROLLBACK was able to\n"
                     "  act inside the still-open SQL transaction. That is the\n"
                     "  AIF-159 defect: COMMIT lands the vetoed write, ROLLBACK\n"
                     "  discards the buffer, and either way the scope stays open.\n"
                     "  If TRG_T1 is also red below, the ROLLBACK was obeyed and\n"
                     "  the buffered change no longer exists to retry.\n";
        ok = false;
    }

    // 5. THE PROPERTY THAT MAKES A REFUSAL SAFE RATHER THAN MERELY OBSTRUCTIVE.
    //    The callback is unregistered by now, so this retries the SAME buffered
    //    change and it must land. A veto that DISCARDED the user's work would
    //    satisfy every assertion above and still be the wrong behaviour.
    //    This also clears the buffer, which is what stops CLOSE ALL raising the
    //    interactive "COMMIT changes? (y/N)" prompt that would hang the arm.
    std::string teardown_out;
    if (!trigger_veto_run_script(area, kTriggerVetoTeardownScript, teardown_out)) return false;
    static constexpr std::array<const char*, 4> retry_required{{
        "TRGVETO-TEARDOWN-END",
        "TRG_T1_retry_committed:.T.",
        "TRG_T2_journal_cleared:.T.",
        "TRG_T3_scope_released:.T."
    }};
    if (!require_transcript_fragments(teardown_out, "TRIGGER VETO RETRY", retry_required)) {
        std::cout << "TRIGGER VETO: FAIL -- the refused change did not survive for\n"
                     "  retry. The veto is destructive, not correctable.\n";
        ok = false;
    }

    if (!ok) return false;
    std::cout << "TRIGGER VETO: PASS -- the write was staged, refused, reported,\n"
                 "  never marked committed, and STILL COMMITTED ON RETRY.\n";
    return true;
}

// Write the arm's own proof. EVIDENCE IS CAPTURED BY THE INSTRUMENT, not around
// it -- measured 2026-09-04: PowerShell's Start-Transcript captured 817 bytes of
// its own headers and NOTHING from the engine, because the engine writes to the
// console directly. An outside capture cannot see this run. The arm can.
void trigger_veto_write_proof(const std::string& body, bool verdict, const std::string& mode)
{
    namespace fs = std::filesystem;
    // ONE FILE PER MODE. A single path meant the SELFTEST run overwrote the
    // real run's proof and nothing said so -- the same shape AIF-081 fixed in
    // SET ALTERNATE, where one transcript held three runs and a conclusion was
    // drawn from the wrong one. Truncate is right; sharing a name is not.
    const char* stem = "trigger_veto_arm_proof.txt";
    if (mode == "SELFTEST") stem = "trigger_veto_arm_selftest_proof.txt";
    else if (mode == "MULTIREP") stem = "trigger_veto_arm_multirep_proof.txt";
    else if (mode == "AFTER") stem = "trigger_veto_arm_after_proof.txt";
    else if (mode == "RECOVERY") stem = "trigger_veto_arm_recovery_proof.txt";
    const fs::path out = dottalk::paths::get_slot(dottalk::paths::Slot::LOGS) / stem;

    std::error_code ec;
    fs::create_directories(out.parent_path(), ec);

    std::ofstream f(out, std::ios::out | std::ios::trunc | std::ios::binary);
    if (!f) {
        std::cout << "TRIGGER VETO: WARNING -- could not write the proof to "
                  << out.string() << "; this run is UNCAPTURED.\n";
        return;
    }
    const std::time_t now = std::time(nullptr);
    f << "AIF-087 M2c -- BEFORE-trigger veto arm, captured proof\n"
      << "mode     : " << mode << "\n"
      << "unix_time: " << static_cast<long long>(now) << "\n"
      << "verdict  : " << (verdict ? "PASS" : "FAIL") << "\n"
      << "note     : both output channels are folded into this file. The routed\n"
      << "           channel (catalog messages) is marked with a leading '|'.\n"
      << "----------------------------------------------------------------\n"
      << body;
    f.close();
    std::cout << "  Proof written: " << out.string() << "\n";
}

// AIF-151 x AIF-087 -- IS A BUFFERED MULTIREP VISIBLE TO A TRIGGER?
//
// The claim the whole AIF-151/AIF-087 connection rests on, and it was INFERRED
// until this ran. Before AIF-151 MULTIREP wrote through regardless of TABLE ON,
// never reached a commit, and was invisible to BOTH phases.
//
// Registers a callback that is CONSULTED and ALLOWS -- refusing would prove
// visibility too, but would prove nothing about the fields actually landing.
//
// SELF-CONTROLLED, so it needs no separate control pass: TRG_MR1 fails if
// MULTIREP did not buffer, TRG_MR2 fails if the commit did not land, and
// calls==0 fails if the hook never fired. The three cannot all pass by accident.
//
// AND IT DISCRIMINATES THE GRANULARITY. One call carrying two fields is the
// AIF-087 M2a design. A per-field hook would report TWO calls of ONE field; a
// dead hook reports zero. The assertion below can tell all three apart.
bool run_trigger_multirep_visibility(DbArea& area)
{
    std::cout << "\nREGRESSION: AIF-151 -- IS A BUFFERED MULTIREP VISIBLE TO A TRIGGER?\n"
                 "  Callback ALLOWS; the assertion is on WHAT IT WAS SHOWN.\n"
                 "  Expect ONE call carrying TWO changed fields -- and only one,\n"
                 "  across THREE MULTIREPs: a rolled-back one, a committed one, and\n"
                 "  an unbuffered direct write. Only the committed one may fire.\n";

    std::string setup_out;
    if (!trigger_veto_run_script(area, kTriggerVetoSetupScript, setup_out)) return false;
    static constexpr std::array<const char*, 2> setup_required{{
        "TRGVETO-SETUP-BEGIN", "TRGVETO-SETUP-END"
    }};
    if (!require_transcript_fragments(setup_out, "MULTIREP SETUP", setup_required)) return false;

    VetoProbe probe;
    std::string work_out;
    {
        VetoRegistration registered(&trigger_veto_allow, &probe);
        if (!trigger_veto_run_script(area, kTriggerMultirepScript, work_out)) return false;
    }

    bool ok = true;

    static constexpr std::array<const char*, 6> required{{
        "TRGMULTI-WORK-END",
        "TRG_MR0_fixture_row1_is_alpha:.T.",
        "TRG_MR1_staged_not_written:.T.",
        "TRG_MR2_rollback_discarded:.T.",
        "TRG_MR3_both_fields_landed:.T.",
        "TRG_MR4_direct_write_immediate:.T."
    }};
    if (!require_transcript_fragments(work_out, "MULTIREP VISIBILITY", required)) ok = false;

    std::cout << "  Before callback consulted " << probe.calls
              << " time(s); first event recno=" << probe.first_recno
              << " changed-field count=" << probe.first_field_count << "\n";

    if (probe.calls == 0) {
        std::cout << "MULTIREP VISIBILITY: FAIL -- the trigger was never consulted.\n"
                     "  A buffered MULTIREP is still invisible to the BEFORE phase.\n";
        ok = false;
    } else if (probe.calls != 1) {
        std::cout << "MULTIREP VISIBILITY: FAIL -- " << probe.calls
                  << " calls, expected exactly 1.\n"
                     "  Either the fire unit reverted to the field (AIF-087 M2a), or\n"
                     "  a ROLLBACK or an unbuffered direct write fired a trigger --\n"
                     "  neither reaches a commit and neither may.\n";
        ok = false;
    } else if (probe.first_field_count != 2) {
        std::cout << "MULTIREP VISIBILITY: FAIL -- the event carried "
                  << probe.first_field_count << " changed field(s), expected 2.\n"
                     "  The commit-entry fold does not match what MULTIREP staged.\n";
        ok = false;
    }

    if (!ok) return false;
    std::cout << "MULTIREP VISIBILITY: PASS -- one event, two fields, both landed.\n"
                 "  A buffered MULTIREP now arrives at commit entry as ONE decision\n"
                 "  over the whole record, which is what M2a reshaped the fire unit for.\n";
    return true;
}

// AIF-087 M3 -- DOES THE AFTER PHASE FIRE ON THE BUFFERED PATH?
//
// Reuses the MULTIREP work script deliberately, because it runs THREE MULTIREPs
// and only one of them may notify:
//
//   rolled back   -> never commits          -> MUST NOT fire
//   committed     -> apply_one_recno lands  -> fires ONCE, TWO fields
//   TABLE OFF     -> direct write           -> MUST NOT fire, because MULTIREP
//                    MIRRORS replaceFieldStored instead of calling it and never
//                    inherited the fire. That is the unfixed half of
//                    AIF-151's finding, and this arm re-measures it rather than
//                    trusting yesterday's reading.
//
// So "fires == 1 with field_count == 2" is four claims in one number, exactly
// as the BEFORE side is.
bool run_trigger_after_visibility(DbArea& area)
{
    std::cout << "\nREGRESSION: AIF-087 M3 -- DOES THE AFTER PHASE FIRE AFTER APPLY?\n"
                 "  Notification only; the callback cannot refuse.\n"
                 "  Three MULTIREPs, ONE commit. Expect ONE fire of TWO fields:\n"
                 "  a ROLLBACK must not notify, and an unbuffered direct write\n"
                 "  still does not fire at all (AIF-151's unfixed half).\n";

    std::string setup_out;
    if (!trigger_veto_run_script(area, kTriggerVetoSetupScript, setup_out)) return false;
    static constexpr std::array<const char*, 2> setup_required{{
        "TRGVETO-SETUP-BEGIN", "TRGVETO-SETUP-END"
    }};
    if (!require_transcript_fragments(setup_out, "AFTER SETUP", setup_required)) return false;

    AfterProbe probe;
    std::string work_out;
    {
        AfterRegistration registered(&trigger_after_observe, &probe);
        if (!trigger_veto_run_script(area, kTriggerMultirepScript, work_out)) return false;
    }

    bool ok = true;
    static constexpr std::array<const char*, 3> required{{
        "TRGMULTI-WORK-END",
        "TRG_MR3_both_fields_landed:.T.",
        "TRG_MR4_direct_write_immediate:.T."
    }};
    if (!require_transcript_fragments(work_out, "AFTER VISIBILITY", required)) ok = false;

    std::cout << "  After callback fired " << probe.fires
              << " time(s); last recno=" << probe.last_recno
              << " changed-field count=" << probe.last_field_count
              << " kind=" << (probe.last_kind.empty() ? "<none>" : probe.last_kind) << "\n";

    if (probe.fires == 0) {
        std::cout << "AFTER VISIBILITY: FAIL -- the AFTER phase never fired.\n"
                     "  A committed buffered write notified nobody.\n";
        ok = false;
    } else if (probe.fires != 1) {
        std::cout << "AFTER VISIBILITY: FAIL -- " << probe.fires
                  << " fires for ONE commit.\n"
                     "  Either a ROLLBACK notified, or an unbuffered direct write\n"
                     "  did, or the fire unit reverted to the field.\n";
        ok = false;
    } else if (probe.last_field_count != 2) {
        std::cout << "AFTER VISIBILITY: FAIL -- the event carried "
                  << probe.last_field_count << " field(s), expected 2.\n";
        ok = false;
    } else if (probe.last_kind != "record_update") {
        // The label must agree with the count. A two-field write reported as
        // "field_replace" contradicted its own field_count, and a consumer
        // reading kind alone would have misclassified it.
        std::cout << "AFTER VISIBILITY: FAIL -- kind was '" << probe.last_kind
                  << "', expected 'record_update' for a multi-field record write.\n";
        ok = false;
    }

    if (!ok) return false;
    std::cout << "AFTER VISIBILITY: PASS -- one notification, two fields, and only\n"
                 "  for the write that actually became true.\n";
    return true;
}

// ---------------------------------------------------------------------------
// AIF-087 M4 -- RECOVERY REPLAYS THE DATA AND DOES NOT RE-FIRE THE TRIGGER.
//
// Decision E 4.4 says replay cannot reach the AFTER fire BY CONSTRUCTION rather
// than by a suppression flag: recover_table_buffer_journal (table_state.cpp:393)
// replays with area.set + writeCurrent + deleteCurrent and never calls
// apply_one_recno, which is where M3 put the fire. A property that holds by
// construction is exactly the kind that a later tidying refactor removes without
// anyone noticing, so this arm exists to make the removal loud.
//
// THE HARD PART IS THE FIXTURE, AND M3 MAKES IT. A committed journal is not
// something a passing run leaves behind: journal_begin_commit writes the COMMIT
// marker and fsyncs, apply runs, and journal_note_commit DELETES the log
// (table_state.cpp:366-375). The file exists only between those two points --
// which is precisely the window the AFTER phase fires in. So the arm registers
// an AFTER callback whose side effect is to COPY THE LIVE JOURNAL, and gets a
// real, engine-written, marker-carrying .tbj out of an ordinary successful
// commit. The mechanism M3 built is the instrument M4 needs.
//
// WHAT THAT IS AND IS NOT. The bytes are identical to what a crash between the
// marker and apply completion would leave: the log is append-only and NOTHING
// writes to it between journal_begin_commit and journal_note_commit -- measured
// by reading table_state.cpp, whose only writers are journal_note_change during
// staging, the marker itself, and rollback's R line. So the on-disk state this
// arm restores is the crash state. What it does NOT prove is anything about the
// crash itself: fsync semantics under a real kill, torn lines, a partially
// written marker. THAT IS STILL THE CRASH TEST'S JOB AND IT IS STILL OWED.
// This is the guard, and it says so.
//
// THE READING DISCIPLINE, which is the whole design:
//
//   TRG_R0  the poison landed          -- without it, TRG_R1 reading VETOED
//                                         cannot mean replay ran; it could mean
//                                         nothing ever changed the record.
//   TRG_R1  the replay landed          -- D1 for the zero below. Zero fires is
//                                         also what you get when the journal was
//                                         never restored or the table never
//                                         opened. NEVER CREDIT G1 WITHOUT D1.
//   fires == 0 across the reopen       -- G1, the claim.
//   TRG_R2 + fires == 1 afterwards     -- D1 for the PROBE. A dead callback
//                                         reads zero too. Zero then one: the
//                                         first number is a measured absence,
//                                         and without the second it is a
//                                         silence.
//
// The liveness write is an ordinary unbuffered REPLACE, which reaches the AFTER
// phase through DbArea::replaceFieldStored (dbarea.cpp:330 -> fire_field_replace
// -> fire_record_write), so its kind must be "field_replace" and not
// "record_update" -- the degenerate one-field case where the field genuinely IS
// the whole write. Checking it here re-measures the M2a/M3 unit-and-label split
// from the other side.
// ---------------------------------------------------------------------------
struct RecoveryProbe {
    int         fires = 0;
    std::string last_kind;

    // Snatch mode: copy the live journal at the instant the AFTER phase fires,
    // which is the only instant a committed .tbj exists on disk.
    bool                  snatch   = false;
    bool                  snatched = false;
    std::filesystem::path snatch_to;
    std::string           snatched_from;
};

void trigger_recovery_observe(xbase::DbArea& area,
                              const xbase::trigger_hooks::WriteEvent& ev,
                              void* user) noexcept
{
    auto* p = static_cast<RecoveryProbe*>(user);
    if (!p) return;
    p->fires += 1;
    // noexcept: every allocating or throwing step is inside the try. A probe
    // that terminates the process would take the run with it.
    try {
        p->last_kind = ev.event_kind ? ev.event_kind : "";
        if (p->snatch && !p->snatched) {
            const std::filesystem::path live = area.filename() + ".tbj";
            p->snatched_from = live.string();
            std::error_code ec;
            std::filesystem::copy_file(
                live, p->snatch_to,
                std::filesystem::copy_options::overwrite_existing, ec);
            p->snatched = !ec && std::filesystem::exists(p->snatch_to, ec);
        }
    } catch (...) {}
}

bool trigger_recovery_journal_is_committed(const std::filesystem::path& p)
{
    // The SAME test recovery uses (table_state.cpp: a line whose first field is
    // "C"), on purpose. A second, differently-written test could agree with
    // recovery today and drift from it tomorrow, and the drift would be silent.
    std::istringstream in(slurp_capture_file(p));
    std::string line;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
        if (!line.empty() && line[0] == 'C' && (line.size() == 1 || line[1] == ' ')) return true;
    }
    return false;
}

bool run_trigger_recovery_nonrefire(DbArea& area)
{
    namespace fs = std::filesystem;

    std::cout << "\nREGRESSION: AIF-087 M4 -- DOES REPLAY RE-FIRE THE AFTER PHASE?\n"
                 "  Decision E 4.4: recovery replays with area.set + writeCurrent and\n"
                 "  never calls apply_one_recno, so the fire is unreachable BY\n"
                 "  CONSTRUCTION. This arm makes that construction loud if removed.\n"
                 "  The fixture is a REAL committed journal, captured by an AFTER\n"
                 "  callback at the one instant such a file exists.\n"
                 "  READ RULE: zero fires means nothing unless TRG_R1 says the replay\n"
                 "  ran AND the liveness step then fires exactly once.\n";

    const fs::path stash =
        dottalk::paths::get_slot(dottalk::paths::Slot::TMP) / "trigger_recovery_committed.tbj";
    std::error_code ec;
    fs::create_directories(stash.parent_path(), ec);
    fs::remove(stash, ec);   // a leftover from an aborted run must not be reused

    // --- 1. fixture ---------------------------------------------------------
    std::string setup_out;
    if (!trigger_veto_run_script(area, kTriggerVetoSetupScript, setup_out)) return false;
    static constexpr std::array<const char*, 2> setup_required{{
        "TRGVETO-SETUP-BEGIN", "TRGVETO-SETUP-END"
    }};
    if (!require_transcript_fragments(setup_out, "RECOVERY SETUP", setup_required)) return false;

    // --- 2. one committed write, and steal the journal on the way past ------
    RecoveryProbe snatcher;
    snatcher.snatch = true;
    snatcher.snatch_to = stash;

    std::string work_out;
    {
        AfterRegistration registered(&trigger_recovery_observe, &snatcher);
        if (!trigger_veto_run_script(area, kTriggerVetoWorkScript, work_out)) return false;
    }

    bool ok = true;
    static constexpr std::array<const char*, 3> work_required{{
        "TRG_W0_fixture_row1_is_alpha:.T.",
        "TRG_W1_row1_took_the_write:.T.",
        "TRG_W2_journal_survived:.F."
    }};
    if (!require_transcript_fragments(work_out, "RECOVERY COMMIT", work_required)) ok = false;

    if (snatcher.fires != 1) {
        std::cout << "RECOVERY: FAIL -- the AFTER phase fired " << snatcher.fires
                  << " time(s) for one committed write.\n"
                     "  The fixture is produced BY that fire, so nothing below is evidence.\n";
        ok = false;
    }
    if (!snatcher.snatched) {
        std::cout << "RECOVERY: NOT RUN -- could not capture the live journal at\n"
                     "  " << snatcher.snatched_from << "\n"
                     "  There is no fixture, so replay is UNMEASURED -- not proven,\n"
                     "  and not refuted.\n";
        return false;
    }
    if (!trigger_recovery_journal_is_committed(stash)) {
        std::cout << "RECOVERY: NOT RUN -- the captured journal carries NO COMMIT marker,\n"
                     "  so recovery would DISCARD it and the arm would be measuring a\n"
                     "  discard while reporting on a replay.\n";
        return false;
    }
    std::cout << "  Captured a committed journal: " << stash.string() << " ("
              << fs::file_size(stash, ec) << " bytes, COMMIT marker present)\n";
    if (!ok) return false;

    // --- 3. poison the record so replay has something to undo ---------------
    std::string poison_out;
    if (!trigger_veto_run_script(area, kTriggerRecoveryPoisonScript, poison_out)) return false;
    static constexpr std::array<const char*, 1> poison_required{{
        "TRG_R0_poison_landed:.T."
    }};
    if (!require_transcript_fragments(poison_out, "RECOVERY POISON", poison_required)) return false;

    // --- 4. put the crash state back on disk --------------------------------
    const fs::path live_journal =
        dottalk::paths::get_slot(dottalk::paths::Slot::DBF) / "TRGVETO.dbf.tbj";
    fs::copy_file(stash, live_journal, fs::copy_options::overwrite_existing, ec);
    if (ec || !fs::exists(live_journal, ec)) {
        std::cout << "RECOVERY: NOT RUN -- could not restore the journal to\n"
                     "  " << live_journal.string() << "\n";
        return false;
    }

    // --- 5. open, let recovery run, and watch a live probe read zero --------
    const fs::path alt_path =
        dottalk::paths::get_slot(dottalk::paths::Slot::TMP) / "trigger_recovery_arm.alt";

    RecoveryProbe probe;
    std::string reopen_out;
    std::string live_out;
    std::string routed_out;
    int fires_after_recovery = -1;
    {
        // The recovery announcement is a catalog message (cmd_use.cpp:991) and
        // travels on the routed channel, so std::cout cannot see it. Capturing
        // it gives a THIRD independent witness that replay ran, beside the data
        // and the fire count.
        AlternateCapture alt(alt_path, "RECOVERY");
        if (!alt.ok()) {
            std::cout << "RECOVERY: NOT RUN -- could not open the ALTERNATE capture at "
                      << alt_path.string() << "\n";
            return false;
        }
        AfterRegistration registered(&trigger_recovery_observe, &probe);
        if (!trigger_veto_run_script(area, kTriggerRecoveryReopenScript, reopen_out)) return false;
        fires_after_recovery = probe.fires;
        if (!trigger_veto_run_script(area, kTriggerRecoveryLivenessScript, live_out)) return false;
    }
    routed_out = slurp_capture_file(alt_path);
    fold_routed_into_cout(routed_out);

    // D1 for the claim: the replay actually ran.
    static constexpr std::array<const char*, 1> reopen_required{{
        "TRG_R1_replay_restored_committed_value:.T."
    }};
    if (!require_transcript_fragments(reopen_out, "RECOVERY REPLAY", reopen_required)) ok = false;

    static constexpr std::array<const char*, 1> routed_required{{
        "recovered a committed table-buffer journal"
    }};
    if (!require_transcript_fragments(routed_out, "RECOVERY REPLAY (routed)", routed_required)) {
        std::cout << "  The engine did not announce a recovery. The data reading above\n"
                  << "  and this are independent witnesses; disagreement between them is\n"
                  << "  itself the finding.\n";
        ok = false;
    }

    std::cout << "  After callback fired " << fires_after_recovery
              << " time(s) across the replay; " << (probe.fires - fires_after_recovery)
              << " time(s) for the liveness write (kind="
              << (probe.last_kind.empty() ? "<none>" : probe.last_kind) << ")\n";

    // G1: the claim itself.
    if (fires_after_recovery != 0) {
        std::cout << "RECOVERY: FAIL -- replay fired the AFTER phase "
                  << fires_after_recovery << " time(s).\n"
                     "  A replayed write is not a new write. Either the fire moved into\n"
                     "  a path recovery reaches, or recovery was refactored to share\n"
                     "  apply_one_recno -- which would look like tidiness.\n";
        ok = false;
    }

    // D1 for the probe: it could have fired, and did, immediately afterwards.
    static constexpr std::array<const char*, 1> live_required{{
        "TRG_R2_liveness_write_landed:.T."
    }};
    if (!require_transcript_fragments(live_out, "RECOVERY LIVENESS", live_required)) ok = false;

    const int liveness_fires = probe.fires - fires_after_recovery;
    if (liveness_fires != 1) {
        std::cout << "RECOVERY: FAIL -- the liveness write produced " << liveness_fires
                  << " fire(s), expected 1.\n"
                     "  THE ZERO ABOVE IS THEREFORE NOT EVIDENCE. A probe that cannot\n"
                     "  fire reads zero for a replay exactly as it reads zero for a\n"
                     "  write, and this arm cannot tell you which one you have.\n";
        ok = false;
    } else if (probe.last_kind != "field_replace") {
        std::cout << "RECOVERY: FAIL -- the liveness event carried kind '"
                  << probe.last_kind << "', expected 'field_replace'.\n"
                     "  A one-field direct write IS the degenerate case; if it now\n"
                     "  reports 'record_update' the unit and the label have parted\n"
                     "  company again.\n";
        ok = false;
    }

    // The replayed log must be gone: recovery removes it, and a survivor would
    // replay again on the next open, forever.
    if (fs::exists(live_journal, ec)) {
        std::cout << "RECOVERY: FAIL -- the journal survived the replay at\n"
                     "  " << live_journal.string() << "\n"
                     "  It would be replayed again on every open.\n";
        ok = false;
    }

    fs::remove(stash, ec);
    fs::remove(alt_path, ec);

    if (!ok) return false;
    std::cout << "RECOVERY: PASS -- a real committed journal replayed its data and\n"
                 "  notified nobody, and the probe that read zero fired one line later.\n"
                 "  STILL OWED: the crash test. This restores the state a crash leaves;\n"
                 "  it does not prove what a crash leaves.\n";
    return true;
}

bool run_trigger_veto_arm_inner(DbArea& area, const std::string& mode)
{
    if (mode == "MULTIREP") return run_trigger_multirep_visibility(area);
    if (mode == "AFTER")    return run_trigger_after_visibility(area);
    if (mode == "RECOVERY") return run_trigger_recovery_nonrefire(area);

    const bool selftest = (mode == "SELFTEST");
    const bool control_ok = run_trigger_veto_control(area);
    if (!control_ok) {
        std::cout << "\nTRIGGER VETO ARM: NOT RUN -- control red, veto pass skipped.\n"
                     "  THIS IS NOT A PASS AND NOT A FAILURE OF THE VETO. The veto\n"
                     "  is UNMEASURED for this run.\n";
        xbase::error::set_last_error(xbase::error::e_invalid_argument());
        return false;
    }

    if (selftest) {
        // Register a callback that IS consulted and ALLOWS the write. Every
        // veto-pass assertion must now fail. If the arm still reports PASS, its
        // detectors do not depend on the refusal and the normal green means
        // nothing.
        std::cout << "\nREGRESSION: TRIGGER VETO SELFTEST -- the arm must go RED.\n"
                     "  Same arm, same scripts, callback ALLOWS instead of refusing.\n"
                     "  A PASS below is a FAILURE of the selftest.\n";
        const bool mutated_ok = run_trigger_veto_refusal(area, &trigger_veto_allow);
        if (mutated_ok) {
            std::cout << "\nTRIGGER VETO SELFTEST: FAIL -- THE ARM PASSED WITH THE VETO\n"
                         "  REMOVED. Its assertions do not depend on the refusal, so a\n"
                         "  green run proves nothing about the veto.\n";
            xbase::error::set_last_error(xbase::error::e_invalid_argument());
            return false;
        }
        std::cout << "\nTRIGGER VETO SELFTEST: PASS -- the arm went red when the veto\n"
                     "  was removed. Its detectors fire on the refusal, not on the\n"
                     "  scaffolding around it.\n";
        xbase::error::clear_last_error();
        return true;
    }

    const bool veto_ok = run_trigger_veto_refusal(area, &trigger_veto_refuse);
    if (!veto_ok) {
        xbase::error::set_last_error(xbase::error::e_invalid_argument());
        return false;
    }

    // WHERE THE EVIDENCE ACTUALLY IS. This banner used to promise that TRGVETO
    // and its journal were left on disk to be read by hand. They are not, and
    // COULD NOT BE, and the second half is why the wording had to change rather
    // than the behaviour: teardown ends with ERASE TABLE TRGVETO CONFIRM, and
    // TRG_T2_journal_cleared ASSERTS the journal is gone after the retry commit.
    // An arm that left a readable journal behind would be an arm reporting a
    // FAILURE. So the promise was not merely stale, it contradicted an assertion
    // in the same run -- and a reader who followed it found an empty sandbox
    // with nothing saying what the emptiness meant.
    //
    // The proof file named on the next line is the evidence, and it is the only
    // capture that HAS the routed channel: the engine writes catalog messages
    // past std::cout, so an outside transcript cannot see them (see
    // trigger_veto_write_proof). Point the reader at the instrument's own
    // capture, never at a fixture the run is required to destroy.
    std::cout << "\nTRIGGER VETO ARM: PASS -- control green, veto green.\n"
                 "  Fixture TRGVETO and its journal are GONE, by design: teardown\n"
                 "  erases the table and TRG_T2 asserts the journal was cleared.\n"
                 "  The proof file named on the next line IS the evidence -- it\n"
                 "  folds in the routed channel, which no outside capture sees.\n";
    xbase::error::clear_last_error();
    return true;
}

// AN EXPLICIT RUN GETS THE SAME INSTRUMENT THE SUITE GETS.
//
// `REGRESSION CURATED SUITE` has carried the arm since cb92ef310. A single
// `REGRESSION RUN <name>` did not, and that is the command a developer uses to
// SOAK a spec -- so the one path where a spec is being evaluated for promotion
// was the one path with no measurement. A spec that wrote production during a
// soak looked exactly like one that did not.
//
const char* outcome_label(RegressionOutcome o)
{
    switch (o) {
        case RegressionOutcome::Passed:     return "PASS";
        case RegressionOutcome::Failed:     return "FAIL";
        case RegressionOutcome::NotGraded:  return "not graded";
        case RegressionOutcome::Unmeasured: return "UNMEASURED";
    }
    return "?";
}

// ---------------------------------------------------------------------------
// AIF-174: route ordinary output, routed messages, stderr and child output
// through one independent capture. Validator tees and SET ALTERNATE stay intact.
class SuiteLog {
public:
    ~SuiteLog() { release(); }
    bool open(const std::string& path, const char* what, bool quiet = false) {
        auto& router = cli::OutputRouter::instance();
        if (router.capture_active()) return false;
        if (!path.empty()) {
            const std::filesystem::path p(path);
            std::error_code ec;
            if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
            file_.open(p, std::ios::out | std::ios::trunc | std::ios::binary);
            if (!file_) return false;
            file_ << what << " log\n";
            if (!file_) return false;
        }
        if (!router.begin_capture(path.empty() ? nullptr : file_.rdbuf(), quiet)) return false;
        path_ = path;
        original_ = std::cout.rdbuf(router.out().rdbuf());
        error_ = std::cerr.rdbuf(router.out().rdbuf());
        return true;
    }
    void summary() { cli::OutputRouter::instance().capture_quiet(false); }
    void progress(const std::string& line, bool quiet) {
        if (!quiet) return;
        summary();
        std::cout << line << "\n";
        cli::OutputRouter::instance().capture_quiet(true);
    }
    void release() {
        if (!original_) return;
        std::cout.flush();
        std::cerr.flush();
        std::cout.rdbuf(original_);
        std::cerr.rdbuf(error_);
        original_ = nullptr;
        bool ok = cli::OutputRouter::instance().end_capture();
        if (file_.is_open()) {
            file_.close();
            ok = ok && !file_.fail();
        }
        if (!ok) {
            std::cout << "REGRESSION: LOG WRITE FAILED -- transcript incomplete.\n";
            xbase::error::set_last_error(xbase::error::e_invalid_argument());
        } else if (!path_.empty()) {
            std::cout << "REGRESSION: log written to " << path_ << "\n";
        }
    }
private:
    std::ofstream file_;
    std::streambuf* original_ = nullptr;
    std::streambuf* error_ = nullptr;
    std::string path_;
};

// ---------------------------------------------------------------------------
// THE FOOTER IS THE POINT OF THIS CHANGE. A suite that runs twenty-nine specs
// and ends on the last one's transcript has told the operator to scroll. A
// suite that says what it measured has told them what it measured.
//
// NOT GRADED IS PRINTED IN FULL, deliberately. It is the number nobody could
// see, and a reader who learns that most of the suite asserts nothing has
// learned more from this block than from any green line above it.
void print_regression_suite_summary(const std::vector<RegressionResult>& results,
                                    bool before_ok,
                                    bool after_ok, const std::string& label = "CURATED SUITE")
{
    std::size_t passed = 0, failed = 0, not_graded = 0, unmeasured = 0;
    for (const auto& r : results) {
        switch (r.outcome) {
            case RegressionOutcome::Passed:     ++passed;     break;
            case RegressionOutcome::Failed:     ++failed;     break;
            case RegressionOutcome::NotGraded:  ++not_graded; break;
            case RegressionOutcome::Unmeasured: ++unmeasured; break;
        }
    }

    std::cout << "\n============================================================\n"
                 << "REGRESSION " << label << " SUMMARY\n" <<
                 "============================================================\n"
              << "  specs run      : " << results.size() << "\n"
              << "  passed         : " << passed << "\n"
              << "  FAILED         : " << failed << "\n"
              << "  UNMEASURED     : " << unmeasured << "\n"
              << "  not graded     : " << not_graded << "\n"
              << "  isolation arm  : BEFORE " << (before_ok ? "ok" : "FAILED")
              << ", AFTER " << (after_ok ? "ok" : "FAILED") << "\n";

    if (failed) {
        std::cout << "\n  FAILED:\n";
        for (const auto& r : results) {
            if (r.outcome == RegressionOutcome::Failed) {
                std::cout << "    " << r.name << "\n";
            }
        }
    }

    if (unmeasured) {
        std::cout << "\n  UNMEASURED -- the instrument failed. NOT a pass and NOT a\n"
                     "  failure. These specs measured nothing this run:\n";
        for (const auto& r : results) {
            if (r.outcome == RegressionOutcome::Unmeasured) {
                std::cout << "    " << r.name << "\n";
            }
        }
    }

    if (not_graded) {
        std::cout << "\n  NOT GRADED -- ran, printed a transcript, and NOTHING checked\n"
                     "  it. These specs cannot go red. Their presence makes the suite\n"
                     "  PARTIAL rather than PASS:\n";
        std::string line = "   ";
        for (const auto& r : results) {
            if (r.outcome != RegressionOutcome::NotGraded) continue;
            const std::string n(r.name);
            if (line.size() + n.size() + 1 > 70) {
                std::cout << line << "\n";
                line = "   ";
            }
            line += " ";
            line += n;
        }
        if (line.size() > 3) std::cout << line << "\n";
    }

    // AIF-165. PASS means the suite graded everything it ran. Transcript-only
    // specs are neither failures nor successes, so a clean but incomplete run
    // is PARTIAL and sets the engine command error context to non-success.
    const bool hard_fail = failed || unmeasured || !before_ok || !after_ok;
    const char* const verdict = hard_fail ? "FAIL" : (not_graded ? "PARTIAL" : "PASS");
    std::cout << "\n  VERDICT: " << verdict << "\n"
                 "============================================================\n";
}

// THE ARM IS DELIBERATELY *NOT* GATED ON spec.mints_catalog, and this is the
// whole point rather than a detail. 19b1928c4 fixed ten specs that mint and
// were flagged false; the flag is set BY HAND from a reading of three verbs,
// and a reader who knows two of them under-flags in the direction of writing
// production. Gate the DETECTOR on the same flag whose correctness it exists
// to verify and it cannot fire on the only case that matters -- a spec that
// mints and is not flagged. That is this project's recurring defect shape, and
// it would have been introduced here by an optimisation that looked obvious.
//
// So the arm runs around EVERY explicit run, including specs believed inert.
// The cost is one directory erase, two scratch mints and two production reads;
// REGRESSION RUN is an interactive act, not a hot loop.
void run_regression_script_measured(DbArea& area,
                                    const RegressionSpec& spec,
                                    const std::string& log_path, bool quiet = false)
{
    SuiteLog log;
    if (!log.open(log_path, "REGRESSION RUN", quiet)) {
        std::cout << "REGRESSION " << spec.name << ": NOT RUN -- could not open the\n"
                     "  log at " << log_path << "\n"
                     "  A run whose evidence went nowhere must not be mistaken for a\n"
                     "  logged one, so nothing was run. Fix the path and re-run.\n";
        xbase::error::set_last_error(xbase::error::e_invalid_argument());
        return;
    }

    const bool before_ok = run_isolation_arm(area, "BEFORE");
    const RegressionOutcome outcome = run_regression_script(area, spec);
    const bool after_ok = run_isolation_arm(area, "AFTER");

    log.summary();
    std::cout << "\n  " << spec.name << ": " << outcome_label(outcome)
              << (outcome == RegressionOutcome::NotGraded
                      ? "  (it ran, and NOTHING checked it)"
                      : "")
              << "\n";

    // The isolation arms are a SECOND condition, not the only one. The spec's
    // own outcome is now carried OUT of the runner rather than inferred from a
    // global that another spec was free to clear.
    if (!before_ok || !after_ok ||
        outcome == RegressionOutcome::Failed ||
        outcome == RegressionOutcome::Unmeasured ||
        outcome == RegressionOutcome::NotGraded) {
        xbase::error::set_last_error(xbase::error::e_invalid_argument());
    }
}

// AIF-160. DEFINED WITH THE GROUP ARMS FURTHER DOWN, WHERE ITS LANE IS
// DOCUMENTED, AND CALLED FROM THE SUITE HERE. The suite needs the name before
// the definition and the definition belongs beside GRPFAIL and GRPNATIVE.
RegressionOutcome run_group_mint_arm(DbArea& area);

void run_regression_default_suite(DbArea& area, const std::string& log_path,
                                  bool quiet = false, const RegressionGroup* group = nullptr)
{
    // REFUSE RATHER THAN RUN UNLOGGED. An operator who asked for a log and got
    // a run instead has no way to know the evidence went nowhere, which is the
    // PKDURABLE lesson (a validator reported PASS on a run that never
    // happened) applied one level up.
    SuiteLog log;
    if (!log.open(log_path, group ? group->name : "REGRESSION CURATED SUITE", quiet)) {
        std::cout << "REGRESSION " << (group ? group->name : "CURATED SUITE")
                  << ": NOT RUN -- could not open the log at\n"
                  << "  " << log_path << "\n"
                     "  A run whose evidence went nowhere must not be mistaken for a\n"
                     "  logged one, so nothing was run. Fix the path and re-run.\n";
        xbase::error::set_last_error(xbase::error::e_invalid_argument());
        return;
    }

    if (group) {
        std::istringstream members(group->members);
        std::string member;
        while (members >> member) {
            const auto* spec = find_regression_spec(member);
            if (!spec || !std::filesystem::exists(resolve_regression_script_path(*spec))) {
                log.summary();
                std::cout << "REGRESSION GROUP: NOT RUN -- missing test/script " << member << "\n";
                xbase::error::set_last_error(xbase::error::e_invalid_argument());
                return;
            }
        }
    }

    std::vector<RegressionResult> results;

    // Plan condition 2: "REGRESSION CURATED SUITE leaves PRODUCTION unchanged." The arm
    // reads production's high-water before and after everything below, and the
    // BEFORE pass is also what proves the detector is alive on this build.
    const bool before_ok = run_isolation_arm(area, "BEFORE");

    // THE DETECTOR RUNS BEFORE THE SPECS IT GUARDS, which is the L3 arm's rule
    // in its general form: a negative reading is worth exactly what the
    // instrument behind it is worth. If FIXTUREDET reds, every "not graded"
    // below it is unverified and the suite says so by failing.
    results.push_back({ "FIXTUREDET", run_fixture_detector_selftest(area) });

    for (const auto& spec : kRegressionSpecs) {
        if (group ? !group_contains(*group, spec.name) : !spec.in_default_suite) continue;
        log.progress(std::string("RUN ") + spec.name, quiet);
        results.push_back({ spec.name, run_regression_script(area, spec) });
        log.progress(std::string(spec.name) + ": " + outcome_label(results.back().outcome), quiet);
    }

    // AIF-160. GRPMINT IS AN ARM AND NOT A SPEC, so it is called here rather
    // than reached by the loop above: it moves Slot::SYS around its own
    // execution and a spec running inside that loop cannot bracket itself.
    // Same reason the L3 catalog arm and the trigger veto arm are not specs.
    //
    // IT IS IN THE DEFAULT SUITE ON PURPOSE. Before this, not one of the
    // twenty-nine specs touched the group catalog, so REGRESSION CURATED SUITE on a
    // fresh clone created nothing at all under data/sys and the manifest's
    // never-published ruling for that directory had never once been exercised.
    if (!group || group->group_mint)
        results.push_back({ "GRPMINT", run_group_mint_arm(area) });

    const bool after_ok = run_isolation_arm(area, "AFTER");

    log.summary();
    print_regression_suite_summary(results, before_ok, after_ok,
                                   group ? std::string("GROUP ") + group->name : "CURATED SUITE");

    // THE STATUS IS SET ONCE, HERE, FROM THE TALLY. It used to be whatever the
    // last spec happened to leave in a global -- and since a passing spec
    // CLEARS that global, a failure in the middle of the suite could not
    // survive to the end of it. AIF-165 also makes NOT GRADED non-success.
    std::size_t failed = 0, not_graded = 0, unmeasured = 0;
    for (const auto& r : results) {
        if (r.outcome == RegressionOutcome::Failed)     ++failed;
        if (r.outcome == RegressionOutcome::NotGraded)  ++not_graded;
        if (r.outcome == RegressionOutcome::Unmeasured) ++unmeasured;
    }

    if (!before_ok || !after_ok || failed || unmeasured || not_graded) {
        xbase::error::set_last_error(xbase::error::e_invalid_argument());
    } else {
        xbase::error::clear_last_error();
    }
}


// ===========================================================================
// AIF-160 -- THE APPLY THAT FAILS AFTER THE GROUP SAID YES
//
// BufferJournalInfo::decided protects the one silent loss this lane can
// produce: a member whose APPLY fails after decide_committed keeps its journal
// on purpose -- the decision row exists, the P record is on the platter, the
// next USE replays it -- and every teardown path in the tree reaches
// journal_note_rollback, which std::removes exactly that file.
//
// JVG_D0..D3 grade that guard at the layer that owns it. NOTHING reached it
// through its two real callers, so an edit deleting commit_group's marking
// loop, or the j.decided check, or moving journal_note_commit above
// commit_apply_area's PartialRecordFailure early return, left all 64 markers
// green. This arm is the detector for all three.
//
// HOW THE FAILURE IS MANUFACTURED. AIF-159 measured and closed three routes: a
// read-only DBF cannot be opened at all (USE opens read-write or not at all),
// FinalizeFailure is gated behind SET INDEXTXN (default OFF then, ON since 2026-12-11), and
// AreaUnknown is unreachable from the command surface. What is left is a
// concurrently held RECORD LOCK, which apply_one_recno takes per record.
//
// AND THE LOCK DOES NOT NEED A LIVE PROCESS BEHIND IT, which is what collapses
// this from PKDURABLE's two-process shape into a file. It needs a LIVE PID and
// a FOREIGN OWNER STRING, and those are different things: liveness is
// `meta.pid_valid && !is_pid_alive(meta.pid)`, and the host field is not
// consulted. So the pid is taken from current_owner().id -- ours, certainly
// alive -- while the owner string reads "foreign:<pid>:1", which is not our
// owner id and is therefore refused to us.
//
// TAKING THE PID BY PARSING current_owner() rather than calling getpid() is
// deliberate: no platform header, and the value is self-evidently the live one.
// ===========================================================================

static const char* const kGroupFailSetupScript    = "group_apply_failure_setup.dts";
// THE WORK IS TWO SCRIPTS BECAUSE THE FENCE GOES BETWEEN THEM, and that was
// measured. Planting the lock before a single work script produced
// "SQLSEL: UPDATE refused -- record locked": SQLSEL takes the record lock when
// it STAGES a change, so a lock already present is caught by fail-fast, the
// table never enlists, and no group is decided at all. Correct behaviour, wrong
// moment. The window this arm needs is AFTER staging and BEFORE apply.
//
// The SQL transaction survives the script boundary -- DOTSCRIPT runs in this
// process, so areas, mode and transaction state all persist.
static const char* const kGroupFailStageScript   = "group_apply_failure_stage.dts";
static const char* const kGroupFailCommitScript  = "group_apply_failure_commit.dts";
static const char* const kGroupFailTeardownScript = "group_apply_failure_teardown.dts";

// "<host>:<pid>:<ms>" -> "<pid>", or empty when the shape is not what we expect.
static std::string owner_pid_field(const std::string& owner_id)
{
    const std::size_t a = owner_id.find(':');
    if (a == std::string::npos) return std::string{};
    const std::size_t b = owner_id.find(':', a + 1);
    if (b == std::string::npos) return std::string{};
    return owner_id.substr(a + 1, b - a - 1);
}

// THE SLOT HAS ALREADY MOVED BY THE TIME THIS IS ASKED, and the first cut of
// this function did not know that. The setup script runs BEFORE the fence and
// does `SET PATH DBF DBF/SANDBOX`, so get_slot(DBF) already points at the
// sandbox -- and appending "SANDBOX" again produced
// ...\DBF\SANDBOX\SANDBOX\GRPFAIL1.dbf.lock.1. create_directories made the
// extra folder, the write succeeded, `armed` read true, and the armed pass came
// out byte-identical to the control. A wrong path that reports success is the
// same shape as every other defect this lane has removed.
//
// So it is the slot AS IT STANDS, and section 3 below stops trusting that.
static std::filesystem::path group_fail_lock_path()
{
    return dottalk::paths::get_slot(dottalk::paths::Slot::DBF) /
           "GRPFAIL1.dbf.lock.1";
}

// RAII, AND THE DESTRUCTOR IS THE POINT. This leaves a live fence on a fixture
// path. If the work script throws, or a marker check returns early, or someone
// adds a branch above the cleanup, the file has to go anyway -- otherwise the
// next run of anything touching GRPFAIL1 meets a stale lock and reports a
// durability failure that is really yesterday's litter. PKDURABLE learned this
// as "a guard against evidence surviving a run has to sit where the run cannot
// skip it".
struct ForeignRecordFence {
    std::filesystem::path path;
    bool armed = false;

    explicit ForeignRecordFence(std::filesystem::path p) : path(std::move(p)) {
        // IT MUST LAND BESIDE A REAL TABLE, and this is the check that would
        // have caught the doubled-SANDBOX path immediately instead of one run
        // later. A sidecar with no .dbf next to it fences nothing; refusing to
        // arm says so, where create_directories said the opposite.
        // TWO STRIPS AND NO APPEND. "GRPFAIL1.dbf.lock.1" -> drop ".1" ->
        // "GRPFAIL1.dbf.lock" -> drop ".lock" -> "GRPFAIL1.dbf", which IS the
        // table. The first cut appended ".dbf" to that and looked for
        // "GRPFAIL1.dbf.dbf". The check was right and its arithmetic was not --
        // which is the check earning its place twice in two runs.
        std::filesystem::path dbf = path;
        dbf.replace_extension();            // drop ".1"
        dbf.replace_extension();            // drop ".lock"  -> "<table>.dbf"
        std::error_code ec;
        if (!std::filesystem::exists(dbf, ec)) {
            std::cout << "  FENCE: no table at " << dbf.string() << "\n"
                         "  Refusing to arm -- a sidecar with no table beside it\n"
                         "  fences nothing and would make this pass a duplicate\n"
                         "  of the control.\n";
            return;
        }

        const std::string pid = owner_pid_field(xbase::locks::current_owner().id);
        if (pid.empty()) return;

        // THE FORMAT IS write_lock_file's, five lines, and the first cut wrote
        // two. `pid` is ITS OWN LINE and is not parsed out of the owner string,
        // so a sidecar without one leaves LockMeta::pid_valid false. OUR pid, so
        // is_pid_alive says live; a FOREIGN owner id, so lock_is_mine says not
        // ours. Those are different fields and the fence needs both answers.
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out) return;
        out << "DotTalk++ lock\n"
            << "owner=foreign:" << pid << ":1\n"
            << "member=member.test.foreign\n"
            << "pid=" << pid << "\n"
            << "ms=1\n";
        out.flush();
        armed = out.good() && std::filesystem::exists(path, ec);
        if (armed) std::cout << "  FENCE: " << path.string() << "\n";
    }

    ~ForeignRecordFence() {
        std::error_code ec;
        std::filesystem::remove(path, ec);
    }

    ForeignRecordFence(const ForeignRecordFence&)            = delete;
    ForeignRecordFence& operator=(const ForeignRecordFence&) = delete;
};

// One pass. `armed` selects the EXPECTED VALUES, not the script -- the script
// is byte for byte the same on both, which is the whole reason the control is
// evidence rather than decoration.
// ---------------------------------------------------------------------------
// GRPNATIVE -- the same apply failure, reached through GROUPCOMMIT, asking a
// DIFFERENT question.
//
// GRPFAIL asks whether a decided journal SURVIVES a teardown. This asks
// whether a RETRY can destroy one, and the two cannot share a fixture because
// the verbs differ in exactly the way that matters:
//
//   SQLSEL     release_sql_transaction walks every member into
//              journal_note_rollback, which refuses to delete a decided
//              journal AND CLOSES ITS HANDLE. After that COMMIT writes
//              nothing -- journal_begin_commit returns early on a null FILE*.
//   GROUPCOMMIT  has NO teardown at all. It gathers members, commits, prints,
//              and walks away from an OPEN handle over a durable P.
//
// THAT OPEN HANDLE IS THE SUBJECT. It is the only state in which COMMIT can
// append a C beside a P -- the one pair recover_table_buffer_journal refuses
// and KEEPS, turning a committed transaction into a log that never replays and
// never goes away.
//
// MEASURED BEFORE THE GUARD WAS TRUSTED: a retry added to GRPFAIL's own script
// passed while measuring NOTHING, because the handle was already closed. The
// arm was green and the guard was never reached. That is why this exists as a
// separate fixture rather than one more line in the other one.
static const char* const kGroupNativeStageScript  = "group_native_failure_stage.dts";
static const char* const kGroupNativeCommitScript = "group_native_failure_commit.dts";

static bool run_group_native_pass(DbArea& area, bool armed)
{
    std::cout << "\nREGRESSION: AIF-160 GROUP NATIVE FAILURE -- PASS "
              << (armed ? "2, ARMED" : "1, CONTROL") << "\n"
              << (armed
                    ? "  A live foreign record lock on GRPFAIL1 row 1. GROUPCOMMIT\n"
                      "  decides, GRPFAIL2 applies, GRPFAIL1 does not -- and NOTHING\n"
                      "  walks the areas afterward, so the journal handle stays OPEN\n"
                      "  and the retry COMMIT reaches journal_begin_commit alive.\n"
                    : "  No lock. Both members apply, both journals are deleted, and\n"
                      "  the retry is the no-op it should be over a clean buffer.\n");

    std::string setup_out;
    if (!trigger_veto_run_script(area, kGroupFailSetupScript, setup_out)) return false;
    static constexpr std::array<const char*, 2> setup_required{{
        "GRPFAIL-SETUP-BEGIN", "GRPFAIL-SETUP-END"
    }};
    if (!require_transcript_fragments(setup_out, "GROUP NATIVE FAILURE SETUP",
                                      setup_required)) {
        return false;
    }

    // STAGE. Two NATIVE buffers go dirty and stay dirty -- no SQL mode, since
    // GROUPCOMMIT refuses outright while a SQL transaction is active.
    //
    // THE PERSISTENCE PROBES ARE GRADED HERE, before anything interesting can
    // happen. Under RamOnly there is no journal, no P and no handle, so every
    // assertion downstream would be satisfied by a transaction that never
    // wrote a log at all -- a fourth distinct way for this arm to pass while
    // measuring nothing, and the cheapest one to close.
    std::string stage_out;
    if (!trigger_veto_run_script(area, kGroupNativeStageScript, stage_out)) return false;
    static constexpr std::array<const char*, 4> stage_required{{
        "GRPNATIVE-STAGE-BEGIN",
        "GN_P1_member_one_journal_armed:.T.",
        "GN_P2_member_two_journal_armed:.T.",
        "GRPNATIVE-STAGE-END"
    }};
    if (!require_transcript_fragments(stage_out, "GROUP NATIVE FAILURE STAGE",
                                      stage_required)) {
        return false;
    }

    std::string work_out;
    bool ran = false;
    {
        // Same window as GRPFAIL: after the buffers are dirty, before the
        // group applies. Both members are already gathered, so the group will
        // decide and only the APPLY can fail.
        std::optional<ForeignRecordFence> fence;
        if (armed) {
            fence.emplace(group_fail_lock_path());
            if (!fence->armed) {
                std::cout << "GROUP NATIVE FAILURE: FAIL -- could not write the foreign\n"
                             "  record lock at " << group_fail_lock_path().string() << "\n"
                             "  The armed pass CANNOT be distinguished from the control\n"
                             "  without it, so this is an unrun measurement, not a pass.\n";
                return false;
            }
        }
        ran = trigger_veto_run_script(area, kGroupNativeCommitScript, work_out);
    }
    if (!ran) return false;

    const char* const t1 = armed ? "GN_T1_member_one_applied:.F."
                                 : "GN_T1_member_one_applied:.T.";
    const char* const t2 = armed ? "GN_T2_member_one_journal_survives:.T."
                                 : "GN_T2_member_one_journal_survives:.F.";
    const std::array<const char*, 7> required{{
        "GRPNATIVE-WORK-BEGIN",
        "GN_G1_member_two_applied:.T.",
        t1,
        t2,
        "GN_T3_reopen_shows_the_member_applied:.T.",
        "GN_T4_and_the_journal_is_gone:.T.",
        "GRPNATIVE-WORK-END"
    }};
    const char* const label = armed ? "GROUP NATIVE FAILURE ARMED"
                                    : "GROUP NATIVE FAILURE CONTROL";
    if (!require_transcript_fragments(work_out, label, required)) return false;

    std::cout << label << ": PASS\n";
    return true;
}

static bool run_group_native_arm(DbArea& area)
{
    std::cout << "\nREGRESSION: AIF-160 GROUP NATIVE FAILURE ARM\n"
                 "  READ RULE, AND IT IS NOT GRPFAIL'S. The control/armed split\n"
                 "  grades GN_T1 and GN_T2, exactly as GRPFAIL grades its pair.\n"
                 "  THE GUARD IS GRADED BY GN_T3 AND GN_T4 ON THE ARMED PASS.\n"
                 "  Those two read .T. on BOTH passes and therefore look like\n"
                 "  decoration. They are not: without the C-over-P refusal in\n"
                 "  journal_begin_commit, the retry appends a C beside the P, USE\n"
                 "  REFUSES the log instead of replaying it, and both go red.\n"
                 "  No marker can watch the retry directly -- both outcomes leave\n"
                 "  a journal on disk and FILE() cannot read inside one -- so the\n"
                 "  reopen is the only place the difference is visible.\n";

    const bool control = run_group_native_pass(area, false);
    const bool armed   = control && run_group_native_pass(area, true);

    std::string teardown_out;
    (void)trigger_veto_run_script(area, kGroupFailTeardownScript, teardown_out);

    std::error_code ec;
    if (std::filesystem::exists(group_fail_lock_path(), ec)) {
        std::filesystem::remove(group_fail_lock_path(), ec);
        std::cout << "GROUP NATIVE FAILURE: warning -- a foreign lock survived the\n"
                     "  arm and was removed here. Some path skipped the guard.\n";
    }

    if (!control || !armed) {
        std::cout << "GROUP NATIVE FAILURE: FAIL\n";
        return false;
    }

    std::cout << "GROUP NATIVE FAILURE: PASS -- control and armed differ at GN_T1\n"
                 "  and GN_T2, and the armed pass reached GN_T3 and GN_T4 through a\n"
                 "  retry COMMIT that journal_begin_commit refused over a live\n"
                 "  handle. GRPFAIL cannot make this measurement.\n";
    return true;
}

static bool run_group_fail_pass(DbArea& area, bool armed)
{
    std::cout << "\nREGRESSION: AIF-160 GROUP APPLY FAILURE -- PASS "
              << (armed ? "2, ARMED" : "1, CONTROL") << "\n"
              << (armed
                    ? "  A live foreign record lock on GRPFAIL1 row 1. The group\n"
                      "  decides, GRPFAIL2 applies, GRPFAIL1 does not, and its\n"
                      "  journal must SURVIVE the teardown and replay on reopen.\n"
                    : "  No lock. Both members apply and BOTH journals are deleted.\n"
                      "  Without this pass, 'the file is still there' is equally\n"
                      "  consistent with a transaction that never happened.\n");

    std::string setup_out;
    if (!trigger_veto_run_script(area, kGroupFailSetupScript, setup_out)) return false;
    static constexpr std::array<const char*, 2> setup_required{{
        "GRPFAIL-SETUP-BEGIN", "GRPFAIL-SETUP-END"
    }};
    if (!require_transcript_fragments(setup_out, "GROUP APPLY FAILURE SETUP",
                                      setup_required)) {
        return false;
    }

    // STAGE. Both members enlist and stage; the transaction stays OPEN.
    std::string stage_out;
    if (!trigger_veto_run_script(area, kGroupFailStageScript, stage_out)) return false;
    static constexpr std::array<const char*, 2> stage_required{{
        "GRPFAIL-STAGE-BEGIN", "GRPFAIL-STAGE-END"
    }};
    if (!require_transcript_fragments(stage_out, "GROUP APPLY FAILURE STAGE",
                                      stage_required)) {
        return false;
    }

    std::string work_out;
    bool ran = false;
    {
        // THE FENCE GOES HERE, in the window between staged and applied. Both
        // tables are already enlisted, so the group will decide and only the
        // APPLY can fail.
        std::optional<ForeignRecordFence> fence;
        if (armed) {
            fence.emplace(group_fail_lock_path());
            if (!fence->armed) {
                std::cout << "GROUP APPLY FAILURE: FAIL -- could not write the foreign\n"
                             "  record lock at " << group_fail_lock_path().string() << "\n"
                             "  The armed pass CANNOT be distinguished from the control\n"
                             "  without it, so this is an unrun measurement, not a pass.\n";
                return false;
            }
        }
        ran = trigger_veto_run_script(area, kGroupFailCommitScript, work_out);
    }
    if (!ran) return false;

    const char* const t1 = armed ? "GF_T1_member_one_applied:.F."
                                 : "GF_T1_member_one_applied:.T.";
    const char* const t2 = armed ? "GF_T2_member_one_journal_survives:.T."
                                 : "GF_T2_member_one_journal_survives:.F.";
    const std::array<const char*, 7> required{{
        "GRPFAIL-WORK-BEGIN",
        "GF_G1_member_two_applied:.T.",
        t1,
        t2,
        "GF_T3_reopen_shows_the_member_applied:.T.",
        "GF_T4_and_the_journal_is_gone:.T.",
        "GRPFAIL-WORK-END"
    }};
    const char* const label = armed ? "GROUP APPLY FAILURE ARMED"
                                    : "GROUP APPLY FAILURE CONTROL";
    if (!require_transcript_fragments(work_out, label, required)) return false;

    std::cout << label << ": PASS\n";
    return true;
}

static bool run_group_apply_failure_arm(DbArea& area)
{
    std::cout << "\nREGRESSION: AIF-160 GROUP APPLY FAILURE ARM\n"
                 "  READ RULE: TWO PASSES, and the CONTROL is the detector.\n"
                 "  GF_T2 is asserted .F. on the control and .T. on the armed\n"
                 "  pass. A run in which both read alike has measured nothing,\n"
                 "  whichever value they share.\n";

    const bool control = run_group_fail_pass(area, false);
    const bool armed   = control && run_group_fail_pass(area, true);

    std::string teardown_out;
    (void)trigger_veto_run_script(area, kGroupFailTeardownScript, teardown_out);

    // The fence is removed by ~ForeignRecordFence, but a leftover from a run
    // that died before the destructor ran would arm the NEXT control pass and
    // turn it red for the wrong reason. Asking the filesystem costs nothing and
    // the answer is reported either way.
    std::error_code ec;
    if (std::filesystem::exists(group_fail_lock_path(), ec)) {
        std::filesystem::remove(group_fail_lock_path(), ec);
        std::cout << "GROUP APPLY FAILURE: warning -- a foreign lock survived the\n"
                     "  arm and was removed here. Some path skipped the guard.\n";
    }

    if (!control || !armed) {
        std::cout << "GROUP APPLY FAILURE: FAIL\n";
        return false;
    }
    std::cout << "GROUP APPLY FAILURE: PASS -- control and armed differ exactly at\n"
                 "  GF_T1 and GF_T2. commit_group marked the member, the teardown\n"
                 "  was refused, and the preserved journal finished the transaction.\n";
    return true;
}

// ===========================================================================
// AIF-160 -- GRPMINT: THE GROUP CATALOG MINTS ITSELF, OR IT DOES NOT.
//
// PROMOTE.manifest rules dottalkpp/data/sys/*.dbf never-published on the
// grounds that "group_log.cpp ensure_table() mints both on first write and the
// read paths never do, so a clone needs nothing shipped."
//
// NOTHING HAS EVER TESTED THAT SENTENCE. On 2026-09-12 it was bypassed by
// hand: data/sys was copied from the development tree to the staging tree
// rather than being allowed to mint there. Both trees now hold byte-identical
// files with identical mtimes, so the claim is not merely untested -- the
// condition that would test it no longer exists on either machine.
//
// WHY AN ARM AND NOT A SPEC. It must move Slot::SYS around its own execution,
// and a spec running inside the suite loop cannot bracket itself. Same reason
// the L3 catalog isolation arm and the trigger veto arm are not specs.
//
// THE READ RULE, WHICH IS THE WHOLE DESIGN:
//
//   A PRESENCE CHECK PASSES HOLLOW. "GROUPS.dbf exists" is green on every
//   machine that already has one, which is currently all of them. That is the
//   INDEX_X64 shape: a spec that cannot go red has measured nothing, and this
//   file already carries twenty of those.
//
//   So GM_D0 IS THE DETECTOR AND IT IS ASSERTED ABSENT. Never credit GM_G1
//   without GM_D0: a catalog present at entry means the redirect did not take
//   and every reading after it is about PRODUCTION, not about a clone.
//
//   THE SLOT IS AIMED AT A DIRECTORY THAT DOES NOT EXIST, not merely an empty
//   one. claim_scratch_root() CREATES what it returns, so pointing SYS straight
//   at it would concede the directory half of the manifest's claim before the
//   measurement began. ensure_table calls fs::create_directories on the parent;
//   if it did not, a clone would need the directory shipped even though the
//   tables self-create, and the ruling would still be wrong.
//
// TWO TABLES IS THE MINIMUM THAT DECIDES A GROUP. A single-area commit takes
// the ordinary path and writes no group row at all, so a one-table fixture
// would mint nothing and the red would mean "the fixture was wrong" rather
// than "the catalog does not self-create".
// ===========================================================================

static const char* const kGroupMintScript = "group_mint_regression.dts";

RegressionOutcome run_group_mint_arm(DbArea& area)
{
    namespace fs = std::filesystem;

    std::cout << "\nREGRESSION: AIF-160 GROUP CATALOG MINT ARM\n"
                 "  READ RULE: GM_D0 IS THE DETECTOR AND IT IS ASSERTED ABSENT.\n"
                 "  A catalog present at entry means the SYS redirect did not\n"
                 "  take, and every reading after it is about PRODUCTION rather\n"
                 "  than about a clone. Never credit GM_G1 without GM_D0.\n";

    const fs::path resolved = resolve_script_token(kGroupMintScript);
    std::cout << "  Script  : " << kGroupMintScript << "\n"
              << "  Resolved: " << resolved.string() << "\n";

    std::error_code ec;
    if (!fs::exists(resolved, ec) || ec) {
        std::cout << "  NOT RUN -- the arm script is not on disk at that path.\n"
                     "  THIS IS NOT A PASS AND IT IS NOT A FAILURE: the group\n"
                     "  catalog is UNMEASURED for this run (AIF-118).\n";
        return RegressionOutcome::Unmeasured;
    }

    // THE FIXTURE MOVES DBF, INDEXES AND LMDB TO SANDBOX AND NEVER PUTS THEM
    // BACK -- exactly as the four GRPFAIL scripts do, and harmless there only
    // because nothing downstream of them cares. This arm runs LAST in the
    // suite, so its leak would land on the AFTER isolation arm and on whatever
    // the operator typed next.
    //
    // DECLARED BEFORE SysSlotGuard SO IT IS DESTROYED AFTER IT. The guard puts
    // SYS back first; the bracket then finds SYS where it left it and stays
    // quiet about the one slot this arm moves on purpose. Reversed, every run
    // would report a SYS leak that is not one.
    PathSlotBracket slots("GRPMINT");
    SysSlotGuard guard;

    const fs::path scratch  = claim_scratch_root();
    const fs::path sys_root = scratch / "sys";
    ScratchRootKeeper keeper(scratch);

    dottalk::paths::set_slot(dottalk::paths::Slot::SYS, sys_root);
    std::cout << "  SYS slot -> " << sys_root.string() << "\n";

    const std::string catalog = dottalk::group::catalog_path();
    const std::string members = dottalk::group::members_path();
    if (catalog.empty() || members.empty()) {
        std::cout << "GROUP CATALOG MINT: UNMEASURED -- the SYS slot resolved to\n"
                     "  nothing, so neither path could be formed.\n";
        return RegressionOutcome::Unmeasured;
    }

    // ---- GM_D*: the detector, and the only arm that can void the rest. ----
    ec.clear();
    const bool dir_absent     = !fs::exists(sys_root, ec);
    const bool catalog_absent = !fs::exists(catalog, ec);
    const bool members_absent = !fs::exists(members, ec);

    std::cout << "  GM_D0_sys_directory_absent:"
              << (dir_absent ? ".T." : ".F.") << "\n"
              << "  GM_D1_group_log_absent:"
              << (catalog_absent ? ".T." : ".F.") << "\n"
              << "  GM_D2_members_table_absent:"
              << (members_absent ? ".T." : ".F.") << "\n";

    if (!dir_absent || !catalog_absent || !members_absent) {
        std::cout << "GROUP CATALOG MINT: UNMEASURED -- something already exists\n"
                     "  beneath the redirected SYS slot, so the redirect did not\n"
                     "  take or a previous run left this root behind. NOTHING below\n"
                     "  that line would have been a measurement of a clone.\n";
        return RegressionOutcome::Unmeasured;
    }

    // ---- The commit. -----------------------------------------------------
    std::string transcript;
    if (!trigger_veto_run_script(area, kGroupMintScript, transcript)) {
        std::cout << "GROUP CATALOG MINT: UNMEASURED -- the fixture script did not\n"
                     "  run, so no group was offered to the catalog.\n";
        return RegressionOutcome::Unmeasured;
    }

    static constexpr std::array<const char*, 2> required{{
        "GM_S1_member_one_applied:.T.",
        "GM_S2_member_two_applied:.T."
    }};
    if (!require_transcript_fragments(transcript, "GROUP CATALOG MINT", required)) {
        std::cout << "  The group did not commit, so the file readings below would\n"
                     "  be about a transaction that never happened. RED HERE IS A\n"
                     "  BROKEN FIXTURE, not a verdict on the manifest's ruling.\n";
        return RegressionOutcome::Failed;
    }

    // ---- GM_G*: what the commit brought into being on its own. -----------
    ec.clear();
    const bool dir_now     = fs::exists(sys_root, ec);
    const bool catalog_now = fs::exists(catalog, ec);
    const bool members_now = fs::exists(members, ec);
    const long long decided = dottalk::group::decision_count();

    std::cout << "  GM_G0_sys_directory_created:"
              << (dir_now ? ".T." : ".F.") << "\n"
              << "  GM_G1_group_log_created:"
              << (catalog_now ? ".T." : ".F.") << "\n"
              << "  GM_G2_members_table_created:"
              << (members_now ? ".T." : ".F.") << "\n"
              << "  GM_G3_decision_rows: " << decided << "\n";

    if (!dir_now || !catalog_now || !members_now || decided < 1) {
        std::cout << "GROUP CATALOG MINT: FAIL -- a group committed and the SYS\n"
                     "  catalog did not come into being beneath it.\n"
                     "  PROMOTE.manifest rules dottalkpp/data/sys/*.dbf\n"
                     "  never-published because a clone needs nothing shipped.\n"
                     "  IF THIS LINE IS PRINTING, THAT RULING IS WRONG and the\n"
                     "  promotion chain ships a tree that cannot commit a group\n"
                     "  until somebody hand-copies engine state into it.\n";
        return RegressionOutcome::Failed;
    }

    keeper.discard();
    std::cout << "GROUP CATALOG MINT: PASS -- absent before, present after.\n"
                 "  The directory, GROUPS.dbf and GROUPMEM.dbf were all created by\n"
                 "  the commit itself, under a SYS root that did not exist when the\n"
                 "  arm started. PROMOTE.manifest's never-published ruling for\n"
                 "  dottalkpp/data/sys is now TESTED rather than asserted.\n";
    return RegressionOutcome::Passed;
}

bool run_trigger_veto_arm(DbArea& area, const std::string& mode)
{
    std::ostringstream captured;
    std::streambuf* const original = std::cout.rdbuf();
    TeeStreamBuf tee(original, captured.rdbuf());
    std::cout.rdbuf(&tee);

    bool verdict = false;
    try {
        verdict = run_trigger_veto_arm_inner(area, mode);
    } catch (...) {
        std::cout.flush();
        std::cout.rdbuf(original);
        trigger_veto_write_proof(captured.str(), false, mode);
        throw;
    }
    std::cout.flush();
    std::cout.rdbuf(original);
    trigger_veto_write_proof(captured.str(), verdict, mode);
    return verdict;
}

// ---------------------------------------------------------------------------
// AIF-121's lesson applied here rather than re-learned: A TAIL THIS DOES NOT
// UNDERSTAND IS REFUSED, NOT IGNORED. USE swallowed unknown arguments for
// years and opened into the wrong area in silence. An operator who typed LOGG
// and got an unlogged run would have exactly the same problem: a command that
// did something other than what was asked and said nothing.
struct LogOption {
    bool ok = true;
    bool quiet = false;
    std::string path;
};

LogOption parse_log_option(std::istringstream& in, const std::string& default_name)
{
    LogOption result;
    std::vector<std::pair<std::string, bool>> tokens;
    bool logged = false;
    while (in >> std::ws && in.peek() != std::char_traits<char>::eof()) {
        std::string token;
        const bool quoted = in.peek() == '"';
        if (quoted) {
            in.get();
            if (!std::getline(in, token, '"') || in.eof()) { result.ok = false; break; }
            if (in.peek() != std::char_traits<char>::eof() && !std::isspace(in.peek())) {
                result.ok = false; break;
            }
        } else in >> token;
        tokens.emplace_back(token, quoted);
    }
    for (std::size_t i = 0; result.ok && i < tokens.size(); ++i) {
        const auto option = upper_copy(tokens[i].first);
        if (!tokens[i].second && option == "QUIET" && !result.quiet) result.quiet = true;
        else if (!tokens[i].second && option == "LOG" && !logged) {
            logged = true;
            result.path = (dottalk::paths::get_slot(dottalk::paths::Slot::TMP) / default_name).string();
            if (i + 1 < tokens.size() && (tokens[i+1].second ||
                (upper_copy(tokens[i+1].first) != "QUIET" && upper_copy(tokens[i+1].first) != "LOG"))) {
                result.path = tokens[++i].first;
                if (result.path.empty()) result.ok = false;
            }
        } else result.ok = false;
    }
    if (!result.ok) {
        std::cout << "REGRESSION: invalid options. Expected [QUIET] [LOG [path]]. Nothing was run.\n";
        xbase::error::set_last_error(xbase::error::e_invalid_argument());
    }
    return result;
}

} // namespace

void cmd_REGRESSION(DbArea& area, std::istringstream& in)
{
    std::string arg1;
    if (!(in >> arg1)) {
        print_regression_usage();
        return;
    }

    const std::string op = upper_copy(arg1);

    if (op == "USAGE" || op == "HELP" || op == "?") {
        print_regression_usage();
        return;
    }

    if (op == "LIST") {
        print_regression_list();
        return;
    }

    if (op == "ALL") {
        std::cout << "REGRESSION: ALL has been replaced by CURATED SUITE. Nothing was run.\n";
        xbase::error::set_last_error(xbase::error::e_invalid_argument());
        return;
    }
    if (op == "CURATED") {
        std::string suite;
        if (!(in >> suite) || upper_copy(suite) != "SUITE") {
            std::cout << "REGRESSION: expected CURATED SUITE. Nothing was run.\n";
            xbase::error::set_last_error(xbase::error::e_invalid_argument());
            return;
        }
        const LogOption lg = parse_log_option(in, "regression_curated_suite.log");
        if (!lg.ok) return;
        run_regression_default_suite(area, lg.path, lg.quiet);
        return;
    }

    if (op == "GROUPS") {
        print_regression_groups();
        return;
    }
    if (op == "GROUP") {
        std::string name;
        in >> name;
        const auto* group = find_regression_group(name);
        if (!group) {
            std::cout << "REGRESSION: unknown process group '" << name << "'. Nothing was run.\n";
            print_regression_groups();
            xbase::error::set_last_error(xbase::error::e_invalid_argument());
            return;
        }
        const auto options = parse_log_option(in, std::string("regression_group_") + group->name + ".log");
        if (options.ok) run_regression_default_suite(area, options.path, options.quiet, group);
        return;
    }

    if (op == "FIND" || op == "SEARCH") {
        std::string rest;
        std::getline(in, rest);
        print_regression_find(rest);
        return;
    }

    if (op == "SHOW" || op == "RUN") {
        std::string name;
        if (!(in >> name)) {
            std::cout << "REGRESSION: missing regression name.\n";
            print_regression_usage();
            return;
        }
        if (op == "SHOW" && upper_copy(name) == "GROUP") {
            in >> name;
            const auto* group = find_regression_group(name);
            if (group) print_regression_group(*group);
            else {
                std::cout << "REGRESSION: unknown group '" << name << "'.\n";
                xbase::error::set_last_error(xbase::error::e_invalid_argument());
            }
            return;
        }
        // RUN ALL / SHOW ALL get the same retirement refusal as bare ALL.
        // They used to fall through to "unknown regression", which read as
        // a typo and left the error status clear (health check 2026-12-08).
        if (upper_copy(name) == "ALL") {
            std::cout << "REGRESSION: ALL has been replaced by CURATED SUITE. Nothing was run.\n";
            xbase::error::set_last_error(xbase::error::e_invalid_argument());
            return;
        }
        const RegressionSpec* spec = find_regression_spec(name);
        if (!spec) {
            std::cout << "REGRESSION: unknown regression '" << name << "'. Nothing was run.\n";
            print_regression_list();
            xbase::error::set_last_error(xbase::error::e_invalid_argument());
            return;
        }
        if (op == "SHOW") {
            print_regression_show(*spec);
            return;
        }
        const LogOption lg =
            parse_log_option(in, std::string("regression_") + spec->name + ".log");
        if (!lg.ok) return;
        run_regression_script_measured(area, *spec, lg.path, lg.quiet);
        return;
    }

    if (op == "TRIGGERVETO" || op == "GRPNATIVE" || op == "GRPFAIL" ||
        op == "FIXTURECHECK" || op == "GRPMINT" || op == "SQLCONTEXT") {
        std::string mode = "NORMAL";
        if (op == "TRIGGERVETO") {
            const auto position = in.tellg();
            std::string token;
            if (in >> token) {
                const auto value = upper_copy(token);
                if (value == "QUIET" || value == "LOG") in.seekg(position);
                else mode = value;
            } else in.clear();
            if (mode != "NORMAL" && mode != "SELFTEST" && mode != "MULTIREP" &&
                mode != "AFTER" && mode != "RECOVERY") {
                std::cout << "REGRESSION TRIGGERVETO: invalid mode. Nothing was run.\n";
                xbase::error::set_last_error(xbase::error::e_invalid_argument());
                return;
            }
        }
        const auto options = parse_log_option(in, "regression_" + op + ".log");
        if (!options.ok) return;
        SuiteLog log;
        if (!log.open(options.path, op.c_str(), options.quiet)) {
            std::cout << "REGRESSION: NOT RUN -- cannot open log/capture.\n";
            xbase::error::set_last_error(xbase::error::e_invalid_argument());
            return;
        }
        RegressionOutcome outcome;
        if (op == "SQLCONTEXT") outcome = run_sqlsel_context_regression() ? RegressionOutcome::Passed : RegressionOutcome::Failed;
        else if (op == "FIXTURECHECK") outcome = run_fixture_detector_selftest(area);
        else if (op == "GRPMINT") outcome = run_group_mint_arm(area);
        else {
            const bool ok = op == "TRIGGERVETO" ? run_trigger_veto_arm(area, mode)
                          : op == "GRPNATIVE" ? run_group_native_arm(area)
                                               : run_group_apply_failure_arm(area);
            outcome = ok ? RegressionOutcome::Passed : RegressionOutcome::Failed;
        }
        log.summary();
        std::cout << "REGRESSION " << op << ": " << outcome_label(outcome) << "\n";
        if (outcome == RegressionOutcome::Passed) xbase::error::clear_last_error();
        else xbase::error::set_last_error(xbase::error::e_invalid_argument());
        return;
    }

    if (const RegressionSpec* spec = find_regression_spec(op)) {
        const LogOption lg =
            parse_log_option(in, std::string("regression_") + spec->name + ".log");
        if (!lg.ok) return;
        run_regression_script_measured(area, *spec, lg.path, lg.quiet);
        return;
    }

    std::cout << "REGRESSION: unknown option or regression '" << arg1 << "'.\n";
    print_regression_list();
}
