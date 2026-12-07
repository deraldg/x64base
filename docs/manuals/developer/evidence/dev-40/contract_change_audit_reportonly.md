# Contract Change Audit -- 2026-12-06

Weekly, deterministic, no AI. Generator: `tools/reports/build_contract_change_audit.py`.

| | |
| --- | --- |
| Ref | `development` at `ecf15a700e1f` |
| Window | 7 days ago (158 commits; base `6cacc107c752`) |
| Scope | .cpp/.hpp/.h/.cc/.cxx/.hxx/.c/.inl/.ipp under src, include, gui, bindings |
| Review threshold | 20 changed body lines |
| Generated | 2026-12-06T16:24:33-08:00 |

## Summary

| Verdict | Files |
| --- | --- |
| FAIL | 0 |
| LIKELY_STALE | 4 |
| REVIEW | 32 |
| OK | 96 |
| Registry rows citing a missing path | 0 |

## LIKELY_STALE

### `src/cli/cmd_calcwrite.cpp`
MODIFIED; body lines changed: 253; contract changed: no; commits: c9e79b8b8 2026-12-04, cb1446e83 2026-12-04

- **LIKELY_STALE** code removed keyword(s) TODAY; usage contract still mentions them
- **REVIEW** 253 body lines changed, contract untouched -- confirm it is still accurate

### `src/cli/cmd_continue.cpp`
MODIFIED; body lines changed: 20; contract changed: no; commits: c53e59e04 2026-12-06

- **LIKELY_STALE** code removed keyword(s) FOR; usage contract still mentions them
- **REVIEW** 20 body lines changed, contract untouched -- confirm it is still accurate

### `src/cli/cmd_replace.cpp`
MODIFIED; body lines changed: 310; contract changed: no; commits: cb1446e83 2026-12-04

- **LIKELY_STALE** code removed keyword(s) TODAY; usage contract still mentions them
- **REVIEW** 310 body lines changed, contract untouched -- confirm it is still accurate

### `src/cli/cmd_replace_multi.cpp`
MODIFIED; body lines changed: 307; contract changed: no; commits: 11f9f95a1 2026-12-04, cb1446e83 2026-12-04

- **LIKELY_STALE** code removed keyword(s) TODAY; usage contract still mentions them
- **REVIEW** 307 body lines changed, contract untouched -- confirm it is still accurate

## REVIEW

### `include/cli/field_store_validation.hpp`
MODIFIED; body lines changed: 22; contract changed: no; commits: cb1446e83 2026-12-04

- **REVIEW** 22 body lines changed, contract untouched -- confirm it is still accurate

### `include/cli/table_buffer.hpp`
MODIFIED; body lines changed: 40; contract changed: no; commits: 98263eb24 2026-12-05, 52c8dfa61 2026-12-04, b5320f4ed 2026-12-04

- **REVIEW** 40 body lines changed, contract untouched -- confirm it is still accurate

### `include/cli/table_state.hpp`
MODIFIED; body lines changed: 134; contract changed: no; commits: fe9c9e67f 2026-12-05, 757410751 2026-12-05, 11f9f95a1 2026-12-04, bad7001b0 2026-12-04, 891aea977 2026-12-04, 0a85d4046 2026-12-03

- **REVIEW** 134 body lines changed, contract untouched -- confirm it is still accurate

### `include/xbase_locks.hpp`
MODIFIED; body lines changed: 75; contract changed: no; commits: 7095ca208 2026-12-05, 162bc935c 2026-12-05, a1ac44df9 2026-12-04, 891aea977 2026-12-04, 0a85d4046 2026-12-03, ac02c2804 2026-12-02

- **REVIEW** 75 body lines changed, contract untouched -- confirm it is still accurate

### `src/cli/append_support.cpp`
MODIFIED; body lines changed: 196; contract changed: no; commits: c53e59e04 2026-12-06, 5c8b3c5ff 2026-12-05

- **REVIEW** 196 body lines changed, contract untouched -- confirm it is still accurate

### `src/cli/cmd_buildlmdb.cpp`
MODIFIED; body lines changed: 45; contract changed: no; commits: 8e6b52629 2026-12-05, 59335e08c 2026-12-05

- **REVIEW** 45 body lines changed, contract untouched -- confirm it is still accurate

### `src/cli/cmd_commit.cpp`
MODIFIED; body lines changed: 978; contract changed: no; commits: 52c8dfa61 2026-12-04, b5320f4ed 2026-12-04, 0a85d4046 2026-12-03

- **REVIEW** 978 body lines changed, contract untouched -- confirm it is still accurate

### `src/cli/cmd_indexseek.cpp`
MODIFIED; body lines changed: 40; contract changed: no; commits: 654d66f7d 2026-11-30

- **REVIEW** 40 body lines changed, contract untouched -- confirm it is still accurate

### `src/cli/cmd_lmdb.cpp`
MODIFIED; body lines changed: 37; contract changed: no; commits: 8e6b52629 2026-12-05

- **REVIEW** 37 body lines changed, contract untouched -- confirm it is still accurate

### `src/cli/cmd_locate.cpp`
MODIFIED; body lines changed: 48; contract changed: no; commits: c53e59e04 2026-12-06

- **REVIEW** 48 body lines changed, contract untouched -- confirm it is still accurate

### `src/cli/cmd_msgmgr.cpp`
MODIFIED; body lines changed: 32; contract changed: no; commits: 8e6b52629 2026-12-05

- **REVIEW** 32 body lines changed, contract untouched -- confirm it is still accurate

### `src/cli/cmd_recall.cpp`
MODIFIED; body lines changed: 38; contract changed: no; commits: 0a85d4046 2026-12-03

- **REVIEW** 38 body lines changed, contract untouched -- confirm it is still accurate

### `src/cli/cmd_reindex.cpp`
MODIFIED; body lines changed: 26; contract changed: no; commits: 3972eaa3c 2026-12-04, 654d66f7d 2026-11-30

- **REVIEW** 26 body lines changed, contract untouched -- confirm it is still accurate

### `src/cli/cmd_rollback.cpp`
MODIFIED; body lines changed: 37; contract changed: no; commits: 52c8dfa61 2026-12-04

- **REVIEW** 37 body lines changed, contract untouched -- confirm it is still accurate

### `src/cli/cmd_seek.cpp`
MODIFIED; body lines changed: 20; contract changed: no; commits: 8e6b52629 2026-12-05

- **REVIEW** 20 body lines changed, contract untouched -- confirm it is still accurate

### `src/cli/cmd_use.cpp`
MODIFIED; body lines changed: 59; contract changed: no; commits: dc923ad54 2026-12-05, da8ac6162 2026-12-05, 56676bf79 2026-12-04

- **REVIEW** 59 body lines changed, contract untouched -- confirm it is still accurate

### `src/cli/expr/date/date_utils.cpp`
MODIFIED; body lines changed: 32; contract changed: no; commits: 4e1db1eb3 2026-12-04

- **REVIEW** 32 body lines changed, contract untouched -- confirm it is still accurate

### `src/cli/expr/eval.cpp`
MODIFIED; body lines changed: 69; contract changed: no; commits: bd2b42d67 2026-12-03, 74eef70f4 2026-11-29

- **REVIEW** 69 body lines changed, contract untouched -- confirm it is still accurate

### `src/cli/expr/rhs_eval.cpp`
MODIFIED; body lines changed: 78; contract changed: no; commits: 6f212aeb6 2026-12-04, 74eef70f4 2026-11-29

- **REVIEW** 78 body lines changed, contract untouched -- confirm it is still accurate

### `src/cli/field_constraints.cpp`
MODIFIED; body lines changed: 36; contract changed: no; commits: b82238c60 2026-12-04

- **REVIEW** 36 body lines changed, contract untouched -- confirm it is still accurate

### `src/cli/group_log.cpp`
MODIFIED; body lines changed: 35; contract changed: no; commits: da8ac6162 2026-12-05

- **REVIEW** 35 body lines changed, contract untouched -- confirm it is still accurate

### `src/cli/memo_display.cpp`
MODIFIED; body lines changed: 95; contract changed: no; commits: 99b8bb3b3 2026-12-04, 6f212aeb6 2026-12-04

- **REVIEW** 95 body lines changed, contract untouched -- confirm it is still accurate

