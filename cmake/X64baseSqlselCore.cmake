# @dottalk.file v1
# subsystem: build
# layer: cmake
# owns: the one list of engine sources the SQL core is built from
# project: project.x64base.runtime
# lane: AIF-177
# owner: member.derald
# status: experimental
#
# WM-3e (AIF-177). The SQL core -- SELECT, and as WM-3e proceeds the DML and
# transaction path -- is compiled by two builds from the same tree:
#
#   the CLI       src/CMakeLists.txt: sqlsel_statement.cpp in the `sqlsel`
#                 library, the rest through the dottalkpp source glob
#   the driver    bindings/odbc/CMakeLists.txt: `sqlsel_native`, built with
#                 SQLSEL_CORE_ONLY so the shell adapters drop out
#
# Before this file the driver kept its own hand-written copy of the list, so a
# source the core started to need was found by the driver's link failing, or
# not at all if nothing built the driver. Now the list is here, once. The
# driver builds from it; the CLI checks at configure time that every file in it
# is compiled into dottalkpp, so a file added here and missed by the CLI (or
# removed from the CLI and still needed here) stops the configure with its name.
#
# Paths are relative to the repository root.

set(X64BASE_SQLSEL_CORE_SOURCES
  src/cli/sqlsel_statement.cpp
  src/cli/tuple_builder.cpp
  src/cli/expr/api.cpp
  src/cli/expr/lexer.cpp
  src/cli/expr/parser.cpp
  src/cli/expr/eval.cpp
  src/cli/expr/text_compare.cpp
  src/cli/expr/fn_string.cpp
  src/cli/expr/fn_numeric.cpp
  src/cli/expr/fn_date.cpp
  src/cli/expr/date/date_arith.cpp
  src/cli/expr/date/date_utils.cpp
  src/cli/field_store_validation.cpp
  # WM-3e-2b: the commit and rollback bodies, and what they stand on. The
  # work-area paths they name (common/path_state.cpp) come from the session
  # support library (cmake/X64baseSession.cmake, AIF-203 L1), which the CLI
  # adds outside its source glob.
  src/cli/table_commit_core.cpp
  src/cli/table_rollback_core.cpp
  src/cli/table_core_output.cpp
  src/cli/table_state.cpp
  src/cli/table_row_locks.cpp
  src/cli/group_log.cpp
  src/help/helpdata_messages.cpp
  # WM-3e-3: the DML path itself, and the field constraints it checks.
  src/cli/field_constraints.cpp
  src/cli/rule_catalog.cpp
  # AIF-184 RD1: DEFAULT and REQUIRED on every new row.
  src/cli/new_row.cpp
  # AIF-201 U5a: the session reports stored help (SQLColumns REMARKS) through
  # the display catalog's reader half (U3); it needs only rule_catalog above.
  src/cli/display_catalog_read.cpp
  src/cli/row_key_plan.cpp
  src/cli/unique_registry.cpp
  # Index-assisted selection S1 (2026-12-20 PT): the shared index probe the
  # WHERE seek and the join key read call (one copy for SQLSEL and FOR).
  src/cli/index_assist.cpp
  # DQ-0149 K4 (2026-12-23 PT): the key check COMMIT runs, so the driver and
  # x64base_sqld refuse a repeated key as the CLI does. key_catalog_read.cpp is
  # the read side of the key catalog (the writer needs the identity layer).
  src/cli/key_index.cpp
  src/cli/key_catalog_read.cpp
  # AUTOINC plan A3: the counter of a classic table, in the same catalog.
  src/cli/autoinc_catalog.cpp
  # AIF-184 FK2 (2026-12-27): the foreign key check, run at the same points.
  # The catalog writer (fkey_catalog.cpp) stays with the CLI.
  src/cli/foreign_keys.cpp
)

# The absolute paths of the list under `root`, in `out_var`.
function(x64base_sqlsel_core_sources root out_var)
  set(_abs)
  foreach(_rel IN LISTS X64BASE_SQLSEL_CORE_SOURCES)
    list(APPEND _abs "${root}/${_rel}")
  endforeach()
  set(${out_var} "${_abs}" PARENT_SCOPE)
endfunction()

# A static library of the SQL core without the shell (SQLSEL_CORE_ONLY), for a
# frontend that is not the CLI. The caller links xbase and memo targets.
function(x64base_add_sqlsel_core target root)
  x64base_sqlsel_core_sources("${root}" _sources)
  add_library(${target} STATIC ${_sources})
  target_compile_definitions(${target} PRIVATE SQLSEL_CORE_ONLY=1)
  target_include_directories(${target} PRIVATE
    "${root}/src" "${root}/src/cli" "${root}/src/cli/expr")
endfunction()

# Configure-time check for the CLI: every core source is in `compiled`, the
# list of files that end up in dottalkpp (its glob plus its libraries' sources).
function(x64base_check_sqlsel_core_in_cli root compiled)
  x64base_sqlsel_core_sources("${root}" _sources)
  set(_missing)
  foreach(_src IN LISTS _sources)
    get_filename_component(_src "${_src}" ABSOLUTE)
    set(_found FALSE)
    foreach(_have IN LISTS compiled)
      get_filename_component(_have "${_have}" ABSOLUTE)
      if (_have STREQUAL _src)
        set(_found TRUE)
        break()
      endif()
    endforeach()
    if (NOT _found)
      list(APPEND _missing "${_src}")
    endif()
  endforeach()
  if (_missing)
    list(JOIN _missing "\n  " _text)
    message(FATAL_ERROR
      "WM-3e (AIF-177): cmake/X64baseSqlselCore.cmake lists SQL core sources "
      "the CLI does not compile, so the driver and the CLI would build "
      "different cores:\n  ${_text}")
  endif()
endfunction()
