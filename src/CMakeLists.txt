# src/CMakeLists.txt — build the main CLI app and local libs when present.

# ---- Options ----------------------------------------------------------------
option(DOTTALK_WITH_TV "Build Turbo Vision UI (browse TUI, palette, etc.)" OFF)
option(DOTTALK_WITH_GUI "Build GUI-neutral application services" OFF)
option(DOTTALK_WITH_WX "Build wxWidgets windowed GUI frontend" OFF)
option(DOTTALK_BUILD_OLD_PALETTE "Build legacy palette demo sources (deprecated)" OFF)
option(DOTTALK_BUILD_PALETTE_EXE "Build standalone fox_palette.exe" OFF)

# Define only if not already provided by the top-level project.
if (NOT DEFINED DOTTALK_WITH_DEV)
  option(DOTTALK_WITH_DEV "Include developer tools and transitional aliases" ON)
endif()

# ---- MSVC runtime (fixes MSVC_RUNTIME_LIBRARY errors) ------------------------
# Use the official CMake mechanism (CMP0091 + CMAKE_MSVC_RUNTIME_LIBRARY).
# This avoids brittle /NODEFAULTLIB hacks and prevents mixed-runtime crashes.
if (MSVC)
  cmake_policy(SET CMP0091 NEW)
  # Multi-config safe: Release => /MD, Debug => /MDd
  # set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
endif()

# 0) Add internal libraries first (so targets exist before linking).
# xbase is the physical table engine and never consumes xindex.  Indexed
# compositions add xindex above it; table-only compositions omit it entirely.
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/xbase/CMakeLists.txt")
  add_subdirectory(xbase)
endif()