### `src/cli/sqlsel_statement.cpp`
MODIFIED; body lines changed: 2021; contract changed: no; commits: f56861807 2026-12-06, fa24b24b3 2026-12-05, d2d5cb70c 2026-12-05, c6ce577ce 2026-12-05, 36ce8405d 2026-12-05, 162bc935c 2026-12-05, bd7316d4b 2026-12-05, 98263eb24 2026-12-05, 757410751 2026-12-05, 11f9f95a1 2026-12-04, a1ac44df9 2026-12-04, 0173148c6 2026-12-04, 9784ec997 2026-12-04, a6d46f27d 2026-12-04, bad7001b0 2026-12-04, b5320f4ed 2026-12-04, 1718216f3 2026-12-04, 56999a3c2 2026-12-04, 891aea977 2026-12-04, fd6187f9e 2026-12-04, 2dd8e2bf7 2026-12-04, 17927ba93 2026-12-03, bd2b42d67 2026-12-03, 0f35465a7 2026-12-02, ac02c2804 2026-12-02, 255a04c23 2026-12-02, a5c14ecc9 2026-11-30

- **REVIEW** 2021 body lines changed, contract untouched -- confirm it is still accurate

### `src/cli/table_state.cpp`
MODIFIED; body lines changed: 476; contract changed: no; commits: 5c8b3c5ff 2026-12-05, da8ac6162 2026-12-05, fe9c9e67f 2026-12-05, 757410751 2026-12-05, 11f9f95a1 2026-12-04, bad7001b0 2026-12-04, 891aea977 2026-12-04, 0a85d4046 2026-12-03

- **REVIEW** 476 body lines changed, contract untouched -- confirm it is still accurate

### `src/cli/tuple_builder.cpp`
MODIFIED; body lines changed: 62; contract changed: no; commits: 11f9f95a1 2026-12-04, bd2b42d67 2026-12-03, ac02c2804 2026-12-02

- **REVIEW** 62 body lines changed, contract untouched -- confirm it is still accurate

### `src/identity/identity_admin.cpp`
MODIFIED; body lines changed: 21; contract changed: no; commits: c1e3cde42 2026-12-04, 44d5b746d 2026-12-03

- **REVIEW** 21 body lines changed, contract untouched -- confirm it is still accurate

### `src/memo/memostore.cpp`
MODIFIED; body lines changed: 226; contract changed: no; commits: c6ce577ce 2026-12-05, fd6187f9e 2026-12-04

- **REVIEW** 226 body lines changed, contract untouched -- confirm it is still accurate

### `src/xbase/dbf_file.cpp`
MODIFIED; body lines changed: 36; contract changed: no; commits: b82238c60 2026-12-04, 0a85d4046 2026-12-03, 7c8925620 2026-12-01

- **REVIEW** 36 body lines changed, contract untouched -- confirm it is still accurate

### `src/xbase/xbase_locks.cpp`
MODIFIED; body lines changed: 612; contract changed: no; commits: f35098eb2 2026-12-06, 7095ca208 2026-12-05, 162bc935c 2026-12-05, a1ac44df9 2026-12-04, 7fe6159df 2026-12-04, 891aea977 2026-12-04, 0a85d4046 2026-12-03, ac02c2804 2026-12-02, 7c8925620 2026-12-01

- **REVIEW** 612 body lines changed, contract untouched -- confirm it is still accurate
- **REVIEW** contract document docs/contracts/PYTHON_BINDING_TRUST_CONTRACT_V1.md cites this file and was not touched in the window

### `src/xindex/cdx_backend.cpp`
MODIFIED; body lines changed: 59; contract changed: no; commits: 8e6b52629 2026-12-05

- **REVIEW** 59 body lines changed, contract untouched -- confirm it is still accurate

### `src/xindex/cdx_meta.cpp`
MODIFIED; body lines changed: 27; contract changed: no; commits: 8e6b52629 2026-12-05, 59335e08c 2026-12-05

- **REVIEW** 27 body lines changed, contract untouched -- confirm it is still accurate

### `src/xindex/index_manager.cpp`
MODIFIED; body lines changed: 93; contract changed: no; commits: 8e6b52629 2026-12-05, 59335e08c 2026-12-05, df268f39f 2026-12-05

- **REVIEW** 93 body lines changed, contract untouched -- confirm it is still accurate

## OK

| File | Change | Body lines | Contract changed |
| --- | --- | --- | --- |
| `bindings/odbc/include/session.hpp` | NEW | 108 | yes |
| `bindings/odbc/src/driver.cpp` | NEW | 2293 | yes |
| `bindings/odbc/src/session.cpp` | NEW | 838 | yes |
| `bindings/odbc/tests/commit_core_test.cpp` | NEW | 123 | yes |
| `bindings/odbc/tests/connection_test.cpp` | NEW | 401 | yes |
| `bindings/odbc/tests/dml_context_test.cpp` | NEW | 291 | yes |
| `bindings/odbc/tests/fixture.hpp` | NEW | 123 | yes |
| `bindings/odbc/tests/session_test.cpp` | NEW | 167 | yes |
| `bindings/odbc/tests/sqlsel_test.cpp` | NEW | 149 | yes |
| `include/cdx/cdx_meta.hpp` | MODIFIED | 17 | no |
| `include/cli/cmd_copy_memo.hpp` | NEW | 8 | yes |
| `include/cli/expr/ast.hpp` | MODIFIED | 6 | no |
| `include/cli/group_log.hpp` | MODIFIED | 8 | no |
| `include/cli/inx_null.hpp` | NEW | 141 | yes |
| `include/cli/memo_display.hpp` | MODIFIED | 12 | no |
| `include/cli/order_nav.hpp` | MODIFIED | 3 | no |
| `include/cli/output_router.hpp` | MODIFIED | 7 | no |
| `include/cli/row_key_plan.hpp` | NEW | 13 | yes |
| `include/cli/table_core_output.hpp` | NEW | 31 | yes |
| `include/cli/table_object.hpp` | MODIFIED | 2 | no |
| `include/cli/table_write.hpp` | MODIFIED | 2 | no |
| `include/dotref.hpp` | MODIFIED | 11 | no |
| `include/foxref.hpp` | MODIFIED | 2 | no |
| `include/identity/identity_admin.hpp` | MODIFIED | 19 | no |
| `include/memo/memostore.hpp` | MODIFIED | 19 | no |
| `include/sqlsel/dml_context.hpp` | NEW | 87 | yes |
| `include/sqlsel/journal_diagnostic.hpp` | NEW | 17 | yes |
| `include/sqlsel/query_result.hpp` | NEW | 13 | yes |
| `include/sqlsel/select_context.hpp` | NEW | 67 | yes |
| `include/sqlsel/statement_result.hpp` | NEW | 27 | yes |
| `include/sqlsel/tuple_types.hpp` | NEW | 113 | yes |
| `include/xbase.hpp` | MODIFIED | 13 | no |
| `include/xbase/fpt_reader.hpp` | NEW | 28 | yes |
| `include/xbase/ole_unwrap.hpp` | NEW | 13 | yes |
| `include/xbase/rewrite_specs.hpp` | NEW | 183 | yes |
| `include/xindex/cdx_backend.hpp` | MODIFIED | 10 | no |
| `include/xindex/lmdb_key.hpp` | NEW | 203 | yes |
| `src/bbs/bbs_server.cpp` | MODIFIED | 3 | no |
| `src/cli/cmd_copy.cpp` | MODIFIED | 189 | yes |
| `src/cli/cmd_copy_memo.cpp` | NEW | 91 | yes |
| `src/cli/cmd_create.cpp` | MODIFIED | 5 | no |
| `src/cli/cmd_delete.cpp` | MODIFIED | 2 | no |
| `src/cli/cmd_dotscript.cpp` | MODIFIED | 7 | yes |
| `src/cli/cmd_index.cpp` | MODIFIED | 146 | yes |
| `src/cli/cmd_list.cpp` | MODIFIED | 74 | yes |
| `src/cli/cmd_lock.cpp` | MODIFIED | 24 | yes |
| `src/cli/cmd_regression.cpp` | MODIFIED | 430 | yes |
| `src/cli/cmd_setindex.cpp` | MODIFIED | 15 | no |
| `src/cli/cmd_sort.cpp` | MODIFIED | 65 | yes |
| `src/cli/cmd_sql_insert.cpp` | MODIFIED | 4 | no |
| `src/cli/cmd_sql_select.cpp` | MODIFIED | 0 | yes |
| `src/cli/cmd_user.cpp` | MODIFIED | 325 | yes |
| `src/cli/expr/date/date_utils.hpp` | MODIFIED | 3 | no |
| `src/cli/expr/fn_string.cpp` | MODIFIED | 4 | no |
| `src/cli/expr/function_catalog.cpp` | MODIFIED | 14 | no |
| `src/cli/expr/glue_xbase.cpp` | MODIFIED | 13 | no |
| `src/cli/expr/parser.cpp` | MODIFIED | 7 | no |
| `src/cli/expr_tuple_glue.hpp` | MODIFIED | 12 | no |
| `src/cli/field_store_validation.cpp` | NEW | 288 | yes |
| `src/cli/index_utils.cpp` | MODIFIED | 10 | no |
| `src/cli/output_router.cpp` | MODIFIED | 13 | no |
| `src/cli/reference_collection.cpp` | MODIFIED | 4 | no |
| `src/cli/row_key_plan.cpp` | NEW | 227 | yes |
| `src/cli/shell_commands.hpp` | MODIFIED | 1 | no |
| `src/cli/shell_transcript.cpp` | MODIFIED | 37 | yes |
| `src/cli/shell_transcript.hpp` | MODIFIED | 1 | yes |
| `src/cli/smartlist_output.cpp` | MODIFIED | 3 | no |
| `src/cli/sqlsel_cli_hooks.hpp` | NEW | 38 | yes |
| `src/cli/sqlsel_context_regression.cpp` | NEW | 133 | yes |
| `src/cli/sqlsel_statement.hpp` | MODIFIED | 8 | no |
| `src/cli/sqlsel_statement_cli.cpp` | NEW | 48 | yes |
| `src/cli/table_buffer.cpp` | MODIFIED | 6 | no |
| `src/cli/table_commit_core.cpp` | NEW | 1180 | yes |
| `src/cli/table_core_output.cpp` | NEW | 25 | yes |
| `src/cli/table_rollback_core.cpp` | NEW | 47 | yes |
| `src/cli/tuple_builder.hpp` | MODIFIED | 1 | no |
| `src/cli/tuple_types.hpp` | MODIFIED | 113 | yes |
| `src/cli/xbase_cli_write.cpp` | MODIFIED | 4 | no |
| `src/help/helpdata_messages.cpp` | MODIFIED | 10 | no |
| `src/help/message_catalog.cpp` | MODIFIED | 11 | no |
| `src/identity/identity_bootstrap.cpp` | MODIFIED | 13 | no |
| `src/tests/test_fpt_reader.cpp` | NEW | 208 | yes |
| `src/tests/test_journal_version_gate.cpp` | MODIFIED | 495 | yes |
| `src/tests/test_lock_protocol.cpp` | MODIFIED | 191 | yes |
| `src/tests/test_table_state_store.cpp` | NEW | 214 | yes |
| `src/tests/test_x64_null_format.cpp` | MODIFIED | 0 | yes |
| `src/tools/identity_catalog_gate_smoke.cpp` | NEW | 104 | yes |
| `src/xbase/dbarea.cpp` | MODIFIED | 7 | no |
| `src/xbase/dbf_create.cpp` | MODIFIED | 12 | no |
| `src/xbase/fpt_reader.cpp` | NEW | 147 | yes |
| `src/xbase/lock_cleanup.cpp` | MODIFIED | 112 | yes |
| `src/xbase/ole_unwrap.cpp` | NEW | 122 | yes |
| `src/xbase/record_view.cpp` | MODIFIED | 13 | no |
| `src/xbase/x64_field_meta.cpp` | MODIFIED | 4 | no |
| `src/xindex/cdx_native_backend.cpp` | MODIFIED | 6 | no |
| `src/xindex/cnx_backend.cpp` | MODIFIED | 6 | no |

