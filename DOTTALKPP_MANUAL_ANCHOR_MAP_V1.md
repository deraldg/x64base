# DotTalk++ Manual Anchor Map v1

Status: working convergence map  
Audience: human developer, AI development agent, documentation maintainer  
Source root: `D:\code\ccode`  
Created: 2026-06-28

This document gives the manual generation work real anchors into the help, SelfDoc, META, harvest, manualgen, runtime proof, and data dictionary systems. It is the bridge between bottom-up evidence and top-down reader manuals.

**The CSV is the SOURCE. The anchor tables below are GENERATED from it** by
`tools/fullstack_docs/derive_anchor_map.py`; edit the CSV and re-run, never the tables.
Everything else on this page is prose and is preserved as written.

- `docs/manuals/anchors/manual_generation_anchor_map_v1.csv`

The prose companion is:

- `DOTTALKPP_MANUAL_PROSE_GUIDE_V1.md`

## Purpose

DotTalk++ now has enough harvested material that prose alone is not a safe organizing unit. The manual needs stable anchors that can be traced back to the system that produced the claim.

The anchor rule is:

```text
Do not promote a manual claim as reader-facing unless it has an anchor.
The anchor must identify the source layer, evidence path, manual target, confidence state, and next closure action.
```

This does not mean every reader paragraph needs a footnote. It means every command family, data structure, schema rule, HELP surface, index/memo claim, and developer workflow must be tied to an anchor record somewhere in the map.

## Convergence Model

The documentation system should converge in this order:

```text
Source contracts
  -> HELP DBFs and metadata
  -> META/selfdoc inventories
  -> cmdhelpchk and maintenance validation
  -> runtime proof transcripts
  -> manualgen reviewed/published artifacts
  -> reader manual, developer manual, data dictionary
```

Each layer has a different job:

| Layer | Job |
|---|---|
| Source contracts | Define what the runtime is allowed to do. |
| HELP DBFs | Expose command and topic language to the user surface. |
| META | Attach semantic identity to commands, functions, arguments, messages, and help links. |
| SelfDoc | Preserve provenance, tool identity, collection limits, and artifact lifecycle. |
| cmdhelpchk | Detect missing, mismatched, or drifting help metadata. |
| Runtime proofs | Show what the executable actually accepts, creates, reads, indexes, and orders. |
| manualgen | Convert reviewed evidence into stable manual sections and catalogs. |
| Data dictionary | Store table, field, index, relation, evidence, and schema meaning. |
| Reader manuals | Explain only the material that is useful and sufficiently grounded for users. |

## Anchor States

Use these confidence states consistently:

| State | Meaning |
|---|---|
| `observed` | The file, table, command, or policy exists and has been located. |
| `proven` | A runtime transcript or readback validates the behavior. |
| `candidate` | The source or harvest suggests the claim, but reader wording needs proof or review. |
| `drift` | The evidence exists but a catalog, count, path, duplicate, or state mismatch is known. |
| `deferred` | The concept is important, but systematic harvesting has not closed it yet. |
| `proven_candidate` | Part of the anchor is runtime-proven and part is not; do not promote the whole row. |

## Core Anchors

