# config/build_vectors.cmake
# Generated build-capacity authority (AIF-044, BUILD_VECTORS lane).
#
# CMake owns the selectable build inputs. These cache variables feed
# config/build_vectors.hpp.in via configure_file() to produce the single compiled
# authority (generated/dottalk/build_vectors.hpp).
#
# GATE #1 (non-negotiable): defaults preserve current COMPILED behavior. In particular
# MAX_AREAS = 512, matching the hard-coded xbase::MAX_AREA that the engine actually used
# (the older, inert DOTTALK_MAX_AREA profile value of 256/128 is deliberately NOT adopted
# here — doing so would silently narrow capacity). The old DOTTALK_MAX_AREA cache var is
# left untouched for now and retired in a later milestone.

set(DOTTALK_MAX_AREAS                "512"                 CACHE STRING "Maximum simultaneously addressable work areas")
set(DOTTALK_MAX_FIELDS               "256"                 CACHE STRING "Maximum fields accepted by the compiled engine")
set(DOTTALK_MAX_ROWS                 "9223372036854775807" CACHE STRING "Maximum row count accepted by engine policy")
set(DOTTALK_LEGACY_MAX_INDEX_SLOTS   "5"                   CACHE STRING "Legacy per-area index-slot capacity")
set(DOTTALK_X64_MAX_RECORD_BYTES     "16777216"            CACHE STRING "Hard x64 fixed-record-size ceiling (bytes, 16 MiB)")
set(DOTTALK_X64_RECORD_ADVISORY_BYTES "65536"              CACHE STRING "Advisory move-to-memo point (bytes, 64 KiB)")
set(DOTTALK_X64_TABLE_NAME_DEFAULT   "128"                 CACHE STRING "x64 table-name default length")
set(DOTTALK_X64_TABLE_NAME_MAX       "192"                 CACHE STRING "Greatest x64 table name this build accepts (<= 255 - DOTTALK_TABLE_FILE_SUFFIX_RESERVE)")
set(DOTTALK_X64_FIELD_NAME_DEFAULT   "128"                 CACHE STRING "x64 field-name default length")
set(DOTTALK_X64_FIELD_NAME_MAX       "256"                 CACHE STRING "Greatest x64 field name this build accepts")
set(DOTTALK_TABLE_BUFFER_MAX_CHANGES "10000"               CACHE STRING "Maximum buffered changes per area")
set(DOTTALK_MAX_RELATION_DEPTH       "24"                  CACHE STRING "Maximum relation-graph traversal depth")
set(DOTTALK_MAX_WORKSPACE_DEPTH      "32"                  CACHE STRING "Maximum workspace-nesting traversal depth")
set(DOTTALK_DOTSCRIPT_MAX_CALL_DEPTH "1000"                CACHE STRING "Maximum DotScript user-function call depth")
set(DOTTALK_DOTSCRIPT_MAX_SCRIPT_DEPTH "16"                CACHE STRING "Maximum nested DOTSCRIPT execution depth")
set(DOTTALK_DOTSCRIPT_MAX_DEFCMD_DEPTH "64"                 CACHE STRING "Maximum nested opt-in DEFCMD runs (C++ stack; keep small for a 1 MB stack)")
set(DOTTALK_DOT_MAX_TREE_DEPTH       "1000"                CACHE STRING "Maximum depth of a tree that WALK of the Dot language goes down")
set(DOTTALK_PROMPT_CHAR              "."                   CACHE STRING "Default interactive shell prompt character (single char; runtime-mutable)")