## Scripts (AIF-181, report-only)

Scripts and build files committed in the window. Not counted in the Summary above, the history row or the exit code. REVIEW 28, OK 105.

| Script | Change | Verdict | Finding |
| --- | --- | --- | --- |
| `CMakeLists.txt` | MODIFIED | REVIEW | no @dottalk.file header |
| `bindings/odbc/CMakeLists.txt` | NEW | OK | - |
| `bindings/odbc/src/driver.def` | NEW | OK | - |
| `bindings/pydottalk/CMakeLists.txt` | MODIFIED | REVIEW | contract document docs/contracts/PYTHON_BINDING_TRUST_CONTRACT_V1.md cites this file and was not touched in the window |
| `bindings/pydottalk/src/table.py` | MODIFIED | OK | - |
| `bindings/pydottalk/src/test_table.py` | MODIFIED | OK | - |
| `bindings/pydottalk_append_update_delete_lifecycle_sandbox.py` | MODIFIED | OK | - |
| `bindings/pydottalk_cursor_matrix_sandbox.py` | MODIFIED | OK | - |
| `bindings/pydottalk_diag_memo_legacy_write_sandbox.py` | MODIFIED | OK | - |
| `bindings/pydottalk_error_contract_sandbox.py` | MODIFIED | OK | - |
| `bindings/pydottalk_fixed_field_type_matrix_sandbox.py` | MODIFIED | OK | - |
| `bindings/pydottalk_helpers.py` | MODIFIED | OK | - |
| `bindings/pydottalk_nonmemo_common.py` | MODIFIED | OK | - |
| `bindings/pydottalk_probe_api.py` | MODIFIED | OK | - |
| `bindings/pydottalk_smoke.py` | MODIFIED | OK | - |
| `bindings/pydottalk_smoke_delete_sandbox.py` | MODIFIED | OK | - |
| `bindings/pydottalk_smoke_memo_legacy_mutation_sandbox.py` | MODIFIED | OK | - |
| `bindings/pydottalk_smoke_memo_legacy_read_sandbox.py` | MODIFIED | OK | - |
| `bindings/pydottalk_smoke_memo_read_sandbox.py` | MODIFIED | OK | - |
| `bindings/pydottalk_smoke_readonly.py` | MODIFIED | OK | - |
| `bindings/pydottalk_smoke_update_sandbox.py` | MODIFIED | OK | - |
| `bindings/pydottalk_smoke_write_sandbox.py` | MODIFIED | OK | - |
| `bindings/pydottalk_smoke_x64.py` | MODIFIED | OK | - |
| `bindings/pydottalk_x64_read_matrix.py` | MODIFIED | OK | - |
| `bindings/pydottalk_xbase_contract_smoke.py` | MODIFIED | OK | - |
| `build.ps1` | MODIFIED | OK | - |
| `build_pydottalk.ps1` | MODIFIED | OK | - |
| `datarun.ps1` | MODIFIED | OK | - |
| `docs/manuals/developer/evidence/dev-39/build_matrix_drift.ps1` | NEW | REVIEW | no @dottalk.file header |
| `docs/manuals/developer/evidence/dev-39/capture_dev39.ps1` | NEW | REVIEW | no @dottalk.file header |
| `gui/uidef/CMakeLists.txt` | MODIFIED | REVIEW | no @dottalk.file header |
| `labtalk/ai_portal/audit_trail.py` | MODIFIED | OK | - |
| `labtalk/ai_portal/build_portal_feed_status.py` | MODIFIED | OK | - |
| `labtalk/ai_portal/check_mandatory_tracked.py` | MODIFIED | OK | - |
| `labtalk/ai_portal/generate_hosted_bootstrap.py` | NEW | OK | - |
| `labtalk/ai_portal/recall.py` | MODIFIED | REVIEW | no @dottalk.file header |
| `labtalk/ai_portal/tests/test_recall_scoring.py` | NEW | REVIEW | no @dottalk.file header |
| `labtalk/ai_portal/validate_portal_assertions.py` | MODIFIED | OK | - |
| `labtalk/ai_portal/validate_portal_feeds.py` | MODIFIED | REVIEW | contract document docs/contracts/DOTTALK_PORTAL_FEED_CONTRACT_V1.md cites this file and was not touched in the window |
| `labtalk/aops/register_backup_schedule.ps1` | MODIFIED | OK | - |
| `labtalk/aops/run_scheduled_backup.ps1` | MODIFIED | OK | - |
| `launch-common.ps1` | MODIFIED | OK | - |
| `src/CMakeLists.txt` | MODIFIED | REVIEW | no @dottalk.file header |
| `src/tests/CMakeLists.txt` | MODIFIED | REVIEW | no @dottalk.file header |
| `start_dtbbsd.ps1` | NEW | OK | - |
| `tools/bbs/relay_outside_ai.py` | NEW | OK | - |
| `tools/ci/source_policy.py` | MODIFIED | REVIEW | no @dottalk.file header |
| `tools/comments/reharvest_source_comment_catalog.py` | MODIFIED | REVIEW | no @dottalk.file header |
| `tools/coordination/aif_collision_gate.py` | MODIFIED | OK | - |
| `tools/coordination/check_aif_claimed.py` | MODIFIED | OK | - |
| `tools/coordination/check_open_items.py` | MODIFIED | OK | - |
| `tools/coordination/check_session_log_row.py` | MODIFIED | OK | - |
| `tools/coordination/next_r.py` | MODIFIED | OK | - |
| `tools/coordination/r_collision_gate.py` | MODIFIED | OK | - |
| `tools/coordination/session_coordinator.py` | MODIFIED | OK | - |
| `tools/fullstack_docs/edrefcheck_v1.py` | MODIFIED | OK | - |
| `tools/fullstack_docs/entity_stages.py` | MODIFIED | REVIEW | no @dottalk.file header |
| `tools/fullstack_docs/normcheck_v1.py` | MODIFIED | OK | - |
| `tools/fullstack_docs/refcheck_v1.py` | MODIFIED | OK | - |
| `tools/fullstack_docs/source_census.py` | MODIFIED | REVIEW | no @dottalk.file header |
| `tools/fullstack_docs/stack_audit_v1.py` | MODIFIED | REVIEW | no @dottalk.file header |
| `tools/fullstack_docs/tests/test_validate_website_content_manifest.py` | MODIFIED | REVIEW | no @dottalk.file header |
| `tools/fullstack_docs/validate_website_content_manifest.py` | MODIFIED | REVIEW | no @dottalk.file header |
| `tools/gates/run_gates.py` | MODIFIED | OK | - |
| `tools/gates/validate_registries.py` | MODIFIED | OK | - |
| `tools/odbc/check_autocommit_failure.py` | NEW | REVIEW | no @dottalk.file header |
| `tools/odbc/prepare_commit.py` | NEW | OK | - |
| `tools/odbc_inspect/CMakeLists.txt` | NEW | OK | - |
| `tools/odbc_inspect/Invoke-OdbcInspection.ps1` | NEW | OK | - |
| `tools/odbc_inspect/New-CascadeErpWorkbook.ps1` | NEW | OK | - |
| `tools/odbc_inspect/OdbcProbe.cs` | NEW | OK | - |
| `tools/odbc_inspect/OdbcProbeRunner.ps1` | NEW | OK | - |
| `tools/odbc_inspect/Run-OdbcInspection.cmd` | NEW | OK | - |
| `tools/odbc_inspect/Test-ExcelPowerQuery.ps1` | NEW | OK | - |
| `tools/odbc_inspect/clients/Test-AccessLink.ps1` | NEW | OK | - |
| `tools/odbc_inspect/clients/Test-DotNetClient.ps1` | NEW | OK | - |
| `tools/odbc_inspect/clients/Test-LibreOfficeOdbc.py` | NEW | OK | - |
| `tools/odbc_inspect/dtx_objects.py` | NEW | OK | - |
| `tools/odbc_inspect/probes.psd1` | NEW | OK | - |
| `tools/odbc_inspect/smb/Measure-SmbSemantics.ps1` | NEW | OK | - |
| `tools/odbc_inspect/smb/Test-TwoHostLocks.ps1` | NEW | OK | - |
| `tools/packaging/build_product_inventory.py` | MODIFIED | OK | - |
| `tools/packaging/start.cmd` | MODIFIED | OK | - |
| `tools/packaging/start.ps1` | MODIFIED | OK | - |
| `tools/register_backup_schedule.ps1` | MODIFIED | OK | - |
| `tools/reports/bbs_auth_relay.py` | MODIFIED | OK | - |
| `tools/reports/build_contract_change_audit.py` | NEW | OK | - |
| `tools/reports/build_contract_inventory_report.py` | NEW | OK | - |
| `tools/reports/build_open_items_report.py` | NEW | OK | - |
| `tools/reports/build_reports.py` | MODIFIED | OK | - |
| `tools/reports/build_rulings_report.py` | MODIFIED | OK | - |
| `tools/reports/check_codex_tracker.py` | NEW | OK | - |
| `tools/reports/engine_capabilities.py` | MODIFIED | REVIEW | no @dottalk.file header |
| `tools/reports/report_notify.py` | NEW | OK | - |
| `tools/reports/run_daily_reports.py` | NEW | OK | - |
| `tools/reports/serve_dynamic_reports.py` | MODIFIED | REVIEW | no @dottalk.file header |
| `tools/reports/test_bbs_auth_relay.py` | MODIFIED | OK | - |
| `tools/reports/tests/test_build_contract_change_audit.py` | NEW | REVIEW | no @dottalk.file header |
| `tools/reports/tests/test_build_contract_inventory_report.py` | NEW | REVIEW | no @dottalk.file header |
| `tools/reports/tests/test_build_open_items_report.py` | NEW | REVIEW | no @dottalk.file header |
| `tools/reports/tests/test_check_codex_tracker.py` | NEW | REVIEW | no @dottalk.file header |
| `tools/reports/tests/test_serve_dynamic_reports.py` | MODIFIED | REVIEW | no @dottalk.file header |
| `tools/run_pydottalk_smoke.ps1` | MODIFIED | OK | - |
| `tools/run_scheduled_backup.ps1` | MODIFIED | OK | - |
| `tools/selfdoc/audit_contracts.py` | MODIFIED | REVIEW | no @dottalk.file header |
| `tools/selfdoc/check_odbc_surface.py` | NEW | OK | - |
| `tools/selfdoc/contract_surface.py` | NEW | OK | - |
| `tools/selfdoc/tests/test_audit_contracts.py` | MODIFIED | REVIEW | no @dottalk.file header |
| `tools/selfdoc/tests/test_check_odbc_surface.py` | NEW | OK | - |
| `tools/selfdoc/tests/test_contract_surface.py` | NEW | OK | - |
| `tools/staging/audit-drift.ps1` | MODIFIED | OK | - |
| `tools/staging/check_ai_orthogonality.py` | NEW | OK | - |
| `tools/staging/check_append_callers.py` | MODIFIED | OK | - |
| `tools/staging/check_cited_paths.py` | MODIFIED | OK | - |
| `tools/staging/check_field_write_callers.py` | MODIFIED | OK | - |
| `tools/staging/check_header_reachability.py` | MODIFIED | OK | - |
| `tools/staging/check_house_style.py` | MODIFIED | OK | - |
| `tools/staging/check_row_dates.py` | MODIFIED | OK | - |
| `tools/staging/check_sandbox_git_guard.py` | MODIFIED | OK | - |
| `tools/staging/check_seed_budget.py` | MODIFIED | OK | - |
| `tools/staging/check_site_artifacts.py` | MODIFIED | OK | - |
| `tools/staging/check_soak_evidence.py` | MODIFIED | OK | - |
| `tools/staging/check_version_coherence.py` | MODIFIED | OK | - |
| `tools/staging/create_public_baseline_escrow.py` | MODIFIED | OK | - |
| `tools/staging/execute_gate5_staging_rebuild.py` | MODIFIED | OK | - |
| `tools/staging/generate_public_manifest.py` | MODIFIED | OK | - |
| `tools/staging/plan_gate5_staging_overlay.py` | MODIFIED | OK | - |
| `tools/staging/prepush_gate.py` | MODIFIED | OK | - |
| `tools/staging/preserve_staging_worktree.py` | MODIFIED | OK | - |
| `tools/staging/rebuild-staging.ps1` | MODIFIED | OK | - |
| `tools/staging/repository_role_guard.py` | MODIFIED | OK | - |
| `tools/staging/test_check_ai_orthogonality.py` | NEW | REVIEW | no @dottalk.file header |
| `wslbuild.sh` | MODIFIED | OK | - |