<!-- BEGIN GENERATED anchors:core -- derive_anchor_map.py; edit the CSV, not this table -->
| Anchor ID | Layer | Evidence path | Manual target | State | Next closure action |
|---|---|---|---|---|---|
| `ANCHOR-X64-TRINITY` | Source contract | `include/xbase.hpp`; `include/xbase_vfp.hpp`; `include/xbase_64.hpp` | Trinity Headers [developer/section]; xBase Lineage [developer/section]; x64 Workflow [developer/section] | observed | Harvest constants, structs, and compatibility rules into data dictionary rows. |
| `ANCHOR-X64-VECTOR-NAMES` | Source contract | `include/xbase_64.hpp` | Vectored Table Names and Field Names [developer/section] | candidate | Add runtime proof for 128-byte names, self-describing `X64M` readback, and any longer-name compile-time policy if constants change. |
| `ANCHOR-X64-MEMOS` | Source contract | `include/memo/dtx_format.hpp`; x64 memo code paths | Theoretical Limits [developer/section]; x64 Memo Limits [developer/section] | candidate | Add proof scripts for memo object IDs, DTX attachment, readback, and failure boundaries. |
| `ANCHOR-X64-INDEXING` | Runtime/indexing | `docs/manuals/developer/proofs/reader_manual_order_cdx_v2.transcript.txt`; `docs/manuals/developer/proofs/reader_manual_order_cnx_v1.transcript.txt`; x64 index source | Indexes, CNX, CDX, and SET ORDER [developer/section] | proven_candidate | Keep CDX/SET ORDER proof promoted; separately harvest x64 theoretical index limits. |
| `ANCHOR-HELP-COMMANDS` | HELP runtime | `dottalkpp/data/help/COMMANDS.dbf` | Commands and Functions Reference [command_reference/section] | observed | Generate command reference pages from COMMANDS plus META identity and proof state. |
| `ANCHOR-HELP-CMDARGS` | HELP runtime | `dottalkpp/data/help/CMD_ARGS.dbf` | Command syntax and arguments [command_reference/section] | observed | Join command rows to argument rows; flag arguments without proof examples. |
| `ANCHOR-HELP-TOPICS` | HELP runtime | `dottalkpp/data/help/HELP_TOPIC.dbf` | Help topics and reader navigation [developer/section] | observed | Map topic rows to manual sections and remove orphan topics or mark as internal. |
| `ANCHOR-HELP-ARTIFACTS` | HELP runtime | `dottalkpp/data/help/HELP_ARTIFACTS.dbf`; `dottalkpp/data/help/HELP_ARTIFACTS.dtx` | Embedded help artifacts [developer/section] | observed | Classify artifacts as reader, developer, legacy, or case-study material. |
| `ANCHOR-META-COLLECT` | META semantic layer | `include/dt/meta/metafact.hpp`; `include/dt/meta/metacollect.hpp`; `x64base/src/tools/metacollect_main.cpp`; `metacollect_facts.csv`; `metacollect_compare.csv` | Manual evidence and command identity [developer/section] | observed | Re-run collection and compare facts before promotion. |
| `ANCHOR-CMDHELPCHK` | Validation | `dottalkpp/tools/help/cmdhelpchk_v2_scan.py`; `dottalkpp/scripts/maintenance/lanes/cmdhelpchk` | HELP/META alignment [developer/section] | observed | Use report-only checks as a gate before regenerating command/function sections. |
| `ANCHOR-COMMAND-USAGE-HARVEST` | Source usage contracts | `DOTTALKPP_COMMAND_REFERENCE_GUIDE_V1.md`; `docs/manuals/command_reference/COMMAND_REFERENCE_USAGE_CONTRACT_HARVEST_V1.md`; `docs/manuals/command_reference/command_reference_guide_v1.csv`; `docs/manuals/command_reference/command_reference_usage_contract_harvest_v1.csv`; source @dottalk.usage v1 blocks | Commands and Functions Reference [command_reference/section] | observed | Join source usage contracts with HELP/META rows and runtime proof state before reader promotion. |
| `ANCHOR-MANUAL-DIAGRAMS` | Visual/manual assets | `docs/manuals/assets/diagrams/MANUAL_DIAGRAM_ASSET_REGISTRY_V1.md`; `docs/manuals/assets/diagrams/manual_diagram_asset_registry_v1.csv`; `docs/manuals/assets/diagrams/*.svg` | Visual Manual Assets [developer/section]; Evidence Anchors and Manual Generation [developer/section]; section-level diagrams [developer/section] | observed | Embed diagrams into relevant manual sections only after checking that each visual claim matches its section anchor and maturity state. |
| `ANCHOR-SELFDOC-POLICY` | SelfDoc policy | `selfdoc/SELFDOC_ARTIFACT_LIFECYCLE_POLICY_v0.md`; `selfdoc/SELFDOC_COLLECTION_IMPERFECTION_POLICY_v0.md`; `selfdoc/SELFDOC_EXTERNAL_TOOL_INTAKE_POLICY_v0.md`; `selfdoc/SELFDOC_INVENTORY_PROBE_PLAN_v0.md`; `selfdoc/pipeline_manifest.yaml`; `selfdoc/tool_manifest.yaml` | Developer Appendix [developer/section]; provenance rules [developer/section] | observed | Add policy excerpts to developer manual only; keep reader copy concise. |
| `ANCHOR-MANUALGEN-LIFECYCLE` | Manualgen | `docs/manuals/developer/manualgen/MDO-*.md`; `docs/manuals/developer/manualgen/PIP-*.md`; `docs/manuals/developer/manualgen/accepted_catalogs` | Developer manual lifecycle [developer/section] | observed | Normalize latest lifecycle state into a compact "how manuals are made" section. |
| `ANCHOR-MANUALGEN-CATALOG` | Manualgen catalog | `docs/manuals/developer/manualgen/accepted_catalogs` | Published manual references [developer/section] | drift | Repair or waive duplicate `EXTRA_MAN_DBF` visibility before calling catalog status clean. |
| `ANCHOR-DATADICT-SCHEMAS` | Data dictionary | `docs/datadict/DDICT_METADATA_RECIPE_BOOK_V1.md`; `src/tests/test_ddict_catalog_view.cpp`; `src/cli/cmd_ddict.cpp` | Data Dictionary and Metadata Recipes [user/chapter]; Data Dictionaries [developer/chapter] | observed | Maintain recipe syntax and dated native regression evidence; runtime catalog and publication refresh remain separate. |
| `ANCHOR-RUNTIME-PROOFS` | Runtime proof | `docs/manuals/developer/proofs` | Promoted command paths [developer/section] | proven | Keep transcript filenames in manual sections and promote only successful, repeatable paths. |
| `ANCHOR-LABTALK-CASES` | Case/manual overlay | `docs/cases`; LabTalk catalog docs | LabTalk Case Catalog [developer/chapter] | observed | Keep cases as optional educational overlays, not runtime dependencies. |
| `ANCHOR-LABTALK-CAMPUS` | Case/manual overlay | `labtalk/registries`; `labtalk/house_schema`; `labtalk/diagrams/labtalk_house_bbs_schema_v1.mmd`; `x64base-site/content/docs/labtalk/overview.mdx`; `x64base-site/content/products/labtalk.mdx` | DEV-44 LabTalk campus layer and house schema [developer/chapter] | observed | Interim home in the developer manual; lifts out into a separate LabTalk manual later (owner 2026-12-13). |
| `ANCHOR-X64BASE-README` | Project positioning | `x64base/README.md`; `x64base/README_NEW.md`; attached README harvest text | What DotTalk++ Is [reader/chapter]; History [reader/chapter]; Educational Purpose [reader/chapter]; Design Philosophy [reader/chapter]; Working Model [reader/chapter]; Current Status Snapshot [reader/chapter] | observed | Keep overview prose curated and reader-facing; verify volatile status claims before release. |
| `ANCHOR-CURSOR-WORKAREAS` | Runtime state | `src/cli/workareas.hpp`; `src/cli/cmd_recno.cpp`; `src/browser/browser_builders.cpp`; `cursor/status messages` | Work Areas and Cursor Control [developer/chapter] | observed | Add proof scripts for `RECNO`, `GOTO`, `SKIP`, current-area selection, and cursor restoration. |
| `ANCHOR-LOCKING` | Concurrency | `src/cli/cmd_lock.cpp`; `src/cli/cmd_unlock.cpp`; `include/xbase_locks.hpp`; lock help messages | Record and Table Locking [developer/chapter] | observed | Add runtime proof for record lock, table lock, status, ownership, failed mutation under lock, and unlock. |
| `ANCHOR-TABLE-BUFFER` | Buffering | `src/cli/table_buffer.cpp`; `include/cli/table_state.hpp`; `include/cli/table_write.hpp`; table-buffer help messages | Table Buffering [developer/chapter] | observed | Add proof scripts for buffer on/off, dirty/clean/stale/fresh, buffered `REPLACE`, `COMMIT`, and `ROLLBACK`. |
| `ANCHOR-COMMIT-ROLLBACK` | Transaction-like lifecycle | `src/cli/cmd_commit.cpp`; `src/cli/cmd_rollback.cpp`; `src/cli/table_state.cpp` | Commit and Rollback [developer/chapter] | observed | Promote current RAM-buffer semantics; mark persistent journal hooks as future/stub until proven. |
| `ANCHOR-USER-GETTING-STARTED` | User onboarding | `docs/manuals/user/getting-started.md`; `docs/manuals/user/proofs/user_quickstart_v1.console.txt`; `docs/manuals/user/proofs/user_first_table_v1.console.txt`; `datarun.ps1` | Getting Started [user/chapter] | proven | Rerun the proofs after each engine fix; derive the website Quickstart (content/docs/getting-started/quickstart.mdx) from this page. |
| `ANCHOR-USER-INSTALL` | User onboarding | `docs/manuals/user/install.md`; `docs/manuals/user/proofs/user_install_release_v1.console.txt`; `docs/manuals/user/proofs/user_install_source_v1.console.txt`; `BUILDING.md` | Installing DotTalk++ [user/chapter] | proven | Reprove both routes for each release (last: v1.4.0-beta); Linux wsl-lean route owed. |
| `ANCHOR-USER-TROUBLESHOOTING` | User onboarding | `docs/manuals/user/troubleshooting.md`; `docs/manuals/user/proofs/user_known_issues_v1.console.txt`; `docs/manuals/developer/dev/dev-27-error-codes-and-diagnostics.md` | Troubleshooting [user/chapter] | proven_candidate | KI-1..KI-5 and KI-7 fixed in c53e59e04 (green run user_known_issues_v1); OI-053/OI-054 open; error-code coverage owed. |
| `ANCHOR-ODBC-DRIVER` | Binding surface | `docs/manuals/developer/dev/dev-37-odbc-driver.md`; `docs/manuals/developer/evidence/dev-37/`; `bindings/odbc/src/driver.cpp`; `src/session/session.cpp`; `bindings/odbc/src/driver.def`; `docs/contracts/X64BASE_ODBC_SPIKE_CONTRACT_V1.md`; `tools/selfdoc/check_odbc_surface.py`; `docs/manuals/user/odbc.md`; `x64base-site/content/products/odbc.mdx`; `docs/maintenance/X64BASE_ODBC_LINUX_PDLC_V1.md`; `docs/manuals/user/odbc-capability-matrix.md` | ODBC Driver Internals [developer/chapter]; ODBC write mode [user/chapter] | proven_candidate | Owner accepted dev-37 2026-12-07 (no line review); add 0.3.6-0.3.8 (code page, WCHAR writes, captions, base column) and the unixODBC .so (AIF-203 L1-L4); probe or justify the NOTE exports check_odbc_surface reports. |
| `ANCHOR-BBS-CHAT` | Agent interface | `src/bbs/bbs_server.cpp`; `src/cli/cmd_bbs.cpp`; `src/cli/cmd_net.cpp`; `start_dtbbsd.ps1`; `docs/maintenance/AI_BBS_OPERATIONS_RUNBOOK_V1.md`; `docs/manuals/developer/dev/dev-38-bbs-chat-daemon.md`; `docs/manuals/developer/evidence/dev-38/`; `docs/manuals/user/bbs.md` | BBS and CHAT [user/chapter]; BBS Daemon, CHAT Bridge and NET EGRESS [developer/chapter] | proven_candidate | Owner accepted dev-38 2026-12-07 (no line review); owner-authenticated BBS_LANE run; ruling on CLI READ/CLOSE permission gaps. User page docs/manuals/user/bbs.md is M4 (owner run 2026-12-07). |
| `ANCHOR-BBS-MESSAGE-PARTS` | Agent interface | `tools/bbs/bbs_parts.py`; `tools/bbs/bbs_wire.py`; `tools/bbs/test_bbs_parts.py`; `docs/manuals/user/bbs.md`; `docs/manuals/user/proofs/user_bbs_parts_v1.console.txt`; `labtalk/diagrams/bbs_message_parts_path_v1.mmd`; `labtalk/diagrams/bbs_message_parts_sequence_v1.mmd`; `x64base-site/content/docs/dottalk/bbs-message-parts.mdx` | BBS section 7, Longer messages in parts [user/section]; BBS: Long Messages in Parts [site/chapter] | proven_candidate | Two-way anchor (owner 2026-12-24): the manual section and the site page link to each other and both name this anchor. Live run on the house BBS 2026-12-24 (post 1035). Next: a live finish with --from-part. |
| `ANCHOR-COMMUNICATIONS` | Agent interface | `docs/manuals/developer/dev/dev-53-communications.md`; `labtalk/diagrams/communications_map_v1.mmd`; `labtalk/ai_portal/AI_HOSTED_BOOTSTRAP_V1.md`; `tools/bbs/relay_outside_ai.py`; `tools/bbs/copilot_inbox_bridge.py`; `tools/ai_plugins/mcp_server/x64base_mcp.py`; `x64base-site/content/docs/dottalk/communications.mdx` | Communications [developer/chapter]; Communications [site/chapter] | observed | DEV-53 written 2026-12-26 from source reading at 68ce65b2d; the site page is its reader version. It indexes the channels and repeats none. Recheck the section 3 table when an AI gains or loses a route. |
| `ANCHOR-BACKUP-RESTORE` | Operations | `docs/manuals/developer/dev/dev-54-backup-and-restore.md`; `docs/maintenance/BACKUP_AND_RESTORE_RUNBOOK_V1.md`; `docs/maintenance/BACKUP_DESIGN_RECORD_V1.md`; `tools/backup_tools/`; `labtalk/diagrams/backup_copies_v1.mmd` | Backup and Restore [developer/chapter] | observed | DEV-54 written 2026-12-28 from source reading; its tests ran on Linux only. Recheck section 9 and the design record once the versioned copies run on Windows. |
| `ANCHOR-PROMOTION-RELEASE` | Release process | `PROMOTION_PROCESS.md`; `PROMOTION_CHECKLIST.md`; `tools/staging/rebuild-staging.ps1`; `tools/staging/audit-drift.ps1`; `tools/staging/generate_public_manifest.py`; `RELEASE_NOTES.md`; `.github/workflows/release.yml`; `tools/packaging`; `config/package`; `docs/contracts/REPOSITORY_ROLE_AND_PROMOTION_CONTRACT_V1.md`; `docs/manuals/developer/dev/dev-39-promotion-release.md`; `docs/manuals/developer/evidence/dev-39` | Promotion, Staging and Release [developer/chapter] | proven_candidate | Owner accepted dev-39 2026-12-07 (no line review); the corrected promotion docs were not reviewed separately; add a tag/version gate; prove the manifest glob engines agree. |
| `ANCHOR-BUILD-MATRIX` | Build/toolchain | `docs/maintenance/X64BASE_BUILD_MATRIX_V1.md`; `CMakePresets.json`; `CMakeLists.txt`; `dottalkpp/data/scripts/metadata/SYSBUILD_SEED_v1.dts`; `docs/manuals/developer/dev/dev-21-build-system.md`; `docs/manuals/developer/evidence/dev-39/build_matrix_drift.ps1` | Build Options and the Build Matrix [developer/section] | proven_candidate | Owner review of dev-21 build-matrix section; write a SYSBUILD generator/check and fix the recorded drift. |
| `ANCHOR-GATES-AND-JOBS` | Validation | `tools/staging/prepush_gate.py`; `tools/staging/repository_role_guard.py`; `tools/gates/run_gates.py`; `tools/reports/run_daily_reports.py`; `tools/reports/build_contract_change_audit.py`; `tools/coordination/session_coordinator.py`; `tools/staging/refresh-tier0.ps1`; `labtalk/ai_portal/generate_tier0_state.py`; `.github/workflows/ci.yml`; `.github/workflows/build-windows.yml`; `.github/workflows/release.yml`; `.github/workflows/copilot-setup-steps.yml`; `docs/maintenance/PREPUSH_GATE_REFERENCE_V1.md`; `docs/manuals/developer/dev/dev-40-gates-and-jobs.md`; `docs/manuals/developer/evidence/dev-40` | Gates, Hooks and Scheduled Jobs [developer/chapter] | proven_candidate | Owner accepted dev-40 2026-12-07 (no line review); settle the working-tree gate stages; track task registrars in the repo. |
| `ANCHOR-LMDB` | Runtime/indexing | `src/cli/cmd_buildlmdb.cpp`; `src/cli/cmd_lmdb.cpp`; `src/cli/cmd_setlmdb.cpp`; `include/xindex/lmdb_key.hpp` | LMDB Key Format and BUILDLMDB [developer/section] | candidate | Refresh dev-09: numeric keys in decimal order, the KEY_FORMAT=2 stamp, and the refusal of an unstamped environment until BUILDLMDB. |
| `ANCHOR-X64-NULL` | Source contract | `docs/maintenance/DESIGN_X64_NATIVE_NULL_V1.md` | x64 Native NULL [developer/section] | candidate | Refresh dev-08 from the R1-R5 rulings and the committed P1-P4 behaviour; one manual mention today. |
| `ANCHOR-WAL-SNAPSHOT` | Durability | `docs/maintenance/X64BASE_WAL_SNAPSHOT_READS_SCOPING_V1.md`; `docs/maintenance/X64BASE_WAL_S0_AIF178_CLOSEOUT_V1.md` | WAL Snapshot Reads [developer/section] | candidate | Refresh dev-25 with stage 0 (AIF-178) as shipped and rulings R-a to R-i as decided, kept apart from what is still scoped. |
| `ANCHOR-X64-INDEX-ENGINES` | Runtime/indexing | `include/xindex/bptree.hpp`; `include/xindex/index_engine.hpp`; `include/xindex/index_backend.hpp`; `src/xindex/cnx_backend.cpp`; `src/cli/cmd_indexbench.cpp`; `docs/maintenance/BPTREE_REUSE_IDX_MINIDB_SCOPING_V1.md`; `docs/maintenance/INDEX_OBJECT_DESIGN_NOTE_V1.md`; `docs/maintenance/INDEX_CONTRACT_SUITE_PLAN_V1.md`; `docs/manuals/developer/dev/dev-45-bptree-index-engines.md` | DEV-45 Index Engines: SORTED, the B+tree, and the Index Object [developer/chapter] | proven_candidate | Owner review of dev-45 (DRAFT 2026-12-13); move AUTO v1 out of the parked section when it is built. |
| `ANCHOR-DTSCHEMA4` | Source contract | `include/dottalk/dtschema.hpp`; `src/cli/cmd_workspace.cpp`; `docs/ai-friendly/R_RULING_REGISTER_V1.md`; `docs/manuals/user/workspaces-and-minidbs.md`; `docs/manuals/developer/dev/dev-12-relations-workspaces-and-tuple-traversal.md` | DTSCHEMA 4: the posture header (R154) [developer/section] | proven_candidate | Owner review of the dev-12 DTSCHEMA 4 section; dev-12 is otherwise still a temporary-evidence chapter. |
| `ANCHOR-LABTALK-LMS-COMMANDS` | Case/manual overlay | `src/cli/cmd_moodle.cpp`; `src/cli/cmd_canvas.cpp`; `src/cli/cmd_m365.cpp`; `src/labtalk/lti`; `labtalk/lms/README.md`; `labtalk/lti/README.md`; `labtalk/proofs/runs`; `x64base-site/content/docs/labtalk/lms-connectors.mdx`; `x64base-site/content/products/labtalk.mdx` | DEV-44 MOODLE, CANVAS, M365 and the LTI tool [developer/section] | candidate | Owner review of dev-44 sections 4.0 to 4.4; M365 INTO (S5) still needs a Windows proof; Canvas OAuth2 (C4) and LTI dynamic registration (L5) are added when merged. |
| `ANCHOR-LABTALK-TWO-COLLEGES` | Case/manual overlay | `labtalk/registries/datasets.yaml`; `labtalk/house_schema/README.md`; `labtalk/house_schema/scripts/house_bundle.py`; `dottalkpp/data/dbf/MyCommunityCollege.zip`; `x64base-site/content/docs/labtalk/overview.mdx`; `x64base-site/app/schemas/page.tsx`; `x64base-site/content/products/labtalk.mdx` | DEV-44 Two college workspaces, distinct but linked [developer/section] | candidate | Owner review of dev-44 section 5.1; the S3 SYSORG mirror run by the owner is still pending. |
| `ANCHOR-LABTALK-STEM` | Case/manual overlay | `labtalk/stem/LABTALK_STEM_NEEDS_V1.md`; `tools/fullstack_docs/derive_stem_pages.py`; `x64base-site/content/docs/labtalk/stem.mdx`; `x64base-site/content/docs/labtalk/stem/computer-data-science.mdx`; `x64base-site/content/docs/labtalk/stem/information-systems.mdx`; `x64base-site/content/docs/labtalk/stem/electronic-communications.mdx`; `x64base-site/content/docs/labtalk/stem/mathematics.mdx`; `x64base-site/content/docs/labtalk/stem/software-engineering.mdx`; `x64base-site/content/docs/labtalk/stem/cybersecurity.mdx`; `x64base-site/content/docs/labtalk/stem/artificial-intelligence.mdx`; `x64base-site/content/docs/labtalk/stem/educational-technology.mdx`; `x64base-site/content/docs/labtalk/stem/computer-engineering.mdx`; `x64base-site/content/docs/labtalk/stem/digital-preservation.mdx`; `x64base-site/content/docs/labtalk/stem/hci-accessibility.mdx` | STEM: Where x64base Could Fill a Need [user/chapter] | candidate | Owner review of the hub and 11 field pages; decide on a sample dataset. |
| `ANCHOR-DESCRIBE` | UI contract | `docs/maintenance/lanes/self_describing_objects/SELF_DESCRIBING_OBJECTS_DESCRIBE_SCOPING_V1.md`; `docs/maintenance/lanes/self_describing_objects/DESCRIBE_UNIFY_SCOPE_V1.md`; `src/cli/cmd_describe.cpp`; `include/cli/field_display.hpp`; `include/cli/picture.hpp`; `src/cli/display_catalog.cpp`; `src/cli/display_catalog_read.cpp`; `src/cli/schema_json_v1.schema.json`; `docs/manuals/developer/dev/dev-46-ui-vocabulary.md` | DESCRIBE and self-describing objects (AIF-201) [developer/chapter]; DESCRIBE and stored display hints [user/section] | observed | Write the chapter from the scoping doc rulings D-a..D-l and the merged D1-D3/U1-U6 PRs; prove DESCRIBE TEXT/JSON/FIT and DDL DISPLAY with REGRESSION RUN DESCRIBE and DESCRIBE_STORED before the user section. |
| `ANCHOR-BULK-WRITE` | Runtime/write path | `include/cli/bulk_rows.hpp`; `include/cli/bulk_source.hpp`; `src/cli/append_support.cpp`; `src/cli/cmd_autodbf.cpp`; `src/cli/table_commit_core.cpp`; `src/xbase/fields_mgr.cpp`; `docs/maintenance/X64BASE_BULK_WRITE_CODEVELOPMENT_GAINS_V1.md` | The bulk row layer: RowSink, row sources and one-phase commits [developer/section] | observed | Document the P1-P5 path (COPY TO AS, SORT TO, AUTODBF, IMPORT CSV, SQLSEL INSERT, BUILDLMDB row source) with the measured before/after numbers from the gains doc. |
| `ANCHOR-SQLD-XWP` | Binding surface | `docs/contracts/X64BASE_SQLD_SERVER_V1.md`; `docs/contracts/X64BASE_XWP_V1.md`; `docs/contracts/X64BASE_XWP_V1_VECTORS.txt`; `src/sqld/`; `src/sqld/RELEASE_NOTES.md`; `include/xwp/`; `src/tools/sqld_smoke.cpp`; `src/tools/xwp_vectors_test.cpp`; `tools/jdbc/xwp_vectors.py` | x64base_sqld and the XWP wire protocol (AIF-196) [developer/chapter]; Running x64base_sqld [user/section] | observed | New chapter from the two contracts and the J1/J5 PRs; sqld_smoke and xwp_vectors_test are the proofs; state that the JDBC driver itself is not built yet. |
| `ANCHOR-CASCADE-SAMPLE-APP` | Case/manual overlay | `cascade_app.run.ps1`; `dottalkpp/data/systems/cascade_erp/app/`; `dottalkpp/data/systems/cascade_erp/app/RELEASE_NOTES.md`; `docs/contracts/X64BASE_SQLD_SERVER_V1.md` | The Cascade ERP sample app (local and client mode) [user/chapter]; Cascade app internals over x64base_sqld [developer/section] | observed | Teach the local-mode walk (browse, drill-down, staged edit, add/delete row) and client mode over x64base_sqld; screenshots exist in project files, re-capture from the tree before publishing. |
| `ANCHOR-DATA-FORMATS` | Import/export | `docs/maintenance/lanes/data_formats/DATA_FORMAT_SUPPORT_SCOPING_V1.md`; `tools/xfmt/`; `src/sqlite/sqlite_adapter.cpp`; `include/sqlite/sqlite_adapter.hpp`; `src/cli/export_sqlite.cpp`; `src/cli/export_vcard.cpp`; `dottalkpp/data/json_rows`; `dottalkpp/data/geojson_rows`; `dottalkpp/data/gedcom_rows`; `dottalkpp/data/schemas/gedcom_child.schema.json` | Data formats: CSV, JSON rows, SQLite, GeoJSON, vCard and GEDCOM (AIF-206) [developer/chapter]; Import and export formats [user/chapter] | observed | Build the format table from the scoping doc and merged M1-M5 PRs (IMPORTSQL FORMAT, DDL SEED, EXPORT, xfmt); every row cites its fixture folder and refusal cases. |
| `ANCHOR-ODBC-CLIENT` | Binding surface | `docs/maintenance/X64BASE_ODBC_CLIENT_SCOPING_V1.md`; `src/cli/cmd_odbc.cpp`; `src/cli/odbc_catalog.cpp`; `src/cli/odbc_catalog.hpp`; `src/odbc_client/` | ODBC command: reading other databases (AIF-205) [developer/section]; ODBC SCHEMA and ODBC IMPORT [user/section] | observed | Prove ODBC SCHEMA / ODBC IMPORT against the Windows SQLite driver (C0/C1) and say which rulings OC-a..OC-l are still open. |
| `ANCHOR-COORDINATION` | Validation | `docs/maintenance/COORDINATION_WORKFLOW_V1.md`; `docs/maintenance/COORDINATION_DEV_QUEUE_V1.md`; `docs/maintenance/COORDINATION_DEVELOPER_MANUAL_V1.md`; `docs/maintenance/COORDINATION_OPERATOR_MANUAL_V1.md`; `docs/maintenance/CONNECTED_PROJECTS_PLAYBOOK_V1.md`; `docs/maintenance/X64BASE_CONCH_LEASE_LOCK_SCOPING_V1.md`; `docs/maintenance/AIF193_SCHEDULED_MAINTENANCE_PASSES_CONCEPT_V1.md`; `coordination/DEV_QUEUE.csv`; `tools/git/dev_queue.py`; `tools/git/pr_queue.py`; `tools/passes/`; `docs/maintenance/DEVTALK_SCOPING_V1.md`; `coordination/X64DE_PROCESSES.csv`; `x64de.ps1`; `tools/x64de/check_x64de.py`; `docs/manuals/developer/dev/dev-50-coordination.md`; `docs/manuals/developer/dev/dev-52-x64base-development-environment.md` | Coordination: dev queue, PR queue, conch and maintenance passes [developer/chapter]; Development Environment [site/section] | observed | Chapters DEV-50 (Coordination, run 3) and DEV-52 (x64de companion, DQ-0068) written 2026-12-17 from the Coordination docs, the process table and the measured root-script banners; the website /docs/dev/ x64de page is derived from it (owner review in dev first; absorbs DQ-0039). |
| `ANCHOR-BENCHMARK-RECIPES` | Performance | `docs/maintenance/lanes/benchmark_recipes/BENCHMARK_RECIPE_BOOK_PLAN_V1.md`; `tools/recipes/`; `tools/recipes/recipes.csv`; `docs/manuals/user/benchmark-recipes.md` | Benchmark recipes (named, versioned TPC-derived and oracle runs) [user/chapter]; The recipe runner and SYSBENCHRUN ledger [developer/section] | observed | Reprove the user page against the 13 recipes in recipes.csv; link the Dec 15 comparison ledger rows; slower results are taught, not hidden (Pinocchio rule). |
| `ANCHOR-AGENT-OBJECTS` | Agent surface | `docs/maintenance/lanes/agent_objects/AGENT_OBJECTS_SCOPING_V1.md`; `src/cli/cmd_agent.cpp` | AGENT command and agent objects (AIF-204) [developer/section] | observed | Document only what A1 shipped (MERMAID, CLEANUP TEMP); keep the rest marked as scoped, not built. |
<!-- END GENERATED anchors:core -->