# FILE-SYSTEM NAME BUDGET (2026-12-15 PT, owner ruling: cap 192). A table name
# becomes a file name, file names are limited to 255 bytes (NTFS, ext4, APFS,
# XFS), and the engine puts files beside a table whose names are longer than
# the table's own: ".dbf" plus, at worst, the read-lock lease tail
# ".lock.r<pid>_<clock>_<seq>" -- 63 bytes in all. Not a cache variable: it is
# a measured fact about the engine, not a choice. include/xbase/table_name_budget.hpp
# derives the same number from the code's own integer types and static_asserts
# that they agree, so a longer suffix added later fails the build.
set(DOTTALK_TABLE_FILE_SUFFIX_RESERVE "63")
# An existing build directory still caches the OLD default (256), because
# set(... CACHE ...) never overwrites a cached value. 256 was a default, never
# a choice, and it cannot work, so move it to the new default with a notice
# rather than failing every existing build tree. Any other too-long value was
# chosen by someone and fails below with the reason.
if (DOTTALK_X64_TABLE_NAME_MAX STREQUAL "256")
  message(NOTICE "build_vectors: DOTTALK_X64_TABLE_NAME_MAX was the old default 256, "
                 "which cannot fit a 255-byte file name; using the new default 192.")
  set(DOTTALK_X64_TABLE_NAME_MAX "192" CACHE STRING
      "Greatest x64 table name this build accepts (<= 255 - DOTTALK_TABLE_FILE_SUFFIX_RESERVE)" FORCE)
endif()
math(EXPR DOTTALK_TABLE_NAME_FS_MAX "255 - ${DOTTALK_TABLE_FILE_SUFFIX_RESERVE}")

# --- Validation: fail configuration early on invalid combinations. ---
# NOTE: MAX_ROWS is intentionally not range-checked in CMake (its value can exceed
# CMake's integer arithmetic range); the C++ side carries it as a uint64 literal.
if (DOTTALK_MAX_AREAS LESS 1)
  message(FATAL_ERROR "build_vectors: DOTTALK_MAX_AREAS must be >= 1")
endif()
if (DOTTALK_MAX_FIELDS LESS 1)
  message(FATAL_ERROR "build_vectors: DOTTALK_MAX_FIELDS must be >= 1")
endif()
if (DOTTALK_LEGACY_MAX_INDEX_SLOTS LESS 1)
  message(FATAL_ERROR "build_vectors: DOTTALK_LEGACY_MAX_INDEX_SLOTS must be >= 1")
endif()
# TWO GRAPHS, TWO CAPS, DELIBERATELY NOT ONE NUMBER. The relation graph and the
# workspace nesting tree are different structures over the same areas and they
# have never shared a bound (24 and 32, measured 2026-08-30). Vectoring them
# under one name would silently change one of them; naming them separately puts
# the mismatch where a reader can see it and rule on it.
if (DOTTALK_MAX_RELATION_DEPTH LESS 1)
  message(FATAL_ERROR "build_vectors: DOTTALK_MAX_RELATION_DEPTH must be >= 1")
endif()
if (DOTTALK_MAX_WORKSPACE_DEPTH LESS 1)
  message(FATAL_ERROR "build_vectors: DOTTALK_MAX_WORKSPACE_DEPTH must be >= 1")
endif()
if (DOTTALK_DOTSCRIPT_MAX_CALL_DEPTH LESS 1)
  message(FATAL_ERROR "build_vectors: DOTTALK_DOTSCRIPT_MAX_CALL_DEPTH must be >= 1")
endif()
if (DOTTALK_DOTSCRIPT_MAX_SCRIPT_DEPTH LESS 1)
  message(FATAL_ERROR "build_vectors: DOTTALK_DOTSCRIPT_MAX_SCRIPT_DEPTH must be >= 1")
endif()
if (DOTTALK_DOTSCRIPT_MAX_DEFCMD_DEPTH LESS 1)
  message(FATAL_ERROR "build_vectors: DOTTALK_DOTSCRIPT_MAX_DEFCMD_DEPTH must be >= 1")
endif()
if (DOTTALK_DOT_MAX_TREE_DEPTH LESS 1)
  message(FATAL_ERROR "build_vectors: DOTTALK_DOT_MAX_TREE_DEPTH must be >= 1")