## HELP store drift

Not measured: skipped (--no-drift)

## Commits in window

- `ecf15a700` 2026-12-06 Full-stack doc run slice C: dev-39 Promotion, Staging and Release (DRAFT) with evidence in docs/manuals/developer/evidence/dev-39; dev-21 build-matrix section and corrected citations; PROMOTION_PROCESS sec 5 corrected and new sec 10 Release; PROMOTION_CHECKLIST and promotion contract brought in line with the one-lane manifest; banners on staging, packaging, build and workflow scripts; ANCHOR-PROMOTION-RELEASE and ANCHOR-BUILD-MATRIX proven_candidate
- `ffc7c63ca` 2026-12-06 AI portal for hosted AIs: generated 8 KB bootstrap with member table, relay path, branch-tip note and fetch manifest; relay_outside_ai.py files outside answers and builds the board pointer; seed roster gains member.ai.copilot.microsoft, member.ai.chatgpt.openai, org.microsoft and house binds
- `4ad88c17b` 2026-12-06 AIF-177 memo writes: outside reviews folded in (MW1 narrow text ruled ANSI code page both ways, MW3 hold the exclusive lock, MW6/MW7/MW8 wording, s9 review record); Codex hand-off s4 HY000 audit, report-only
- `a4512169a` 2026-12-06 Codex hand-off 2026-12-06: AIF-177 MW-0 probes, OI-053 SET ECHO, LIST merge (SMARTLIST becomes LIST, old LIST becomes DEVLIST; replaces OI-054)
- `84cd11fc7` 2026-12-06 Codex hand-off 2026-12-06: AIF-177 MW-0 probes, OI-053 SET ECHO, LIST merge (SMARTLIST becomes LIST, old LIST becomes DEVLIST; replaces OI-054)
- `0598f8ee7` 2026-12-06 Full-stack doc run slice C: dev-38 BBS, CHAT and the bbsd Daemon (DRAFT) at be3cac1ca with evidence in docs/manuals/developer/evidence/dev-38; banners on three BBS scripts; OI-055 CLI BBS READ skips bbs.read, OI-056 CLI BBS CLOSE has no permission check (fix after AIF-176); gains rows C10-C14; ANCHOR-BBS-CHAT proven_candidate
- `be3cac1ca` 2026-12-06 Full-stack doc run slice C: dev-37 ODBC Driver Internals (DRAFT) from source at 94f35f9b0 with fresh evidence in docs/manuals/developer/evidence/dev-37 (surface check, driver ctest, probe matrix both flavors: nolmdb 201 PASS, lmdb 209 PASS); ANCHOR-ODBC-DRIVER proven_candidate
- `94f35f9b0` 2026-12-06 User manual on release v1.3.0-beta: install page reproven (release zip hash/FirstRun, clean clone of main 336740829), all user proofs retaken on the release package, v1.2.0-beta version note removed, upgrade note added, troubleshooting marks fixes as shipped; ANCHOR-USER-INSTALL next action updated
- `f35098eb2` 2026-12-06 CI fixes for beta 1.d found on GitHub runners: lock reader retries a transient open, index tests skip table-only builds, source policy reads the moved COMMIT core
- `73bc1c646` 2026-12-06 Merge origin/development: fddc7b0da (beta 1.d bump pushed together with the manuals install page) into the local release commits
- `9ba2b4804` 2026-12-06 Release notes: verified-build line for beta 1.d
- `6a454e537` 2026-12-06 Lock protocol test: fixtures follow the WM-12 host rule
- `87f50ac60` 2026-12-06 Release 1.3 beta (beta 1.d): VERSION 1.3, release notes and changelog for the fix release
- `fddc7b0da` 2026-12-06 Release 1.3 beta (beta 1.d): VERSION 1.3, release notes and changelog for the fix release
- `b541b6785` 2026-12-06 User manual after the engine fixes (c53e59e04): proofs rerun on 7b87b7fe3 with trace defaults; pages teach INDEX ON f TAG f, plain CONTINUE, LOCATE under an order, LIST NEXT; known-issues green run; gains doc moves 7 rows to fixed, OI-053/OI-054 open; troubleshooting anchor updated
- `7b87b7fe3` 2026-12-06 Open items OI-053 (SET ECHO ON in --script runs) and OI-054 (bare SMARTLIST prints usage and lists)
- `c53e59e04` 2026-12-06 User-manual proof fixes: CONTINUE after LOCATE, LIST NEXT, LOCATE in order, DOTSCRIPT OUT full transcript, INDEX ON on x64 into the CDX, HELP rows, APPEND TRACE off
- `d93f1f5c9` 2026-12-06 Registry merge: fold 25 ai_runs and 6 proofs fragments (ODBC AIF-177, AIF-171 doc-flush, AIF-174, user-manual co-development) into the flat registries via registry_fragments.py merge --write; commit their source fragments so a clean clone has every flat row's source
- `103d8acb5` 2026-12-06 Full-stack doc run slice D: user manual getting-started, core commands, indexes and orders, troubleshooting at M4/M3 from tracked console proofs (website route ruling); README blocked line becomes a maturity table; known-issues proof; co-development record X64BASE_USER_MANUAL_CODEVELOPMENT_ENGINE_GAINS_V1 + proofs.d entry + doctrine pointer; anchors USER-GETTING-STARTED proven, USER-TROUBLESHOOTING proven_candidate
- `550bae276` 2026-12-06 Full-stack doc run slice B: 11 candidate MDO anchors for the measured manual gaps (USER-GETTING-STARTED, USER-INSTALL, USER-TROUBLESHOOTING, ODBC-DRIVER, BBS-CHAT, PROMOTION-RELEASE, BUILD-MATRIX, GATES-AND-JOBS, LMDB, X64-NULL, WAL-SNAPSHOT); SQLSEL-SURFACE gains src/sqlsel evidence and a dev-42 target and its user chapter is labelled user; PYTHON-BINDINGS gains a user page target; MD regenerated by derive_anchor_map.py, --check in sync, 63 anchors
- `f61c59dbb` 2026-12-06 AIF-181 wave 1: @dottalk.file banners on 67 durable scripts (pre-commit chain and its gates, tools/gates, daily and weekly report tasks, backup scheduler, pydottalk scripts and build, start_dtbbsd.ps1); headers only, each a 10-line insert; script coverage 36 to 104 of 931
- `5a1f1ff9f` 2026-12-06 AIF-181 slice 3: script contract surface is read, report-only; audit_contracts --scripts, source_census --emit-sysscript (SYSSCRIPT, kept apart from SYSSRC), weekly audit Scripts section (REVIEW at worst, outside counts, summary line and exit code); banner reader reads wrapped values (6 headers misread as empty owner and status); tools/locale, docs/messaging and labtalk/proofs/runs declared out of scope; layer build documented; default outputs byte-identical before and after; tests pass
- `169479890` 2026-12-06 Website content manifest: classify /products/odbc
- `f56861807` 2026-12-06 SQLsel truth catch-up: USAGE, user manual and the capability generator
- `23452b215` 2026-12-05 AIF-177 memo writes over ODBC: MW5 ruled by the owner 2026-12-05 (memo version retention by payload: engine containers and M(16) catalog memos such as the workspace catalog keep every version, plain text and binary memos keep the current version only by default, a field can be declared versioned; compaction counts superseded and deleted rows, never renumbers, never retires workspace rows); s4.1 records how workspace history is kept today; documentation only
- `f684ad0c1` 2026-12-05 AIF-181 slice 2: ODBC driver surface check (tools/selfdoc/check_odbc_surface.py), report-only; compares driver.def exports with driver.cpp definitions, the SQLGetFunctions supported() list, the contract doc and the probe harness DllImports; first run 41 exported, 41 defined, 41 advertised, FAIL 0, REVIEW 23 (not named in the contract), NOTE 4, OK 14; unit tests pass
- `d0045f9b1` 2026-12-05 OI-052: a # in a BBS post body silently cuts the body there (script reader strip_inline_comment treats an unquoted # as a comment); measured on board.worklog post 50; ruling owed: keep free text after the verb untouched, or refuse or warn like the 240-byte limit
- `60e63cd05` 2026-12-05 AIF-181 slice 1: one definition of the contract-scanned file sets (tools/selfdoc/contract_surface.py), imported by source_census, audit_contracts, stack_audit_v1, entity_stages and the COMMENTS reharvest instead of five copies; banner reader for every comment leader; script banner grammar (entry, invoked_by, status retired) in SOURCE_CONTRACT_VOCABULARY_CONTRACT_V1; no behaviour change, all five scanners byte-identical before and after; 16 selfdoc tests pass
- `dc923ad54` 2026-12-05 AIF-177 thread 27 (Codex, finished by Claude): Linux LEGACY build includes lmdb.h only when DOTTALK_WITH_INDEX (order_nav.hpp; MDB_val redefined against cdx_backend.hpp), LEAN NONE build guards the WM-9 CNX replay warning with DOTTALK_HAS_XINDEX (cmd_use.cpp, cnxfile undeclared), both proven by full WSL builds; @dottalk.file v1 banners on 16 ODBC build, export and inspection files (AIF-181 wave 1), tools/odbc/prepare_commit.py status retired, blank line after the banner where a PowerShell help block follows so Get-Help still reads it; function-surface table in the spike contract, one row per driver.def export, check_odbc_surface 0 FAIL 0 REVIEW; inspection nolmdb 201 PASS, lmdb 209 PASS
- `5be1df80a` 2026-12-05 AIF-177 memo writes over ODBC: scoping of what is left after WM-10 (blank M(8) slot read as an object id, PACK/ZAP take no table lock, Unicode memo parameters, sidecar growth and size bound), proposed rulings MW1-MW10, steps MW-0..MW-5, PDLC method friction; pointer in write-mode scoping s8 and the search map; documentation only
- `6a26721b5` 2026-12-05 AIF-177 housekeeping: release notes name the 0.3.2 tags (was not yet tagged); ODBC spike contract cites its source targets with the bindings/odbc/ prefix (cited-paths flagged include/session.hpp and src/session.cpp missing); Access thread inspection report 20261205-190034, 201 PASS
- `d025492c2` 2026-12-05 AIF-177 housekeeping: release notes name the 0.3.2 tags (was not yet tagged); ODBC spike contract cites its source targets with the bindings/odbc/ prefix (cited-paths flagged include/session.hpp and src/session.cpp missing)
- `430e5f044` 2026-12-05 ODBC driver 0.3.2 both flavors (AIF-177): a blank N or F field reads as SQL NULL, always, no diagnostic (owner ruling 2026-12-05; was empty text or 22018, Access threw on 5 of 43 Cascade ERP tables); D1 blank D/L unchanged; driver test and probes type.numeric-blank-*, dotnet.numeric-blank; inspection nolmdb 201 PASS, lmdb 209 PASS
- `8e6b52629` 2026-12-05 LMDB numeric key order, ODBC driver 0.3.1 both flavors (AIF-177): xindex/lmdb_key.hpp is the one key builder for BUILDLMDB, CdxBackend rebuild, IndexManager seam keys, SEEK and the help catalog; N F I B Y key as a 34-byte decimal form in numeric order (CLI and lmdb driver ordered them as text); BUILDLMDB stamps KEY_FORMAT=2 in .meta and openCdx refuses an unstamped env with a numeric tag until BUILDLMDB (behaviour change); SEEK compares numerics on every backend (behaviour change); blank I B Y key as zero; one-time sweep of the runtime data tree, 63 envs rebuilt; probe 26/26, curated 39/39, inspection nolmdb 197 PASS, lmdb 205 PASS
- `59335e08c` 2026-12-05 WM-14: ODBC driver lmdb flavor, both flavors 0.3.0 (AIF-177): X64BASE_ODBC_FLAVOR=lmdb builds x64base_odbc_lmdb.dll with LMDB static (vcpkg feature, x64-windows-static-md); every LMDB tag maintained inside the commit; s7.4 guard lifted in lmdb only; crash recovery marks the CDX NEEDS_REBUILD in its .meta, openCdx refuses a marked container (CLI behaviour change: refused at SET ORDER, USE skips auto-attach) and BUILDLMDB clears it; LMDB tables read-only on shares in both flavors; harness -Flavor lmdb with CLI-in-another-process probes (lmdb.*); gates green, inspection nolmdb 197 PASS, lmdb 205 PASS
- `da487dcfd` 2026-12-05 ODBC driver 0.2.0 nolmdb: version and flavor set once in bindings/odbc/CMakeLists.txt (X64BASE_ODBC_VERSION, X64BASE_ODBC_FLAVOR; lmdb refused until WM-14), generated header and version resource; SQL_DRIVER_VER and SQL_DBMS_VER 00.02.0000 nolmdb (were 00.01.0000); nolmdb recorded as a permanent flavor in the contract and build matrix; release notes 0.2.0; two-machine run owner-reported, logs not kept; inspection 197 PASS (AIF-177)
- `7095ca208` 2026-12-05 WM-12: writes on network shares; host-aware stale-lock rule (AIF-178 F-4): every lock sidecar records host and a host id (Windows computer name + system volume serial, Linux machine-id), and a lock is reclaimed only on the host that wrote it; one stale predicate replaces three copies; INIT's sweep uses it and no longer deletes unreadable locks (behaviour change); OW12 lifted in the driver, write.network-share regraded to a write; F-4 reproduced with WSL first; SMB semantics measured over the admin share; two-host kit; inspection 197 PASS (AIF-177)
- `6f7d33a54` 2026-12-05 WM-11: LibreOffice Base GUI measured; table view edits a cell and inserts a row with the ID minted, read back through .NET; IM002 did not reproduce in a fresh LibreOffice; manual trap note (AIF-177)
- `5c8b3c5ff` 2026-12-05 WM-11: ODBC client matrix (.NET, Access linked tables, LibreOffice Base); SQL INSERT mints the PRIMARY key at row creation as APPEND does (shared commit and journal replay, CLI too); integer N typed by width SMALLINT/INTEGER/BIGINT (owner ruling 2026-12-05); named DSNs and SQLConnect; SQLSpecialColumns, SQLStatistics, ODBC 2 dates; timestamp parameters; base-table, updatable and auto-unique column attributes; client scripts; inspection 192 PASS (AIF-177)
- `fa24b24b3` 2026-12-05 SQL: CLI SQLSEL INSERT/UPDATE refuse an empty or blank value into a D field 22007, like ODBC (owner ruling 2026-12-05, second: SQL consistent everywhere); native xBase commands still write blank dates; graded-behaviour change for CLI SQL, no graded spec affected; inspection 180 PASS (AIF-177)
- `d2d5cb70c` 2026-12-05 ODBC: an empty string into a D field is refused 22007 (owner ruling 2026-12-05, the mirror of the D1 read refusal); a blank date is written by omitting the column; the CLI keeps storing a blank date; write.empty-date now refused, write.empty-date-param and write.empty-date-omitted new, inspection 180 PASS (AIF-177)
- `c6ce577ce` 2026-12-05 WM-10 and WM-10b: memo writes through SQL and ODBC, copy-on-write (the DTX store locks each write and re-reads its header, never reissues an id after a crash, and is synced before the commit decision; containers and token memos refused 0A000); binary memo writes from SQL_C_BINARY parameters (a new Binary object, bytes beside the SQL text by a per-statement nonce token; 07006 in a WHERE, 0A000 elsewhere) and data-at-execution (SQLParamData, SQLPutData, SQLCancel); 14 probes with a DTX census, inspection 178 PASS (AIF-177)
- `786a6f8fc` 2026-12-05 WM-13: first ODBC write release documented; user manual page, contract section Write mode, hand-off 12.14, driver release notes and README; four write cases measured through the driver (extra decimals 22003, blank date stored then unreadable, ISO date, ISO datetime), inspection 164 PASS (AIF-177)
- `9f6aca984` 2026-12-05 docs: what building the ODBC write mode did for the CLI; 13 CLI and engine defects fixed, 9 structural changes, 4 measured and not fixed, each with its commit and proof (AIF-177)
- `da8ac6162` 2026-12-05 WM-9: test-only crash points in the shared commit (harness build only) and 6 crash probes; recovery now marks a bound CNX for rebuild (driver and CLI USE), and CLI recovery asks the table's own group catalog so a committed driver transaction outside the CLI data root is no longer deleted as presumed abort; field-write-callers baseline follows apply_one_recno to table_commit_core.cpp (AIF-177)
- `2cbfe1f56` 2026-12-05 WM-8c: measured, the LMDB CLI does not notice rows written past its index, so DML on a table with a bound .cdx is refused 0A000 until LMDB is on in the driver; a commit decided but not fully applied marks each bound CNX dirty for rebuild; code landed in 36ce8405d, this adds the doc entry and proof run (AIF-177)
- `36ce8405d` 2026-12-05 WM-8b: the driver builds xindex LEGACY (no LMDB) and keeps an x64 table's bound CNX current at commit, every tag per record, saved before the decision; an unopenable bound CNX refuses the write HY000; LMDB is chosen by build mode, not header visibility; 7 index probes (AIF-177)
- `df268f39f` 2026-12-05 WM-8a: a CNX record write keeps every tag current, not only the active order; fixes direct REPLACE and buffered COMMIT with SET INDEXTXN ON leaving other tags stale; CTest dottalkpp_cnx_every_tag_test, x64 and VFP (AIF-177)
- `fe9c9e67f` 2026-12-05 WM-7c: recovery on open (s10, F14); a read-write ODBC connection replays a decided, unapplied table-buffer journal before first use, a read-only connection refuses that table HY000 and writes nothing; inspect_table_buffer_journal reads a journal and its owner lock without replaying; 5 journal probes (AIF-177)
- `34e914ec1` 2026-12-05 WM-7b: manual transactions over ODBC; SQL_ATTR_AUTOCOMMIT off begins a transaction at the first DML, SQLEndTran on a connection or environment, autocommit back on commits, SQLDisconnect with a transaction open 25000, a dropped session rolls back, read committed isolation, s12.1 SQLGetInfo; write tables reopen on first use per statement or transaction; 21 txn and lock probes (AIF-177)
- `4ba9b0371` 2026-12-05 WM-7a: driver write mode, autocommit; ACCESS=READWRITE opts a connection in (OW2), DML through SQLExecDirect and SQLPrepare in a per-connection DML context, exact SQLRowCount, read-only DML 25006, foreign formats 0A000 (OW10), transaction text 0A000 (OW11), network share HY000 (OW12), commit decisions recorded in the data tree's SYS group log; 26 write probes (AIF-177)
- `162bc935c` 2026-12-05 WM-6: the lock ladder (OW4 option A); a SQL transaction takes a write-intent table lock that admits readers and refuses writers, its commit publishes a pending sidecar before the first prepare marker and is refused 40001 while a reader holds a lease, single-table SELECT takes a reader lease (closes F6), LOCK STATUS and LOCK WHO show intent and pending (AIF-177)
- `bd7316d4b` 2026-12-05 WM-5: a SELECT inside a SQL transaction sees its own staged rows (D3, owner option 1); one reader folds them in for SELECT, joins and DML; two-table joins over staged rows route through the multi-join executor, RIGHT/FULL refused; SQLSEL_DML O2 now runs the transaction in SQLite (AIF-177)
- `98263eb24` 2026-12-05 WM-4c: commit-failure policy per context; the CLI holds as before, created contexts roll back and report 40001 for contention and HY000 otherwise, and a refused enlistment lock in a manual transaction rolls back too (AIF-177)
- `757410751` 2026-12-05 WM-4b: statement savepoints; SQL transactions run history ON, a failed statement is cut back to its mark in the buffer and the redo log and the transaction stays open; reads fold history entries; ROLLBACK counts records (AIF-177)
- `11f9f95a1` 2026-12-04 WM-4a: history mode made sound; the table buffer's write priority becomes a 64-bit sequence that does not wrap, and capacity counts records, not writes; 300 REPLACEs under HISTORY ON now commit 300 (AIF-177)
- `a1ac44df9` 2026-12-04 WM-3e-3: SQL DML and transactions compile into the ODBC driver; caller-created contexts with their own resolver, sink and acting lock owner; two-connection test (AIF-177)
- `52c8dfa61` 2026-12-04 WM-3e-2b: commit and rollback bodies move into shell-free core files the ODBC driver compiles, lines through a sink or the CLI's host; driver test runs them with no shell (AIF-177)
- `0173148c6` 2026-12-04 SQL INSERT and UPDATE take ISO datetime literals into a T field under the UTC ruling: Z and no zone stored as written, offsets converted, non-zero fractions refused 22007 (AIF-177)
- `9784ec997` 2026-12-04 SQL INSERT and UPDATE take ISO YYYY-MM-DD into a D field; T-field time zone measured and the owner's ruling recorded: a T field holds UTC (AIF-177)
- `c9e79b8b8` 2026-12-04 CALCWRITE hands typed values to the type gate whole instead of cutting them to the field width first; write-up and one gate run over the three fixes (AIF-177)
- `4e1db1eb3` 2026-12-04 CTOD reads M/D/YYYY and MM/DD/YYYY, so SQL CTOD('01/15/2024') stores 20240115 instead of a blank (AIF-177)
- `7fe6159df` 2026-12-04 Lock sidecar delete retries a sharing violation, so a lost table-lock race no longer leaks its sidecar; lock protocol test 4 of 30 red before, 40 of 40 green after (AIF-177)
- `a6d46f27d` 2026-12-04 WM-3e-2c: SQL DML type refusals report 22007, 22003 or 22018 from the shared gate's cause (AIF-177)
- `cb1446e83` 2026-12-04 WM-3e-2a: one field-store type gate for REPLACE, MULTIREP, CALCWRITE and SQL DML, with a refusal cause; date-forms probe before and after (AIF-177)
- `1abcc804f` 2026-12-04 WM-3e-1: the SQL core's source list is defined once for the CLI and the ODBC driver; retire build-odbc-spike in the driver README (AIF-177)
- `0806e9f3e` 2026-12-04 SYSBUILD seed: BUILDLMDB per table, track the two .dbf like SYSCMD, mark generator as planned, note ODBC gate fix
- `1d9aedb83` 2026-12-04 Build-option inventory and proposed build matrix as x64 registries SYSBUILDOPT/SYSBUILDMX
- `bad7001b0` 2026-12-04 WM-3d: buffers and journals get one store per connection, each locking as its own owner; drift gate passes a platform only to Visual Studio (AIF-177)
- `b5320f4ed` 2026-12-04 WM-3c: commit_group takes options and an output sink; CLI-only SQLsel code moves to its own file (AIF-177)
- `1718216f3` 2026-12-04 WM-3a/3b: per-connection DML context with its own lock owner (AIF-177)
- `23f760c7a` 2026-12-04 CTest builds and tests the ODBC driver from the same commit (AIF-177 WM-3 drift gate)
- `0901d4a3f` 2026-12-04 Header reachability follows headers beside their sources; suppress snapshot rows in ODBC inspection report (AIF-177)
- `3972eaa3c` 2026-12-04 Fix VFP+INX buffered COMMIT reindex routing; record OW7 gold, OW13 rulings (AIF-177)
- `56999a3c2` 2026-12-04 WM-2: DML statement result seam with SQLSTATE categories (AIF-177)
- `891aea977` 2026-12-04 WM-1: structured journal and lock refusal causes, SQLSTATE mapping (AIF-177)
- `dd790266b` 2026-12-04 docs: register AIF-180 (intake row, projects.yaml with proofs); PROMOTION_PROCESS 3a runs REGRESSION CURATED SUITE
- `27900da97` 2026-12-04 docs: ODBC write mode -- OW7 CDX indexing without LMDB; record owner rulings OW1 OW2 OW4 OW5 OW10 (AIF-177)
- `83dbe5e85` 2026-12-04 OPEN_ITEMS status pass: nine rows close, owner rulings recorded, dates moved
- `c2cbda8a1` 2026-12-04 docs: scope ODBC write mode with proposed rulings OW1-OW12 (AIF-177)
- `7b4dcb6d2` 2026-12-04 onboarding: raw development URLs for hosted AIs with web access only
- `56676bf79` 2026-12-04 USE: let the existence guard see RAM-disk tables (MEMO_RAM_HELLO green again)
- `a8c6c51eb` 2026-12-04 contracts: clear the three contract-audit FAILs (headers only)
- `c1e3cde42` 2026-12-04 USER TOKEN: drop "shown only once" from the saved-to-file case
- `31ea85508` 2026-12-04 USER TOKEN writes the token file instead of printing it; close OI-050/OI-051
- `d98a98d78` 2026-12-04 AIF-179 follow-ups: no-echo USER LOGIN/PASSWD prompt (OI-050); owner-session regression specs (OI-051)
- `0b55a1615` 2026-12-04 proofs: record ODBC as the front-line lane (three engine defects found by real clients)
- `40c7afd08` 2026-12-04 docs: AIF-180 yields to ODBC work on shared files (owner 2026-12-04)
- `ba655970b` 2026-12-04 docs: claim AIF-180 for VFP/dBASE memo files; record W rulings
- `99b8bb3b3` 2026-12-04 memo: declare the .dbt slot; record the flavor dispatch for support files
- `b82238c60` 2026-12-04 xbase: stop VFP memo pointer corruption, make CREATE VFP readable (AIF-070 W0)
- `e8476ade4` 2026-12-04 docs: scope FPT writes (AIF-070 section 8c), design only
- `d96d4248f` 2026-12-04 tools/vfp: correct the expected-result note for row 2 of the General fixture
- `beafec8b4` 2026-12-04 COPY MEMO: unwrap VFP General fields to their file (G-d)
- `73302a0fd` 2026-12-04 docs: record G-d (unwrap yes, x64 G conversion later) and propose COPY MEMO
- `69e8547db` 2026-12-04 docs: record G-g -- General/OLE work folds into AIF-070 as a DTX object type
- `68693de59` 2026-12-04 docs: record owner ruling G-e -- no declared binary type; binary lives in the DTX object memo
- `c0a094eac` 2026-12-04 ODBC: read FoxPro/VFP .fpt memos -- M as UTF-8 text, G as raw bytes
- `6f212aeb6` 2026-12-04 xbase: read-only FoxPro/VFP .fpt memo reader; CLI shows VFP memos or refuses
- `fd6187f9e` 2026-12-04 ODBC-018: D7 binary memo reads, General refusal, JOIN-source field pruning
- `13a560349` 2026-12-04 docs: park G/FPT scoping on owner's word; note the fast-path port
- `3f038f877` 2026-12-04 docs: reframe G scoping -- FPT was never supported; refusal (G-0) first
- `9821346f0` 2026-12-04 docs: scope General (G) field reads and the missing engine FPT reader
- `231fc011d` 2026-12-04 Daily check of Codex's 6:00 project tracker + takeover runbook, no AI
- `3a8c0febe` 2026-12-04 docs/messaging: track the 715 frozen run records that have no producer
- `2be471d8b` 2026-12-04 docs/messaging: split -- track the authored lane, ignore generated output, map every producer
- `2dd8e2bf7` 2026-12-04 ODBC-017: resolve read-only text memos and close both memo probes
- `f2e809b36` 2026-12-04 Release 1.2 beta (beta 1.c): VERSION 1.2 and release notes
- `848957c4a` 2026-12-04 PROMOTE.manifest: publish the three NULL_CONVERT fixtures
- `f3bec6c1e` 2026-12-04 ODBC-016: expose bare result labels while preserving SQL aliases
- `49b9c7456` 2026-12-04 ODBC-015: size computed numeric columns to their values; Cascade ERP views in Excel
- `396d8e92c` 2026-12-03 ODBC-014: fix NOT precedence in the expression parser; Excel Power Query verified
- `b1c5e0fd3` 2026-12-03 ODBC-013: answer client info types, add SQLGetTypeInfo and SQLSetStmtAttr
- `965a5075a` 2026-12-03 Weekly contract audit: BBS post + Gmail summary email, best effort, no AI
- `f0a7bc177` 2026-12-03 ODBC inspection baseline after ODBC-012: 63 pass, 2 memo gaps
- `572ecbced` 2026-12-03 Add start_dtbbsd.ps1 and the agent hand-off rule on board.worklog
- `db3389ff2` 2026-12-03 Add ODBC parameter markers (ODBC-012)
- `24f5b5f10` 2026-12-03 ODBC inspection: double-click-safe launcher; post-ODBC-011 baseline report
- `0f25a1197` 2026-12-03 xAIbase: name the four layers and gate AI orthogonality (pre-push 6b)
- `ef832e6a0` 2026-12-03 Add SQLColAttribute and SQLTables/SQLColumns/SQLPrimaryKeys catalog functions (ODBC-011)
- `b9d165f64` 2026-12-03 Untrack the identity catalog (b8703c305 ignored it but left it tracked)
- `44d5b746d` 2026-12-03 AIF-179: USER SAVE/VERIFY owner-only and path-less; no bootstrap login over the socket or when degraded; gate smoke ctest
- `127633bf5` 2026-12-03 OPEN_ITEMS: OI-050 USER LOGIN no-echo prompt; OI-051 owner-session grading for identity regressions
- `17927ba93` 2026-12-03 Preserve ODBC date, logical and binary double conversions (ODBC-010)
- `f9789f30a` 2026-12-03 Complete read-only diagnostics, types and reparse preparation (ODBC-009)
- `fcafdde33` 2026-12-03 Weekly contract co-change audit (no AI): build_contract_change_audit.py, tests, weekly/ ignore, search-map row
- `970b2d198` 2026-12-03 AIF-177: hand-off 12.6 - exempt the SQLCONTEXT fixture from the write and append gates (docs only)
- `b626d2c91` 2026-12-03 AI onboarding: state why the ASCII rule exists (cross-platform) and name the ascii_normalize.py fixer
- `e2e015de9` 2026-12-03 AI: record GPTbase GPT-to-plugin migration; repo copy kept as documentation (not installed)
- `aacf405d1` 2026-12-03 AIF-177: ruling D7, cross-database lane, Codex/Claude split, ODBC-009 report
- `578a0e811` 2026-12-03 AIF-177: ODBC inspection harness, baseline report and closeout
- `bd2b42d67` 2026-12-03 Standalone SQLsel core and read-only ODBC execute/fetch (ODBC-008)
- `202755005` 2026-12-03 AIF-177: hand-off update - Codex readiness, AIF-178 journal refusal (docs only)
- `0a85d4046` 2026-12-03 AIF-178 WAL stage 0: journal owner lock, memo sync before DBF, RECALL via writeCurrent
- `b8537fa59` 2026-12-02 WAL snapshot stage 0: M3 header-gate and M4 bypass measurements (docs only)
- `ba8a6085a` 2026-12-02 WAL snapshot reads: record owner rulings R-a..R-i, users and roles, fix citations (docs only)
- `0f35465a7` 2026-12-02 AIF-177: refuse DML into a scope held by a failed autocommit
- `ac02c2804` 2026-12-02 Add explicit SQLsel contexts, diagnostics and shared reader locks (ODBC-007)
- `255a04c23` 2026-12-02 Extract shared SQLsel carriers and reproduce autocommit continuation (ODBC-006)
- `b3fe50cd1` 2026-12-02 AIF-177: co-worker notes - rulings D1-D6, VFP tables and 32-bit driver open items (docs only)
- `9c9924096` 2026-12-02 WAL snapshot reads: measurement, design and staged scoping (docs only)
- `cd932536c` 2026-12-01 AIF-177: record owner rulings D1-D5 in SQLsel ODBC hand-off
- `5790188a2` 2026-12-01 AIF-177: SQLsel seam hand-off for the ODBC driver (docs only)
- `7c8925620` 2026-12-01 Add experimental x64 ODBC connection driver and peer-review fixes
- `83afc4490` 2026-12-01 Contract inventory: shareable page in the September design, written daily
- `43bda4973` 2026-12-01 Reports: daily private views for open items + R backlog and the command contract inventory
- `7bfc174ac` 2026-12-01 User manual: card clone (mobile) setup chapter
- `56dbd19c7` 2026-12-01 Track the manualgen workspace-selection contract and MDO-295E/381E/382E packets cited by the MDO skill and DEV-36
- `ad3c03718` 2026-12-01 Track SelfDoc/MDO roles note and manualgen publication README cited by DEV-36 and the skills
- `442ac9320` 2026-12-01 DEV-36: agent skills and recall routing chapter, ANCHOR-AGENT-SKILLS
- `9febd328a` 2026-11-30 AIF-082: register xAIBase, SelfDoc and MDO skills; route Python companions; fix recall scoring
- `c46bf153d` 2026-11-30 BBS and identity regressions use the owner session instead of a passwordless login
- `b8703c305` 2026-11-30 Gitignore the identity catalog: SYSUSER.CRED now holds credential hashes
- `88f62dd5b` 2026-11-30 AIF-169: promote X64NULLASSERT into the curated suite
- `0c098c845` 2026-11-30 AIF-169: promote NULL_INDEX, NULL_CONVERT, NULL_INX, FORMULA_MARKERS
- `a5c14ecc9` 2026-11-30 AIF-169: SORT TO keeps NULL, plus the NULL-lane small items and blank order
- `654d66f7d` 2026-11-30 AIF-169: NULL in an INX key (INDEX ON / REINDEX INX)
- `74eef70f4` 2026-11-29 AIF-169: '?' marker line -- dotted operators, cursor functions, no silent 0

## Method

- FAIL: no `@dottalk.file`; empty owner/status; command file with no `@dottalk.usage`; declared command not in `include/dotref.hpp`; deleted file still cited by a contract document; registry row citing a missing path.
- LIKELY_STALE: usage contract untouched while the code added a quoted keyword literal the contract never mentions, or removed one it still mentions.
- REVIEW: contract untouched on a change of >= threshold body lines; a contract document citing the file not touched in the window; HELP store differs from the file's contract.
- Verdicts read committed content only (`git show`), never the working tree.
- A REVIEW is a prompt, not a defect: many changes do not move the contract.
- Scripts (AIF-181 phase A): REVIEW for a missing or incomplete `@dottalk.file`, or a citing contract document not touched; never FAIL.
