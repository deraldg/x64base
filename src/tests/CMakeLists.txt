# ---- Regression output capture --------------------------------------------
add_executable(dottalkpp_regression_output_capture_test
  ${CMAKE_CURRENT_SOURCE_DIR}/test_regression_output_capture.cpp
  ${CMAKE_SOURCE_DIR}/src/cli/output_router.cpp
)
target_link_libraries(dottalkpp_regression_output_capture_test PRIVATE xbase)
target_include_directories(dottalkpp_regression_output_capture_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_compile_definitions(dottalkpp_regression_output_capture_test PRIVATE NOMINMAX)
target_compile_features(dottalkpp_regression_output_capture_test PRIVATE cxx_std_17)
add_test(NAME dottalkpp_regression_output_capture_test COMMAND dottalkpp_regression_output_capture_test)

# ---- ArcticTalk: a command shows above its answer ---------------------------
find_package(Threads REQUIRED)
add_executable(dottalkpp_arctictalk_output_order_test
  ${CMAKE_CURRENT_SOURCE_DIR}/test_arctictalk_output_order.cpp
  ${CMAKE_SOURCE_DIR}/src/tv/foxtalk_redirect.cpp
  ${CMAKE_SOURCE_DIR}/src/cli/output_router.cpp
)
target_link_libraries(dottalkpp_arctictalk_output_order_test PRIVATE xbase Threads::Threads)
target_include_directories(dottalkpp_arctictalk_output_order_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_compile_definitions(dottalkpp_arctictalk_output_order_test PRIVATE NOMINMAX)
target_compile_features(dottalkpp_arctictalk_output_order_test PRIVATE cxx_std_17)
add_test(NAME dottalkpp_arctictalk_output_order_test COMMAND dottalkpp_arctictalk_output_order_test)

# ---- PDLC / DTV foundation smoke test --------------------------------------
# Canonical DotTalk Value + qualified reference + DataAddress (tuple/PDLC Phase-0).
# Links the isolated dottalk_value lib; proves signed/unsigned exact integers
# (incl. RECNO64 UINT64_MAX), ExactDecimal, reference parse/reject, and address text.
if(TARGET dottalk_value)
  add_executable(dottalkpp_pdlc_foundation_smoke
    ${CMAKE_CURRENT_SOURCE_DIR}/test_pdlc_foundation_smoke.cpp
  )
  target_link_libraries(dottalkpp_pdlc_foundation_smoke PRIVATE dottalk_value)
  target_include_directories(dottalkpp_pdlc_foundation_smoke PRIVATE ${CMAKE_SOURCE_DIR}/include)
  add_test(NAME dottalkpp_pdlc_foundation_smoke COMMAND dottalkpp_pdlc_foundation_smoke)
endif()

# ---- LMDB backend smoke test -----------------------------------------------

if(DOTTALK_WITH_INDEX AND TARGET xindex)
  add_executable(dottalkpp_lmdb_backend_smoke
    ${CMAKE_CURRENT_SOURCE_DIR}/test_lmdb_backend.cpp
  )
  target_link_libraries(dottalkpp_lmdb_backend_smoke PRIVATE xindex)
  target_include_directories(dottalkpp_lmdb_backend_smoke PRIVATE ${CMAKE_SOURCE_DIR}/include)
  add_test(NAME dottalkpp_lmdb_backend_smoke COMMAND dottalkpp_lmdb_backend_smoke)
endif()

# ---- Workspace membership: R6, absent is not a value -----------------------
# Header-only (include/xbase/workspace_membership.hpp is all inline), so this
# links nothing and touches no filesystem. Proves join()/leave() refuse a
# NEGATIVE engine slot -- the value that used to mean both "this area has no
# slot" and "this member entry is free". See ruling D10 sec 2a.
add_executable(dottalkpp_workspace_membership_test
  ${CMAKE_CURRENT_SOURCE_DIR}/test_workspace_membership.cpp
)
target_include_directories(dottalkpp_workspace_membership_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
add_test(NAME dottalkpp_workspace_membership_test COMMAND dottalkpp_workspace_membership_test)

# ---- Relation merge and parse: AIF-078 decision-owed #6 --------------------
# relation_parse.cpp is text in, rows out -- so this compiles those translation
# units directly and links nothing. It deliberately does NOT link
# dottalk_gui_core, which would drag in session.cpp, xbase and memo to test a
# pure function.
#
# R124 (2026-08-24) split the unit: the posture round trip moved to
# src/xbase/relation_wire.cpp so the CLI can reach it too, and what stayed here
# is the GUI's own -- merging into the model, and scraping human CLI text. Both
# halves are still standard-library only, and this target is the reason we know
# that: it has been compiling the unit outside dottalk_gui_core since before the
# move, which is what made the move cheap.
# STALE UNTIL 2026-08-24, corrected here. This said "Two arms PIN known defects
# (the unparsed ` TO ` clause, and the tree that flattens below depth 1) and are
# written to go RED when those are fixed." Both defects WERE fixed, and the arms
# were repointed at the time -- the fixture's own transcript now reads "4a: `ON p
# TO c` splits both sides; 4e: the tree nests instead of flattening onto the
# root", which is the FIXED behaviour asserted, not a defect pinned. Only this
# comment was left describing the old world.
#
# It survived because a comment cannot go red. That is the same shape as the
# setting AIF-123 restored, and the same shape as the ~80% cross-file citation
# rot this project has measured and not yet gated -- a claim that decays without
# ever failing. It was caught by READING THE FIXTURE'S TRANSCRIPT rather than by
# trusting a green suite, which is the only thing that could have caught it.
add_executable(dottalkpp_relation_merge_test
  ${CMAKE_CURRENT_SOURCE_DIR}/test_relation_merge.cpp
  ${CMAKE_SOURCE_DIR}/src/gui/core/relation_parse.cpp
  # R124: the posture round trip moved to xbase, so this fixture compiles that
  # TU as well. It still links NOTHING -- relation_wire.cpp is standard-library
  # only and is filed under src/xbase for reach, not for dependencies.
  ${CMAKE_SOURCE_DIR}/src/xbase/relation_wire.cpp
)
target_compile_features(dottalkpp_relation_merge_test PRIVATE cxx_std_20)
target_include_directories(dottalkpp_relation_merge_test PRIVATE
  ${CMAKE_SOURCE_DIR}/include
  ${CMAKE_SOURCE_DIR}/src
)
add_test(NAME dottalkpp_relation_merge_test COMMAND dottalkpp_relation_merge_test)

# ---- GUI match counter: the fixture the two-counters fix was owed ----------
# Unlike the relation-merge test this one LINKS dottalk_gui_core, because the
# counter under test needs a live Session with real open tables -- which is
# exactly why it drifted from the engine's counter unnoticed. Guarded on the
# target existing, since gui/core is only added under DOTTALK_WITH_GUI or
# DOTTALK_WITH_WX.
#
# It builds its own tables and does NOT skip when data is absent: everything it
# reads, it wrote.
if (TARGET dottalk_gui_core)
  add_executable(dottalkpp_gui_match_count_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_gui_match_count.cpp
  )
  target_compile_features(dottalkpp_gui_match_count_test PRIVATE cxx_std_20)
  target_link_libraries(dottalkpp_gui_match_count_test PRIVATE dottalk_gui_core)
  target_include_directories(dottalkpp_gui_match_count_test PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src
  )
  add_test(NAME dottalkpp_gui_match_count_test COMMAND dottalkpp_gui_match_count_test)
endif()

# ---- AIF-078: GUI areas are real engine-array areas -------------------------
#
# The discriminator for step 2b. Against the pre-2b code -- where
# Session::Impl::Area held a DbArea BY VALUE and so carried _engine_slot == -1
# for life -- workspace::join(h, -1) matched the free-slot sentinel and claimed
# nothing, so member_count reads the baseline and every area reports the same
# local slot. This fixture reads 2 and two DISTINCT slots, and destroys the
# Session to prove ~Area() releases them again.
#
# Gated on dottalk_gui_core like the counter test above it, which is why both
# need .\build.ps1 -WithGui: src/gui/core is behind DOTTALK_WITH_GUI and a
# plain build does not compile it.
if (TARGET dottalk_gui_core)
  add_executable(dottalkpp_gui_area_membership_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_gui_area_membership.cpp
  )
  target_compile_features(dottalkpp_gui_area_membership_test PRIVATE cxx_std_20)
  target_link_libraries(dottalkpp_gui_area_membership_test PRIVATE dottalk_gui_core)
  target_include_directories(dottalkpp_gui_area_membership_test PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src
  )
  add_test(NAME dottalkpp_gui_area_membership_test COMMAND dottalkpp_gui_area_membership_test)
endif()

add_executable(dottalkpp_security_policy_test
  ${CMAKE_CURRENT_SOURCE_DIR}/test_security_policy.cpp
)
target_include_directories(dottalkpp_security_policy_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
add_test(NAME dottalkpp_security_policy_test COMMAND dottalkpp_security_policy_test)

# ---- AIF-120 R146: a derived panel is bound to the AREA ---------------------
#
# Grades the BINDING RULE: re-derive when the area changes, and NOT on a repaint
# of the same area. The second half is the one a naive fix gets wrong -- it would
# resolve a schema per page turn.
#
# IT IS A ctest AND NOT A .dts FOR A MEASURED REASON. SMARTBROWSER is an
# interactive pager and under a script it paints the first page and exits on the
# failed getline, recorded in the probe's own header
# (dottalkpp/data/scripts/buffer_visibility_probe_v3_smartbrowser.dts). So no
# script in this tree can reach OPEN CHILD, and the defect R146 names can be
# neither provoked nor proven fixed from the .dts suite. A spec that cannot fail
# is the INDEX_X64 v2 shape the suite reported as PASS on 2026-09-13.
#
# Header-only and resolver-injected, so it links nothing, opens no table and
# gates on no option: it runs on every build, including a plain one.
add_executable(dottalkpp_area_bound_view_test
  ${CMAKE_CURRENT_SOURCE_DIR}/test_area_bound_view.cpp
)
target_compile_features(dottalkpp_area_bound_view_test PRIVATE cxx_std_20)
target_include_directories(dottalkpp_area_bound_view_test PRIVATE
  ${CMAKE_SOURCE_DIR}/include
  ${CMAKE_SOURCE_DIR}/src/cli
)
add_test(NAME dottalkpp_area_bound_view_test COMMAND dottalkpp_area_bound_view_test)

# ---- X64 record-size hard-guard test (16 MiB ceiling via create_dbf) --------
# If the linker reports unresolved memo/xindex symbols pulled in by create_dbf,
# add those libs here (e.g. PRIVATE xbase memo). The over-ceiling path returns
# before any sidecar/index work, so xbase alone is expected to suffice.
if(TARGET xbase)
  add_executable(dottalkpp_x64_record_limit_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_x64_record_limit.cpp
  )
  target_link_libraries(dottalkpp_x64_record_limit_test PRIVATE xbase)
  target_include_directories(dottalkpp_x64_record_limit_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  add_test(NAME dottalkpp_x64_record_limit_test COMMAND dottalkpp_x64_record_limit_test)
endif()

# ---- x64 native NULL format (AIF-169 P1) -------------------------------------
# Byte-level checks of DESIGN_X64_NATIVE_NULL_V1 sections 3.1-3.4: a table with
# no NULL field carries no trace of the feature; a nullable table's header,
# descriptors, X64M flags and trailing bitmap are where the rule puts them; and
# the reader refuses each tampered word. There is no foreign x64 writer, so the
# expected offsets and bits are computed from the design rule, not decoded.
if(TARGET xbase)
  add_executable(dottalkpp_x64_null_format_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_x64_null_format.cpp
  )
  target_link_libraries(dottalkpp_x64_null_format_test PRIVATE xbase memo)
  target_include_directories(dottalkpp_x64_null_format_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  add_test(NAME dottalkpp_x64_null_format_test COMMAND dottalkpp_x64_null_format_test)
endif()

# DQ-0084 B0 -- x64 native BLOB (type W): CREATE gate and width, the BLOB table
# flag, the slot-kind owner, a Binary object round trip through the record, the
# text refusal, NULL vs empty, and the reader refusals on tampered headers.
# Design: docs/maintenance/X64_BLOB_TYPE_SCOPING_V1.md.
if(TARGET xbase)
  add_executable(dottalkpp_x64_blob_format_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_x64_blob_format.cpp
  )
  target_link_libraries(dottalkpp_x64_blob_format_test PRIVATE xbase memo)
  target_include_directories(dottalkpp_x64_blob_format_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  add_test(NAME dottalkpp_x64_blob_format_test COMMAND dottalkpp_x64_blob_format_test)
endif()

# Columnar C1a (CS-d): the x64 write generation moves once per writing open and
# never on reads; the whole-file helpers PACK/ZAP/WRITEBACK call.
if(TARGET xbase)
  add_executable(dottalkpp_x64_write_generation_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_x64_write_generation.cpp
  )
  target_link_libraries(dottalkpp_x64_write_generation_test PRIVATE xbase memo)
  target_include_directories(dottalkpp_x64_write_generation_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  add_test(NAME dottalkpp_x64_write_generation_test COMMAND dottalkpp_x64_write_generation_test)
endif()

# DQ-0084 B5 -- FIELDMGR MODIFY <field> TYPE W: a binary-flagged x64 memo
# becomes a BLOB in place (bytes, rows and .dtx unchanged), and the refusals.
if(TARGET xbase)
  # fields_mgr.cpp reaches xindex (stale-index warning), and xindex's
  # index_manager calls dottalk::paths::resolve_lmdb_env_for_cdx, which lives
  # in src/common, not in a library. MSVC refused the link without these two
  # (LNK2019, 2026-12-18 PT); GCC happened to drop the unused object.
  add_executable(dottalkpp_x64_blob_convert_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_x64_blob_convert.cpp
    ${CMAKE_SOURCE_DIR}/src/common/path_state.cpp
    ${CMAKE_SOURCE_DIR}/src/common/path_resolver.cpp
  )
  target_compile_features(dottalkpp_x64_blob_convert_test PRIVATE cxx_std_20)
  target_link_libraries(dottalkpp_x64_blob_convert_test PRIVATE xbase memo)
  if(TARGET xindex)
    target_link_libraries(dottalkpp_x64_blob_convert_test PRIVATE xindex)
  endif()
  target_include_directories(dottalkpp_x64_blob_convert_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  add_test(NAME dottalkpp_x64_blob_convert_test COMMAND dottalkpp_x64_blob_convert_test)
endif()

# DQ-0084 B2c -- the dependency-free SHA-256 behind SHA256() (CLI and ODBC
# driver) against the FIPS 180-2 vectors and libsodium, byte for byte.
if(TARGET unofficial-sodium::sodium)
  add_executable(dottalkpp_sha256_crosscheck_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_sha256_crosscheck.cpp
  )
  target_include_directories(dottalkpp_sha256_crosscheck_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  target_compile_features(dottalkpp_sha256_crosscheck_test PRIVATE cxx_std_20)
  target_link_libraries(dottalkpp_sha256_crosscheck_test PRIVATE unofficial-sodium::sodium)
  add_test(NAME dottalkpp_sha256_crosscheck_test COMMAND dottalkpp_sha256_crosscheck_test)
endif()

# AIF-186 endian/dbt-seed: the dBASE DBT seed written by CREATE is checked as
# literal bytes, so a host-order write fails on a big-endian machine.
if(TARGET xbase)
  add_executable(dottalkpp_dbt_seed_bytes_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_dbt_seed_bytes.cpp
  )
  target_link_libraries(dottalkpp_dbt_seed_bytes_test PRIVATE xbase memo)
  target_include_directories(dottalkpp_dbt_seed_bytes_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  add_test(NAME dottalkpp_dbt_seed_bytes_test COMMAND dottalkpp_dbt_seed_bytes_test)
endif()

# ---- RECNO64 boundary test (M4-5: accessors past 2^31) ----------------------
# Fabricates 64-bit cursor/count/length state via DbArea's public setters (no
# giant table) and asserts recno64/recCount64/recLength64 resolve distinct values
# past 2^31 while the legacy recno()/recCount()/recLength() return -1 at overflow.
# DbArea's ctor pulls the memo context, so link memo alongside xbase.
if(TARGET xbase)
  add_executable(dottalkpp_recno64_boundary_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_recno64_boundary.cpp
  )
  target_link_libraries(dottalkpp_recno64_boundary_test PRIVATE xbase memo)
  target_include_directories(dottalkpp_recno64_boundary_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  add_test(NAME dottalkpp_recno64_boundary_test COMMAND dottalkpp_recno64_boundary_test)
endif()

# ---- RECNO64 sparse-file end-to-end test (M4-5: real record past 2^31) -------
# Builds a real x64 table whose record_count is set past 2^31, writes records at
# recno 1 / 2^31+1 / 2^31+2 into a SPARSE file (the ~19 GB gap is a filesystem
# hole), reopens through the engine, and asserts gotoRec64 reads them distinctly.
# Uses create_dbf + full DbArea open/read, so link xbase + memo (add xindex here
# if the linker reports unresolved index symbols from the open path).
if(TARGET xbase)
  add_executable(dottalkpp_recno64_sparse_e2e_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_recno64_sparse_e2e.cpp
  )
  target_link_libraries(dottalkpp_recno64_sparse_e2e_test PRIVATE xbase memo)
  target_include_directories(dottalkpp_recno64_sparse_e2e_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  add_test(NAME dottalkpp_recno64_sparse_e2e_test COMMAND dottalkpp_recno64_sparse_e2e_test)
endif()

# ---- FIELDTYPE M2 codec boundary test (I/B/Y/T binary encode/decode) --------
# Exercises the field-type codec registry directly (no DBF): encodes text into a
# field-width byte region and decodes it back, asserting round-trips and exact
# on-disk encoding at boundaries. Codecs live in xbase.lib; no memo/index needed.
if(TARGET xbase)
  add_executable(dottalkpp_field_codec_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_field_codec.cpp
  )
  target_link_libraries(dottalkpp_field_codec_test PRIVATE xbase)
  target_include_directories(dottalkpp_field_codec_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  add_test(NAME dottalkpp_field_codec_test COMMAND dottalkpp_field_codec_test)
endif()

# ---- DTSCHEMA 4 posture header (2026-12-13, PR 1 of 3) -----------------------
# The shared header parser in include/dottalk/dtschema.hpp: old DTSHEMA 1-3
# spelling still read, DTSCHEMA 4 needs its KIND line, newer/malformed refused.
# Header-only: no library, no I/O.
add_executable(dottalkpp_dtschema_header_test
  ${CMAKE_CURRENT_SOURCE_DIR}/test_dtschema_header.cpp
)
target_include_directories(dottalkpp_dtschema_header_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_compile_features(dottalkpp_dtschema_header_test PRIVATE cxx_std_17)
add_test(NAME dottalkpp_dtschema_header_test COMMAND dottalkpp_dtschema_header_test)

# ---- WORKSPACE_WRITEBACK grading: counts come from the posture --------------
# 12-table and 13-table transcripts pass; short or disagreeing counts fail.
# Header-only: no library, no I/O.
add_executable(dottalkpp_workspace_persistence_grader_test
  ${CMAKE_CURRENT_SOURCE_DIR}/test_workspace_writeback_counts.cpp
)
target_include_directories(dottalkpp_workspace_persistence_grader_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_compile_features(dottalkpp_workspace_persistence_grader_test PRIVATE cxx_std_17)
add_test(NAME dottalkpp_workspace_persistence_grader_test COMMAND dottalkpp_workspace_persistence_grader_test)

# ---- Code pages: tables, the reading rule, the .cpg override (DQ-0243) ------
if(TARGET xbase)
  add_executable(dottalkpp_code_page_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_code_page.cpp
  )
  target_link_libraries(dottalkpp_code_page_test PRIVATE xbase)
  target_include_directories(dottalkpp_code_page_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  add_test(NAME dottalkpp_code_page_test COMMAND dottalkpp_code_page_test)
endif()

# ---- FoxPro/VFP .fpt memo reader (read-only, 2026-12-04) -------------------
# Synthesised .fpt files: text/General/Picture blocks, NULL pointers, the
# width-decides-pointer rule, the trailing-space restore, EOF and block-type
# refusals, and that a read never writes. No DBF, no VFP needed.
if(TARGET xbase)
  add_executable(dottalkpp_fpt_reader_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_fpt_reader.cpp
  )
  target_link_libraries(dottalkpp_fpt_reader_test PRIVATE xbase)
  target_include_directories(dottalkpp_fpt_reader_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  add_test(NAME dottalkpp_fpt_reader_test COMMAND dottalkpp_fpt_reader_test)
endif()

# ---- Cooperative lock handshake: table fence vs record writers ------------
# SQLSEL JOIN uses two table locks as its statement read transaction. The
# underlying protocol must therefore close both publication races: a table
# fence refuses an older foreign record lock, and a record writer refuses a
# foreign table fence. The test writes live-owner sidecars deliberately; this
# reaches contention paths a one-process DotScript cannot manufacture.
if(TARGET xbase)
  add_executable(dottalkpp_lock_protocol_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_lock_protocol.cpp
  )
  target_link_libraries(dottalkpp_lock_protocol_test PRIVATE xbase memo)
  if(WIN32)
    target_link_libraries(dottalkpp_lock_protocol_test PRIVATE advapi32)
  endif()
  target_include_directories(dottalkpp_lock_protocol_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  add_test(NAME dottalkpp_lock_protocol_test COMMAND dottalkpp_lock_protocol_test)
endif()

find_package(Python3 COMPONENTS Interpreter REQUIRED)
if (TARGET dottalkpp)
  add_test(
    NAME dottalkpp_profile_smoke
    COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/profile_smoke.py"
            --exe "$<TARGET_FILE:dottalkpp>"
            --root "${CMAKE_SOURCE_DIR}"
            --index-mode "${DOTTALK_INDEX_MODE}"
            --product "${DOTTALK_PRODUCT}"
  )
  set_tests_properties(dottalkpp_profile_smoke PROPERTIES
    LABELS "profile;runtime;xbase"
  )
endif()

# ---- Trigger hooks smoke (AIF-087 Phase-1 spike: per-DbArea trigger fire) ----
# Fires a C++ callback after a successful index_hooks::apply_replace in
# replaceFieldStored, via a dedicated per-DbArea trigger hook (NOT cursor_hook).
# DbArea's ctor pulls the memo context, so link memo alongside xbase. If the
# linker reports unresolved index_hooks/xindex symbols, add xindex here too.
if(TARGET xbase)
  add_executable(dottalkpp_trigger_hooks_smoke
    ${CMAKE_CURRENT_SOURCE_DIR}/test_trigger_hooks_smoke.cpp
  )
  target_link_libraries(dottalkpp_trigger_hooks_smoke PRIVATE xbase memo)
  target_include_directories(dottalkpp_trigger_hooks_smoke PRIVATE ${CMAKE_SOURCE_DIR}/include)
  add_test(NAME dottalkpp_trigger_hooks_smoke COMMAND dottalkpp_trigger_hooks_smoke)
endif()

# ---- Tracking schema-lint smoke (AIF-086 M1: DBF-native tracking layer) --------
# Header-only lint over portal/tracking_schema.hpp (SYSLANE/SYSRUN/SYSRUNLANE/
# SYSPROOF/SYSTASK): asserts physical names <=10, no duplicate fields, and every
# 64-bit id/epoch field is N(20). No engine or DBF -- needs only the include path.
add_executable(dottalkpp_tracking_schema_test
  ${CMAKE_CURRENT_SOURCE_DIR}/test_tracking_schema.cpp
)
target_include_directories(dottalkpp_tracking_schema_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
add_test(NAME dottalkpp_tracking_schema_test COMMAND dottalkpp_tracking_schema_test)

# ---- RECNO64 gate 3: tuple-stream order-vector capacity (AIF-120 R69) -------
# The order vector is the one place in DbTupleStream where widening has a real
# memory cost, so its width is a DECLARED CAPACITY chosen once -- IIndexBackend's
# shape from RECNO64 M4-4, one layer up. This asserts the narrow backing holds a
# classic table's whole unsigned range, REFUSES a value past its ceiling instead of
# truncating it (the previous path narrowed a 64-bit CDX/LMDB recno to uint32_t
# silently, and 2^32 truncates to 0 -- the engine's own "no current record"), and
# that the wide backing keeps two record numbers past 2^32 distinct.
# Header-only against db_tuple_stream.hpp: no table, no index, no engine link.
add_executable(dottalkpp_tuple_order_capacity_test
  ${CMAKE_CURRENT_SOURCE_DIR}/test_tuple_stream_order_capacity.cpp
)
target_include_directories(dottalkpp_tuple_order_capacity_test PRIVATE
  ${CMAKE_SOURCE_DIR}/include
  ${CMAKE_SOURCE_DIR}/src
  ${CMAKE_SOURCE_DIR}/src/cli
)
add_test(NAME dottalkpp_tuple_order_capacity_test
         COMMAND dottalkpp_tuple_order_capacity_test)

# ---- IN FREE allocator test (AIF-078 slot lane, step 1) ---------------------
# THE FIRST FIXTURE THE FREE-SLOT POLICY HAS EVER HAD. It was a `static` inside
# cmd_use.cpp that fetched shell_engine() and the process-global membership
# table, so nothing could call it; step 1 lifted it into workarea_util and made
# the engine, the table and the handle parameters. The discriminating arm is the
# workspace-SCOPED placement: a naive lowest-free sweep and this policy return
# different slots (2 vs 7), so the arm fails if the scoping is ever lost.
#
# Compiles the three CLI translation units it needs rather than linking the
# shell: workarea_util (the policy), workareas (its array access), and
# workareas_engine_bridge (the real forwarding indirection). The test itself
# supplies the two symbols the shell would -- shell_engine(), deliberately null,
# and an inert cmdout::print_line -- which is why the CLI's output layer
# (OutputRouter/doc/helpdata) is NOT dragged in for a path no arm reaches.
if(TARGET xbase)
  add_executable(dottalkpp_area_alloc_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_area_alloc.cpp
    ${CMAKE_SOURCE_DIR}/src/cli/workarea_util.cpp
    ${CMAKE_SOURCE_DIR}/src/cli/workareas.cpp
    ${CMAKE_SOURCE_DIR}/src/cli/workareas_engine_bridge.cpp
    # R131 (2026-08-29): workarea_util.cpp gained workspace_roots_apply_to_slots,
    # which calls dottalk::paths::get_slot/set_slot -- defined in path_state.cpp.
    # This target compiles workarea_util.cpp directly and links only xbase+memo,
    # so it went to LNK2019 the first time anything built ALL the targets. The
    # GUI closure already pairs these two files (gui/uidef/CMakeLists.txt); this
    # is the one place the pairing was missing. path_state.cpp is self-contained
    # (its own header plus std), so it drags nothing else in.
    ${CMAKE_SOURCE_DIR}/src/common/path_state.cpp
  )
  target_link_libraries(dottalkpp_area_alloc_test PRIVATE xbase memo)
  target_include_directories(dottalkpp_area_alloc_test PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/src/cli
  )
  add_test(NAME dottalkpp_area_alloc_test COMMAND dottalkpp_area_alloc_test)
endif()

# ---- VFP _NullFlags bit assignment, the R1 guard (AIF-091 M1) ----------------
# The M1 design named the bit-assignment order as its one open ambiguity and said
# "do not ship M1 on the assumption alone". The assumption was BACKWARDS: Microsoft's
# VFP 9 chapter 9 states that for a field which is both nullable and Varchar/Varbinary
# the LOWER bit is the "full" status and the HIGHER bit is the null status. This test
# is what keeps the corrected order from drifting back.
#
# IT ASSERTS HAND-COMPUTED BYTES, NOT A ROUND TRIP, and that is deliberate: a
# create-then-read proof would only show our encoder and our decoder agreeing with
# each other -- which they do just as happily with the order inverted. Every
# expectation is derived from the documentation so a human can check it against the
# documentation.
#
# This block used to add "there is no VFP fixture with a nullable field anywhere in
# this tree (21 VFP tables measured 2026-09-04)". Both halves were wrong: the sweep
# globbed *.dbf and missed the .SCX/.VCX tables VFP also writes (see 7a46a4a01), and
# a nullable fixture was authored in VFP later the same day. It is graded by
# dottalkpp_vfp_nullfix_r1a_test below, which AGREED with the hand-computed bytes.
#
# Header-only against xbase/vfp_null_bits.hpp: no table, no index, no engine link.
add_executable(dottalkpp_vfp_null_bits_test
  ${CMAKE_CURRENT_SOURCE_DIR}/test_vfp_null_bits.cpp
)
target_include_directories(dottalkpp_vfp_null_bits_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
add_test(NAME dottalkpp_vfp_null_bits_test COMMAND dottalkpp_vfp_null_bits_test)

# ---- VFP/x64 field descriptor flags byte (AIF-091 M1) ------------------------
# `VfpField::flags` sat at byte 23 -- the autoincrement STEP value -- while the
# format puts field flags at byte 18. The struct was a dBASE III descriptor wearing
# a VFP name, so nullable and binary have never been decoded correctly, and nothing
# noticed because every VFP- and x64-flavor table in the tree carries zero at BOTH
# bytes: the wrong byte and the right byte agree on all existing data.
#
# The decoy case is the discriminator -- 0x02 at byte 18 and 0x04 at byte 23 give
# opposite readings under the two layouts. Links xbase for the generated build
# vectors that xbase.hpp pulls in.
if(TARGET xbase)
  add_executable(dottalkpp_vfp_field_descriptor_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_vfp_field_descriptor.cpp
  )
  target_link_libraries(dottalkpp_vfp_field_descriptor_test PRIVATE xbase memo)
  target_include_directories(dottalkpp_vfp_field_descriptor_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  add_test(NAME dottalkpp_vfp_field_descriptor_test COMMAND dottalkpp_vfp_field_descriptor_test)
endif()

# ---- VFP field flags read from files Visual FoxPro wrote (AIF-091 M1) --------
# Every other test in this lane grades the decoder against byte tables computed by
# hand. Necessary, not sufficient: until 2026-09-04 dbf_create.cpp held its OWN
# declaration of the field subrecord with the SAME wrong layout as the reader, so
# the writer put flags at byte 23 and the reader took them from 23 and agreed
# perfectly. A create-then-read round trip cannot tell that from correct.
#
# These fixtures are .SCX/.VCX -- VFP forms and class libraries, which are
# DBF-format tables authored by Visual FoxPro and NOT named `.dbf`. That naming is
# why the first sweep of this tree missed them and wrongly reported that byte 18
# and byte 23 agree everywhere. OBJCODE carries 0x04 (binary) at byte 18 and 0x00
# at byte 23, so this test goes red under the old layout on a file we did not write.
#
# VFP_FIXTURE_ROOT is passed rather than discovered: a test that hunts for its own
# fixtures can quietly find none and pass. Missing fixture is a FAILURE here.
if(TARGET xbase)
  add_executable(dottalkpp_vfp_real_fixture_flags_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_vfp_real_fixture_flags.cpp
  )
  target_link_libraries(dottalkpp_vfp_real_fixture_flags_test PRIVATE xbase memo)
  target_include_directories(dottalkpp_vfp_real_fixture_flags_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  target_compile_definitions(dottalkpp_vfp_real_fixture_flags_test
    PRIVATE VFP_FIXTURE_ROOT="${CMAKE_SOURCE_DIR}/tools/vfp")
  add_test(NAME dottalkpp_vfp_real_fixture_flags_test COMMAND dottalkpp_vfp_real_fixture_flags_test)
endif()

# ---- _NullFlags partition and the offset hazard (AIF-091 M1) -----------------
# DbArea::fieldByteOffset_() accumulates field lengths and ignores the descriptor
# `displacement`, so removing a field shifts everything after it. Only a TRAILING
# system field can be partitioned out safely; a system field anywhere else makes
# partitionTrailingSystemField() decline and report, which case (3) proves.
#
# Descriptors are BUILT here rather than read from a file: no tracked table
# carries 0x01 at byte 18, because no writer has ever set it. What is under test
# is our partition arithmetic, not our reading of someone else's format -- the
# real-file evidence lives in dottalkpp_vfp_real_fixture_flags_test.
if(TARGET xbase)
  add_executable(dottalkpp_vfp_null_partition_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_vfp_null_partition.cpp
  )
  target_link_libraries(dottalkpp_vfp_null_partition_test PRIVATE xbase memo)
  target_include_directories(dottalkpp_vfp_null_partition_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  add_test(NAME dottalkpp_vfp_null_partition_test COMMAND dottalkpp_vfp_null_partition_test)
endif()

# ---- R1a: the bit assignment read out of a VFP-authored file (AIF-091 M1) ----
# dottalkpp_vfp_null_bits_test grades the bit order against bytes computed BY HAND
# from Microsoft's sentence, and its own header says that is not proof against a
# real file. tools/vfp/fixtures/nullfix.DBF is the real file: created inside Visual
# FoxPro 9 on 2026-09-04 by tools/vfp/make_nullfix.prg, with a Varchar field that is
# also nullable -- the only shape where the two-bit order can be observed at all.
#
# It came back 0x02 / 0x0F / 0x08, which are three of the bytes Arrangement A had
# already computed. Row 2 is the load-bearing one: both Varchar fields carry a
# length byte there and both their bits are SET, which is what rules out "the bit
# is set when the field is full".
#
# Header-only. The file is parsed by hand rather than through the loader because
# what is under test is the format claim, not our reading of it.
if(EXISTS "${CMAKE_SOURCE_DIR}/tools/vfp/fixtures/nullfix.DBF")
  add_executable(dottalkpp_vfp_nullfix_r1a_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_vfp_nullfix_r1a.cpp
  )
  target_include_directories(dottalkpp_vfp_nullfix_r1a_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  target_compile_definitions(dottalkpp_vfp_nullfix_r1a_test
    PRIVATE VFP_FIXTURE_ROOT="${CMAKE_SOURCE_DIR}/tools/vfp")
  add_test(NAME dottalkpp_vfp_nullfix_r1a_test COMMAND dottalkpp_vfp_nullfix_r1a_test)
else()
  message(FATAL_ERROR
    "AIF-091 R1a fixture missing: tools/vfp/fixtures/nullfix.DBF. It is tracked; "
    "rebuild it with tools/vfp/make_nullfix.prg inside Visual FoxPro 9 if it was lost. "
    "This is a configure FAILURE and not a skip on purpose -- a lane whose only "
    "real-file proof can silently vanish has no real-file proof.")
endif()

# ---- per-row null decode through a real open (AIF-091 M1) -------------------
# Everything else in this lane stops at the field descriptors. This goes through
# DbArea::open() -> gotoRec() -> fieldIsNullFromBuffer(), which is the path a
# consumer takes, and is the "getters" half of the section-6 accept gate.
#
# IT OPENS A COPY. DbArea::open() uses ios::in|ios::out and fixtures here are
# report-only; a test that opened nullfix.DBF writable would leave the lane's only
# real-file evidence one stray write from being evidence of nothing, silently.
#
# Its expectations are transcribed from make_nullfix.prg -- the statements that
# told VFP which cells to null -- and NOT derived from the _NullFlags bytes.
# Deriving them from the bytes would make the test agree with the decoder by
# construction, which is the closed loop this whole lane exists to correct.
if(TARGET xbase)
  add_executable(dottalkpp_vfp_null_rowdecode_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_vfp_null_rowdecode.cpp
  )
  target_link_libraries(dottalkpp_vfp_null_rowdecode_test PRIVATE xbase memo)
  target_include_directories(dottalkpp_vfp_null_rowdecode_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  target_compile_definitions(dottalkpp_vfp_null_rowdecode_test
    PRIVATE VFP_FIXTURE_ROOT="${CMAKE_SOURCE_DIR}/tools/vfp")
  add_test(NAME dottalkpp_vfp_null_rowdecode_test COMMAND dottalkpp_vfp_null_rowdecode_test)
endif()

# ---- does a write preserve the row's null bitmap? (AIF-091 M1) --------------
# storeFieldsToBuffer() space-fills the whole record and then re-encodes one field
# per entry in `_fields`. Since fbd7e5ee5 the `_NullFlags` column is NOT in
# `_fields` -- the partition removed it -- and nothing writes its bytes back, so a
# write leaves the bitmap as 0x20: every null becomes not-null and every short
# Varchar claims to be full.
#
# The record keeps its length, its field values and its deleted flag. Only the
# nulls are gone. That is the AIF-110 shape exactly, whose spec says it in one
# line: a test that asserts SHAPE passes green on a blanked table.
#
# No existing write test could see this, because every write test in this project
# runs on tables THIS ENGINE created and this engine cannot yet create a nullable
# table. The fixture is the only nullable table in the tree.
#
# It writes to a COPY. The fixture is never opened writable.
if(TARGET xbase)
  add_executable(dottalkpp_vfp_null_write_guard_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_vfp_null_write_preserves_bitmap.cpp
  )
  target_link_libraries(dottalkpp_vfp_null_write_guard_test PRIVATE xbase memo)
  target_include_directories(dottalkpp_vfp_null_write_guard_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  target_compile_definitions(dottalkpp_vfp_null_write_guard_test
    PRIVATE VFP_FIXTURE_ROOT="${CMAKE_SOURCE_DIR}/tools/vfp")
  add_test(NAME dottalkpp_vfp_null_write_guard_test COMMAND dottalkpp_vfp_null_write_guard_test)
endif()

# ---- Varchar read/write behaviour, measured before it is changed (AIF-091) --
# The 6a10c9353 finding: read-without-create format features are invisible to
# every write test, and `V` is next in line for that hole. The mitigation named
# there was to ask what the WRITE path does with a feature BEFORE adding read
# support for it. This is that question.
#
# Every expectation is a FORMAT CONTRACT, not a description of current behaviour,
# so its reds name defects instead of pinning them in place. Expected to fail when
# first added; it is the specification for the Varchar work, not a guard on it.
#
# The load-bearing case is the NO-OP WRITE. If that is byte-clean today only
# because an unaware read and an unaware write cancel out, then landing read
# trimming ALONE introduces a corruption that does not currently exist -- and the
# read fix and the write fix have to land together.
if(TARGET xbase)
  add_executable(dottalkpp_vfp_varchar_roundtrip_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_vfp_varchar_roundtrip.cpp
  )
  target_link_libraries(dottalkpp_vfp_varchar_roundtrip_test PRIVATE xbase memo)
  target_include_directories(dottalkpp_vfp_varchar_roundtrip_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  target_compile_definitions(dottalkpp_vfp_varchar_roundtrip_test
    PRIVATE VFP_FIXTURE_ROOT="${CMAKE_SOURCE_DIR}/tools/vfp")
  add_test(NAME dottalkpp_vfp_varchar_roundtrip_test COMMAND dottalkpp_vfp_varchar_roundtrip_test)
endif()

# ---- The journal version gate (AIF-160 / AIF-061) ---------------------------
# recover_table_buffer_journal() never read the "TBJ<n>" header it has always
# written: it scanned for a 'C' marker, replayed I/U/D, and skipped every other
# line with no default branch. A log from a newer build would be HALF replayed
# -- its commit marker honoured, its unknown records dropped in silence. For the
# memo records AIF-061 designed, that leaves recovered rows pointing at memo
# objects the store was never told to write.
#
# The gate must exist BEFORE TBJ2 does, or the fleet already holds binaries that
# half-replay; this target is what keeps it honest.
#
# Compiles src/cli/table_state.cpp directly rather than linking the shell, the
# pattern dottalkpp_area_alloc_test established. table_state.cpp includes its
# own header, the standard library, xbase.hpp, xbase/durable.hpp, path_state
# and group_log -- all of which are themselves self-contained, so this target
# still drags in nothing that needs the CLI's output layer. That list has grown
# twice and is spelled out here rather than summarised, because "includes only
# its own header" is the kind of sentence that stops being true without anyone
# editing it.
if(TARGET xbase)
  add_executable(dottalkpp_journal_version_gate_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_journal_version_gate.cpp
    ${CMAKE_SOURCE_DIR}/src/cli/table_state.cpp
    ${CMAKE_SOURCE_DIR}/src/cli/table_row_locks.cpp
    # AIF-160: table_state.cpp now asks dottalk::paths::get_slot(SYS) whether a
    # table is engine state, and the test sets that slot. path_state.cpp is
    # self-contained (its own header plus std), so it drags nothing else in --
    # the same pairing dottalkpp_area_alloc_test records, added UP FRONT rather
    # than after the LNK2019 that comment was written about.
    ${CMAKE_SOURCE_DIR}/src/common/path_state.cpp
    # AIF-160, TBJ2: recovery now ASKS THE GROUP LOG whether a prepared member
    # committed, so this target compiles group_log.cpp for the same reason it
    # compiles the other two. The dependency runs one way -- the reader calls
    # is_committed, and is_committed opens the catalog with a bare DbArea --
    # and recovery is driven from cmd_use rather than from DbArea::open, so
    # nothing re-enters. dottalkpp_group_log_test already compiles this exact
    # trio; this target is now the second of the pair.
    ${CMAKE_SOURCE_DIR}/src/cli/group_log.cpp
    # AIF-177, WM-11: journal replay now mints a SQL-inserted row's keys as
    # APPEND does, through row_key_plan.cpp, which reads the unique registry.
    ${CMAKE_SOURCE_DIR}/src/cli/row_key_plan.cpp
    # Shared APPEND key diagnostics use the shell-free catalog router.
    ${CMAKE_SOURCE_DIR}/src/cli/table_core_output.cpp
    ${CMAKE_SOURCE_DIR}/src/help/helpdata_messages.cpp
    ${CMAKE_SOURCE_DIR}/src/cli/unique_registry.cpp
    # AIF-184 P4: unique_registry.cpp asks the table's database for its
    # UNIQUE fields (rules::unique_fields_for_area, rule_catalog.cpp).
    ${CMAKE_SOURCE_DIR}/src/cli/rule_catalog.cpp
  )
  target_link_libraries(dottalkpp_journal_version_gate_test PRIVATE xbase memo)
  target_include_directories(dottalkpp_journal_version_gate_test PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/src/cli
  )
  add_test(NAME dottalkpp_journal_version_gate_test
           COMMAND dottalkpp_journal_version_gate_test)

  # Recovery puts each new row of a killed COMMIT in the table once (TBJ5).
  # The same sources as the test above, taken from it so there is one list.
  get_target_property(_journal_sources dottalkpp_journal_version_gate_test SOURCES)
  list(FILTER _journal_sources EXCLUDE REGEX "test_journal_version_gate\\.cpp$")
  add_executable(dottalkpp_journal_insert_once_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_journal_insert_once.cpp ${_journal_sources})
  target_link_libraries(dottalkpp_journal_insert_once_test PRIVATE xbase memo)
  target_include_directories(dottalkpp_journal_insert_once_test PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/src/cli
  )
  add_test(NAME dottalkpp_journal_insert_once_test
           COMMAND dottalkpp_journal_insert_once_test)
endif()

# ---- The multi-area commit group log (AIF-160) ------------------------------
# One row in this catalog is the instant a group of tables becomes true. It is
# graded before anything depends on it, and three of its arms are the mechanism
# rather than formalities: presumed abort (an unknown key must read NOT
# committed, because there is no abort row); a lookup must not MINT the catalog
# it is asking (recovery asks this question on a machine that may have just
# crashed, and an empty catalog answers "not committed" to everything); and the
# catalog must be recognised as engine state, which is what keeps it out of the
# table buffer and out of journal recovery.
#
# Compiles the two CLI translation units it needs plus path_state, the pattern
# dottalkpp_area_alloc_test established -- table_state for is_engine_state_file,
# path_state because both it and group_log read the SYS slot.
if(TARGET xbase)
  add_executable(dottalkpp_group_log_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_group_log.cpp
    ${CMAKE_SOURCE_DIR}/src/cli/group_log.cpp
    ${CMAKE_SOURCE_DIR}/src/cli/table_state.cpp
    ${CMAKE_SOURCE_DIR}/src/cli/table_row_locks.cpp
    ${CMAKE_SOURCE_DIR}/src/common/path_state.cpp
    # AIF-177, WM-11: table_state.cpp mints keys on replay (row_key_plan.cpp).
    ${CMAKE_SOURCE_DIR}/src/cli/row_key_plan.cpp
    # Shared APPEND key diagnostics use the shell-free catalog router.
    ${CMAKE_SOURCE_DIR}/src/cli/table_core_output.cpp
    ${CMAKE_SOURCE_DIR}/src/help/helpdata_messages.cpp
    ${CMAKE_SOURCE_DIR}/src/cli/unique_registry.cpp
    # AIF-184 P4: unique_registry.cpp asks the table's database for its
    # UNIQUE fields (rules::unique_fields_for_area, rule_catalog.cpp).
    ${CMAKE_SOURCE_DIR}/src/cli/rule_catalog.cpp
  )
  target_link_libraries(dottalkpp_group_log_test PRIVATE xbase memo)
  target_include_directories(dottalkpp_group_log_test PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/src/cli
  )
  add_test(NAME dottalkpp_group_log_test COMMAND dottalkpp_group_log_test)
endif()

# ---- CREATE for nullable / Varchar columns (AIF-091 M2) ---------------------
# THE EXPECTED VALUES ARE NOT IN THIS TEST. They are read out of
# tools/vfp/fixtures/nullfix.DBF, which Visual FoxPro 9 wrote, and our CREATE is
# asked to emit the same structure for the same schema.
#
# That inversion is the whole point. Every other way of proving a writer here
# reads its output back through our own loader, and this lane exists because
# dbf_create.cpp and the reader shared a wrong field-flags offset for years while
# exactly that test stayed green. VFP is the authority; where we differ, we are
# wrong.
#
# The control arm matters as much as the comparison: a table with nothing
# nullable and nothing variable must gain NO hidden column and must NOT be bumped
# to 0x32. Without it, a writer that appended a bitmap to every table it made
# would pass every other check in the file.
if(TARGET xbase)
  add_executable(dottalkpp_vfp_create_nullable_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_vfp_create_nullable.cpp
  )
  target_link_libraries(dottalkpp_vfp_create_nullable_test PRIVATE xbase memo)
  target_include_directories(dottalkpp_vfp_create_nullable_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  target_compile_definitions(dottalkpp_vfp_create_nullable_test
    PRIVATE VFP_FIXTURE_ROOT="${CMAKE_SOURCE_DIR}/tools/vfp")
  add_test(NAME dottalkpp_vfp_create_nullable_test COMMAND dottalkpp_vfp_create_nullable_test)
endif()

# ---- Visual FoxPro wrote into a table OUR CREATE made (AIF-091 M2) ----------
# THE THIRD DIRECTION, and the only one that is not a closed loop.
#
#   we write -> we read     our encoder agreeing with our decoder. This is how
#                           dbf_create.cpp and the reader shared a wrong
#                           field-flags offset for years, green the whole time.
#   VFP -> we read          nullfix.DBF. Real, but a schema VFP designed.
#   OUR CREATE -> VFP wrote a row -> we read     THIS TEST.
#
# On 2026-09-05 Visual FoxPro 9 opened nullnew.dbf -- built by our CREATE, filled
# by our APPEND/REPLACE -- and appended a record with a .NULL. numeric and a short
# Varchar (tools/vfp/read_created.prg section S4). It raised no errors. The
# resulting file is preserved as tools/vfp/fixtures/nullwrote.DBF and is
# REPORT-ONLY EVIDENCE; nullnew.dbf remains the regenerable scratch path.
#
# If our `_NullFlags` column sat at the wrong displacement, or carried the wrong
# descriptor flags, or if assign_null_bits() ordered the bits differently from
# VFP, that row would have landed somewhere we do not look -- and neither of the
# other two directions could see it.
#
# The fixture is guarded rather than assumed: a missing evidence file is a
# CONFIGURE-TIME message here and a FAILURE inside the test, never a silent skip.
if(TARGET xbase)
  if(EXISTS "${CMAKE_SOURCE_DIR}/tools/vfp/fixtures/nullwrote.DBF")
    add_executable(dottalkpp_vfp_foreign_write_test
      ${CMAKE_CURRENT_SOURCE_DIR}/test_vfp_foreign_write.cpp
    )
    target_link_libraries(dottalkpp_vfp_foreign_write_test PRIVATE xbase memo)
    target_include_directories(dottalkpp_vfp_foreign_write_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
    target_compile_definitions(dottalkpp_vfp_foreign_write_test
      PRIVATE VFP_FIXTURE_ROOT="${CMAKE_SOURCE_DIR}/tools/vfp")
    add_test(NAME dottalkpp_vfp_foreign_write_test COMMAND dottalkpp_vfp_foreign_write_test)
  else()
    message(STATUS
      "AIF-091 M2 foreign-write fixture missing: tools/vfp/fixtures/nullwrote.DBF. "
      "It is tracked. It is NOT regenerated by rerunning read_created.prg alone -- "
      "see the provenance note in src/tests/test_vfp_foreign_write.cpp. "
      "dottalkpp_vfp_foreign_write_test is not built.")
  endif()
endif()

# ---- set-to-null (AIF-091) --------------------------------------------------
# THE EXPECTED BYTES ARE NOT IN THE TEST. It nulls a field with our engine and
# compares the result to the bytes Visual FoxPro wrote for a row already in that
# state -- nullfix.DBF row 4 has a null numeric and row 5 a null Varchar, so the
# fixture carries its own answer key.
#
# That inversion is the point. A create-then-read test of set-to-null proves our
# encoder agrees with our decoder, which is exactly how dbf_create.cpp and the
# reader shared a wrong field-flags offset for years while staying green.
#
# Each arm starts from a PRISTINE copy: arm B's expected bitmap is only correct
# while ID is not null, so sharing one copy between arms would silently turn a
# VFP-written expectation into a number this suite made up -- and still pass.
if(TARGET xbase)
  if(EXISTS "${CMAKE_SOURCE_DIR}/tools/vfp/fixtures/nullfix.DBF")
    add_executable(dottalkpp_vfp_set_null_test
      ${CMAKE_CURRENT_SOURCE_DIR}/test_vfp_set_null.cpp
    )
    target_link_libraries(dottalkpp_vfp_set_null_test PRIVATE xbase memo)
    target_include_directories(dottalkpp_vfp_set_null_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
    target_compile_definitions(dottalkpp_vfp_set_null_test
      PRIVATE VFP_FIXTURE_ROOT="${CMAKE_SOURCE_DIR}/tools/vfp")
    add_test(NAME dottalkpp_vfp_set_null_test COMMAND dottalkpp_vfp_set_null_test)
  else()
    message(STATUS
      "AIF-091 set-to-null fixture missing: tools/vfp/fixtures/nullfix.DBF. "
      "It is tracked; rebuild it with tools/vfp/make_nullfix.prg inside Visual "
      "FoxPro 9 if it was lost. dottalkpp_vfp_set_null_test is not built.")
  endif()
endif()

# ---- DDict catalog directory: chosen by name, not by working directory -----
# Measured 2026-09-18: catalog_candidates() never named dottalkpp/data/datadict.
# The Workbench's DDict panel found it only because the launcher pushes cwd to
# dottalkpp/data; from the repo root the winner was the nested mirror
# dottalkpp/data/datadict/datadict instead. Both catalogs are byte-identical
# today, so nothing looked wrong, and nothing would have until one was rebuilt.
#
# Compiles the two translation units it exercises rather than linking a target:
# ddict_catalog_paths.cpp is filesystem-only and ddict_read_helpers.cpp is the
# string helper it calls. No engine library, no fixture, no repo file touched --
# the test builds its own tree under temp_directory_path().
add_executable(dottalkpp_ddict_catalog_dir_test
  ${CMAKE_CURRENT_SOURCE_DIR}/test_ddict_catalog_dir.cpp
  ${CMAKE_SOURCE_DIR}/src/datadict/ddict_catalog_paths.cpp
  ${CMAKE_SOURCE_DIR}/src/datadict/ddict_read_helpers.cpp
)
target_compile_features(dottalkpp_ddict_catalog_dir_test PRIVATE cxx_std_20)
target_include_directories(dottalkpp_ddict_catalog_dir_test PRIVATE
  ${CMAKE_SOURCE_DIR}/include)
add_test(NAME dottalkpp_ddict_catalog_dir_test COMMAND dottalkpp_ddict_catalog_dir_test)

# DDICT read view: native x64base-created long-name fixtures and read-only DTX.
add_executable(dottalkpp_ddict_catalog_view_test
  test_ddict_catalog_view.cpp
  ${CMAKE_SOURCE_DIR}/src/help/helpdata_messages.cpp
  ${CMAKE_SOURCE_DIR}/src/cli/cmd_ddict.cpp
  ${CMAKE_SOURCE_DIR}/src/cli/command_output.cpp
  ${CMAKE_SOURCE_DIR}/src/cli/command_catalog.cpp
  ${CMAKE_SOURCE_DIR}/src/cli/output_router.cpp
  ${CMAKE_SOURCE_DIR}/src/datadict/ddict_catalog_paths.cpp
  ${CMAKE_SOURCE_DIR}/src/datadict/ddict_callsite_bridge.cpp
  ${CMAKE_SOURCE_DIR}/src/datadict/ddict_catalog_resolver.cpp
  ${CMAKE_SOURCE_DIR}/src/datadict/ddict_catalog_view.cpp
  ${CMAKE_SOURCE_DIR}/src/datadict/ddict_dbf_reader.cpp
  ${CMAKE_SOURCE_DIR}/src/datadict/ddict_object_resolver.cpp
  ${CMAKE_SOURCE_DIR}/src/datadict/ddict_read_helpers.cpp
  # cmd_ddict.cpp's DIFF / ANOMALIES / FROM read the metadata model (M4a moved
  # it here from gui/uidef; DQ-0162).
  ${CMAKE_SOURCE_DIR}/src/datadict/ddict_schema_model.cpp
  # cmd_ddict.cpp's scope_from_folder calls dottalk::paths::get_slot.
  ${CMAKE_SOURCE_DIR}/src/common/path_state.cpp
)
target_compile_features(dottalkpp_ddict_catalog_view_test PRIVATE cxx_std_20)
# cmd_ddict.cpp and ddict_schema_model.cpp include nlohmann/json.hpp; MSVC
# finds it only through the vcpkg target (Linux had it in /usr/include).
target_link_libraries(dottalkpp_ddict_catalog_view_test PRIVATE xbase memo nlohmann_json::nlohmann_json)
target_include_directories(dottalkpp_ddict_catalog_view_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(dottalkpp_ddict_catalog_view_test PRIVATE
  DDICT_TEST_ROOT="${CMAKE_BINARY_DIR}/ddict-dogfood")
add_test(NAME dottalkpp_ddict_catalog_view_test COMMAND dottalkpp_ddict_catalog_view_test)

# ---- Workspace catalog nesting order: PARENT_ID, never PREV_ID -------------
# WORKSPACES.dbf carries two edges -- PARENT_ID/TREE_DEPTH for containment and
# PREV_ID/SUPERSEDED for retirement -- and cmd_workspace.cpp writes both while
# nothing in this tree ever walked either. Walk the wrong one and the catalog
# renders as a tree built out of its own history.
#
# Header-only, so this links nothing and touches no filesystem. It runs on any
# build.
add_executable(dottalkpp_workspace_catalog_order_test
  ${CMAKE_CURRENT_SOURCE_DIR}/test_workspace_catalog_order.cpp
)
target_compile_features(dottalkpp_workspace_catalog_order_test PRIVATE cxx_std_20)
target_include_directories(dottalkpp_workspace_catalog_order_test PRIVATE
  ${CMAKE_SOURCE_DIR}/include)
add_test(NAME dottalkpp_workspace_catalog_order_test
         COMMAND dottalkpp_workspace_catalog_order_test)

# ---- HELP namespace and predicate-shortcut precedence ---------------------
# An explicit catalog namespace must win over the bare HELP PREDICATES
# convenience spelling. Header-only: no runtime or filesystem dependency.
add_executable(dottalkpp_help_router_test
  ${CMAKE_CURRENT_SOURCE_DIR}/test_help_router.cpp
)
target_compile_features(dottalkpp_help_router_test PRIVATE cxx_std_20)
target_include_directories(dottalkpp_help_router_test PRIVATE
  ${CMAKE_SOURCE_DIR}/src)
add_test(NAME dottalkpp_help_router_test COMMAND dottalkpp_help_router_test)

# ---- BBS READ view: THREAD title filter and author names -------------------
# Runs against a throwaway BBS store in the temp directory, never the live
# data/metadata/bbs, so it is safe while dottalk_bbsd serves. Same source set as
# the daemon (the top-level _bbsd_* globs), because bbs_store.cpp needs identity.
if(TARGET dottalk_bbsd)
  add_executable(dottalkpp_bbs_read_view_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_bbs_read_view.cpp
    ${_bbsd_identity} ${_bbsd_bbs} ${_bbsd_sec} ${_bbsd_self} ${_bbsd_cdx}
    ${CMAKE_SOURCE_DIR}/src/common/path_state.cpp
    ${CMAKE_SOURCE_DIR}/src/common/path_resolver.cpp)
  target_include_directories(dottalkpp_bbs_read_view_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  target_compile_features(dottalkpp_bbs_read_view_test PRIVATE cxx_std_20)
  target_link_libraries(dottalkpp_bbs_read_view_test PRIVATE
    xbase memo dottalk_inx_payload
    nlohmann_json::nlohmann_json unofficial-sodium::sodium)
  if(WIN32)
    target_link_libraries(dottalkpp_bbs_read_view_test PRIVATE ws2_32)
  endif()
  add_test(NAME dottalkpp_bbs_read_view_test COMMAND dottalkpp_bbs_read_view_test)
endif()

# ---- The build script's test-target list: DERIVED, not enumerated ----------
# Written last, deliberately, so it sees every target this directory created.
#
# WHY IT EXISTS. build.ps1 named src/tests targets BY HAND. On 2026-08-23 that
# list had four entries while ctest ran seventeen, and the other thirteen
# binaries were whatever an earlier full build had left on disk. On 2026-09-11
# it happened again and worse: ctest reported dottalkpp_group_log_test Passed
# from a binary compiled before eleven of that test's markers existed. The
# suite was green because it had not RUN the test that was written that
# morning. build.ps1 recorded this gap in a comment on 2026-08-23 and left it
# for a decision. This is the decision.
#
# WHY NOT THE TWO OPTIONS THAT COMMENT REJECTED. It was right to reject both.
# ALL_BUILD would build dottalk_wb_next, which was deliberately excluded (that
# target was retired 2026-12-18 PT; the other objections below still stand).
# A hand-maintained list is the thing that failed, twice, and it fails
# SILENTLY -- the omitted target does not error, it reports the last answer it
# knew. That is the same shape as a file:line baseline going stale, and the
# same shape as a comment that cannot go red.
#
# THE THIRD OPTION. This directory already knows the answer. It does not need
# to be told which targets exist here; it CREATED them, conditions and all --
# the GUI-gated pair, the two that skip when a VFP fixture is missing, the
# ones behind TARGET xbase. BUILDSYSTEM_TARGETS is that knowledge, and writing
# it down costs one edit here and none per test. Adding a test now adds it to
# the build by existing.
#
# EXECUTABLE ONLY. BUILDSYSTEM_TARGETS also reports UTILITY and INTERFACE
# targets, which are not things `cmake --build --target` should be handed.
# TYPE is read per target rather than assumed from the name.
#
# IT LIVES IN THE BUILD DIRECTORY because it is REGENERABLE: it is an output
# of configure, and build.ps1 always configures before it builds, so a stale
# copy cannot outlive the run that produced it. That is the same reasoning
# that puts a regeneration product in the TMP slot rather than SYS.
get_property(_dottalk_test_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
set(_dottalk_test_executables "")
foreach(_dottalk_t IN LISTS _dottalk_test_targets)
  get_target_property(_dottalk_t_type ${_dottalk_t} TYPE)
  if(_dottalk_t_type STREQUAL "EXECUTABLE")
    list(APPEND _dottalk_test_executables "${_dottalk_t}")
  endif()
endforeach()
list(SORT _dottalk_test_executables)
list(LENGTH _dottalk_test_executables _dottalk_test_executable_count)
string(REPLACE ";" "\n" _dottalk_test_target_text "${_dottalk_test_executables}")
file(WRITE "${CMAKE_BINARY_DIR}/test_targets.txt" "${_dottalk_test_target_text}\n")
message(STATUS
  "src/tests: ${_dottalk_test_executable_count} test executable(s) written to "
  "${CMAKE_BINARY_DIR}/test_targets.txt for build.ps1.")

# ---- OI-088 bulk append: byte-identical to the per-row append (2026-12-12) ---
# IMPORTSQL's bulk path (DbArea::bulkAppendBegin/StageRow/CommitRow/End) must
# write exactly the bytes appendBlank + set + writeCurrent writes: x64, dBase and
# VFP (NULL bitmap, Varchar) fixtures, several chunks and a remainder.
if(TARGET xbase)
  add_executable(dottalkpp_bulk_append_identical_test
    ${CMAKE_CURRENT_SOURCE_DIR}/test_bulk_append_identical.cpp
  )
  target_link_libraries(dottalkpp_bulk_append_identical_test PRIVATE xbase memo)
  target_include_directories(dottalkpp_bulk_append_identical_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  target_compile_definitions(dottalkpp_bulk_append_identical_test
    PRIVATE BULK_FIXTURE_ROOT="${CMAKE_SOURCE_DIR}")
  add_test(NAME dottalkpp_bulk_append_identical_test COMMAND dottalkpp_bulk_append_identical_test)
endif()