endif()
if (DOTTALK_X64_TABLE_NAME_DEFAULT GREATER DOTTALK_X64_TABLE_NAME_MAX)
  message(FATAL_ERROR "build_vectors: TABLE_NAME_DEFAULT must be <= TABLE_NAME_MAX")
endif()
if (DOTTALK_X64_FIELD_NAME_DEFAULT GREATER DOTTALK_X64_FIELD_NAME_MAX)
  message(FATAL_ERROR "build_vectors: FIELD_NAME_DEFAULT must be <= FIELD_NAME_MAX")
endif()
if (DOTTALK_X64_TABLE_NAME_MAX GREATER 65535)
  message(FATAL_ERROR "build_vectors: TABLE_NAME_MAX must fit uint16 metadata capacity (<= 65535)")
endif()
if (DOTTALK_X64_TABLE_NAME_MAX GREATER DOTTALK_TABLE_NAME_FS_MAX)
  message(FATAL_ERROR "build_vectors: TABLE_NAME_MAX=${DOTTALK_X64_TABLE_NAME_MAX} is too long for the file system. "
                      "File names are limited to 255 bytes and the engine adds up to "
                      "${DOTTALK_TABLE_FILE_SUFFIX_RESERVE} bytes to a table name (.dbf plus lock files), "
                      "so TABLE_NAME_MAX must be <= ${DOTTALK_TABLE_NAME_FS_MAX}.")
endif()
if (DOTTALK_X64_FIELD_NAME_MAX GREATER 65535)
  message(FATAL_ERROR "build_vectors: FIELD_NAME_MAX must fit uint16 metadata capacity (<= 65535)")
endif()
if (DOTTALK_X64_RECORD_ADVISORY_BYTES GREATER DOTTALK_X64_MAX_RECORD_BYTES)
  message(FATAL_ERROR "build_vectors: RECORD_ADVISORY_BYTES must be <= MAX_RECORD_BYTES")
endif()
string(LENGTH "${DOTTALK_PROMPT_CHAR}" _dottalk_prompt_len)
if (NOT _dottalk_prompt_len EQUAL 1)
  message(FATAL_ERROR "build_vectors: DOTTALK_PROMPT_CHAR must be exactly one character (got '${DOTTALK_PROMPT_CHAR}')")
endif()

message(STATUS "== Build vectors (AIF-044) ==")
message(STATUS "   areas=${DOTTALK_MAX_AREAS} fields=${DOTTALK_MAX_FIELDS} rows=${DOTTALK_MAX_ROWS} index_slots=${DOTTALK_LEGACY_MAX_INDEX_SLOTS}")
message(STATUS "   x64 record hard=${DOTTALK_X64_MAX_RECORD_BYTES} advisory=${DOTTALK_X64_RECORD_ADVISORY_BYTES}")
message(STATUS "   depth caps relation=${DOTTALK_MAX_RELATION_DEPTH} workspace=${DOTTALK_MAX_WORKSPACE_DEPTH} dotscript_call=${DOTTALK_DOTSCRIPT_MAX_CALL_DEPTH} dotscript_script=${DOTTALK_DOTSCRIPT_MAX_SCRIPT_DEPTH} dotscript_defcmd=${DOTTALK_DOTSCRIPT_MAX_DEFCMD_DEPTH} dot_tree=${DOTTALK_DOT_MAX_TREE_DEPTH}")
message(STATUS "   table file suffix reserve=${DOTTALK_TABLE_FILE_SUFFIX_RESERVE} (table names <= ${DOTTALK_TABLE_NAME_FS_MAX} bytes fit a 255-byte file name)")
message(STATUS "   x64 names default=${DOTTALK_X64_TABLE_NAME_DEFAULT}/${DOTTALK_X64_FIELD_NAME_DEFAULT} max=${DOTTALK_X64_TABLE_NAME_MAX}/${DOTTALK_X64_FIELD_NAME_MAX} table-buffer changes=${DOTTALK_TABLE_BUFFER_MAX_CHANGES} prompt='${DOTTALK_PROMPT_CHAR}'")