if (DOTTALK_HAS_XINDEX AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/xindex/CMakeLists.txt")
  add_subdirectory(xindex)
endif()

# CdxDocument is also used by table-only compositions where the full xindex
# library is intentionally absent. Keep its payload implementation in one
# reusable internal target instead of compiling a library-owned source into an
# executable and bypassing the duplicate-basename guard below.
add_library(dottalk_inx_payload STATIC
  xindex/inx_payload.cpp
)
target_include_directories(dottalk_inx_payload PUBLIC "${CMAKE_SOURCE_DIR}/include")
target_compile_features(dottalk_inx_payload PUBLIC cxx_std_20)

if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/memo/CMakeLists.txt")
  add_subdirectory(memo)
endif()

# AIF-120. xbase's dbarea.cpp constructs and closes a dottalk::memo::MemoManager,
# so xbase depends on memo exactly as much as memo depends on xbase
# (src/memo/CMakeLists.txt:32). Only the second edge was ever declared. CMake
# therefore had no reason to emit memo after xbase or to repeat either archive,
# and GNU ld -- which scans left to right and resolves only undefineds it
# already knows about -- could not satisfy dbarea.o's two references when
# libxbase.a was scanned last. Declaring the real cycle is what lets CMake
# repeat the archives; that is what static-library cycles are for.
#
# This cannot live in src/xbase/CMakeLists.txt: xbase is added above, before the
# memo target exists.
#
# Nothing recompiles. memo's one PUBLIC compile definition (DOTTALK_WITH_INDEX)
# is already on xbase's command line from the common settings, and no xbase
# source reads it; memo's PUBLIC include directory is the same include root
# xbase already carries.
#
# MSVC never showed this -- link.exe resolves across all inputs regardless of
# order -- so every Windows build has always been clean. On Linux, survival was
# decided by declaration shape: src/tests/CMakeLists.txt:53 names
# "PRIVATE xbase memo" in one call and gets a second xbase entry by accident,
# while src/gui/core names them in two PUBLIC calls and gets one, placed after
# memo. Same true dependency, opposite outcome.
if (TARGET xbase AND TARGET memo)
  target_link_libraries(xbase PUBLIC memo)
endif()

# Phase 1: xexpr is a facade over the existing CLI expression layer.
# It must be added before dottalkpp so the target exists for top-level common settings.
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/xexpr/CMakeLists.txt")
  add_subdirectory(xexpr)
endif()

# SQLsel is a statement engine consumer over xbase/xexpr/tuple seams. Keep its
# object code out of the CLI executable so other frontends can link it without
# inheriting the command registry.
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/sqlsel/CMakeLists.txt")
  add_subdirectory(sqlsel)
endif()

# ---- DotTalk Value (DTV) domain foundation -----------------------------------
# Canonical domain value + qualified-reference parser + DataAddress (tuple/PDLC,
# AIF-038 shared Phase-0). Compile-only foundation; no DbArea/tuple/expression/array
# integration yet. Built as an isolated static lib (like xexpr) so both dottalkpp and
# the foundation smoke test can link it, and excluded from the dottalkpp glob above.
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/value/value.cpp")
  add_library(dottalk_value STATIC
    value/value.cpp
    reference/qualified_reference.cpp
    reference/data_address.cpp
  )
  target_include_directories(dottalk_value PUBLIC "${CMAKE_SOURCE_DIR}/include")
  if (TARGET memo)
    target_link_libraries(dottalk_value PUBLIC memo)   # real dottalk::memo::MemoRef
  endif()
  if (MSVC)
    target_compile_options(dottalk_value PRIVATE /W4 /permissive-)
  else()
    target_compile_options(dottalk_value PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

# Legacy/experimental expr/browse subdirectories, if they exist.
# These paths are relative to src/. Keep them guarded; do not assume they exist.
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/expr/CMakeLists.txt")
  add_subdirectory(tests/expr)
endif()

if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cli/expr/CMakeLists.txt")
  add_subdirectory(cli/expr)
endif()

if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cli/browse/CMakeLists.txt")
  add_subdirectory(cli/browse)
endif()

# 1) Collect sources for the CLI under src/
file(GLOB_RECURSE DOTTALKPP_SOURCES CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/*.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/*.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/*.cxx"
  "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
)

# 2) Exclude subtrees that are built as separate libs (and bindings)
set(_EXCLUDE_DIRS
  "${CMAKE_CURRENT_SOURCE_DIR}/xbase"
  "${CMAKE_CURRENT_SOURCE_DIR}/xindex"
  "${CMAKE_CURRENT_SOURCE_DIR}/xexpr"
  "${CMAKE_CURRENT_SOURCE_DIR}/sqlsel"
  "${CMAKE_CURRENT_SOURCE_DIR}/value"      # dottalk_value (DTV) built as a separate lib
  "${CMAKE_CURRENT_SOURCE_DIR}/reference"  # dottalk_value (DTV) built as a separate lib
  "${CMAKE_CURRENT_SOURCE_DIR}/memo"
  "${CMAKE_CURRENT_SOURCE_DIR}/meta"
  "${CMAKE_CURRENT_SOURCE_DIR}/tools"
# "${CMAKE_CURRENT_SOURCE_DIR}/help"
  "${CMAKE_CURRENT_SOURCE_DIR}/bindings"
  "${CMAKE_CURRENT_SOURCE_DIR}/binding"
  "${CMAKE_CURRENT_SOURCE_DIR}/python"
  "${CMAKE_CURRENT_SOURCE_DIR}/pybind"
  "${CMAKE_CURRENT_SOURCE_DIR}/pydottalk"
  "${CMAKE_CURRENT_SOURCE_DIR}/tests"     # avoid test mains
  "${CMAKE_CURRENT_SOURCE_DIR}/tv"        # TV isolated, not globbed
  "${CMAKE_CURRENT_SOURCE_DIR}/cli/tui"   # orthogonal FOXTUI shell; only with DOTTALK_WITH_TV
  "${CMAKE_CURRENT_SOURCE_DIR}/gui"       # GUI isolated, not globbed
  "${CMAKE_CURRENT_SOURCE_DIR}/palette"   # palette handled explicitly
  "${CMAKE_CURRENT_SOURCE_DIR}/build"     # exclude src in src/build
  "${CMAKE_CURRENT_SOURCE_DIR}/common"
  "${CMAKE_CURRENT_SOURCE_DIR}/session"     # x64base_session (AIF-203 L1): ODBC driver + x64base_sqld only, built by cmake/X64baseSession.cmake
  "${CMAKE_CURRENT_SOURCE_DIR}/sqld"        # x64base_sqld (AIF-196 J1): its own executable (root CMakeLists DOTTALK_BUILD_SQLD); has its own main()
  "${CMAKE_CURRENT_SOURCE_DIR}/AIPortal"  # AI session collection point (AI_README) — never compiled; candidate source drafts keep native filenames, no .txt renaming needed
)

# Filter without re-globbing (avoids glob cache issues)
set(DOTTALKPP_SOURCES_FILTERED "")

# Hard safety: never compile src/bindings into dottalkpp (those are optional modules)
foreach(_src IN LISTS DOTTALKPP_SOURCES)
  string(REPLACE "\\" "/" _src_norm "${_src}")
  if(_src_norm MATCHES "/src/bindings/")
    continue()
  endif()
  set(_keep TRUE)
  foreach(_dir IN LISTS _EXCLUDE_DIRS)
    if(_keep AND _src MATCHES "^${_dir}(/|\\\\)")
      set(_keep FALSE)
    endif()
  endforeach()
  if(_keep)
    list(APPEND DOTTALKPP_SOURCES_FILTERED "${_src}")
  endif()
endforeach()
set(DOTTALKPP_SOURCES "${DOTTALKPP_SOURCES_FILTERED}")

# Product component filtering -------------------------------------------------
# Source presence, command registration, and packaged data all follow the same
# top-level product selection.  Keep these lists explicit so a lean build is
# auditable from CMake rather than inferred from a large recursive glob.

# This legacy duplicate implements DbArea methods inside the CLI.  The physical
# implementation is owned exclusively by xbase.lib.
list(REMOVE_ITEM DOTTALKPP_SOURCES
  "${CMAKE_SOURCE_DIR}/src/cli/record_view.cpp"
  "${CMAKE_SOURCE_DIR}/src/cli/sqlsel_statement.cpp"
  "${CMAKE_SOURCE_DIR}/src/cli/index_summary_none.cpp"
  # Stale duplicate of xbase::dbf_create::create_dbf. When globbed into the CLI
  # it links into the exe and shadows xbase.lib's ramfs-aware create_dbf (the
  # exe's own object wins over the library member), so CREATE writes to disk
  # while USE/open read RAM — the AIF-043 in-memory split. The live, ramfs-aware
  # implementation is owned exclusively by src/xbase/dbf_create.cpp. The dup is
  # now parked to src/core/dbf_create.cpp.bak (out of the glob); this REMOVE_ITEM
  # + the duplicate-basename shadow guard below remain as belt-and-suspenders if
  # it is ever un-parked.
  "${CMAKE_SOURCE_DIR}/src/core/dbf_create.cpp"
)

if (NOT DOTTALK_HAS_XINDEX)
  list(FILTER DOTTALKPP_SOURCES EXCLUDE REGEX "/src/cnx/")
  list(REMOVE_ITEM DOTTALKPP_SOURCES
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_ascend.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_buildlmdb.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_cdx.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_cnx.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_indexbench.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_descend.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_index.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_indexseek.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_list_lmdb.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_lmdb.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_lmdb_dump.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_lmdb_util.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_rebuild.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_reindex.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_scx.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_seek.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_setcdx.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_setcnx.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_setindex.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_setlmdb.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_setorder.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/index_legacy.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/index_legacy_loader.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/index_summary.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/index_utils.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/inx_meta.cpp"
  )
  list(APPEND DOTTALKPP_SOURCES
    "${CMAKE_SOURCE_DIR}/src/cli/index_summary_none.cpp"
  )
endif()

if (NOT DOTTALK_WITH_INDEX)
  list(REMOVE_ITEM DOTTALKPP_SOURCES
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_buildlmdb.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_cdx.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_list_lmdb.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_lmdb.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_lmdb_dump.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_lmdb_util.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_setcdx.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_setlmdb.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/lmdb_shared_shim.cpp"
  )
endif()

set(DOTTALKPP_EDU_ESSENTIAL_SOURCES
  "${CMAKE_SOURCE_DIR}/src/edu/edu_ascii_table.cpp"
  "${CMAKE_SOURCE_DIR}/src/edu/edu_boolean.cpp"
  "${CMAKE_SOURCE_DIR}/src/edu/edu_evaluate.cpp"
  "${CMAKE_SOURCE_DIR}/src/edu/edu_formula.cpp"
  "${CMAKE_SOURCE_DIR}/src/edu/edu_normalize.cpp"
  "${CMAKE_SOURCE_DIR}/src/edu/edu_edit.cpp"
  "${CMAKE_SOURCE_DIR}/src/edu/edu_text.cpp"
)

if (NOT DOTTALK_COMPONENT_LABTALK)
  foreach(_src IN LISTS DOTTALKPP_SOURCES)
    string(REPLACE "\\" "/" _src_norm "${_src}")
    if (_src_norm MATCHES "/src/edu/")
      list(FIND DOTTALKPP_EDU_ESSENTIAL_SOURCES "${_src}" _essential_index)
      if (_essential_index EQUAL -1)
        list(REMOVE_ITEM DOTTALKPP_SOURCES "${_src}")
      endif()
    endif()
  endforeach()

  list(REMOVE_ITEM DOTTALKPP_SOURCES
    "${CMAKE_SOURCE_DIR}/src/cli/app_army.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/app_erp.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/app_paxon.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/case_catalog.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_codasyl.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_drawio.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_erp.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_idx.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_mcc.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_retro.cpp"
  )
endif()

if (NOT DOTTALK_COMPONENT_DOT)
  list(FILTER DOTTALKPP_SOURCES EXCLUDE REGEX "/src/dot/")
endif()

if (NOT DOTTALK_COMPONENT_EXTERNAL)
  list(FILTER DOTTALKPP_SOURCES EXCLUDE REGEX "/src/ext/")
  list(REMOVE_ITEM DOTTALKPP_SOURCES
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_bang.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_buildvectors.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_defcmd.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_deffn.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_example.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_image_display.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_sftp.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_web.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_moodle.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/lms/lms_core.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/lms/lms_oauth.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/canvas_oauth.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_m365.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_google.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_canvas.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_odbc.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/odbc_catalog.cpp"
    "${CMAKE_SOURCE_DIR}/src/odbc_client/odbc_client_live.cpp"
    "${CMAKE_SOURCE_DIR}/src/odbc_client/odbc_client_text.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_zip.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/sys_ftp.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/sys_ssh.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/zip_backend_posix.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/zip_backend_win.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/zip_service.cpp"
  )
endif()

if (NOT DOTTALK_COMPONENT_MAINTENANCE)
  list(REMOVE_ITEM DOTTALKPP_SOURCES
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_bbox.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_ddict.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_maint.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_manstar.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_manual.cpp"
    "${CMAKE_SOURCE_DIR}/src/cli/cmd_msgmgr.cpp"
  )
endif()

# 2.5) Remove duplicates/legacy demos & probes that we control explicitly
foreach(_maybe IN ITEMS
  "${CMAKE_SOURCE_DIR}/src/cli/test_app.cpp"
  "${CMAKE_SOURCE_DIR}/src/cli/palette.cpp"
  "${CMAKE_SOURCE_DIR}/src/cli/palette_app.cpp"
  "${CMAKE_SOURCE_DIR}/src/cli/cmd_palette.cpp"
  "${CMAKE_SOURCE_DIR}/src/cli/tv_sanity_probe.cpp"
  "${CMAKE_SOURCE_DIR}/src/palette/cmd_fox_palette_entry.cpp"
  "${CMAKE_SOURCE_DIR}/src/cli/test_sql_where.cpp"
  "${CMAKE_SOURCE_DIR}/tests/test_where_cache_only.cpp"
  "${CMAKE_SOURCE_DIR}/src/cli/cmd_ttestapp.cpp"
  "${CMAKE_SOURCE_DIR}/src/cli/cmd_palette_shim.cpp"
)
  if (EXISTS "${_maybe}")
    list(REMOVE_ITEM DOTTALKPP_SOURCES "${_maybe}")
  endif()
endforeach()

# 2.6) Strip any extra mains under src that aren't the CLI entry
foreach(_extra_main IN ITEMS
  "${CMAKE_SOURCE_DIR}/src/dli/demo_main.cpp"
  "${CMAKE_SOURCE_DIR}/src/tests/test_sql_where.cpp"
  "${CMAKE_SOURCE_DIR}/src/tests/test_where_cache_only.cpp"
)
  if (EXISTS "${_extra_main}")
    list(REMOVE_ITEM DOTTALKPP_SOURCES "${_extra_main}")
  endif()
endforeach()

# 2.7) Dev-only / transitional command sources
# These are deliberately filename-specific, not subtree-wide.
# Public builds should exclude backend/dev helpers and transitional wrappers.
set(DOTTALKPP_DEV_SOURCES
  "${CMAKE_SOURCE_DIR}/src/cli/cmd_buildlmdb.cpp"
  "${CMAKE_SOURCE_DIR}/src/cli/cmd_lmdb.cpp"
  "${CMAKE_SOURCE_DIR}/src/cli/cmd_lmdb_dump.cpp"
  "${CMAKE_SOURCE_DIR}/src/cli/cmd_lmdb_util.cpp"
  "${CMAKE_SOURCE_DIR}/src/cli/cmd_setlmdb.cpp"
  "${CMAKE_SOURCE_DIR}/src/cli/cmd_setcnx.cpp"
  "${CMAKE_SOURCE_DIR}/src/cli/cmd_setcdx.cpp"
  "${CMAKE_SOURCE_DIR}/src/cli/cmd_setindex.cpp"
  "${CMAKE_SOURCE_DIR}/src/cli/cmd_setorder.cpp"
  "${CMAKE_SOURCE_DIR}/src/cli/cmd_rebuild.cpp"
  "${CMAKE_SOURCE_DIR}/src/cli/cmd_indexseek.cpp"
  "${CMAKE_SOURCE_DIR}/src/cli/cmd_list_lmdb.cpp"
)

# Optional extra dev/debug helpers that may or may not exist in your tree
foreach(_dev_optional IN ITEMS
  "${CMAKE_SOURCE_DIR}/src/cli/cmd_area51.cpp"
  "${CMAKE_SOURCE_DIR}/src/cli/cmd_cdx.cpp"
  "${CMAKE_SOURCE_DIR}/src/cli/cmd_cnx.cpp"
)
  if (EXISTS "${_dev_optional}")
    list(APPEND DOTTALKPP_DEV_SOURCES "${_dev_optional}")
  endif()
endforeach()

# These implementations remain linked because supported core commands delegate
# to them internally (for example COMMIT/REINDEX and the SET dispatcher).
# DOTTALK_WITH_DEV controls registration and visibility, not link availability.

# 2.8) Platform-select ABOUT info implementation
# Prevent both platform files from being compiled at once.
set(_ABOUT_INFO_WIN   "${CMAKE_SOURCE_DIR}/src/cli/about_info_win.cpp")
set(_ABOUT_INFO_POSIX "${CMAKE_SOURCE_DIR}/src/cli/about_info_posix.cpp")
set(_ABOUT_INFO_OLD   "${CMAKE_SOURCE_DIR}/src/cli/about_info.cpp")

list(REMOVE_ITEM DOTTALKPP_SOURCES
  "${_ABOUT_INFO_WIN}"
  "${_ABOUT_INFO_POSIX}"
  "${_ABOUT_INFO_OLD}"
)

if (WIN32)
  if (EXISTS "${_ABOUT_INFO_WIN}")
    list(APPEND DOTTALKPP_SOURCES "${_ABOUT_INFO_WIN}")
  else()
    message(FATAL_ERROR "Missing Windows ABOUT source: ${_ABOUT_INFO_WIN}")
  endif()
else()
  if (EXISTS "${_ABOUT_INFO_POSIX}")
    list(APPEND DOTTALKPP_SOURCES "${_ABOUT_INFO_POSIX}")
  else()
    message(FATAL_ERROR "Missing POSIX ABOUT source: ${_ABOUT_INFO_POSIX}")
  endif()
endif()

# --- Duplicate-basename shadow guard (AIF-043 build hardening) --------------
# A CLI source that shares a filename with a library-owned source compiles into
# the exe; at link the exe's own object silently wins over the static-library
# member of the same name. That is exactly how src/core/dbf_create.cpp shadowed
# xbase.lib's ramfs-aware create_dbf and made in-memory CREATE write to disk
# while USE read RAM — a bug that no clean rebuild could surface. Fail loudly at
# configure time instead of shipping a silently-shadowed link.
file(GLOB_RECURSE _dottalk_lib_srcs CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/xbase/*.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/xindex/*.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/xexpr/*.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/sqlsel/*.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/value/*.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/memo/*.cpp"
)
set(_dottalk_lib_stems "")
foreach(_s IN LISTS _dottalk_lib_srcs)
  get_filename_component(_n "${_s}" NAME)
  list(APPEND _dottalk_lib_stems "${_n}")
endforeach()
set(_dottalk_shadows "")
foreach(_s IN LISTS DOTTALKPP_SOURCES)
  get_filename_component(_n "${_s}" NAME)
  if(_n IN_LIST _dottalk_lib_stems)
    list(APPEND _dottalk_shadows "${_s}")
  endif()
endforeach()
if(_dottalk_shadows)
  message(FATAL_ERROR
    "dottalkpp: CLI source(s) share a filename with a library-owned object and "
    "would silently win the link (exe object shadows the static-lib member). "
    "Exclude via list(REMOVE_ITEM DOTTALKPP_SOURCES ...) or rename:\n  "
    "${_dottalk_shadows}")
endif()

# WM-3e (AIF-177): the SQL core's source list lives once, in
# cmake/X64baseSqlselCore.cmake, and the ODBC driver builds from it. Check here
# that the CLI compiles every file in it, so the two cannot build different cores.
include("${CMAKE_SOURCE_DIR}/cmake/X64baseSqlselCore.cmake")
set(_sqlsel_core_compiled ${DOTTALKPP_SOURCES})
if (TARGET sqlsel)
  get_target_property(_sqlsel_lib_srcs sqlsel SOURCES)
  get_target_property(_sqlsel_lib_dir sqlsel SOURCE_DIR)
  foreach(_s IN LISTS _sqlsel_lib_srcs)
    get_filename_component(_s "${_s}" ABSOLUTE BASE_DIR "${_sqlsel_lib_dir}")
    list(APPEND _sqlsel_core_compiled "${_s}")
  endforeach()
endif()
x64base_check_sqlsel_core_in_cli("${CMAKE_SOURCE_DIR}" "${_sqlsel_core_compiled}")

# 3) Define the main CLI executable
add_executable(dottalkpp ${DOTTALKPP_SOURCES})

# Build hardening (AIF-043): disable incremental linking so a recompiled object
# is always re-embedded into the exe. Incremental links left a stale object in
# the exe during this lane, which made a fixed source appear unfixed.
if(MSVC)
  target_link_options(dottalkpp PRIVATE "/INCREMENTAL:NO")
endif()

# The runtime message catalog maintains LMDB mirrors even when the optional
# interactive index command surface is disabled.
find_package(unofficial-lmdb CONFIG REQUIRED)
target_link_libraries(dottalkpp PRIVATE unofficial::lmdb::lmdb)

# AIF-197 S0: cli::net::http_request (src/cli/net/http_client.cpp) backs WEB,
# MOODLE and M365. Windows uses WinHTTP. Elsewhere libcurl is optional: found
# -> DOTTALK_HAVE_CURL; not found -> the network verbs say "no HTTP support".
include("${CMAKE_SOURCE_DIR}/cmake/X64baseHttpClient.cmake")
x64base_link_http_client(dottalkpp)
# AIF-205 C0 (rulings OC-a..OC-l): the ODBC command reads other
# databases through the driver manager -- odbc32 on Windows, unixODBC
# elsewhere when found (DOTTALK_HAVE_ODBC); without one, ODBC says so.
include("${CMAKE_SOURCE_DIR}/cmake/X64baseOdbcClient.cmake")
if (DOTTALK_COMPONENT_EXTERNAL)
  x64base_link_odbc_client(dottalkpp)
endif()
# The DUCKDB command: optional to build, and the library is optional to
# download (loaded at run time, never linked).
include("${CMAKE_SOURCE_DIR}/cmake/X64baseDuckDb.cmake")
x64base_use_duckdb(dottalkpp)
if (WIN32)
  # AIF-197: MOODLE stores its token with DPAPI (CryptProtectData).
  target_link_libraries(dottalkpp PRIVATE crypt32)
endif()
if (NOT DOTTALK_HAS_XINDEX)
  target_link_libraries(dottalkpp PRIVATE dottalk_inx_payload)
endif()

# Common shared infrastructure extracted from CLI.
# src/common stays excluded from the glob above, so these are added explicitly.
target_sources(dottalkpp PRIVATE
  "${CMAKE_SOURCE_DIR}/src/common/path_state.cpp"
  "${CMAKE_SOURCE_DIR}/src/common/path_resolver.cpp"
)

# Compile-time flag for shell registration / help visibility.
if (DOTTALK_WITH_DEV)
  target_compile_definitions(dottalkpp PRIVATE DOTTALK_WITH_DEV=1)
else()
  target_compile_definitions(dottalkpp PRIVATE DOTTALK_WITH_DEV=0)
endif()

# NOTE:
# Removed: target_link_options(dottalkpp PRIVATE "/NODEFAULTLIB:LIBCMTD")
# Rationale: when combined with other libs, it can produce mixed runtime behavior
# and hard-to-diagnose crashes. The proper runtime selection is handled above.

# 3.1) Turbo Vision UI — build isolated lib and link only when enabled
if (DOTTALK_WITH_TV)
  add_subdirectory(tv)
  target_link_libraries(dottalkpp PRIVATE dottalk_tvui)
  target_sources(dottalkpp PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/cli/tui/foxpro.cpp"
  )
endif()

# 3.1b) Windowed GUI architecture: GUI-neutral core only in this phase.
if (DOTTALK_WITH_GUI OR DOTTALK_WITH_WX)
  add_subdirectory(gui/core)
endif()

if (DOTTALK_WITH_WX)
  add_subdirectory(gui/wx)
endif()

# 3.2) PALETTE command: a stub so scripts don't explode.
#
# AIF-122. This block used to GENERATE the stub with file(WRITE) on every
# configure. file(WRITE) is not copy-if-different, so it rewrote identical
# bytes with a fresh mtime and cost one recompile per configure; and its body
# was a bracket argument with nothing to substitute -- a constant, generated.
# The stub is now src/cli/cmd_palette_stub.cpp, picked up by the GLOB_RECURSE
# above like every other command, so there is nothing to list here.

# 3.3) Optional standalone fox_palette.exe (opt-in)
if (DOTTALK_WITH_TV AND DOTTALK_BUILD_PALETTE_EXE)
  add_executable(fox_palette
    ${CMAKE_SOURCE_DIR}/palette/cmd_fox_palette.cpp
    ${CMAKE_SOURCE_DIR}/palette/fox_palette.cpp
  )
  target_include_directories(fox_palette PRIVATE
    ${CMAKE_SOURCE_DIR}/palette
    ${CMAKE_SOURCE_DIR}/include
  )
  if (TARGET xbase)
    target_link_libraries(fox_palette PRIVATE xbase)
  elseif (TARGET xindex)
    target_link_libraries(fox_palette PRIVATE xindex)
  endif()
  if (TARGET memo)
    target_link_libraries(fox_palette PRIVATE memo)
  endif()
  if (TARGET tvision::tvision)
    target_link_libraries(fox_palette PRIVATE tvision::tvision)
  else()
    message(FATAL_ERROR "DOTTALK_BUILD_PALETTE_EXE=ON but tvision::tvision target not found.")
  endif()
endif()

# 4) Header search paths
set(DOTTALKPP_PUBLIC_INC "${CMAKE_SOURCE_DIR}/include")
if (EXISTS "${DOTTALKPP_PUBLIC_INC}")
  target_include_directories(dottalkpp PUBLIC "${DOTTALKPP_PUBLIC_INC}")
endif()

# Private source-tree headers still referenced by some CLI glue headers.
# Beta portability fix.
target_include_directories(dottalkpp PRIVATE
  "${CMAKE_SOURCE_DIR}/src"
  "${CMAKE_SOURCE_DIR}/src/cli"
)

# 5) Warnings
if (MSVC)
  target_compile_options(dottalkpp PRIVATE /W4 /permissive- /MP)
else()
  target_compile_options(dottalkpp PRIVATE -Wall -Wextra -Wpedantic)
endif()

# 6) Link our libs
# NOTE: top-level CMake also applies shared links through dottalk_apply_common_settings().
# These local links are retained for compatibility with the existing src-level build.
if (TARGET xbase)
  target_link_libraries(dottalkpp PRIVATE xbase)
elseif (TARGET xindex)
  target_link_libraries(dottalkpp PRIVATE xindex)
endif()

if (TARGET xexpr)
  target_link_libraries(dottalkpp PRIVATE xexpr)
endif()

if (TARGET memo)
  target_link_libraries(dottalkpp PRIVATE memo)
endif()

if (TARGET dottalk_value)
  target_link_libraries(dottalkpp PRIVATE dottalk_value)
endif()

if (TARGET sqlsel)
  target_link_libraries(dottalkpp PRIVATE sqlsel)
endif()

# AI-BBS lane libs (libsodium/ws2_32) are linked at the top level, where
# find_package(unofficial-sodium) is in scope (see CMakeLists.txt after add_subdirectory(src)).

# 7) Build summary
message(STATUS "dottalkpp: DOTTALK_WITH_DEV = ${DOTTALK_WITH_DEV}")
message(STATUS "dottalkpp: DOTTALK_WITH_TV  = ${DOTTALK_WITH_TV}")
message(STATUS "dottalkpp: DOTTALK_WITH_GUI = ${DOTTALK_WITH_GUI}")
message(STATUS "dottalkpp: DOTTALK_WITH_WX  = ${DOTTALK_WITH_WX}")

# DD-089H guarded Data Dictionary helper source wiring.
add_executable(ddict_export
  tools/ddict_export_main.cpp
  datadict/ddict_catalog_view.cpp
  datadict/ddict_dbf_reader.cpp
  datadict/ddict_read_helpers.cpp
)
target_compile_features(ddict_export PRIVATE cxx_std_20)
target_include_directories(ddict_export PRIVATE "${CMAKE_SOURCE_DIR}/include")
target_link_libraries(ddict_export PRIVATE xbase memo)

# These files support the refactored DDICT read-only catalog command surface.
if(TARGET dottalkpp)
  target_sources(dottalkpp PRIVATE
    datadict/ddict_read_helpers.cpp
    datadict/ddict_catalog_paths.cpp
    datadict/ddict_dbf_reader.cpp
    datadict/ddict_catalog_view.cpp
    datadict/ddict_object_resolver.cpp
    datadict/ddict_schema_model.cpp   # snapshot model: DDICT DIFF/ANOMALIES + Workbench Metadata (DQ-0094)
  )
endif()

# WM-2 (AIF-177): the DML statement result seam, end to end. Runs the built CLI
# on a throwaway data root and grades the SQLSTATE categories it reports.
if (BUILD_TESTING AND TARGET dottalkpp)
  add_test(NAME dottalkpp_sqlsel_statement_result_seam_test
    COMMAND "${CMAKE_COMMAND}"
            "-DDOTTALKPP=$<TARGET_FILE:dottalkpp>"
            "-DWORK=${CMAKE_BINARY_DIR}/test-work/sqlsel_statement_result_seam"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/sqlsel_statement_result_seam_test.cmake")
  # RECNO64 (AIF-027): SEEK, LOCATE, SQLSEL, COUNT and APPEND past 2^31-1 rows, on a
  # sparse table that takes a few KB of disk. Needs the LMDB tags.
  if (NOT DOTTALK_INDEX_MODE STREQUAL "NONE")
    add_executable(dottalkpp_cli_rows_past_int32_test
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cli_rows_past_int32.cpp")
    target_compile_features(dottalkpp_cli_rows_past_int32_test PRIVATE cxx_std_20)
    add_test(NAME dottalkpp_cli_rows_past_int32_test
      COMMAND dottalkpp_cli_rows_past_int32_test "$<TARGET_FILE:dottalkpp>"
              "${CMAKE_BINARY_DIR}/test-work/cli_rows_past_int32")
    set_tests_properties(dottalkpp_cli_rows_past_int32_test PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  endif()
  # AIF-186 ruling M-a: the golden bytes of every table and memo format.
  add_test(NAME dottalkpp_format_golden_bytes_tables_test
    COMMAND "${CMAKE_COMMAND}"
            "-DDOTTALKPP=$<TARGET_FILE:dottalkpp>"
            "-DWORK=${CMAKE_BINARY_DIR}/test-work/format_golden_bytes_tables"
            "-DFIXTURES=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/golden_formats"
            "-DSET=tables"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/format_golden_bytes_test.cmake")
  if (NOT DOTTALK_INDEX_MODE STREQUAL "NONE")
  # AIF-186 ruling M-a: the golden bytes of the INX, CNX and CDX containers.
  add_test(NAME dottalkpp_format_golden_bytes_indexes_test
    COMMAND "${CMAKE_COMMAND}"
            "-DDOTTALKPP=$<TARGET_FILE:dottalkpp>"
            "-DWORK=${CMAKE_BINARY_DIR}/test-work/format_golden_bytes_indexes"
            "-DFIXTURES=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/golden_formats"
            "-DSET=indexes"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/format_golden_bytes_test.cmake")
    # AIF-186 (owner "yes" 2026-12-09): LMDB KEY_FORMAT 3 -- equal keys in
    # record order, the LMDB_HOST stamp, and the two refusals. DQ-0213 step 4c:
    # the DELETED_ROWS_KEYED stamp and narrowing with deleted rows visible.
    add_test(NAME dottalkpp_lmdb_key_format_test
      COMMAND "${CMAKE_COMMAND}"
              "-DDOTTALKPP=$<TARGET_FILE:dottalkpp>"
              "-DWORK=${CMAKE_BINARY_DIR}/test-work/lmdb_key_format"
              -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/lmdb_key_format_test.cmake")
  endif()
  # The two index tests below need an index engine: the portable core presets
  # build with DOTTALK_INDEX_MODE NONE, where INX/CNX maintenance is not compiled.
  if (NOT DOTTALK_INDEX_MODE STREQUAL "NONE")
  # AIF-177 s7.0 item 5: buffered COMMIT re-sorts the attached INX (VFP + dBASE).
  add_test(NAME dottalkpp_inx_commit_routing_test
    COMMAND "${CMAKE_COMMAND}"
            "-DDOTTALKPP=$<TARGET_FILE:dottalkpp>"
            "-DWORK=${CMAKE_BINARY_DIR}/test-work/inx_commit_routing"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/inx_commit_routing_test.cmake")
  # AIF-177 WM-8a: a CNX record write keeps every tag current (x64 and VFP).
  add_test(NAME dottalkpp_cnx_every_tag_test
    COMMAND "${CMAKE_COMMAND}"
            "-DDOTTALKPP=$<TARGET_FILE:dottalkpp>"
            "-DWORK=${CMAKE_BINARY_DIR}/test-work/cnx_every_tag"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cnx_every_tag_test.cmake")
  # DEV-43: CNX on the vdisk (F7), ADDTAG on a built container (F8), keyed SEEK (s9).
  add_test(NAME dottalkpp_cnx_dev43_test
    COMMAND "${CMAKE_COMMAND}"
            "-DDOTTALKPP=$<TARGET_FILE:dottalkpp>"
            "-DWORK=${CMAKE_BINARY_DIR}/test-work/cnx_dev43"
            "-DSCRIPTS=${CMAKE_SOURCE_DIR}/dottalkpp/data/scripts"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cnx_dev43_regressions_test.cmake")
  endif()
  # OI-102: two programs write one record, or one CNX index, and both changes stay.
  find_package(Python3 COMPONENTS Interpreter)
  if (Python3_Interpreter_FOUND)
    set(_two_program_args "$<TARGET_FILE:dottalkpp>")
    if (DOTTALK_INDEX_MODE STREQUAL "NONE")
      list(APPEND _two_program_args --rows-only)
    endif()
    add_test(NAME dottalkpp_two_program_writes_test
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_two_program_writes_cli.py"
              ${_two_program_args})
    set_tests_properties(dottalkpp_two_program_writes_test PROPERTIES TIMEOUT 180)
    # AIF-038: indexed assignment through --script and DOTSCRIPT.
    add_test(NAME dottalkpp_array_assign_cli_test
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_array_assign_cli.py"
              "$<TARGET_FILE:dottalkpp>")
    set_tests_properties(dottalkpp_array_assign_cli_test PROPERTIES TIMEOUT 180)
    # SAVEPOINT and ROLLBACK TO over changes that wait for COMMIT.
    add_test(NAME dottalkpp_savepoint_test
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_savepoint_cli.py"
              "$<TARGET_FILE:dottalkpp>")
    set_tests_properties(dottalkpp_savepoint_test PROPERTIES TIMEOUT 180)
    # DQ-0466: SQLSEL reads a memo's text, never its object number.
    add_test(NAME dottalkpp_memo_in_sql_test
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_memo_in_sql_cli.py"
              "$<TARGET_FILE:dottalkpp>")
    set_tests_properties(dottalkpp_memo_in_sql_test PROPERTIES TIMEOUT 180)
    # AIF-218 M2: DotScript functions through --script and DOTSCRIPT.
    add_test(NAME dottalkpp_functions_test
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dotscript_functions_cli.py"
              "$<TARGET_FILE:dottalkpp>")
    set_tests_properties(dottalkpp_functions_test PROPERTIES TIMEOUT 180)
    # AIF-225: the CS101 examples in HELP /ED print what their pages say they print.
    add_test(NAME dottalkpp_cs101_examples_test
      COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cs101_examples_cli.py"
              "$<TARGET_FILE:dottalkpp>")
    set_tests_properties(dottalkpp_cs101_examples_test PROPERTIES TIMEOUT 180)
    # AIF-105: Cascade's accounting periods and posting, with a second session and kills.
    set(_glpost_args "$<TARGET_FILE:dottalkpp>")
    if (DOTTALK_INDEX_MODE STREQUAL "NONE")
      list(APPEND _glpost_args --no-index)   # no CDX in this build
    endif()
    add_test(NAME dottalkpp_cascade_glpost_test
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cascade_glpost_cli.py"
              ${_glpost_args})
    set_tests_properties(dottalkpp_cascade_glpost_test PROPERTIES TIMEOUT 180)
    # AIF-105: Cascade's Today list. Papers, shelf and ledger are saved as one step, also when the program is killed.
    add_test(NAME dottalkpp_cascade_today_test
      COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cascade_today.py"
              "$<TARGET_FILE:dottalkpp>")
    set_tests_properties(dottalkpp_cascade_today_test PROPERTIES TIMEOUT 600)
    # AIF-105: Cascade V2, one test for each gui/uidef/cascade_*_test.py. They need this program and Python, no window. A new file is picked up by itself.
    file(GLOB _cascade_v2_tests CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/gui/uidef/cascade_*_test.py")
    foreach(_file IN LISTS _cascade_v2_tests)
      get_filename_component(_name "${_file}" NAME_WE)
      add_test(NAME ${_name} COMMAND "${Python3_EXECUTABLE}" -B "${_file}" "$<TARGET_FILE:dottalkpp>")
      set_tests_properties(${_name} PROPERTIES TIMEOUT 900 LABELS cascade_v2)
    endforeach()
    # A refused LOCK and a failed USE are recorded as errors (2026-12-30).
    add_test(NAME dottalkpp_refused_lock_and_use_test
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_refused_lock_and_use_cli.py"
              "$<TARGET_FILE:dottalkpp>")
    set_tests_properties(dottalkpp_refused_lock_and_use_test PROPERTIES TIMEOUT 180)
    # APPEND n after a single APPEND or SET ORDER TO 0 stays on the fast path (2026-12-30).
    add_test(NAME dottalkpp_append_after_append_test
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_append_after_append_cli.py"
              ${_two_program_args})
    set_tests_properties(dottalkpp_append_after_append_test PROPERTIES TIMEOUT 180)
    # A COMMIT given again after it failed at the index adds no row twice (2026-12-31).
    add_test(NAME dottalkpp_commit_again_test
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_commit_again_cli.py"
              ${_two_program_args})
    set_tests_properties(dottalkpp_commit_again_test PROPERTIES TIMEOUT 180)
    # AUTOINC plan, step A2: a VFP field the table numbers, checked in the file's bytes.
    add_test(NAME dottalkpp_vfp_autoinc_test
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_vfp_autoinc_cli.py"
              "$<TARGET_FILE:dottalkpp>")
    set_tests_properties(dottalkpp_vfp_autoinc_test PROPERTIES TIMEOUT 180)
    # A row write the disk refused is not written later either (2026-12-31). The refusal needs Linux's prlimit.
    if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
      add_test(NAME dottalkpp_failed_row_write_test
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_failed_row_write_cli.py"
                "$<TARGET_FILE:dottalkpp>")
      set_tests_properties(dottalkpp_failed_row_write_test PROPERTIES TIMEOUT 180)
    endif()
    # TURBOPACK writes the end-of-file mark at the end, not over the first record's delete flag.
    add_test(NAME dottalkpp_turbopack_eof_test
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_turbopack_eof_cli.py"
              "$<TARGET_FILE:dottalkpp>")
    set_tests_properties(dottalkpp_turbopack_eof_test PROPERTIES TIMEOUT 180)
    # AIF-219 E15: unclosed blocks through --script and DOTSCRIPT.
    add_test(NAME dottalkpp_unclosed_blocks_cli_test
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_unclosed_blocks_cli.py"
              "$<TARGET_FILE:dottalkpp>")
    set_tests_properties(dottalkpp_unclosed_blocks_cli_test PROPERTIES TIMEOUT 300)
    if (DOTTALK_WITH_DEV)
      add_test(NAME dottalkpp_hier_cli_test
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_hier_cli.py"
                "$<TARGET_FILE:dottalkpp>")
      set_tests_properties(dottalkpp_hier_cli_test PROPERTIES TIMEOUT 240)
    endif()
    # AIF-220: DO prefers .prg; DOTSCRIPT runs .dts only.
    add_test(NAME dottalkpp_do_prg_lookup_cli_test
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_do_prg_lookup_cli.py"
              "$<TARGET_FILE:dottalkpp>")
    set_tests_properties(dottalkpp_do_prg_lookup_cli_test PROPERTIES TIMEOUT 180)
    # AIF-224: the first line DOT <version> decides. Without Dot, nothing in the file runs.
    add_test(NAME dottalkpp_dot_first_line_cli_test
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dot_first_line_cli.py"
              "$<TARGET_FILE:dottalkpp>" $<$<BOOL:${DOTTALK_COMPONENT_DOT}>:--dot>)
    set_tests_properties(dottalkpp_dot_first_line_cli_test PROPERTIES TIMEOUT 180)
    # AIF-224: the Dot test programs give their expected results in the engine.
    if (DOTTALK_COMPONENT_DOT)
      add_test(NAME dottalkpp_dot_programs_cli_test
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dot_programs_cli.py"
                "$<TARGET_FILE:dottalkpp>")
      set_tests_properties(dottalkpp_dot_programs_cli_test PROPERTIES TIMEOUT 300)
      # The examples of the two Dot chapters of the user manual print what the page says.
      add_test(NAME dottalkpp_dot_manual_cli_test
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dot_manual_cli.py"
                "$<TARGET_FILE:dottalkpp>")
      set_tests_properties(dottalkpp_dot_manual_cli_test PROPERTIES TIMEOUT 300)
    endif()
    # A unique key whose data.mdb was lost while its stamp.txt stayed still refuses repeats.
    if (NOT DOTTALK_INDEX_MODE STREQUAL "NONE" AND NOT DOTTALK_INDEX_MODE STREQUAL "LEGACY")
      add_test(NAME dottalkpp_lost_key_index_test
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_lost_key_index_cli.py"
                "$<TARGET_FILE:dottalkpp>")
      set_tests_properties(dottalkpp_lost_key_index_test PROPERTIES TIMEOUT 180)
    endif()
  endif()
  # AIF-192: TALK with no model server fails cleanly, refuses cloud models,
  # and leaves SET TALK alone. Needs no AI on the build host.
  add_test(NAME dottalkpp_talk_mode_test
    COMMAND "${CMAKE_COMMAND}"
            "-DDOTTALKPP=$<TARGET_FILE:dottalkpp>"
            "-DWORK=${CMAKE_BINARY_DIR}/test-work/talk_mode"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/talk_mode_test.cmake")
  # AIF-195 C2: the CONCH client answers cleanly with no BBS daemon, finds the
  # member's token file and never prints the token. Needs no daemon.
  add_test(NAME dottalkpp_conch_cli_test
    COMMAND "${CMAKE_COMMAND}"
            "-DDOTTALKPP=$<TARGET_FILE:dottalkpp>"
            "-DWORK=${CMAKE_BINARY_DIR}/test-work/conch_cli"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/conch_cli_test.cmake")
endif()

# AIF-177 WM-3 drift gate. The ODBC driver (bindings/odbc) is its own CMake
# project that compiles engine sources out of THIS tree by path, and until now
# only the ODBC inspection harness built it -- so a commit could break the
# driver with every CLI gate green. This builds the driver from the same commit
# into the build tree and runs the driver's own tests, so one CTest run proves
# both. Windows x64 only, because the driver is.
if (BUILD_TESTING AND WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 8)
  # Only Visual Studio generators take a platform; Ninja (the CI Windows job)
  # refuses one, and gets x64 from the developer prompt it runs in instead.
  set(_odbc_check_generator_args)
  if (CMAKE_GENERATOR MATCHES "^Visual Studio")
    set(_odbc_check_generator_args --build-generator-platform x64)
  elseif (CMAKE_MAKE_PROGRAM)
    set(_odbc_check_generator_args --build-makeprogram "${CMAKE_MAKE_PROGRAM}")
  endif()
  add_test(NAME odbc_driver_build_and_test
    COMMAND "${CMAKE_CTEST_COMMAND}"
            --build-and-test
            "${CMAKE_SOURCE_DIR}/bindings/odbc"
            "${CMAKE_BINARY_DIR}/odbc-check"
            --build-generator "${CMAKE_GENERATOR}"
            ${_odbc_check_generator_args}
            --build-config $<CONFIG>
            --build-noclean
            --test-command "${CMAKE_CTEST_COMMAND}" -C $<CONFIG> --output-on-failure)
  set_tests_properties(odbc_driver_build_and_test PROPERTIES
    LABELS "odbc" TIMEOUT 1800)
endif()

# AIF-177 WM-3d: per-connection table-state stores. Same trio of translation
# units as dottalkpp_journal_version_gate_test (src/tests/CMakeLists.txt),
# declared here because that file is being edited by another lane.
if (BUILD_TESTING AND TARGET xbase)
  add_executable(dottalkpp_table_state_store_test
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_table_state_store.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/table_state.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/table_row_locks.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/common/path_state.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/group_log.cpp
    # AIF-177 WM-11: journal replay mints a SQL-inserted row's keys
    # (row_key_plan.cpp, which reads the unique registry).
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/row_key_plan.cpp
    # Shared APPEND key diagnostics use the shell-free catalog router.
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/table_core_output.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/help/helpdata_messages.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/unique_registry.cpp
    # AIF-184 P4: unique_registry.cpp asks the table's database for its
    # UNIQUE fields (rules::unique_fields_for_area, rule_catalog.cpp).
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/rule_catalog.cpp)
  target_link_libraries(dottalkpp_table_state_store_test PRIVATE xbase memo)
  target_include_directories(dottalkpp_table_state_store_test PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/src/cli)
  add_test(NAME dottalkpp_table_state_store_test COMMAND dottalkpp_table_state_store_test)
endif()
# AIF-197 S0: the shared HTTP client's portable half (URL cracking with the
# query string kept, loopback test, credential redaction). No network unless
# DOTTALK_HTTP_TEST_URL is set.
if (BUILD_TESTING)
  add_executable(dottalkpp_finish_temp_table_test
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_finish_temp_table.cpp)
  target_compile_features(dottalkpp_finish_temp_table_test PRIVATE cxx_std_17)
  add_test(NAME dottalkpp_finish_temp_table_test
    COMMAND dottalkpp_finish_temp_table_test
      "${CMAKE_CURRENT_BINARY_DIR}/finish_temp_table_$<CONFIG>")

  add_executable(dottalkpp_http_client_test
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_http_client.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/net/http_client.cpp)
  target_include_directories(dottalkpp_http_client_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
  target_compile_features(dottalkpp_http_client_test PRIVATE cxx_std_17)
  x64base_link_http_client(dottalkpp_http_client_test)
  add_test(NAME dottalkpp_http_client_test COMMAND dottalkpp_http_client_test)
  # AIF-038: indexed assignment in the array core.
  add_executable(dottalkpp_array_assign_test
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_array_assign.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xexpr/var_store.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xexpr/array_value.cpp)
  target_include_directories(dottalkpp_array_assign_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  target_compile_features(dottalkpp_array_assign_test PRIVATE cxx_std_17)
  add_test(NAME dottalkpp_array_assign_test COMMAND dottalkpp_array_assign_test)
  # Columnar CG-1 (DQ-0245, ruling CG-c): the column copy's computed values
  # round exactly as the row path's std::to_string / std::stod round trip.
  add_executable(dottalkpp_text_round_test ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_text_round.cpp)
  target_include_directories(dottalkpp_text_round_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  target_compile_features(dottalkpp_text_round_test PRIVATE cxx_std_17)
  add_test(NAME dottalkpp_text_round_test COMMAND dottalkpp_text_round_test)
  # AIF-218 M2: the DotScript call stack on its own.
  add_executable(dottalkpp_frames_test
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dotscript_frames.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/dotscript_frames.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xexpr/var_store.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xexpr/array_value.cpp)
  target_include_directories(dottalkpp_frames_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  add_test(NAME dottalkpp_frames_test COMMAND dottalkpp_frames_test)
  # AIF-219 M5 (E4a): read-only error probe functions ERROR_STATE() and ERROR_GEN().
  add_executable(dottalkpp_error_probe_test
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_error_probe.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/expr/fn_error.cpp)
  target_include_directories(dottalkpp_error_probe_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  target_compile_features(dottalkpp_error_probe_test PRIVATE cxx_std_17)
  add_test(NAME dottalkpp_error_probe_test COMMAND dottalkpp_error_probe_test)
  # AIF-201 D4 (DQ-0012): every expression function declares its argument and
  # result types, and each builtin's answers fit what it declares.
  add_executable(dottalkpp_function_signature_test
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_function_signature.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/datadict/ddict_dbf_reader.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/datadict/ddict_read_helpers.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/expr/function_signature.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/expr/function_catalog.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/expr/fn_string.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/expr/fn_date.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/expr/fn_numeric.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/expr/fn_error.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/expr/date/date_arith.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/expr/date/date_utils.cpp)
  target_compile_definitions(dottalkpp_function_signature_test PRIVATE SQLSEL_CORE_ONLY)
  target_include_directories(dottalkpp_function_signature_test PRIVATE
    ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src)
  target_compile_features(dottalkpp_function_signature_test PRIVATE cxx_std_17)
  add_test(NAME dottalkpp_function_signature_test COMMAND dottalkpp_function_signature_test
    ${CMAKE_SOURCE_DIR}/dottalkpp/data/metadata)
  # DQ-0069: a command's usage line either reads completely, as words and
  # blanks, or is refused with a reason.
  add_executable(dottalkpp_usage_line_test
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_usage_line.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/usage_line.cpp)
  target_include_directories(dottalkpp_usage_line_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  target_compile_features(dottalkpp_usage_line_test PRIVATE cxx_std_17)
  add_test(NAME dottalkpp_usage_line_test COMMAND dottalkpp_usage_line_test)
  # AIF-201 D4 (DQ-0012): what DESCRIBE EXPR says an expression returns, held
  # against the evaluator's own answers.
  add_executable(dottalkpp_expression_type_test
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_expression_type.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/expr/expression_type.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/expr/function_signature.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/expr/function_catalog.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/expr/api.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/expr/lexer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/expr/parser.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/expr/eval.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/expr/text_compare.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/expr/fn_string.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/expr/fn_date.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/expr/fn_numeric.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/expr/fn_error.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/expr/date/date_arith.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/expr/date/date_utils.cpp)
  target_compile_definitions(dottalkpp_expression_type_test PRIVATE SQLSEL_CORE_ONLY)
  target_include_directories(dottalkpp_expression_type_test PRIVATE
    ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src)
  target_compile_features(dottalkpp_expression_type_test PRIVATE cxx_std_17)
  add_test(NAME dottalkpp_expression_type_test COMMAND dottalkpp_expression_type_test)
  # DQ-0250 step 1: long decimal texts compare by their digits, not as doubles.
  add_executable(dottalkpp_exact_number_test ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_exact_number.cpp)
  target_include_directories(dottalkpp_exact_number_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  target_compile_features(dottalkpp_exact_number_test PRIVATE cxx_std_17)
  add_test(NAME dottalkpp_exact_number_test COMMAND dottalkpp_exact_number_test)
  # DQ-0235 step 1: exact decimal arithmetic; the cases are Python's answers.
  add_executable(dottalkpp_exact_decimal_test ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_exact_decimal.cpp)
  target_include_directories(dottalkpp_exact_decimal_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  target_compile_features(dottalkpp_exact_decimal_test PRIVATE cxx_std_17)
  add_test(NAME dottalkpp_exact_decimal_test COMMAND dottalkpp_exact_decimal_test)
  # DQ-0250 step 2: the 8-byte index key of a T field (xindex/datetime_key.hpp).
  add_executable(dottalkpp_datetime_key_test ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_datetime_key.cpp)
  target_link_libraries(dottalkpp_datetime_key_test PRIVATE xbase)
  target_include_directories(dottalkpp_datetime_key_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  target_compile_features(dottalkpp_datetime_key_test PRIVATE cxx_std_17)
  add_test(NAME dottalkpp_datetime_key_test COMMAND dottalkpp_datetime_key_test)
  # DQ-0250 step 3: a T field reads and writes milliseconds (field_codec.cpp).
  add_executable(dottalkpp_datetime_codec_test ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_datetime_codec.cpp)
  target_link_libraries(dottalkpp_datetime_codec_test PRIVATE xbase)
  target_include_directories(dottalkpp_datetime_codec_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
  target_compile_features(dottalkpp_datetime_codec_test PRIVATE cxx_std_17)
  add_test(NAME dottalkpp_datetime_codec_test COMMAND dottalkpp_datetime_codec_test)
  # AIF-205 C0: the ODBC client adapter. Portable checks always; live checks
  # against a copy of the tracked Chinook.db when a driver manager is linked
  # and a "SQLite3" ODBC driver is installed (SKIPPED otherwise).
  if (DOTTALK_COMPONENT_EXTERNAL)
    add_executable(dottalkpp_odbc_client_test
      ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_odbc_client.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/odbc_client/odbc_client_text.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/odbc_client/odbc_client_live.cpp)
    target_include_directories(dottalkpp_odbc_client_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
    target_compile_features(dottalkpp_odbc_client_test PRIVATE cxx_std_17)
    x64base_link_odbc_client(dottalkpp_odbc_client_test)
    add_test(NAME dottalkpp_odbc_client_test
             COMMAND dottalkpp_odbc_client_test ${CMAKE_SOURCE_DIR}/dottalkpp/data/systems/chinook/sqlite/Chinook.db)
  endif()
  # AIF-199 S1: offline checks of the M365 sign-in helper (no network, msal mocked;
  # the cache tests skip when msal-extensions is not installed).
  if (DOTTALK_COMPONENT_EXTERNAL)
    find_package(Python3 COMPONENTS Interpreter)
    if (Python3_Interpreter_FOUND)
      add_test(NAME m365_token_helper_test
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/dottalkpp/tools/m365/test_m365_token.py)
      # AIF-198 C4: CANVAS CLIENT / LOGIN / LOGOUT end to end against the
      # offline fixture server (fake keys and tokens; scratch state only).
      add_test(NAME canvas_oauth_e2e
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/labtalk/canvas/fixtures/canvas_oauth_e2e.py
                --exe $<TARGET_FILE:dottalkpp>)
      # AIF-223: GOOGLE end to end against a stand-in server on this machine.
      add_test(NAME google_e2e
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/dottalkpp/tools/google/google_e2e.py
                --exe $<TARGET_FILE:dottalkpp>)
    endif()
  endif()
endif()
# AIF-186 (rulings M-a2, M-b): the generated on-disk format codecs.
#   *_codec_dbf_header_test : byte literals, so it proves little-endian output
#                             on ANY host (x86 now, s390x under QEMU later).
#   *_format_spec_drift_test: the checked-in generated codecs and format docs
#                             match what the specs generate today.
if (BUILD_TESTING)
  add_executable(dottalkpp_format_codec_dbf_header_test
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_format_codec_dbf_header.cpp)
  target_include_directories(dottalkpp_format_codec_dbf_header_test PRIVATE
    ${CMAKE_SOURCE_DIR}/include)
  target_compile_features(dottalkpp_format_codec_dbf_header_test PRIVATE cxx_std_20)
  add_test(NAME dottalkpp_format_codec_dbf_header_test
           COMMAND dottalkpp_format_codec_dbf_header_test)
  # The x64 header extension and field metadata (endian/x64-header).
  add_executable(dottalkpp_format_codec_x64_header_test
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_format_codec_x64_header.cpp)
  target_include_directories(dottalkpp_format_codec_x64_header_test PRIVATE
    ${CMAKE_SOURCE_DIR}/include)
  target_compile_features(dottalkpp_format_codec_x64_header_test PRIVATE cxx_std_20)
  add_test(NAME dottalkpp_format_codec_x64_header_test
           COMMAND dottalkpp_format_codec_x64_header_test)
  # The DTX memo store (endian/x64-memo).
  add_executable(dottalkpp_format_codec_dtx_test
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_format_codec_dtx.cpp)
  target_include_directories(dottalkpp_format_codec_dtx_test PRIVATE
    ${CMAKE_SOURCE_DIR}/include)
  target_compile_features(dottalkpp_format_codec_dtx_test PRIVATE cxx_std_20)
  add_test(NAME dottalkpp_format_codec_dtx_test
           COMMAND dottalkpp_format_codec_dtx_test)
  # The house CDX container (endian/cdx-house).
  add_executable(dottalkpp_format_codec_cdx_test
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_format_codec_cdx.cpp)
  target_include_directories(dottalkpp_format_codec_cdx_test PRIVATE
    ${CMAKE_SOURCE_DIR}/include)
  target_compile_features(dottalkpp_format_codec_cdx_test PRIVATE cxx_std_20)
  add_test(NAME dottalkpp_format_codec_cdx_test
           COMMAND dottalkpp_format_codec_cdx_test)
  # The house CNX container (endian/cnx-house).
  add_executable(dottalkpp_format_codec_cnx_test
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_format_codec_cnx.cpp)
  target_include_directories(dottalkpp_format_codec_cnx_test PRIVATE
    ${CMAKE_SOURCE_DIR}/include)
  target_compile_features(dottalkpp_format_codec_cnx_test PRIVATE cxx_std_20)
  add_test(NAME dottalkpp_format_codec_cnx_test
           COMMAND dottalkpp_format_codec_cnx_test)

  # The local index stub, SCX and SIX (endian/local-index).
  add_executable(dottalkpp_format_codec_local_index_test
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_format_codec_local_index.cpp)
  target_include_directories(dottalkpp_format_codec_local_index_test PRIVATE
    ${CMAKE_SOURCE_DIR}/include)
  target_compile_features(dottalkpp_format_codec_local_index_test PRIVATE cxx_std_20)
  add_test(NAME dottalkpp_format_codec_local_index_test
           COMMAND dottalkpp_format_codec_local_index_test)

  # The XIDX save file of the map-backed B+tree backend (endian/bptree-xidx).
  # The backend source is compiled in: it has no library of its own.
  add_executable(dottalkpp_bptree_xidx_bytes_test
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_bptree_xidx_bytes.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xindex/bptree_backend.cpp)
  target_include_directories(dottalkpp_bptree_xidx_bytes_test PRIVATE
    ${CMAKE_SOURCE_DIR}/include)
  target_compile_features(dottalkpp_bptree_xidx_bytes_test PRIVATE cxx_std_20)
  add_test(NAME dottalkpp_bptree_xidx_bytes_test
           COMMAND dottalkpp_bptree_xidx_bytes_test)

  # The in-memory B+tree (include/xindex/bptree.hpp) against a std::set oracle:
  # random inserts/erases, separator-key erase, merge/borrow, BPT2 round trip,
  # BPT1 read, damaged-stream refusal. Header-only, no library needed.
  add_executable(dottalkpp_bptree_oracle_test
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_bptree_oracle.cpp)
  target_include_directories(dottalkpp_bptree_oracle_test PRIVATE
    ${CMAKE_SOURCE_DIR}/include)
  target_compile_features(dottalkpp_bptree_oracle_test PRIVATE cxx_std_20)
  add_test(NAME dottalkpp_bptree_oracle_test
           COMMAND dottalkpp_bptree_oracle_test)

  find_package(Python3 COMPONENTS Interpreter REQUIRED)
  add_test(NAME dottalkpp_format_spec_drift_test
           COMMAND "${Python3_EXECUTABLE}"
                   "${CMAKE_SOURCE_DIR}/tools/formats/gen_format_codecs.py"
                   --check --root "${CMAKE_SOURCE_DIR}")
endif()
# ---- Demos (AIF-173, option C ruled 2026-12-09) ----
# One CTest per narrated demo in dottalkpp/data/scripts/demos. The runner
# replays the demo and compares it with its golden transcript. It reports
# CURRENT or DRIFTED, not PASS: a demo asserts nothing, and its paired
# regression specs are the evidence. Label "demo" keeps these apart from
# the curated regression count.
# The runner uses the STAGED runtime exe (dottalkpp/bin, beside its .ini),
# not $<TARGET_FILE:dottalkpp>, because a bare build exe has no .ini and
# resolves the data root as data/data. Stage with build.ps1 or datarun.ps1
# before ctest -L demo.
# The tours show index and column-copy (BUILDCOL) lines, so an index-free build
# cannot replay them: they are registered where that engine is compiled, like
# the index tests above (DQ-0264).
if (BUILD_TESTING AND TARGET dottalkpp AND NOT DOTTALK_INDEX_MODE STREQUAL "NONE")
  find_package(Python3 COMPONENTS Interpreter REQUIRED)
  file(GLOB _dottalk_demo_scripts CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/dottalkpp/data/scripts/demos/*.dts")
  foreach(_demo IN LISTS _dottalk_demo_scripts)
    get_filename_component(_demo_name "${_demo}" NAME_WE)
    add_test(
      NAME dottalkpp_demo_${_demo_name}
      COMMAND "${Python3_EXECUTABLE}"
              "${CMAKE_SOURCE_DIR}/tools/demos/run_demo.py"
              ${_demo_name}
    )
    set_tests_properties(dottalkpp_demo_${_demo_name} PROPERTIES LABELS "demo")
  endforeach()
endif()