## Spine Anchors (added 2026-09-15)

These bind material the manual ALREADY CARRIES. They were unanchored because the core table
was written 2026-06-28 and the doctrine spine kept growing after it -- dev-21, dev-22 and dev-23
were all written later. An unanchored chapter is not a missing chapter; it is a chapter whose
claims have no recorded evidence path, which is what the anchor rule exists to prevent.

<!-- BEGIN GENERATED anchors:spine -- derive_anchor_map.py; edit the CSV, not this table -->
| Anchor ID | Layer | Evidence path | Manual target | State | Next closure action |
|---|---|---|---|---|---|
| `ANCHOR-SQLSEL-SURFACE` | Source usage contracts | `docs/manuals/user/sqlsel.md`; `docs/manuals/assimilation/sqlsel-state-of-the-surface.md`; `src/cli/sqlsel_statement.hpp`; `src/cli/sqlsel_statement.cpp`; `src/cli/cmd_sql_select.cpp`; `src/cli/cmd_sql_help.cpp`; `src/sqlsel/`; `include/sqlsel/`; `cmake/X64baseSqlselCore.cmake`; `docs/manuals/developer/dev/dev-42-sqlsel-internals.md`; `docs/manuals/developer/evidence/dev-42/` | SQLsel: typed SQL over x64base work areas [user/chapter]; SQL conformance boundary [developer/section]; SQLsel Engine [developer/chapter] | proven_candidate | Owner accepted dev-42 2026-12-07 (no line review); fill owns:/lane: on SQL core banners; prove CDX seek in a transcript; WSL/index-NONE run. Every registered SQLsel spec, SQLCONTEXT, both SQLsel ctests and a SELECT transcript measured on Windows 2026-12-06 (dev-42 section 10). |
| `ANCHOR-WORKSPACES-MINIDB` | Runtime state | `docs/manuals/user/workspaces-and-minidbs.md`; `src/cli/cmd_workspace.cpp`; `src/workspace/schema_workspace.cpp`; `include/xbase/workspace_membership.hpp` | Workspaces and MiniDBs [developer/chapter]; Workspace catalog and durable identity [developer/section] | observed | Reconcile the chapter against the full WORKSPACE verb list; the June command guide lists six of twenty-one. |
| `ANCHOR-BUILD-SYSTEM` | Build/toolchain | `docs/manuals/developer/dev/dev-21-build-system.md`; `CMakePresets.json`; `CMakeLists.txt`; `build.ps1`; `BUILDING.md`; `vcpkg.json` | Build System [developer/chapter]; Getting Started: Installation [reader/chapter] | observed | Bind the chapter's measured landmines to preset names; re-verify platform status each release. |
| `ANCHOR-UIDEF-LANGUAGE` | UI contract | `docs/manuals/developer/dev/dev-22-uidef-gui-language.md`; `gui/uidef/`; `src/cli/app_gui.cpp` | The UIDEF GUI Language [developer/chapter]; Application UI DSL lane [developer/chapter] | observed | Resolve section 17 of the chapter, where the chapter and the v1 contract disagree out loud. |
| `ANCHOR-DOTSCRIPT` | Script surface | `docs/manuals/developer/dev/dev-06-dotscript.md`; `DOTSCRIPT_README_TESTING.md`; `samples/` | DotScript [developer/chapter]; DotScript Language Guide [developer/chapter] | deferred | dev-06 is 543 bytes against a published language-guide page; harvest the script grammar before promotion. |
| `ANCHOR-EXPRESSION-FUNCTIONS` | Expression engine | `docs/manuals/developer/dev/dev-11-expression-engine.md`; `src/cli/expr/`; `dottalkpp/data/metadata/SYSFUNC.dbf`; `dottalkpp/data/scripts/metadata/SYSFUNC_IMPORT_v1.csv`; `dottalkpp/data/scripts/metadata/SYSFUNC_SEED_v1.dts` | Expression Engine [developer/chapter]; Function Catalog [command_reference/section] | observed | Join SYSFUNC rows to proof state; AIF-117 is open against the bare-predicate path and must be cited as a caveat. Evidence retargeted 2026-09-16 to the schema-intended metadata lane. Dropped: harvested/META_SYSFUNC.csv -- gitignored derived output. Dropped: root SYSFUNC_IMPORT_v1.csv -- an UNTRACKED STALE DUPLICATE (30722 B / 2026-06-27) of the tracked schema-placed file (35446 B / 2026-08-14). Regenerate the harvest with EXPFUNCS. No accepted catalog carries function rows -- man_catalog_v1 is the MANUAL catalog and command_reference_artifact_v1.json has zero function entries. |
| `ANCHOR-RELATIONS-ERSATZ` | Relational traversal | `docs/manuals/developer/dev/dev-12-relations-workspaces-and-tuple-traversal.md`; `src/cli/set_relations.cpp`; `src/xbase/relation_wire.cpp`; `src/browser/browser_relation_adapter.cpp` | Relations, Workspaces, and Tuple Traversal [developer/chapter]; RelTalk [developer/chapter] | observed | Promote the Cascade double-milestone transcripts where SET RELATION and SQLsel agreed on one 34-table graph; add the REL keyed hop (seeks the child's index, character keys too, 2026-12-15). |
| `ANCHOR-TUPLE-PROJECTION` | Projection surface | `src/cli/cmd_tuple.hpp`; `src/cli/tuple_types.hpp`; `src/cli/db_tuple_stream.cpp` | TupTalk [developer/chapter]; Tuple projections, export, and validation [developer/section] | observed | Add proof scripts for projection, export, and relation-aware row output before reader promotion. |
| `ANCHOR-BROWSERS-WORKBENCH` | Front end | `docs/manuals/developer/dev/dev-13-browsers-and-tui.md`; `src/browser/`; `src/tv/`; `src/gui/wx/` | Browsers and TUI [developer/chapter]; Arctic TUI [developer/chapter]; Parallel GUI/TUI [developer/chapter] | observed | Keep the open-architecture rule visible: the runtime owns truth, the front ends consume it. |
| `ANCHOR-REGRESSION-SUITE` | Validation | `docs/manuals/developer/dev/dev-16-smoke-tests-and-canaries.md`; `src/cli/cmd_regression.cpp`; `x64base-site/scripts/engine-capabilities-v1.json` | Smoke Tests and Canaries [developer/chapter]; Regression and Proof Testing [developer/section] | observed | kRegressionSpecs is the capability authority the website sweep already consumes; bind the manual to the same list. |
| `ANCHOR-PYTHON-BINDINGS` | Binding surface | `bindings/pydottalk/`; `build_pydottalk.ps1`; `bindings/PYDOTTALK_STARTER_README.md`; `docs/manuals/developer/dev/dev-41-pydottalk.md`; `docs/manuals/developer/evidence/dev-41/`; `docs/manuals/user/pydottalk.md` | Python Integration [developer/chapter]; pydottalk [developer/section]; Using x64base from Python [user/chapter] | proven_candidate | Owner accepted dev-41 2026-12-07 (no line review); track run_pydottalk_smokes.ps1; prove memo read and writes (dev-41 gap 6). User page docs/manuals/user/pydottalk.md is M4 (read path). Build, import, API and the read path measured on Windows 2026-12-06 (dev-41 section 7); pycrud/pydottalk_api dropped from evidence: it never imports the binding (dev-41 gap 8). |
| `ANCHOR-EXTERNAL-REFERENCES` | Reference catalog | `docs/manuals/developer/dev/dev-23-external-references.md`; `include/dotref.hpp`; `include/foxref.hpp` | External References [developer/chapter]; Reference-header policy [developer/section] | drift | The file is dev-23 and its own H1 still reads DEV-19; repair the heading before this anchor leaves drift. |
| `ANCHOR-DATA-MUTATORS` | Mutation surface | `src/cli/cmd_replace.cpp`; `src/cli/cmd_replace_multi.cpp`; `src/cli/cmd_calc.cpp`; `src/cli/cmd_calcwrite.cpp` | Data Mutators [developer/chapter]; REPLACE, CALC, CALCWRITE, MULTIREP [developer/section] | observed | Carry AIF-117's F1 finding as a caveat: a REPLACE whose right-hand side fails stores blank and reports success. |
| `ANCHOR-AGENT-SKILLS` | Agent interface | `docs/manuals/developer/dev/dev-36-agent-skills-and-recall-routing.md`; `.claude/skills/`; `labtalk/registries/portal_recall_graph.yaml`; `labtalk/ai_portal/recall.py`; `labtalk/ai_portal/tests/test_recall_scoring.py` | Agent Skills and Recall Routing [developer/chapter] | observed | Chapter accepted 2026-12-01 from commit 9febd328a; re-verify the trigger and skill tables against the recall graph whenever a skill is added. |
<!-- END GENERATED anchors:spine -->

## Website Coverage Anchors (added 2026-09-15)

These are topics the PUBLISHED WEBSITE already covers and the manual does not mention at all.
Every row names the site page that makes the claim. They enter at `deferred` by definition:
the concept is important and published, and systematic harvesting has not closed it.
A site page is evidence that the topic matters to a reader; it is NOT evidence for the claim itself.

<!-- BEGIN GENERATED anchors:website -- derive_anchor_map.py; edit the CSV, not this table -->
| Anchor ID | Layer | Evidence path | Manual target | State | Next closure action |
|---|---|---|---|---|---|
| `ANCHOR-PRIMARY-KEYS` | Key policy | `src/cli/unique_registry.cpp`; `src/cli/cmd_setunique.cpp`; `src/xbase/x64_field_meta.cpp`; `x64base-site/content/docs/engine/primary-keys.mdx` | Primary Keys: policy, proof, and boundary [developer/chapter] | deferred | The site states generate/reserve/refuse with a named spec for each; the manual has no primary-key section at all. |
| `ANCHOR-ERROR-IDENTITY` | Error contract | `src/cli/xbase_error_codes.cpp`; `src/cli/cmd_error_status.cpp`; `src/cli/help_errors.hpp`; `x64base-site/content/docs/engine/error-codes.mdx` | Error Codes [developer/chapter]; Severity, facility, and code [developer/section] | deferred | HRESULT-style error identity is published and unmentioned in the manual; harvest the code table from source. |
| `ANCHOR-IDENTITY-RBAC` | Security | `src/identity/identity_dbf_store.cpp`; `src/identity/identity_admin.cpp`; `src/identity/identity_bootstrap.cpp`; `src/security/token_crypto.cpp`; `docs/manuals/developer/dev/dev-28-identity-authentication-and-rbac.md`; `labtalk/diagrams/security_doors_v1.mmd`; `x64base-site/content/docs/engine/identity-security.mdx`; `x64base-site/content/docs/engine/security-and-libsodium.mdx` | Identity, Authentication, and RBAC [developer/chapter]; Security and libsodium [site/chapter] | observed | DEV-28 written 2026-12-26 from source reading at 68ce65b2d; the site page is its reader version. Next: run the identity ctest and the two owner specs, then recheck the gap table after each fix. |
| `ANCHOR-MESSAGING-LOCALE` | Messaging | `src/cli/message_catalog.cpp`; `src/help/locale_spine_catalog.cpp`; `src/cli/cmd_msgmgr.cpp`; `x64base-site/content/docs/engine/messaging-and-localization.mdx` | Messaging and Localization [developer/chapter] | deferred | The locale spine was promoted and announced; the manual spine never gained a chapter for it. |
| `ANCHOR-INMEMORY-VDISK` | Storage substrate | `src/cli/cmd_vdisk.cpp`; `src/cli/vdisk_config.cpp`; `include/cli/vdisk_config.hpp`; `x64base-site/content/docs/engine/in-memory-databases.mdx`; `x64base-site/content/docs/engine/ram-dbf-vdisk.mdx` | In-Memory Databases [developer/chapter]; RAM DBF and VDISK [developer/section] | deferred | Two published pages, no manual section; bind lifetime and visibility rules to the VDISK source before promotion. |
| `ANCHOR-ENGINE-API` | API boundary | `include/xbase.hpp`; `include/xbase_64.hpp`; `include/xbase_vfp.hpp`; `x64base-site/content/docs/engine/api-reference.mdx` | Open Engine API Reference [developer/chapter] | deferred | The site publishes public API boundaries; decide whether this is its own chapter or an appendix to the trinity anchor. |
| `ANCHOR-BENCHMARKS` | Performance | `src/cli/cmd_regression.cpp`; `src/cli/db_tuple_stream.hpp`; `x64base-site/content/docs/engine/pinocchio-benchmarks.mdx`; `x64base-site/app/schemas/page.tsx` | Pinocchio Engine Benchmarks [developer/chapter] | deferred | The published page already states its evidence limits and machine-identity rules; do not promote numbers without a rerun. |
| `ANCHOR-ECOSYSTEM-POSITION` | Positioning | `x64base-site/content/docs/engine/xbase-ecosystem-context.mdx`; `x64base-site/content/docs/engine/ecosystem-feature-comparison.mdx`; `README.md` | xBase Ecosystem Context [developer/chapter]; Feature comparison [developer/section] | deferred | Comparison claims about other products age fastest of anything published; date them or keep them off the manual. |
| `ANCHOR-ACID-BOUNDARY` | Durability | `include/xbase/durable.hpp`; `src/cli/cmd_commit.cpp`; `src/cli/cmd_rollback.cpp`; `x64base-site/content/docs/engine/acid-and-glass-box.mdx` | ACID and the Glass-Box Engine [developer/chapter] | deferred | Consumer of ANCHOR-COMMIT-ROLLBACK; durable.hpp names the compaction gap itself, which belongs in the caveat. |
| `ANCHOR-DBF-PATH-POLICY` | Path policy | `DOTTALKPP_DBF_PATH_POLICY.md`; `src/cli/cmd_setpath.cpp`; `config/` | Path policy and the sys layout [developer/section] | deferred | Owner-flagged 2026-09-14: the website describes paths but never references the current sys layout. No page owns this yet. |
| `ANCHOR-NAMING-CONVENTIONS` | House convention | `include/conventions.hpp`; `docs/manuals/developer/dev/dev-17-contributor-rules.md`; `x64base-site/content/docs/dev/naming-conventions.mdx` | Naming Conventions [developer/chapter] | deferred | Published as a site page with no manual counterpart; fold into the contributor chapter or give it its own. |
| `ANCHOR-COINED-VOCABULARY` | Glossary | `labtalk/ai_portal/AI_GLOSSARY_V1.md`; `x64base-site/content/docs/dev/coined-vocabulary.mdx`; `x64base-site/content/docs/dev/coined-vocabulary-index.mdx` | Coined Vocabulary [developer/chapter]; Global glossary [developer/section] | observed | The developer README already names this the global glossary for all manuals; it has never had an anchor. |
| `ANCHOR-AI-PORTAL` | Agent interface | `AI_PORTAL.md`; `AI_README.md`; `docs/ai-friendly/`; `x64base-site/content/portal/schemas.mdx` | AI Portal [developer/chapter]; Registered schemas and identity crosswalk [developer/section] | deferred | Nineteen registered schemas are published; decide whether the portal belongs in the developer manual or stays external. |
| `ANCHOR-FRONTAL-MEMORY` | Research lane | `x64base-site/content/memory/overview.mdx`; `x64base-site/content/memory/roadmap.mdx`; `x64base-site/content/memory/team-model.mdx` | Frontal Memory [developer/chapter] | deferred | Three published pages with no source lane and no manual section; confirm this is a thesis surface before anchoring deeper. |
| `ANCHOR-PERFORMANCE` | Performance | `docs/maintenance/ENGINE_PERF_PDLC_LANE_V1.md`; `docs/manuals/user/performance.md`; `dottalkpp/data/scripts/sqlsel_parallel_regression.dts`; `x64base-site/content/docs/engine/pinocchio-benchmarks.mdx` | Performance [user/chapter]; Pinocchio Engine Benchmarks [developer/chapter] | observed | Keep the user chapter and the benchmarks page tied to ONE source (the lane record): numbers move only by transcription from it; the owed sections (memory; disk; topology) become anchored evidence before they become prose. |
<!-- END GENERATED anchors:website -->

## Manual Generation Rules

1. Start with the anchor, not the prose.
2. Classify the target reader: ordinary user, developer, AI maintainer, data dictionary consumer, or case-study reader.
3. Check whether the anchor state is `proven`, `observed`, `candidate`, `drift`, or `deferred`.
4. Promote `proven` behavior into direct instructions.
5. Promote `observed` structure into architecture or glossary language.
6. Keep `candidate` and `deferred` material in planning, appendices, or explicit caveat sections.
7. Never hide `drift`; either repair it, waive it with a reason, or keep it out of reader instructions.

## Prose Generation Rules

Anchors are not prose. They are the evidence keys used to write prose safely.

Each manual section should declare or imply a prose role:

| Prose role | Use for |
|---|---|
| `orientation` | What a subsystem is and why it matters. |
| `tutorial` | How to complete a proven workflow. |
| `reference` | Commands, functions, arguments, files, statuses, fields, and catalog entries. |
| `concept` | Design ideas such as trinity headers, x64 vectors, memo limits, and indexing model. |
| `caveat` | Drift, failure modes, unproven edges, and compatibility boundaries. |
| `handoff` | Developer or AI next steps, gates, and closure actions. |
| `data_dictionary` | Entity, field, relation, index, schema, and evidence descriptions. |

The prose pattern is:

```text
Anchor -> reader purpose -> command or concept -> proof/readback -> caveat or next step
```

Use `DOTTALKPP_MANUAL_PROSE_GUIDE_V1.md` for the detailed prose contract.

## Data Dictionary Rules

Manual anchors and data dictionary rows should share concepts, but they should not collapse into one artifact.

Manual anchors answer:

```text
What can we safely say to a reader?
```

Data dictionary rows answer:

```text
What object, field, relation, index, source, or proof exists in the system?
```

When harvesting data dictionary material:

- Use `ANCHOR-X64-TRINITY` for structural contracts.
- Use `ANCHOR-HELP-*` for command and topic surfaces.
- Use `ANCHOR-META-COLLECT` for semantic IDs and joins.
- Use `ANCHOR-RUNTIME-PROOFS` for validated behavior.
- Use `ANCHOR-MANUALGEN-*` for reviewed publication state.

## Immediate Manual Impact

The reader manual should now treat these sections as anchored:

- Trinity Headers: `ANCHOR-X64-TRINITY`
- What DotTalk++ Is: `ANCHOR-X64BASE-README`
- Theoretical Limits of x64base: `ANCHOR-X64-TRINITY`, `ANCHOR-X64-MEMOS`, `ANCHOR-X64-INDEXING`
- Vectored Table Names and Field Names: `ANCHOR-X64-VECTOR-NAMES`
- Creating DBFs: `ANCHOR-RUNTIME-PROOFS`
- Indexes, CNX, CDX, and SET ORDER: `ANCHOR-X64-INDEXING`, `ANCHOR-RUNTIME-PROOFS`
- Commands and Functions Reference: `ANCHOR-HELP-COMMANDS`, `ANCHOR-HELP-CMDARGS`, `ANCHOR-META-COLLECT`, `ANCHOR-CMDHELPCHK`, `ANCHOR-COMMAND-USAGE-HARVEST`
- Work Areas and Cursor Control: `ANCHOR-CURSOR-WORKAREAS`
- Record and Table Locking: `ANCHOR-LOCKING`
- Table Buffering: `ANCHOR-TABLE-BUFFER`
- Commit and Rollback: `ANCHOR-COMMIT-ROLLBACK`
- Developer Appendix: `ANCHOR-SELFDOC-POLICY`, `ANCHOR-MANUALGEN-LIFECYCLE`, `ANCHOR-MANUALGEN-CATALOG`

## Next Build Step

The next harvest task should generate a command/function reference skeleton from HELP and META using this anchor pattern:

```text
command_id
primary_name
aliases
argument_rows
help_topic
meta_identity
proof_status
manual_section
reader_status
```

That will let the command and function manual grow from the ground up while remaining readable from the top down.
