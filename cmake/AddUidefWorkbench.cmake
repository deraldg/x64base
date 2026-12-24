# AIF-120: compose the generated host from the CLI's actual build inventory.
# Keep product filters, platform exclusions and linked libraries in one home.
find_package(unofficial-lmdb CONFIG REQUIRED)
# dottalkpp links CURL::libcurl off Windows (cmake/X64baseHttpClient.cmake finds
# it in src/'s scope); imported targets are directory-scoped, so find it here too
# or the LINK_LIBRARIES copied below name a target this scope cannot see.
if(NOT WIN32)
  find_package(CURL QUIET)
endif()
get_target_property(_wb_sources dottalkpp SOURCES)
get_target_property(_wb_source_dir dottalkpp SOURCE_DIR)
set(_wb_runtime_sources)
set(_wb_main_sources)
foreach(_source IN LISTS _wb_sources)
  if(NOT IS_ABSOLUTE "${_source}")
    set(_source "${_wb_source_dir}/${_source}")
  endif()
  if(_source MATCHES "/cli/main\\.cpp$")
    list(APPEND _wb_main_sources "${_source}")
  else()
    list(APPEND _wb_runtime_sources "${_source}")
  endif()
endforeach()
list(REMOVE_DUPLICATES _wb_runtime_sources)
# Object linking preserves command units whose only entry is static
# registration, just as the original executable's direct source inventory does.
add_library(dottalk_cli_runtime OBJECT ${_wb_runtime_sources})
foreach(_property IN ITEMS INCLUDE_DIRECTORIES COMPILE_DEFINITIONS COMPILE_OPTIONS)
  set_property(TARGET dottalk_cli_runtime PROPERTY ${_property} "$<TARGET_PROPERTY:dottalkpp,${_property}>")
endforeach()
target_link_libraries(dottalk_cli_runtime PUBLIC "$<TARGET_PROPERTY:dottalkpp,LINK_LIBRARIES>")

# COMPILE THE CLI ONCE (owner, 2026-12-15: the generated Workbench is the house
# GUI and is built with the CLI by default). Until now the object library above
# compiled every CLI source a SECOND time beside dottalkpp's own copy, so turning
# the Workbench on roughly doubled a full build. dottalkpp now takes the SAME
# objects: its sources become main.cpp plus $<TARGET_OBJECTS:dottalk_cli_runtime>.
# The objects are compiled with dottalkpp's own include directories, definitions
# and options (copied above), and dottalkpp keeps its own link libraries and link
# options, so the executable is built from the same inputs as before. Objects go
# in as SOURCES, not as a link library, because the runtime's link interface is
# read FROM dottalkpp and linking it back would be a cycle.
if(NOT _wb_main_sources)
  message(FATAL_ERROR "AddUidefWorkbench: dottalkpp has no cli/main.cpp; cannot share objects.")
endif()
set_property(TARGET dottalkpp PROPERTY SOURCES ${_wb_main_sources})
target_sources(dottalkpp PRIVATE $<TARGET_OBJECTS:dottalk_cli_runtime>)
# DOTTALK_STAGE_WORKBENCH (build.ps1 and pro-md turn it on) copies the house
# GUI, its DLLs and its stamp into dottalkpp/bin, the GUI path slot, after each
# build. OFF by default so a side build (gui/uidef/build_workbench.py, with its
# own vcpkg tree) never overwrites the DLLs the CLI runs with. The stamp and
# staging commands live in gui/uidef/CMakeLists.txt beside the target.
option(DOTTALK_STAGE_WORKBENCH "Stage the house GUI into dottalkpp/bin after each build" OFF)
set(UIDEF_BUILD_WORKBENCH ON)
enable_testing()
add_subdirectory("${DOTTALK_ROOT}/gui/uidef" "${CMAKE_BINARY_DIR}/uidef")

# -----------------------------------------------------------------------------
# Keep the house GUI in step with the CLI (owner, 2026-12-15).
#
# Building dottalkpp builds the Workbench. The house landing scripts build
# `--target dottalkpp` only; this order dependency (no linking) means any CLI
# build also brings the GUI up to date. With the shared objects above, that
# costs the Workbench's own files and one link. Stamp + staging: see
# gui/uidef/CMakeLists.txt; WORKBENCH (src/cli/cmd_workbench.cpp) checks it.
#
# build.ps1 turns this OFF since 2026-12-24 (owner: "we don't have to/want to build
# EVERYTHING each time we update a prg") and builds the Workbench on -WithWorkbench.
option(DOTTALK_WORKBENCH_WITH_CLI "Building dottalkpp also builds the house GUI" ON)
if(TARGET arctictalk_workbench)
  if(DOTTALK_WORKBENCH_WITH_CLI)
    add_dependencies(dottalkpp arctictalk_workbench)
  endif()

  install(TARGETS arctictalk_workbench RUNTIME DESTINATION bin)
  install(FILES "${UIDEF_WORKBENCH_STAMP}" DESTINATION bin
          RENAME "${UIDEF_WORKBENCH_OUTPUT_NAME}.stamp")
  if(WIN32)
    # vcpkg's app-local step puts every DLL the exe needs beside it in the build
    # tree; install that set (wxWidgets included) beside the installed exe.
    install(DIRECTORY "$<TARGET_FILE_DIR:arctictalk_workbench>/" DESTINATION bin
            FILES_MATCHING PATTERN "*.dll")
  endif()
endif()
