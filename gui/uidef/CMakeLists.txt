cmake_minimum_required(VERSION 3.21)

# ============================================================================

# The sample below remains standalone. The commissioned Workbench uses the root
# DOTTALK_BUILD_UIDEF_WORKBENCH option and the complete shared command runtime;
# its host and the prompt execute the same language on their bound engine.
# uidef_wx_demo -- build a wx frontend FROM A UIDEF DOCUMENT. AIF-120 R76.
#
# WHAT IS ACTUALLY BEING BUILT
#   A UIDEF document is a DBF "design table". This target treats it as a SOURCE:
#   author the document, generate C++ from it, compile the C++, link it against
#   the engine. `cmake --build` does all four. That is the point of the lane --
#   if the document is a source, the build should say so.
#
#       author_cases.py / author_frame.py   ->  FRAMEDEMO.DBF     (the document)
#       uidef_wx.py --stream                ->  framedemo_ui.cpp  (generated C++)
#       wx_host.cpp                         ->  the host (R72)
#
#   Nothing here is checked in except the scripts. The .DBF and the .cpp are
#   build outputs, which is why R75 made the fixtures reproducible rather than
#   committing them.
#
# STANDALONE, ON PURPOSE -- the pydottalk precedent (AIF-119)
#   Configuring the root build to produce one window would also build dottalkpp:
#   roughly 400 cmd_*.cpp, plus whatever else is on by default. pydottalk hit
#   exactly this in August and the answer was a standalone project that adds the
#   libraries it needs by DOTTALK_ROOT and lets them describe themselves. Same
#   answer here, same reason, and this file does not restate one line of
#   src/xbase, src/memo, src/xexpr or src/help.
#
# NOT `DOTTALK_WITH_WX`, AND NOT `DOTTALK_WITH_GUI`
#   The root CMakeLists already has both:
#       DOTTALK_WITH_GUI  "Build GUI-neutral application services"       OFF
#       DOTTALK_WITH_WX   "Build wxWidgets windowed GUI frontend"        OFF
#   Owner, 2026-08-20: those two build the **template samples** -- the wx GUIs
#   written in parallel as tests, for someone to copy from. They are not a
#   permanent product and this target is not one of them.
#
#   2026-12-15, owner: "the generated one outgrew the internal copy. freeze
#   app_gui as alpha/exp. I accept the recommendation to make arctictalk
#   workbench our house gui." The Workbench below (arctictalk_workbench, under
#   DOTTALK_BUILD_UIDEF_WORKBENCH) is the HOUSE GUI, launched by WORKBENCH and
#   built with the CLI by build.ps1 / pro-md. dottalk_wb (DOTTALK_WITH_WX,
#   launched by APPGUI / GUI) is frozen as alpha/experimental. uidef_wx_demo and
#   the other small samples are still samples and still attach to no switch.
#
#   So this file defines its own target and does not attach to either switch.
#   Wiring `uidef_wx_demo` into `DOTTALK_WITH_WX` would fuse a generated frontend
#   into the sample's build and make one option mean two things. If the root
#   build should ever gain this target, the house pattern is a new option plus a
#   `cmake/AddUidefWxIfPresent.cmake` on the AddPydotTalkIfPresent model -- an
#   owner decision, not made here.
#
# THE ONE LIST THIS FILE DOES CARRY, AND WHY IT IS NOT A DUPLICATE
#   Measured with `nm` (R72 section 5c): a wx frontend that fills one grid needs
#   46 house translation units. 16 of them already belong to a library target and
#   are linked, never re-listed. The other 29 belong to NO library -- they are
#   globbed straight into the dottalkpp executable by src/CMakeLists.txt:92.
#   Listing them here is not a second copy of someone's list; it is the first
#   list those files have ever had.
#
#   The right end state is a `dottalk_cli_rt` static library that both dottalkpp
#   and this target link. That is an engine-build change, it belongs to whoever
#   owns src/CMakeLists.txt, and it is R61's boundary with a build consequence.
#   Until then this list drifts LOUDLY: a new dependency fails at link, not
#   silently at runtime.
# ============================================================================

if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
  set(UIDEF_STANDALONE TRUE)
else()
  set(UIDEF_STANDALONE FALSE)
endif()

if(UIDEF_STANDALONE)
  project(uidef_wx_demo LANGUAGES CXX)
  set(CMAKE_CXX_STANDARD 20)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  set(CMAKE_CXX_EXTENSIONS OFF)
  # The root build supplies these to engine libraries too. Without NOMINMAX,
  # Windows headers turn numeric_limits::max() into a macro invocation.
  if(WIN32)
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
  endif()
endif()

# ---- Locate the repository, and fail HERE if it is wrong -------------------
# gui/uidef/ -> gui/ -> repo root. Verified against a file that exists only at
# the root, so a wrong answer fails at configure rather than as a missing-header
# error two hundred lines into the build. Same check pydottalk makes.
if(NOT DEFINED DOTTALK_ROOT OR DOTTALK_ROOT STREQUAL "")
  get_filename_component(DOTTALK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
  set(DOTTALK_ROOT "${DOTTALK_ROOT}" CACHE INTERNAL "DotTalk++ repository root")
endif()
if(NOT EXISTS "${DOTTALK_ROOT}/include/xbase.hpp")
  message(FATAL_ERROR
    "uidef: DOTTALK_ROOT resolved to '${DOTTALK_ROOT}', which does not contain "
    "include/xbase.hpp. Standalone expects this file at <repo>/gui/uidef/.")
endif()

option(DOTTALK_WITH_INDEX "Enable LMDB-backed xindex support" OFF)
set(UIDEF_DOCUMENT "FRAMEDEMO" CACHE STRING
    "UIDEF document stem to build a frontend from")
# Which authoring script writes that document. author_frame.py (the ERSATZ
# frame) by default; author_cascade.py writes CASCADEAPP, the Cascade ERP
# sample app (2026-12-16).
set(UIDEF_AUTHOR "author_frame.py" CACHE STRING
    "Authoring script (in this directory) that writes UIDEF_DOCUMENT")

find_package(wxWidgets REQUIRED COMPONENTS core base)
include(${wxWidgets_USE_FILE})

find_package(Python3 REQUIRED COMPONENTS Interpreter)

# ---- Globals the ROOT build supplies silently ------------------------------
# AIF-118 measured this exact failure for pydottalk: "extracting it exposed four
# globals the parent had been supplying silently", and the FIRST item on that
# list was the generated `dottalk/build_vectors.hpp`. Standalone hits the same
# two, and neither is subtle once seen -- xbase.hpp includes build_vectors.hpp
# unconditionally, and src/help includes "cli/...", so both need a path nobody
# below the root sets.
#
# Reused, not restated: this runs the root's own build_vectors.cmake and its own
# .hpp.in template. A second hand-kept capacity table would be exactly the
# drift AIF-119 forbids.
include("${DOTTALK_ROOT}/config/build_vectors.cmake")
configure_file(
    "${DOTTALK_ROOT}/config/build_vectors.hpp.in"
    "${CMAKE_BINARY_DIR}/generated/dottalk/build_vectors.hpp"
    @ONLY)

# Directory-scoped ON PURPOSE: the library subprojects below do not take include
# paths as parameters, and the root build sets these the same way for the same
# reason (root CMakeLists.txt:300).
include_directories(
    "${CMAKE_BINARY_DIR}/generated"
    "${DOTTALK_ROOT}/include"
    "${DOTTALK_ROOT}/src"
    "${DOTTALK_ROOT}/src/cli")

# ---- The libraries describe themselves -------------------------------------
if(UIDEF_STANDALONE)
  add_subdirectory("${DOTTALK_ROOT}/src/xbase" "${CMAKE_BINARY_DIR}/xbase")
  add_subdirectory("${DOTTALK_ROOT}/src/memo"  "${CMAKE_BINARY_DIR}/memo")
  add_subdirectory("${DOTTALK_ROOT}/src/xexpr" "${CMAKE_BINARY_DIR}/xexpr")
  add_subdirectory("${DOTTALK_ROOT}/src/help"  "${CMAKE_BINARY_DIR}/help")
endif()

# ---- The 31 files no library owns -------------------------------------------
set(UIDEF_CLI_SOURCES
  src/cli/command_catalog.cpp      src/cli/command_output.cpp
  src/cli/db_tuple_stream.cpp      src/cli/memo_display.cpp
  src/cli/filters/filter_registry.cpp # DbTupleStream checks row visibility
  src/cli/order_state.cpp          src/cli/output_router.cpp
  src/cli/predicate_chain.cpp      src/cli/predicate_eval.cpp
  src/cli/relations_status.cpp     src/cli/set_relations.cpp
  src/cli/table_state.cpp          src/cli/tuple_builder.cpp
  src/cli/table_row_locks.cpp
  src/cli/workarea_util.cpp        src/cli/workareas_engine_bridge.cpp
  src/cli/expr/api.cpp             src/cli/expr/eval.cpp
  src/cli/expr/fn_custom.cpp       src/cli/expr/fn_date.cpp
  src/cli/expr/fn_error.cpp        src/cli/expr/fn_numeric.cpp
  src/cli/expr/fn_string.cpp
  src/cli/expr/glue_xbase.cpp      src/cli/expr/lexer.cpp
  src/cli/expr/parser.cpp          src/cli/expr/rhs_eval.cpp
  src/cli/expr/text_compare.cpp    src/cli/expr/value_eval.cpp
  src/cli/expr/date/date_arith.cpp src/cli/expr/date/date_utils.cpp
  src/common/path_resolver.cpp     src/common/path_state.cpp
  src/sqlsel/mode.cpp              src/cli/group_log.cpp
  src/cli/row_key_plan.cpp         src/cli/unique_registry.cpp
  src/cli/table_core_output.cpp    # localized row key diagnostics
  src/cli/rule_catalog.cpp         # AIF-184 P4: unique_registry asks the database
  src/cli/order_iterator.cpp       # db_tuple_stream walks orders through it (measured 2026-12-16)
  src/cli/display_catalog_read.cpp # AIF-201 D5a: a stream grid reads DESCRIBE (captions, formats)
)
list(TRANSFORM UIDEF_CLI_SOURCES PREPEND "${DOTTALK_ROOT}/")
foreach(_s IN LISTS UIDEF_CLI_SOURCES)
  if(NOT EXISTS "${_s}")
    message(FATAL_ERROR "uidef: closure source missing: ${_s}")
  endif()
endforeach()

# ---- The document is a build input ------------------------------------------
set(_doc "${CMAKE_CURRENT_BINARY_DIR}/${UIDEF_DOCUMENT}.DBF")
set(_gen "${CMAKE_CURRENT_BINARY_DIR}/${UIDEF_DOCUMENT}_ui.cpp")

add_custom_command(
  OUTPUT "${_doc}"
  COMMAND ${CMAKE_COMMAND} -E env PYTHONDONTWRITEBYTECODE=1
          ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/${UIDEF_AUTHOR}"
          "${UIDEF_DOCUMENT}"
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
  DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${UIDEF_AUTHOR}"
          "${CMAKE_CURRENT_SOURCE_DIR}/uidef.py"
  COMMENT "UIDEF: authoring document ${UIDEF_DOCUMENT}.DBF")

add_custom_command(
  OUTPUT "${_gen}"
  COMMAND ${CMAKE_COMMAND} -E env PYTHONDONTWRITEBYTECODE=1
          ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/uidef_wx.py"
          "${_doc}" "${_gen}" --stream
  DEPENDS "${_doc}"
          "${CMAKE_CURRENT_SOURCE_DIR}/uidef_wx.py"
          "${CMAKE_CURRENT_SOURCE_DIR}/uidef.py"
  COMMENT "UIDEF: generating wx C++ from ${UIDEF_DOCUMENT}.DBF")

# WIN32 is ignored everywhere except Windows, where it is the difference between
# a GUI-subsystem executable and a console one. wx supplies WinMain on Windows,
# so a console-subsystem target is the classic first MSVC link failure for a wx
# CMake project -- an unresolved entry point, with nothing about it that names wx.
# Added unqualified because it costs the Linux build nothing (R87).
if(UIDEF_STANDALONE)
# uidef_data_local.cpp: the in-process data provider behind the generated
# file's data seam (uidef_data.hpp, owner 2026-12-17 "go client mode").
add_executable(uidef_wx_demo WIN32 "${_gen}" wx_host.cpp uidef_data_local.cpp uidef_grid.cpp uidef_paper.cpp ${UIDEF_CLI_SOURCES})

target_include_directories(uidef_wx_demo PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${DOTTALK_ROOT}/include"
  "${DOTTALK_ROOT}/src"
  "${DOTTALK_ROOT}/src/cli"
  "${DOTTALK_ROOT}/generated")

target_link_libraries(uidef_wx_demo PRIVATE
  xbase memo xexpr dottalk_helpdata ${wxWidgets_LIBRARIES})

target_compile_definitions(uidef_wx_demo PRIVATE
  DOTTALK_WITH_INDEX=$<BOOL:${DOTTALK_WITH_INDEX}>)

if(EXISTS "${DOTTALK_ROOT}/cmake/MSVCWarnings.cmake")
  include("${DOTTALK_ROOT}/cmake/MSVCWarnings.cmake")
  target_enable_warnings(uidef_wx_demo)
endif()

message(STATUS "uidef: document=${UIDEF_DOCUMENT}  index=${DOTTALK_WITH_INDEX}  root=${DOTTALK_ROOT}")

endif()

# A separate product document. Existing examples and APPGUI stay independent.
option(UIDEF_BUILD_WORKBENCH "Build the generated live and saved workspace Workbench" OFF)
if(UIDEF_BUILD_WORKBENCH)
  if(NOT TARGET dottalk_cli_runtime)
    message(FATAL_ERROR "Workbench requires the root build with DOTTALK_BUILD_UIDEF_WORKBENCH=ON; use build_workbench.py. Standalone samples remain available.")
  endif()
  set(_wb_doc "${CMAKE_CURRENT_BINARY_DIR}/WORKBENCH.DBF")
  set(_wb_cpp "${CMAKE_CURRENT_BINARY_DIR}/WORKBENCH_ui.cpp")
  add_custom_command(OUTPUT "${_wb_doc}" "${CMAKE_CURRENT_BINARY_DIR}/WORKBENCH.FPT"
    COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/author_workbench.py" WORKBENCH
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    DEPENDS author_workbench.py uidef.py
    COMMENT "UIDEF: authoring the Workbench design table")
  add_custom_command(OUTPUT "${_wb_cpp}"
    COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/uidef_wx.py"
            "${_wb_doc}" "${_wb_cpp}" --dispatch
    DEPENDS "${_wb_doc}" "${CMAKE_CURRENT_BINARY_DIR}/WORKBENCH.FPT" uidef_wx.py uidef.py
    COMMENT "UIDEF: generating the Workbench frontend")
  add_library(uidef_catalog STATIC workbench_catalog.cpp)
  target_link_libraries(uidef_catalog PUBLIC xbase memo)
  target_include_directories(uidef_catalog PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
  add_library(uidef_session STATIC workbench_session.cpp workbench_images.cpp workbench_table.cpp workbench_navigation.cpp workbench_paths.cpp workbench_command_panel.cpp)   # the Metadata model is src/datadict/ddict_schema_model.cpp, in dottalk_cli_runtime
  target_link_libraries(uidef_session PUBLIC uidef_catalog dottalk_cli_runtime)
  add_executable(uidef_session_test workbench_session_test.cpp)
  target_link_libraries(uidef_session_test PRIVATE uidef_session dottalk_cli_runtime)
  add_executable(uidef_paths_test workbench_paths_test.cpp)
  target_link_libraries(uidef_paths_test PRIVATE uidef_session dottalk_cli_runtime)
  add_executable(uidef_metadata_test workbench_metadata_test.cpp)   # metadata viewer M3 (DQ-0093)
  target_link_libraries(uidef_metadata_test PRIVATE uidef_session dottalk_cli_runtime)
  # Metadata viewer M5b (DQ-0095): the page's server source against DESCRIBE
  # DATABASE over the same folder, through a scratch x64base_sqld.
  add_executable(uidef_metadata_server_test workbench_metadata_server_test.cpp workbench_metadata_server.cpp)
  target_link_libraries(uidef_metadata_server_test PRIVATE uidef_session dottalk_cli_runtime)
  target_compile_definitions(uidef_metadata_server_test PRIVATE DOTTALK_SOURCE_ROOT="${DOTTALK_ROOT}")
  if(WIN32)
    target_link_libraries(uidef_metadata_server_test PRIVATE ws2_32)
  endif()
  # M5c (DQ-0095): two copies of the Cascade app's server data layer over one
  # writable scratch x64base_sqld (owner: "open two guiapps over the server").
  add_executable(uidef_two_client_test two_client_test.cpp uidef_data_server.cpp workbench_metadata_server.cpp)
  target_link_libraries(uidef_two_client_test PRIVATE uidef_session dottalk_cli_runtime)
  target_compile_definitions(uidef_two_client_test PRIVATE DOTTALK_SOURCE_ROOT="${DOTTALK_ROOT}")
  if(WIN32)
    target_link_libraries(uidef_two_client_test PRIVATE ws2_32)
  endif()
  add_executable(uidef_images_test workbench_images_test.cpp)
  target_link_libraries(uidef_images_test PRIVATE uidef_session dottalk_cli_runtime)
  add_executable(uidef_table_test workbench_table_test.cpp)
  target_link_libraries(uidef_table_test PRIVATE uidef_session dottalk_cli_runtime)
  add_executable(uidef_save_test workbench_save_test.cpp)
  target_link_libraries(uidef_save_test PRIVATE uidef_session dottalk_cli_runtime)
  add_executable(uidef_memo_image_test workbench_memo_image_test.cpp)
  target_link_libraries(uidef_memo_image_test PRIVATE uidef_session dottalk_cli_runtime)
  add_executable(uidef_store_image_test workbench_store_image_test.cpp)
  target_link_libraries(uidef_store_image_test PRIVATE uidef_session dottalk_cli_runtime)
  add_executable(uidef_describe_test workbench_describe_test.cpp)   # AIF-201 DESCRIBE in the grid
  target_link_libraries(uidef_describe_test PRIVATE uidef_session dottalk_cli_runtime)
  add_executable(uidef_command_panel_test workbench_command_panel_test.cpp)   # DQ-0069 the TupTalk page
  target_link_libraries(uidef_command_panel_test PRIVATE uidef_session dottalk_cli_runtime)
  target_compile_definitions(uidef_command_panel_test PRIVATE DOTTALK_SOURCE_ROOT="${DOTTALK_ROOT}")
  # Shared-grids plan phase 1 (owner go 2026-12-19): the Cascade app's data seam
  # (uidef_data.hpp) answered over the Workbench's session worker. It reuses the
  # in-process provider (uidef_data_local.cpp) unchanged, built here without
  # UIDEF_WITH_SERVER; uidef_data_session.cpp supplies the empty host release
  # wx_host.cpp would. Never link this library into an exe that links wx_host.cpp.
  add_library(uidef_data_session STATIC uidef_data_session.cpp uidef_data_local.cpp)
  target_compile_definitions(uidef_data_session PRIVATE UIDEF_HOST_IN_TREE=1)
  target_include_directories(uidef_data_session PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(uidef_data_session PUBLIC uidef_session dottalk_cli_runtime)
  add_executable(uidef_provider_test workbench_provider_test.cpp)
  target_link_libraries(uidef_provider_test PRIVATE uidef_data_session uidef_session dottalk_cli_runtime)
  # The Cascade ERP sample app with editing (owner go, 2026-12-16): the same
  # CASCADEAPP document, generated with --edit, linked to the Workbench's
  # staged-edit code and the CLI runtime. The standalone uidef_wx_demo build of
  # it stays read-only.
  set(_casc_doc "${CMAKE_CURRENT_BINARY_DIR}/CASCADEAPP.DBF")
  set(_casc_cpp "${CMAKE_CURRENT_BINARY_DIR}/CASCADEAPP_edit_ui.cpp")
  add_custom_command(OUTPUT "${_casc_doc}"
    COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/author_cascade.py" CASCADEAPP
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    DEPENDS author_cascade.py erp_pages.py uidef.py
            "${DOTTALK_ROOT}/dottalkpp/data/systems/cascade_erp/scripts/cascade_erp_views.dts"   # the live reports
    COMMENT "UIDEF: authoring the Cascade sample app")
  add_custom_command(OUTPUT "${_casc_cpp}"
    COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/uidef_wx.py"
            "${_casc_doc}" "${_casc_cpp}" --stream --edit
    DEPENDS "${_casc_doc}" uidef_wx.py uidef.py manifest.py
    COMMENT "UIDEF: generating the Cascade sample app (editing)")
  # Client mode (AIF-196 J1 step 4): uidef_data_server.cpp answers the same
  # seam over XWP when the launcher sets UIDEF_SERVER (cascade_app.run.ps1 -Server).
  add_executable(cascade_app WIN32 "${_casc_cpp}" wx_host.cpp uidef_grid.cpp uidef_paper.cpp uidef_data_local.cpp uidef_data_server.cpp
    ui_text_settings.cpp   # one text size for the house apps (owner 2026-12-19)
    uidef_form.cpp         # AIF-201 D5: the default form and its Tables menu
    uidef_record.cpp       # step 4: typing in a form's boxes
    uidef_menu.cpp uidef_menu_rules.cpp    # GUI app harness step 1: the menu bar read from a table
    uidef_app.cpp uidef_rows.cpp          # step 3: the whole app as one row
    uidef_theme.cpp uidef_paint.cpp uidef_look.cpp uidef_prefs.cpp uidef_region.cpp uidef_zone.cpp)       # its colors: a row of HOUSE_Themes
  target_compile_definitions(cascade_app PRIVATE UIDEF_HOST_IN_TREE=1 UIDEF_WITH_SERVER=1 UIDEF_TEXT_SIZE=1 UIDEF_DEFAULT_FORM=1 UIDEF_MENU_TABLE=1)
  # The app's own version (owner 2026-12-17: "we version it starting alpha", and
  # "yes" to the app having its own). Set here and nowhere else; rendered by
  # dottalk::version::release_label_of (1.0 + alpha -> "alpha 1.a") in the
  # window title and the console log, beside the engine it runs.
  set(CASCADE_APP_VERSION 1.0.0)
  set(CASCADE_APP_MATURITY alpha)
  target_compile_definitions(cascade_app PRIVATE
    CASCADE_APP_VERSION="${CASCADE_APP_VERSION}" CASCADE_APP_MATURITY="${CASCADE_APP_MATURITY}")
  if(WIN32)
    target_link_libraries(cascade_app PRIVATE ws2_32)
  endif()
  target_include_directories(cascade_app PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(cascade_app PRIVATE uidef_session dottalk_cli_runtime ${wxWidgets_LIBRARIES})
  # The house icon (owner 2026-12-17, "add our icon"), wired exactly as the
  # Workbench below: the .rc gives the exe its Explorer icon and the named
  # resource app_icon_bundle() loads; elsewhere the XPMs are compiled in.
  target_include_directories(cascade_app PRIVATE "${DOTTALK_ROOT}/src/gui/wx/res")
  if(WIN32)
    target_sources(cascade_app PRIVATE "${DOTTALK_ROOT}/src/gui/wx/res/x64base.rc")
    # Scaling-aware (owner 2026-12-19): drawn for the display's DPI, not stretched.
    target_sources(cascade_app PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/house_dpi_aware.manifest")
  endif()

  # The shared grid runtime (DQ-0128) over a fake provider: bind, rebind,
  # DESCRIBE per area, status bar follows. Needs a display; exits 77 (skipped)
  # without one.
  add_executable(uidef_grid_test uidef_grid_test.cpp uidef_grid.cpp uidef_paper.cpp uidef_theme.cpp uidef_paint.cpp uidef_rows.cpp)
  target_include_directories(uidef_grid_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(uidef_grid_test PRIVATE uidef_session dottalk_cli_runtime ${wxWidgets_LIBRARIES})

  # Step 4: a designed form's record. Fake provider, so no engine and no data.
  add_executable(uidef_record_test uidef_record_test.cpp uidef_record.cpp uidef_grid.cpp uidef_paper.cpp)
  target_include_directories(uidef_record_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(uidef_record_test PRIVATE uidef_session dottalk_cli_runtime ${wxWidgets_LIBRARIES})

  # The default form (AIF-201 D5) over a fake provider: no document, no engine.
  add_executable(uidef_form_test uidef_form_test.cpp uidef_form.cpp uidef_record.cpp uidef_grid.cpp uidef_paper.cpp)
  target_include_directories(uidef_form_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(uidef_form_test PRIVATE uidef_session dottalk_cli_runtime ${wxWidgets_LIBRARIES})

  # The app's screens as a list, from its document (step 2), and the checker
  # that reads an app's row for its launcher and says what is wrong with the
  # row and its menu before the app starts. Built beside the apps, where the
  # launchers look for it.
  set(_casc_screens "${CMAKE_CURRENT_BINARY_DIR}/CASCADEAPP_screens.cpp")
  add_custom_command(OUTPUT "${_casc_screens}"
    COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/uidef_screens.py"
            "${_casc_doc}" "${_casc_screens}"
    DEPENDS "${_casc_doc}" uidef_screens.py manifest.py
    COMMENT "UIDEF: listing the Cascade sample app's screens")

  # The pseudo-SAP sample app (owner 2026-12-25): the Cascade app's layout
  # (erp_pages.py) over the S/4-style tables, and the list of its screens.
  set(_sap_scripts "${DOTTALK_ROOT}/dottalkpp/data/systems/s4style_erp/scripts")
  set(_sap_doc "${CMAKE_CURRENT_BINARY_DIR}/SAPAPP.DBF")
  set(_sap_cpp "${CMAKE_CURRENT_BINARY_DIR}/SAPAPP_edit_ui.cpp")
  set(_sap_screens "${CMAKE_CURRENT_BINARY_DIR}/SAPAPP_screens.cpp")
  add_custom_command(OUTPUT "${_sap_doc}"
    COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/author_sap.py" SAPAPP
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    DEPENDS author_sap.py erp_pages.py uidef.py "${_sap_scripts}/s4style_schema.py" "${_sap_scripts}/s4style_reports.py"
    COMMENT "UIDEF: authoring the pseudo-SAP sample app")
  add_custom_command(OUTPUT "${_sap_cpp}"
    COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/uidef_wx.py"
            "${_sap_doc}" "${_sap_cpp}" --stream --edit
    DEPENDS "${_sap_doc}" uidef_wx.py uidef.py manifest.py
    COMMENT "UIDEF: generating the pseudo-SAP sample app (editing)")
  add_custom_command(OUTPUT "${_sap_screens}"
    COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/uidef_screens.py"
            "${_sap_doc}" "${_sap_screens}" uidef_sap_screens
    DEPENDS "${_sap_doc}" uidef_screens.py manifest.py
    COMMENT "UIDEF: listing the pseudo-SAP sample app's screens")
  add_executable(sap_app WIN32 "${_sap_cpp}" wx_host.cpp uidef_grid.cpp uidef_paper.cpp uidef_data_local.cpp uidef_data_server.cpp
    ui_text_settings.cpp uidef_form.cpp uidef_record.cpp uidef_menu.cpp uidef_menu_rules.cpp uidef_app.cpp uidef_rows.cpp uidef_theme.cpp uidef_paint.cpp uidef_look.cpp uidef_prefs.cpp uidef_region.cpp uidef_zone.cpp)
  target_compile_definitions(sap_app PRIVATE UIDEF_HOST_IN_TREE=1 UIDEF_WITH_SERVER=1 UIDEF_TEXT_SIZE=1 UIDEF_DEFAULT_FORM=1 UIDEF_MENU_TABLE=1)
  target_include_directories(sap_app PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${DOTTALK_ROOT}/src/gui/wx/res")
  target_link_libraries(sap_app PRIVATE uidef_session dottalk_cli_runtime ${wxWidgets_LIBRARIES})
  if(WIN32)
    target_link_libraries(sap_app PRIVATE ws2_32)
    target_sources(sap_app PRIVATE "${DOTTALK_ROOT}/src/gui/wx/res/x64base.rc" "${CMAKE_CURRENT_SOURCE_DIR}/house_dpi_aware.manifest")
  endif()

  add_executable(house_app_check uidef_app_check.cpp uidef_app.cpp uidef_prefs.cpp uidef_region.cpp uidef_zone.cpp uidef_document.cpp uidef_dot_rules.cpp uidef_work_rules.cpp uidef_menu_rules.cpp uidef_rows.cpp "${_casc_screens}" "${_sap_screens}")
  target_include_directories(house_app_check PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(house_app_check PRIVATE uidef_session dottalk_cli_runtime)
  add_dependencies(cascade_app house_app_check)   # one build gives both
  add_dependencies(sap_app house_app_check)

  # Every app that is only rows (GUI app harness step 3): one program, and the
  # app is a row of dottalkpp/data/apps/HOUSE_Apps. Its designed screens, if it
  # has any, are read from their table when it starts (step 5).
  add_executable(house_app WIN32 house_app.cpp uidef_dot.cpp uidef_dot_rules.cpp uidef_work.cpp uidef_work_rules.cpp uidef_screen.cpp uidef_document.cpp wx_host.cpp uidef_grid.cpp uidef_paper.cpp uidef_data_local.cpp uidef_data_server.cpp
    ui_text_settings.cpp uidef_form.cpp uidef_record.cpp uidef_menu.cpp uidef_menu_rules.cpp uidef_app.cpp uidef_rows.cpp uidef_theme.cpp uidef_paint.cpp uidef_look.cpp uidef_prefs.cpp uidef_region.cpp uidef_zone.cpp)
  target_compile_definitions(house_app PRIVATE UIDEF_HOST_IN_TREE=1 UIDEF_WITH_SERVER=1 UIDEF_TEXT_SIZE=1 UIDEF_DEFAULT_FORM=1 UIDEF_MENU_TABLE=1 UIDEF_WORK_WINDOW=1)
  target_include_directories(house_app PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${DOTTALK_ROOT}/src/gui/wx/res")
  target_link_libraries(house_app PRIVATE uidef_session dottalk_cli_runtime ${wxWidgets_LIBRARIES})
  if(WIN32)
    target_link_libraries(house_app PRIVATE ws2_32)
    target_sources(house_app PRIVATE "${DOTTALK_ROOT}/src/gui/wx/res/x64base.rc" "${CMAKE_CURRENT_SOURCE_DIR}/house_dpi_aware.manifest")
  endif()
  add_dependencies(house_app house_app_check)

  # FoxPro's form STUDENTS.SCX, as its form wizard wrote it, to a UIDEF document,
  # to C++ (GUI app harness step 4). Since step 5 the app `foxpro` is house_app
  # reading that document's rows from a table; the C++ is what the test below
  # compares its window with.
  set(_scx "${DOTTALK_ROOT}/tools/vfp/fixtures/STUDENTS.SCX")
  set(_scx_stem "${CMAKE_CURRENT_BINARY_DIR}/STUDENTS_SCX")
  add_custom_command(OUTPUT "${_scx_stem}.DBF" "${_scx_stem}.FPT"
    COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/import_scx.py" "${_scx}" "${_scx_stem}"
    DEPENDS "${_scx}" "${DOTTALK_ROOT}/tools/vfp/fixtures/STUDENTS.SCT" import_scx.py classlib.py uidef.py
    COMMENT "UIDEF: importing the FoxPro form STUDENTS.SCX")
  add_custom_command(OUTPUT "${_scx_stem}_ui.cpp"
    COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/uidef_wx.py"
            "${_scx_stem}.DBF" "${_scx_stem}_ui.cpp" --stream --edit
    DEPENDS "${_scx_stem}.DBF" uidef_wx.py uidef.py manifest.py
    COMMENT "UIDEF: generating the FoxPro form's window")
  add_custom_target(foxpro_app DEPENDS house_app)   # the program it was; older check scripts build it by name

  # Step 5: a screen drawn from its table is the window its generated C++ makes.
  # One program for each document, because the generated file, which the test
  # includes, is a whole wxApp. The *_ui targets make each file once.
  add_custom_target(uidef_cascade_ui DEPENDS "${_casc_cpp}")
  add_custom_target(uidef_sap_ui DEPENDS "${_sap_cpp}")
  add_custom_target(uidef_foxpro_ui DEPENDS "${_scx_stem}_ui.cpp")
  add_dependencies(cascade_app uidef_cascade_ui)
  add_dependencies(sap_app uidef_sap_ui)
  function(uidef_screen_test name cpp document)
    set(_t uidef_screen_test_${name})
    add_executable(${_t} uidef_screen_test.cpp uidef_screen.cpp uidef_document.cpp uidef_rows.cpp uidef_menu_rules.cpp uidef_record.cpp uidef_grid.cpp uidef_paper.cpp)
    add_dependencies(${_t} uidef_${name}_ui)
    target_compile_definitions(${_t} PRIVATE UIDEF_GENERATED="${cpp}" UIDEF_DOCUMENT="${document}")
    target_include_directories(${_t} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(${_t} PRIVATE uidef_session dottalk_cli_runtime ${wxWidgets_LIBRARIES})
    set_target_properties(${_t} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
    add_test(NAME ${_t} COMMAND ${_t})
    set_tests_properties(${_t} PROPERTIES SKIP_RETURN_CODE 77)
  endfunction()
  uidef_screen_test(cascade "${_casc_cpp}" "${DOTTALK_ROOT}/dottalkpp/data/systems/cascade_erp/app/screens/CASCADE_App_Screens.dbf")   # what ships
  uidef_screen_test(sap "${_sap_cpp}" "${DOTTALK_ROOT}/dottalkpp/data/systems/s4style_erp/app/screens/SAP_App_Screens.dbf")   # what ships
  uidef_screen_test(foxpro "${_scx_stem}_ui.cpp" "${DOTTALK_ROOT}/dottalkpp/data/systems/student_app/screens/STUDENTS_Form.dbf")

  # What a wrong row of a screen's table does: said, and the rest is kept.
  add_executable(uidef_document_test uidef_document_test.cpp uidef_document.cpp uidef_rows.cpp uidef_menu_rules.cpp)
  target_include_directories(uidef_document_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(uidef_document_test PRIVATE uidef_session dottalk_cli_runtime)

  # The table of apps: the shipped rows read, and wrong rows named.
  add_executable(uidef_app_test uidef_app_test.cpp uidef_app.cpp uidef_prefs.cpp uidef_region.cpp uidef_zone.cpp uidef_theme.cpp uidef_menu_rules.cpp uidef_rows.cpp)
  target_include_directories(uidef_app_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(uidef_app_test PRIVATE uidef_session dottalk_cli_runtime)
  target_compile_definitions(uidef_app_test PRIVATE HOUSE_APPS_DBF="${DOTTALK_ROOT}/dottalkpp/data/apps/HOUSE_Apps.dbf"
    REGION_CASES="${DOTTALK_ROOT}/gui/web/test/region_cases.txt" ZONE_CASES="${DOTTALK_ROOT}/gui/web/test/zone_cases.txt")   # the web page's test reads the same cases

  # Work forms are rows too: the boat company's table of them is read.
  add_executable(uidef_dot_test uidef_dot_test.cpp uidef_dot_rules.cpp)
  target_include_directories(uidef_dot_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  add_executable(uidef_work_test uidef_work_test.cpp uidef_work_rules.cpp uidef_rows.cpp)
  target_include_directories(uidef_work_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(uidef_work_test PRIVATE uidef_session dottalk_cli_runtime)
  target_compile_definitions(uidef_work_test PRIVATE ORF_WORK_DBF="${DOTTALK_ROOT}/dottalkpp/data/systems/oregon_rain_forest/app/work/ORF_App_Work.dbf")

  # The menu bar from a table (GUI app harness steps 1 and 2): the shipped Cascade menu
  # table read and built, then a changed row, wrong rows and a missing table.
  add_executable(uidef_menu_test uidef_menu_test.cpp uidef_menu.cpp uidef_menu_rules.cpp uidef_rows.cpp "${_casc_screens}" uidef_form.cpp uidef_record.cpp uidef_grid.cpp uidef_paper.cpp ui_text_settings.cpp uidef_theme.cpp uidef_paint.cpp uidef_look.cpp uidef_prefs.cpp uidef_region.cpp uidef_zone.cpp)
  target_include_directories(uidef_menu_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(uidef_menu_test PRIVATE uidef_session dottalk_cli_runtime ${wxWidgets_LIBRARIES})
  target_compile_definitions(uidef_menu_test PRIVATE
    HOUSE_REGIONS_DBF="${DOTTALK_ROOT}/dottalkpp/data/apps/HOUSE_Regions.dbf"
    HOUSE_PREFS_DBF="${DOTTALK_ROOT}/dottalkpp/data/apps/HOUSE_Prefs.dbf"
    HOUSE_THEMES_DBF="${DOTTALK_ROOT}/dottalkpp/data/apps/HOUSE_Themes.dbf"
    CASCADE_MENU_DBF="${DOTTALK_ROOT}/dottalkpp/data/systems/cascade_erp/app/menu/CASCADE_App_Menu.dbf")

  # The in-process grid cursor reads past a short page: FOR matches beyond the
  # first page of records are found (DQ-0129).
  add_executable(uidef_data_local_test uidef_data_local_test.cpp uidef_data_local.cpp)
  target_include_directories(uidef_data_local_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(uidef_data_local_test PRIVATE uidef_session dottalk_cli_runtime)
  target_compile_definitions(uidef_data_local_test PRIVATE UIDEF_HOST_IN_TREE=1)   # the root build's provider, as cascade_app

  # The student app's rules over its own copy and over a server, one list of
  # questions for both data layers (uidef_rules.hpp).
  add_executable(uidef_same_rules_test same_rules_test.cpp uidef_data_local.cpp uidef_data_server.cpp)
  target_include_directories(uidef_same_rules_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(uidef_same_rules_test PRIVATE uidef_session dottalk_cli_runtime)
  target_compile_definitions(uidef_same_rules_test PRIVATE UIDEF_HOST_IN_TREE=1 DOTTALK_SOURCE_ROOT="${DOTTALK_ROOT}")
  if(WIN32)
    target_link_libraries(uidef_same_rules_test PRIVATE ws2_32)
  endif()

  add_executable(arctictalk_workbench WIN32 "${_wb_cpp}" wx_workbench.cpp
    ui_text_settings.cpp   # one text size for the house apps (owner 2026-12-19)
    uidef_grid.cpp uidef_paper.cpp         # shared grids phase 2 (DQ-0132): the Cascade app's grid
    wx_command_panel.cpp   # DQ-0069: the TupTalk page
    wx_agent_chart.cpp     # agent objects A2 (AIF-204): Agents menu, chart dialog, output window
    workbench_metadata_server.cpp   # metadata viewer M5b (DQ-0095): the Metadata page over x64base_sqld
    "${DOTTALK_ROOT}/src/gui/core/localization.cpp")
  target_link_libraries(arctictalk_workbench PRIVATE uidef_data_session uidef_session dottalk_cli_runtime ${wxWidgets_LIBRARIES})
  if(WIN32)
    target_link_libraries(arctictalk_workbench PRIVATE ws2_32)   # M5b: the Metadata page's XWP client
  endif()
  # The x64base logo (owner, 2026-12-15): reuse the tracked icon set the wx GUI
  # already carries (src/gui/wx/res, provenance in its README). On Windows the
  # .rc links the .ico as the exe icon (Explorer) and the named resource
  # app_icon_bundle() loads; elsewhere the XPMs are compiled in.
  target_include_directories(arctictalk_workbench PRIVATE "${DOTTALK_ROOT}/src/gui/wx/res")
  if(WIN32)
    target_sources(arctictalk_workbench PRIVATE "${DOTTALK_ROOT}/src/gui/wx/res/x64base.rc")
    target_sources(arctictalk_workbench PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/house_dpi_aware.manifest")
  endif()
  set(UIDEF_WORKBENCH_OUTPUT_NAME "arctictalk_workbench" CACHE STRING "Executable name for a side-by-side Workbench preview")
  set_target_properties(arctictalk_workbench PROPERTIES OUTPUT_NAME "${UIDEF_WORKBENCH_OUTPUT_NAME}")
  # House GUI freshness (owner, 2026-12-15). <name>.stamp beside the exe holds
  # the commit identity in the format of dottalk::build_identity(); WORKBENCH
  # refuses a copy whose stamp is missing or different. file(CONFIGURE) is
  # copy-if-different; a changed identity recompiles build_stamp.cpp, which
  # relinks this target, which reruns the POST_BUILD copy.
  set(UIDEF_WORKBENCH_STAMP "${CMAKE_BINARY_DIR}/generated/dottalk/workbench.stamp" CACHE INTERNAL "")
  file(CONFIGURE OUTPUT "${UIDEF_WORKBENCH_STAMP}"
    CONTENT "identity=${DOTTALKPP_VERSION_LABEL}|${DOTTALKPP_GIT_SHA}|${DOTTALKPP_GIT_DIRTY}\n")
  add_custom_command(TARGET arctictalk_workbench POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${UIDEF_WORKBENCH_STAMP}"
      "$<TARGET_FILE_DIR:arctictalk_workbench>/$<TARGET_FILE_BASE_NAME:arctictalk_workbench>.stamp"
    COMMENT "Stamping the Workbench with the commit it was built from")
  if(DOTTALK_STAGE_WORKBENCH)
    add_custom_command(TARGET arctictalk_workbench POST_BUILD
      COMMAND ${CMAKE_COMMAND}
        "-DEXE=$<TARGET_FILE:arctictalk_workbench>"
        "-DDEST=${DOTTALK_ROOT}/dottalkpp/bin"
        -P "${DOTTALK_ROOT}/cmake/StageWorkbench.cmake"
      COMMENT "Staging the Workbench into dottalkpp/bin (the GUI path slot)")
  endif()
  add_executable(uidef_catalog_test workbench_catalog_test.cpp)
  target_link_libraries(uidef_catalog_test PRIVATE uidef_catalog)
  # Every Workbench test exe lands in the build root, where verify_workbench.py
  # and build_workbench.py look (DQ-0157: the five newer tests landed in
  # uidef/<config> and verify_workbench.py stopped on uidef_metadata_test).
  foreach(_exe arctictalk_workbench uidef_catalog_test uidef_session_test uidef_paths_test uidef_images_test uidef_table_test uidef_save_test uidef_memo_image_test uidef_store_image_test
               uidef_metadata_test uidef_metadata_server_test uidef_two_client_test uidef_describe_test uidef_command_panel_test uidef_provider_test uidef_grid_test uidef_form_test uidef_record_test uidef_menu_test uidef_app_test uidef_data_local_test uidef_same_rules_test uidef_document_test uidef_work_test uidef_dot_test)
    set_target_properties(${_exe} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
  endforeach()
  enable_testing()
  add_test(NAME uidef_catalog_test COMMAND uidef_catalog_test)
  add_test(NAME uidef_session_test COMMAND uidef_session_test)
  add_test(NAME uidef_paths_test COMMAND uidef_paths_test)
  add_test(NAME uidef_metadata_test COMMAND uidef_metadata_test)
  if(TARGET x64base_sqld)
    add_test(NAME uidef_metadata_server_test COMMAND uidef_metadata_server_test "$<TARGET_FILE:x64base_sqld>")
    if(TARGET dottalkpp)
      add_test(NAME uidef_two_client_test COMMAND uidef_two_client_test "$<TARGET_FILE:x64base_sqld>" "$<TARGET_FILE:dottalkpp>")
      # Record-level writers (DQ-0161): the same scenarios with DOTTALK_ROW_WRITE_LOCKS=1.
      add_test(NAME uidef_two_client_test_row_locks COMMAND uidef_two_client_test "$<TARGET_FILE:x64base_sqld>" "$<TARGET_FILE:dottalkpp>" --row-locks)
      add_test(NAME uidef_same_rules_test COMMAND uidef_same_rules_test "$<TARGET_FILE:x64base_sqld>" "$<TARGET_FILE:dottalkpp>")
    endif()
  endif()
  add_test(NAME uidef_images_test COMMAND uidef_images_test)
  add_test(NAME uidef_table_test COMMAND uidef_table_test)
  add_test(NAME uidef_save_test COMMAND uidef_save_test)
  add_test(NAME uidef_memo_image_test COMMAND uidef_memo_image_test)
  add_test(NAME uidef_store_image_test COMMAND uidef_store_image_test)
  add_test(NAME uidef_describe_test COMMAND uidef_describe_test)
  add_test(NAME uidef_command_panel_test COMMAND uidef_command_panel_test)
  add_test(NAME uidef_grid_test COMMAND uidef_grid_test)
  set_tests_properties(uidef_grid_test PROPERTIES SKIP_RETURN_CODE 77)
  add_test(NAME uidef_import_form_test COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/import_form_test.py")
  # Every shared word of the apps is in app_messages.csv, and its two generated files are fresh.
  add_test(NAME uidef_app_words_test COMMAND ${Python3_EXECUTABLE} -B "${DOTTALK_ROOT}/tools/gui/check_app_words.py")
  add_test(NAME uidef_app_words_fresh_test COMMAND ${Python3_EXECUTABLE} -B "${DOTTALK_ROOT}/tools/gui/generate_gui_messages.py" --check-apps)
  add_test(NAME student_app_tables_test COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/student_app_tables_test.py")
  add_test(NAME uidef_record_test COMMAND uidef_record_test)
  set_tests_properties(uidef_record_test PROPERTIES SKIP_RETURN_CODE 77)
  add_test(NAME uidef_form_test COMMAND uidef_form_test)
  set_tests_properties(uidef_form_test PROPERTIES SKIP_RETURN_CODE 77)
  add_test(NAME uidef_menu_test COMMAND uidef_menu_test)
  add_test(NAME uidef_app_test COMMAND uidef_app_test)
  add_test(NAME uidef_document_test COMMAND uidef_document_test)
  add_test(NAME uidef_work_test COMMAND uidef_work_test)
  if(TARGET dottalkpp)
    add_test(NAME uidef_dot_test COMMAND uidef_dot_test "$<TARGET_FILE:dottalkpp>")
  endif()
  foreach(_app cascade cascade2 sap students foxpro boats creamery chinook)
    add_test(NAME house_app_check_${_app} COMMAND house_app_check
      "${DOTTALK_ROOT}/dottalkpp/data/apps/HOUSE_Apps.dbf" ${_app} --data "${DOTTALK_ROOT}/dottalkpp/data")
  endforeach()
  add_test(NAME s4style_app_test COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/s4style_app_test.py")
  set(_casc_engine "")
  if(TARGET dottalkpp)
    set(_casc_engine "$<TARGET_FILE:dottalkpp>")   # it builds the tables too (2 seconds)
  endif()
  add_test(NAME cascade_modules_test COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/cascade_modules_test.py" ${_casc_engine})
  add_test(NAME cascade_supply_test COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/cascade_supply_test.py" ${_casc_engine})
  add_test(NAME cascade_purchasing_test COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/cascade_purchasing_test.py" ${_casc_engine})
  add_test(NAME orf_app_test COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/orf_app_test.py")
  add_test(NAME ltc_app_test COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/ltc_app_test.py")
  set_tests_properties(uidef_menu_test PROPERTIES SKIP_RETURN_CODE 77)
  # They open windows and need the keyboard focus, so ctest -j runs them one at a time.
  foreach(_t uidef_screen_test_cascade uidef_screen_test_sap uidef_screen_test_foxpro uidef_record_test uidef_form_test uidef_grid_test uidef_menu_test)
    set_property(TEST ${_t} APPEND PROPERTY RESOURCE_LOCK window_focus)
  endforeach()
  add_test(NAME uidef_data_local_test COMMAND uidef_data_local_test)
  add_test(NAME uidef_provider_test COMMAND uidef_provider_test)
  add_test(NAME uidef_workbench_m1_design COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/workbench_m1_test.py")
endif()
