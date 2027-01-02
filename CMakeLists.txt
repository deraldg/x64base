cmake_minimum_required(VERSION 3.21)

# ============================================================
# Policies
# ============================================================

# Honor CMAKE_MSVC_RUNTIME_LIBRARY on MSVC.
if (POLICY CMP0091)
    cmake_policy(SET CMP0091 NEW)
endif()

# The generated product opts in independently of the handwritten GUI samples.
option(DOTTALK_BUILD_UIDEF_WORKBENCH "Build the generated Workbench with the shared command runtime" OFF)

# Honor *_ROOT hints more consistently.
if (POLICY CMP0144)
    cmake_policy(SET CMP0144 NEW)
endif()

# ============================================================
# Project
# ============================================================

project(DotTalkpp VERSION 1.4 LANGUAGES CXX)

# DOTTALK_ROOT -- the repository root, as the SHARED libraries should refer to it.
#
# Added 2026-08-17. src/xbase, src/memo and src/xindex used ${CMAKE_SOURCE_DIR}
# for include/ and for three explicit cnx sources. That is correct only while
# THIS file is the top of the configure, which silently made those three
# libraries unusable from any other top-level project: a standalone build
# rooted elsewhere resolves CMAKE_SOURCE_DIR to its own directory and the
# includes vanish.
#
# Setting it here (identical value, zero behaviour change for this build) and
# having the libraries read DOTTALK_ROOT lets bindings/pydottalk configure them
# directly, WITHOUT re-listing their sources. That matters more than the
# convenience: the source lists are globbed, and a second hand-copied list is
# the shape this project keeps finding -- two restatements that drift, silently,
# the first time somebody adds a file to src/xbase.
if(NOT DEFINED DOTTALK_ROOT)
  set(DOTTALK_ROOT "${CMAKE_SOURCE_DIR}" CACHE INTERNAL "DotTalk++ repository root")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Default build type for single-config generators (e.g. Ninja).
if (NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

# ============================================================
# Version Metadata
# ============================================================

set(DOTTALKPP_VERSION_LABEL "${PROJECT_VERSION}")

# THE MATURITY WORD, AND WHY THE NUMBER ABOVE MOVED FROM 0.6 TO 1.1 (2026-09-11).
#
# The product read v0.6 for months. Not because nothing changed -- because the
# numeral was the only thing anyone saw, and a numeral nobody can interpret is a
# numeral nobody bumps. The label a reader wants is "which beta is this", and
# that is not a second fact to keep in step: it is these same two numbers,
# rendered by dottalk::version::release_label().
#
#     major -> the cycle      1
#     minor -> a letter       0 -> a, 1 -> b, 2 -> c ...
#
# so VERSION 1.1 with maturity `beta` displays as "beta 1.b", and the next bump
# is this one line. Nothing else in the tree restates it.
#
# THE BARE NUMERAL IS NOT DISPLAYED WHILE MATURITY IS PRE-RELEASE, which is what
# makes a 1.x numbering honest at this stage: "1.1" reaches nobody until the
# word below says `release`, so the number cannot be mistaken for a shipped one.
# At release the word changes and the SAME numbers render "1.1" -- the version
# line never has to jump to tell the truth.
#
# HAND-KEEPING THE LABEL WAS THE ALTERNATIVE AND IT WAS THE WORSE ONE. AIF-120
# collapsed five hand-typed copies of the version and check_version_coherence.py
# blocks a sixth -- but it finds copies by looking for MAJOR.MINOR, and a
# hand-kept "beta 1.b" holds none. It would have been the one copy the gate
# could not see, drifting silently and permanently. Derived, it cannot drift.
#
# Alpha features and the campus's other programs sit at their own maturities;
# this variable is per-project by construction, so each one answers for itself.
set(DOTTALKPP_MATURITY "beta" CACHE STRING
    "Product maturity word: alpha, beta, rc or release")
set_property(CACHE DOTTALKPP_MATURITY PROPERTY STRINGS alpha beta rc release)

execute_process(
    COMMAND git -C "${CMAKE_SOURCE_DIR}" rev-parse --short=8 HEAD
    OUTPUT_VARIABLE DOTTALKPP_GIT_SHA
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
)
execute_process(
    COMMAND git -C "${CMAKE_SOURCE_DIR}" log -1 --format=%cs
    OUTPUT_VARIABLE DOTTALKPP_VERSION_DATE
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
)
# --untracked-files=no is LOAD-BEARING, not tidiness (AIF-120 R118, 2026-08-22).
# Without it `status --porcelain` emits a `??` line per untracked file, and this
# tree carries thousands of them by design -- 4251 under docs/ (manualgen
# published output, review packets, runlogs, datadict contracts) and 260 under
# scripts/. _dottalk_git_status was therefore NEVER empty, so DOTTALKPP_GIT_DIRTY
# was structurally pinned at 1 and every build ever stamped said "dirty",
# including a spotless tree. The flag could not report clean. It now means what
# a reader assumes: TRACKED files differ from HEAD.
#
# --no-optional-locks so configure does not take .git/index.lock. This house has
# been wedged by an orphaned index.lock twice (2026-07-31, 2026-08-22); a build
# configure is not worth a third.
execute_process(
    COMMAND git -C "${CMAKE_SOURCE_DIR}" --no-optional-locks status --porcelain --untracked-files=no
    OUTPUT_VARIABLE _dottalk_git_status
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
)

if (NOT DOTTALKPP_GIT_SHA)
    set(DOTTALKPP_GIT_SHA "nogit")
endif()

if (NOT DOTTALKPP_VERSION_DATE)
    string(TIMESTAMP DOTTALKPP_VERSION_DATE "%Y-%m-%d")
endif()

if (_dottalk_git_status)
    set(DOTTALKPP_GIT_DIRTY 1)
else()
    set(DOTTALKPP_GIT_DIRTY 0)
endif()

# AIF-122 follow-up (2026-08-29). THE STAMP WAS FROZEN AT THE LAST CONFIGURE.
# Everything above is captured by execute_process at CONFIGURE time, and
# `cmake --build` does not re-configure, so the SHA the banner printed was the
# commit the tree was CONFIGURED at -- never the one it was BUILT from.
# MEASURED 2026-08-29: `dottalk++ v0.6 (2026-08-29, ec3402e8 dirty)` printed by
# a binary built three commits later, and that stale line was then used to
# identify which commit a run had come from. A second declaration of build
# identity, drifted from the thing it describes -- the shape this file's own
# comments keep catching one layer down.
#
# Depending on HEAD and the branch ref it names makes a COMMIT re-trigger the
# configure. That is the RIGHT FREQUENCY and specifically not the churn AIF-122
# removed below: those 254 entries were runtime data that the regression suite
# rewrote, so verifying the build dirtied the build. A ref moves once per
# commit. It is also nearly free by construction -- configure_file is
# copy-if-different and only two TUs include the stamp, so re-reading an
# unchanged SHA costs nothing at all.
#
# DIRTY IS STILL AS-OF-CONFIGURE AND CANNOT BE OTHERWISE. It reports the
# working tree at the moment CMake ran; no dependency can express "a tracked
# file has changed since". Read dirty=1 as "the tree was dirty when this was
# configured", never as "these bytes differ from HEAD". Stated rather than
# implied, because the half that CAN be fixed being fixed is exactly what makes
# a reader trust the half that cannot.
if (IS_DIRECTORY "${CMAKE_SOURCE_DIR}/.git")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${CMAKE_SOURCE_DIR}/.git/HEAD")
    # HEAD is usually a symref; depend on the ref it names so an ordinary
    # commit (which moves the ref, not HEAD) is seen. A packed ref has no
    # loose file and simply is not added -- a detached HEAD moves HEAD itself,
    # which is already covered above.
    file(READ "${CMAKE_SOURCE_DIR}/.git/HEAD" _dottalk_head_contents)
    string(STRIP "${_dottalk_head_contents}" _dottalk_head_contents)
    if (_dottalk_head_contents MATCHES "^ref: (.+)$")
        set(_dottalk_head_ref "${CMAKE_SOURCE_DIR}/.git/${CMAKE_MATCH_1}")
        if (EXISTS "${_dottalk_head_ref}")
            set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
                "${_dottalk_head_ref}")
        endif()
    endif()
endif()

# ============================================================
# User Options
# ============================================================

option(DOTTALK_WITH_TV        "Enable Turbo Vision features" OFF)
option(DOTTALK_WITH_GUI       "Build GUI-neutral application services" OFF)
option(DOTTALK_WITH_WX        "Build wxWidgets windowed GUI frontend" OFF)
option(DOTTALK_TV_TESTS       "Build Turbo Vision probe tests" ON)
option(DOTTALK_WITH_INDEX     "Compatibility switch: enable LMDB-backed xindex support" OFF)
option(DOTTALK_WITH_EDUCATION "Compatibility switch: include the full education surface" ON)
option(BUILD_PYDOTTALK        "Build Python bindings" OFF)
option(DOTTALK_WITH_RELATIONS "Enable relationship support" ON)
option(DOTTALK_BUILD_METACOLLECT "Build the developer metadata collector" OFF)

# Transitional / developer-only command surfaces.
# Build profile: use this to steer capacity and diagnostics defaults.
set(DOTTALK_PROFILE "DEV" CACHE STRING "Build profile: DEV or PROD")
set_property(CACHE DOTTALK_PROFILE PROPERTY STRINGS DEV PROD)

# Maximum visible work areas for the shell / CLI layer.
# This may be overridden by the profile block below.
set(DOTTALK_MAX_AREA "" CACHE STRING "Maximum open work areas (empty = choose from profile)")

string(TOUPPER "${DOTTALK_PROFILE}" DOTTALK_PROFILE)
if (NOT DOTTALK_PROFILE STREQUAL "DEV" AND NOT DOTTALK_PROFILE STREQUAL "PROD")
    message(FATAL_ERROR "DOTTALK_PROFILE must be DEV or PROD")
endif()

set(_dottalk_with_dev_default ON)
set(_dottalk_extra_diagnostics_default ON)
if (DOTTALK_PROFILE STREQUAL "PROD")
    set(_dottalk_with_dev_default OFF)
    set(_dottalk_extra_diagnostics_default OFF)
endif()

# Transitional / developer-only command surfaces.
option(DOTTALK_WITH_DEV "Include developer tools and transitional aliases" ${_dottalk_with_dev_default})

# Authoritative engine/product selections.  The older boolean options remain
# as compatibility outputs so existing source guards and build scripts keep
# working while the product matrix becomes explicit.
set(DOTTALK_INDEX_MODE "" CACHE STRING "Index engine: NONE, LEGACY, or LMDB")
set_property(CACHE DOTTALK_INDEX_MODE PROPERTY STRINGS NONE LEGACY LMDB)

if (DOTTALK_INDEX_MODE STREQUAL "")
    if (DOTTALK_WITH_INDEX)
        set(DOTTALK_INDEX_MODE "LMDB" CACHE STRING "Index engine" FORCE)
    else()
        # Historical WITH_INDEX=OFF disabled LMDB only; legacy xindex remained.
        set(DOTTALK_INDEX_MODE "LEGACY" CACHE STRING "Index engine" FORCE)
    endif()
endif()
string(TOUPPER "${DOTTALK_INDEX_MODE}" DOTTALK_INDEX_MODE)
if (NOT DOTTALK_INDEX_MODE MATCHES "^(NONE|LEGACY|LMDB)$")
    message(FATAL_ERROR "DOTTALK_INDEX_MODE must be NONE, LEGACY, or LMDB")
endif()

if (DOTTALK_INDEX_MODE STREQUAL "NONE")
    set(DOTTALK_HAS_XINDEX OFF)
    set(DOTTALK_WITH_INDEX OFF CACHE BOOL "LMDB-backed xindex enabled" FORCE)
elseif (DOTTALK_INDEX_MODE STREQUAL "LEGACY")
    set(DOTTALK_HAS_XINDEX ON)
    set(DOTTALK_WITH_INDEX OFF CACHE BOOL "LMDB-backed xindex enabled" FORCE)
else()
    set(DOTTALK_HAS_XINDEX ON)
    set(DOTTALK_WITH_INDEX ON CACHE BOOL "LMDB-backed xindex enabled" FORCE)
endif()

set(DOTTALK_PRODUCT "DEVELOPMENT" CACHE STRING
    "Product composition: LEAN, PROFESSIONAL, EDUCATIONAL, or DEVELOPMENT")
set_property(CACHE DOTTALK_PRODUCT PROPERTY STRINGS LEAN PROFESSIONAL EDUCATIONAL DEVELOPMENT)
string(TOUPPER "${DOTTALK_PRODUCT}" DOTTALK_PRODUCT)
if (NOT DOTTALK_PRODUCT MATCHES "^(LEAN|PROFESSIONAL|EDUCATIONAL|DEVELOPMENT)$")
    message(FATAL_ERROR
        "DOTTALK_PRODUCT must be LEAN, PROFESSIONAL, EDUCATIONAL, or DEVELOPMENT")
endif()

set(DOTTALK_COMPONENT_EDU_ESSENTIALS ON)
set(DOTTALK_COMPONENT_LABTALK OFF)
set(DOTTALK_COMPONENT_MAINTENANCE OFF)
set(DOTTALK_COMPONENT_EXTERNAL OFF)
set(DOTTALK_COMPONENT_DEV OFF)
set(DOTTALK_COMPONENT_DOT OFF)   # the Dot language, src/dot (AIF-224)

if (DOTTALK_PRODUCT STREQUAL "EDUCATIONAL")
    set(DOTTALK_COMPONENT_LABTALK ON)
elseif (DOTTALK_PRODUCT STREQUAL "DEVELOPMENT")
    set(DOTTALK_COMPONENT_LABTALK ON)
    set(DOTTALK_COMPONENT_MAINTENANCE ON)
    set(DOTTALK_COMPONENT_EXTERNAL ON)
    set(DOTTALK_COMPONENT_DEV ON)
    set(DOTTALK_COMPONENT_DOT ON)
endif()

set(DOTTALK_WITH_EDUCATION ${DOTTALK_COMPONENT_LABTALK}
    CACHE BOOL "Include full education surface" FORCE)
set(DOTTALK_WITH_DEV ${DOTTALK_COMPONENT_DEV}
    CACHE BOOL "Include developer tools and transitional aliases" FORCE)

foreach(_dottalk_bool IN ITEMS
    DOTTALK_HAS_XINDEX
    DOTTALK_WITH_INDEX
    DOTTALK_COMPONENT_EDU_ESSENTIALS
    DOTTALK_COMPONENT_LABTALK
    DOTTALK_COMPONENT_MAINTENANCE
    DOTTALK_COMPONENT_EXTERNAL
    DOTTALK_COMPONENT_DEV
    DOTTALK_COMPONENT_DOT)
    if (${_dottalk_bool})
        add_compile_definitions(${_dottalk_bool}=1)
    else()
        add_compile_definitions(${_dottalk_bool}=0)
    endif()
endforeach()
unset(_dottalk_bool)

# Optional extra diagnostics.
option(DOTTALK_EXTRA_DIAGNOSTICS "Enable extra internal diagnostics/logging" ${_dottalk_extra_diagnostics_default})

# ============================================================
# Profile Resolution
# ============================================================

if (DOTTALK_PROFILE STREQUAL "DEV")
    if (DOTTALK_MAX_AREA STREQUAL "")
        set(DOTTALK_MAX_AREA "256" CACHE STRING "Maximum open work areas" FORCE)
    endif()
else()
    if (DOTTALK_MAX_AREA STREQUAL "")
        set(DOTTALK_MAX_AREA "128" CACHE STRING "Maximum open work areas" FORCE)
    endif()
endif()

# ============================================================
# Environment / Local Hints
# ============================================================

# Optional Turbo Vision local source hint.
set(_TV_ENV "$ENV{TVISION_ROOT}")
if (_TV_ENV)
    set(TVISION_ROOT "${_TV_ENV}" CACHE PATH "Local Turbo Vision source tree")
elseif (EXISTS "${CMAKE_SOURCE_DIR}/../tvision/CMakeLists.txt")
    set(TVISION_ROOT "${CMAKE_SOURCE_DIR}/../tvision" CACHE PATH "Local Turbo Vision source tree")
else()
    set(TVISION_ROOT "" CACHE PATH "Local Turbo Vision source tree")
endif()

# Optional vcpkg root hint.
set(_VCPKG_ENV "$ENV{VCPKG_ROOT}")
if (_VCPKG_ENV)
    set(VCPKG_ROOT "${_VCPKG_ENV}" CACHE PATH "vcpkg root (hint)")
else()
    set(VCPKG_ROOT "" CACHE PATH "vcpkg root (hint)")
endif()

# ============================================================
# MSVC / Windows Defaults
# ============================================================

if (MSVC)
    if (DEFINED VCPKG_TARGET_TRIPLET AND VCPKG_TARGET_TRIPLET MATCHES "static")
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    else()
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
    endif()

    add_compile_definitions(
        NOMINMAX
        _CRT_SECURE_NO_WARNINGS
    )
endif()

# ============================================================
# Prefix Search Hints
# ============================================================

if (EXISTS "${CMAKE_BINARY_DIR}/vcpkg_installed/x64-windows-static")
    list(INSERT CMAKE_PREFIX_PATH 0 "${CMAKE_BINARY_DIR}/vcpkg_installed/x64-windows-static")
endif()

if (VCPKG_ROOT AND EXISTS "${VCPKG_ROOT}/installed/x64-windows-static")
    list(INSERT CMAKE_PREFIX_PATH 0 "${VCPKG_ROOT}/installed/x64-windows-static")
endif()

if (EXISTS "${CMAKE_BINARY_DIR}/vcpkg_installed/x64-windows")
    list(APPEND CMAKE_PREFIX_PATH "${CMAKE_BINARY_DIR}/vcpkg_installed/x64-windows")
endif()

if (VCPKG_ROOT AND EXISTS "${VCPKG_ROOT}/installed/x64-windows")
    list(APPEND CMAKE_PREFIX_PATH "${VCPKG_ROOT}/installed/x64-windows")
endif()

# ============================================================
# Main Source Tree
# ============================================================

# AIF-120. CTest.cmake:175 does find_program(MEMORYCHECK_COMMAND NAMES purify
# valgrind boundscheck drmemory cuda-memcheck compute-sanitizer). None of those
# are installed here, so the cache holds MEMORYCHECK_COMMAND-NOTFOUND -- and
# CMake re-runs a find_program whose cached result is NOTFOUND on EVERY
# configure. Measured 14.7 seconds per configure searching for memory checkers
# that are not there, over a 9p mount.
#
# Seeding the cache with an empty (but not NOTFOUND) value makes find_program
# return immediately. Nothing is lost: ctest -T memcheck has no checker today
# either. Set MEMORYCHECK_COMMAND explicitly to use a real one.
if (NOT DEFINED MEMORYCHECK_COMMAND)
    set(MEMORYCHECK_COMMAND "" CACHE FILEPATH
        "Memory checker for ctest -T memcheck; empty skips the probe")
endif()

include(CTest)

# ============================================================
# Build Vectors — generated capacity authority (AIF-044)
# ============================================================
# CMake owns selectable build inputs; configure_file emits the one compiled authority
# (generated/dottalk/build_vectors.hpp). include_directories() here (before any target)
# makes it findable by every subdirectory target that includes xbase.hpp.
include("${CMAKE_SOURCE_DIR}/config/build_vectors.cmake")
configure_file(
    "${CMAKE_SOURCE_DIR}/config/build_vectors.hpp.in"
    "${CMAKE_BINARY_DIR}/generated/dottalk/build_vectors.hpp"
    @ONLY)
configure_file(
    "${CMAKE_SOURCE_DIR}/config/build_vectors.json.in"
    "${CMAKE_BINARY_DIR}/generated/dottalk/build_vectors.json"
    @ONLY)

# AIF-122. The version stamp, as a GENERATED HEADER rather than as -D on every
# command line. configure_file is copy-if-different, so this file's mtime moves
# only when one of the four values changes -- and only the two TUs that include
# dottalk/version.hpp recompile when it does. See config/version_stamp.hpp.in.
configure_file(
    "${CMAKE_SOURCE_DIR}/config/version_stamp.hpp.in"
    "${CMAKE_BINARY_DIR}/generated/dottalk/version_stamp.hpp"
    @ONLY)
include_directories("${CMAKE_BINARY_DIR}/generated")

# ---- Position-independent code: REQUIRED on ELF, A NO-OP ON WINDOWS ---------
# OI-006, raised 2026-08-17, ruled and set 2026-09-20.
#
# THE FAILURE THIS PREVENTS, measured 2026-08-17 on the first Linux configure
# of this project. Every translation unit compiled cleanly under GCC 11.4 and
# then the LINK failed:
#
#   relocation R_X86_64_TPOFF32 against
#   `xbase::trigger_hooks::(anonymous)::g_suppress_depth`
#   can not be used when making a shared object; recompile with -fPIC
#
# Note where it failed: not at configure, not at compile, but at LINK, naming a
# thread-local in an anonymous namespace three libraries deep. Nothing earlier
# hinted at it, and nothing in the message says "the root build sets no PIC".
#
# WHY IT HAS TO BE HERE AND NOT IN THE BINDING, WHICH ALREADY SETS IT.
# bindings/pydottalk/CMakeLists.txt:112 carries the same line, and it CANNOT
# help this build for two independent reasons: it is a different directory
# scope, and it runs three lines BELOW -- `add_subdirectory(src)` has already
# created every static library by then, and the property is read when a target
# is created. That file's own comment anticipated this: "if the root build ever
# grows a Linux .so target it needs the same line."
#
# GLOBAL RATHER THAN PER-TARGET, and that is the ruling (owner, 2026-09-20).
# The obvious alternative is set_target_properties on xbase, memo and xindex --
# the three the binding links today. THIS TREE DECLARES NINE STATIC LIBRARIES:
# also sqlsel, xexpr, dottalk_helpdata, dottalk_tvui, dottalk_value and
# dottalk_inx_payload. A three-name list is a LIST, correct only while the
# module's link set does not grow, and the failure for a tenth is the same
# unhelpful relocation error above. One declaration covers the targets nobody
# has written yet -- the same reason the append primitive got one gatekeeper
# rather than 37 audited call sites.
#
# WHAT IT COSTS, stated rather than left to be discovered. MSVC HAS NO SUCH
# CONCEPT and CMake emits nothing for it, so the house build on Windows is
# byte-for-byte unaffected -- this is why the change can ship without a Linux
# run to prove it. On ELF the CLI executable becomes PIE, which is already the
# default on every modern distribution and is the state a Linux user would
# expect anyway.
#
# THE MECHANISM IS RE-MEASURED, THE WHOLE BUILD IS NOT, AND THE DIFFERENCE
# MATTERS. Re-measured 2026-09-20 at 70a0287d4 under the SAME compiler as the
# original finding, g++ 11.4.0, on the real translation unit rather than a
# sketch -- src/xbase/trigger_hooks.cpp compiled without -fPIC and linked with
# -shared:
#
#   /usr/bin/ld: relocation R_X86_64_TPOFF32 against
#   `_ZN5xbase13trigger_hooks12_GLOBAL__N_116g_suppress_depthE'
#   can not be used when making a shared object; recompile with -fPIC
#
# which demangles to exactly the symbol the 2026-08-17 note named. The same TU
# with -fPIC links clean. So the defect still exists a month and many commits
# later, and -fPIC is demonstrably the repair.
#
# WHAT IS STILL UNPROVEN: that the WHOLE root build links on Linux with
# -DBUILD_PYDOTTALK=ON. One TU is not nine libraries. Nobody builds the root on
# Linux today -- that is precisely why this sat unfixed for a month -- and the
# first real run there is what closes the gap. The claim made here is the
# narrow one: the property is now set where target creation can see it, and the
# specific failure that was measured no longer has a cause.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# System-library dependency path (pkg-config), OFF unless a preset asks for it.
# Must precede add_subdirectory(src): src/ and src/xindex/ call
# find_package(unofficial-lmdb). See the module header for the reasoning.
include(cmake/sysdeps/DotTalkSystemDeps.cmake)

add_subdirectory(src)

# Add Python binding helper after code targets exist.
include(cmake/AddPydotTalkIfPresent.cmake OPTIONAL)

# ============================================================
# Turbo Vision Detection
# ============================================================

set(_tvision_found OFF)
set(_tvision_origin "not-found")

if (DOTTALK_WITH_TV)
    find_package(tvision CONFIG QUIET)

    if (TARGET tvision::tvision AND NOT TARGET tvision)
        add_library(tvision INTERFACE IMPORTED)
        target_link_libraries(tvision INTERFACE tvision::tvision)
    endif()

    if (TARGET tvision)
        set(_tvision_found ON)
        set(_tvision_origin "config-package")
    endif()

    if (NOT _tvision_found AND TVISION_ROOT AND EXISTS "${TVISION_ROOT}/CMakeLists.txt")
        message(STATUS "Turbo Vision: using local source at ${TVISION_ROOT}")
        add_subdirectory("${TVISION_ROOT}" _tvision_local EXCLUDE_FROM_ALL)

        if (TARGET tvision)
            set(_tvision_found ON)
            set(_tvision_origin "local-source")
        endif()
    endif()
endif()

# ============================================================
# SQLite Detection
# ============================================================

set(_sqlite_found OFF)
set(_sqlite_origin "not-found")

find_package(SQLite3 QUIET)
if (SQLite3_FOUND)
    set(_sqlite_found ON)
    set(_sqlite_origin "official")
else()
    find_package(unofficial-sqlite3 CONFIG QUIET)
    if (TARGET unofficial::sqlite3::sqlite3)
        set(_sqlite_found ON)
        set(_sqlite_origin "unofficial")
    endif()
endif()

# JSON is used by the DDL/schema command surface and is a core dependency.
find_package(nlohmann_json CONFIG REQUIRED)

# libsodium: gold-standard identity crypto (Argon2id + CSPRNG) for the AI-BBS lane (M3).
find_package(unofficial-sodium CONFIG REQUIRED)

# ============================================================
# Target Helper
# ============================================================

# AIF-122. dottalk_apply_version_metadata() DELETED, not emptied.
#
# It put the four version defines on the compiler command line of every TU in
# every target it touched. Changing the SHA changed every command line, so a
# one-line doc commit recompiled ~400 files -- measured 2026-08-22 at
# 83f5032e -> 3908abed, twice, for change sets of 8 and 4 files. The stamp now
# arrives as generated/dottalk/version_stamp.hpp (copy-if-different) and is
# read only through include/dottalk/version.hpp, whose two includers are
# cmd_version.cpp and gui/wx/main_frame.cpp.
#
# Emptied rather than deleted would have left a function with no effect and two
# live call sites -- the AIF-079 shape this lane has now catalogued five times.

function(dottalk_apply_common_settings target_name)
    if (NOT TARGET ${target_name})
        return()
    endif()

    target_compile_definitions(${target_name} PRIVATE
        DOTTALK_PROFILE_${DOTTALK_PROFILE}=1
        DOTTALK_MAX_AREA=${DOTTALK_MAX_AREA}
    )

    if (DOTTALK_EXTRA_DIAGNOSTICS)
        target_compile_definitions(${target_name} PRIVATE DOTTALK_EXTRA_DIAGNOSTICS=1)
    else()
        target_compile_definitions(${target_name} PRIVATE DOTTALK_EXTRA_DIAGNOSTICS=0)
    endif()

    if (DOTTALK_WITH_DEV)
        target_compile_definitions(${target_name} PRIVATE DOTTALK_WITH_DEV=1)
    else()
        target_compile_definitions(${target_name} PRIVATE DOTTALK_WITH_DEV=0)
    endif()

    if (DOTTALK_WITH_RELATIONS)
        target_compile_definitions(${target_name} PRIVATE DOTTALK_WITH_RELATIONS=1)
    else()
        target_compile_definitions(${target_name} PRIVATE DOTTALK_WITH_RELATIONS=0)
    endif()

    # Expression engine. During Phase 1 this is a facade over the existing CLI expression layer.
    if (TARGET xexpr)
        target_link_libraries(${target_name} PRIVATE xexpr)
        target_compile_definitions(${target_name} PRIVATE DOTTALK_XEXPR_AVAILABLE=1)
    else()
        target_compile_definitions(${target_name} PRIVATE DOTTALK_XEXPR_AVAILABLE=0)
    endif()

    if (DOTTALK_HAS_XINDEX)
        target_compile_definitions(${target_name} PRIVATE DOTTALK_HAS_XINDEX=1)
        if (TARGET xindex)
            target_link_libraries(${target_name} PRIVATE xindex)
        endif()
    else()
        target_compile_definitions(${target_name} PRIVATE DOTTALK_HAS_XINDEX=0)
    endif()

    if (_tvision_found)
        target_link_libraries(${target_name} PRIVATE tvision)
        target_compile_definitions(${target_name} PRIVATE DOTTALK_TV_AVAILABLE=1)
    else()
        target_compile_definitions(${target_name} PRIVATE DOTTALK_TV_AVAILABLE=0)
    endif()

    if (_sqlite_found)
        if (SQLite3_FOUND)
            target_link_libraries(${target_name} PRIVATE SQLite::SQLite3)
        else()
            target_link_libraries(${target_name} PRIVATE unofficial::sqlite3::sqlite3)
        endif()
        target_compile_definitions(${target_name} PRIVATE DOTTALK_SQLITE_AVAILABLE=1)
    else()
        target_compile_definitions(${target_name} PRIVATE DOTTALK_SQLITE_AVAILABLE=0)
    endif()

    target_link_libraries(${target_name} PRIVATE nlohmann_json::nlohmann_json)
endfunction()

# ============================================================
# Apply Target Settings
# ============================================================

if (TARGET dottalkpp)
    dottalk_apply_common_settings(dottalkpp)

    # AI-BBS lane: Argon2id/CSPRNG (M3) + Winsock for BBS SERVE (M4). Linked here where
    # find_package(unofficial-sodium) is in scope.
    target_link_libraries(dottalkpp PRIVATE unofficial-sodium::sodium)
    if (WIN32)
        target_link_libraries(dottalkpp PRIVATE ws2_32)
    endif()

    if (_tvision_found)
        message(STATUS "Turbo Vision ENABLED for 'dottalkpp' via ${_tvision_origin}.")
    elseif (DOTTALK_WITH_TV)
        message(WARNING "Turbo Vision NOT found; 'dottalkpp' will build WITHOUT TV.")
    else()
        message(STATUS "Turbo Vision explicitly disabled for 'dottalkpp'.")
    endif()

    if (DOTTALK_HAS_XINDEX)
        message(STATUS "Index engine ${DOTTALK_INDEX_MODE} ENABLED for 'dottalkpp'.")
    else()
        message(STATUS "Index engine NONE for 'dottalkpp'.")
    endif()

    if (DOTTALK_WITH_DEV)
        message(STATUS "Developer tools ENABLED for 'dottalkpp'.")
    else()
        message(STATUS "Developer tools DISABLED for 'dottalkpp'.")
    endif()

    if (DOTTALK_WITH_RELATIONS)
        message(STATUS "Relations ENABLED for 'dottalkpp'.")
    else()
        message(STATUS "Relations DISABLED for 'dottalkpp'.")
    endif()
endif()

# ============================================================
# M6: standalone BBS agent-server daemon (dottalk_bbsd)
# A long-lived process that runs dottalk::bbs::serve() independent of the interactive CLI,
# reusing the identity + bbs + security sources (compiled here) and the shared static libs.
# ============================================================
option(DOTTALK_BUILD_BBSD "Build the standalone BBS agent-server daemon (dottalk_bbsd)" ON)
if (DOTTALK_BUILD_BBSD AND NOT TARGET dottalk_bbsd)
    file(GLOB _bbsd_identity CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/identity/*.cpp")
    file(GLOB _bbsd_bbs      CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/bbs/*.cpp")
    file(GLOB _bbsd_sec      CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/security/*.cpp")
    file(GLOB _bbsd_self     CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/selfdoc/*.cpp")
    # CDX impl: xbase.lib -> xindex.lib references CdxDocument::/cdxfile:: whose bodies live in
    # src/cdx (un-libraried). Pull them in so the transitive index refs resolve. (Test dive.)
    file(GLOB _bbsd_cdx      CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/cdx/*.cpp")
    add_executable(dottalk_bbsd
        "${CMAKE_SOURCE_DIR}/src/tools/bbsd_main.cpp"
        ${_bbsd_identity} ${_bbsd_bbs} ${_bbsd_sec} ${_bbsd_self} ${_bbsd_cdx}
        "${CMAKE_SOURCE_DIR}/src/common/path_state.cpp"
        "${CMAKE_SOURCE_DIR}/src/common/path_resolver.cpp"
        # fields::findFieldCI came from src/core/fields_mgr.cpp until 2026-08-30, when the
        # file moved to src/xbase/ to sit beside the header that already declared it
        # (include/xbase/fields.hpp). It is now an xbase.lib member and dottalk_bbsd
        # links xbase below, so listing the source here would compile a SECOND copy into
        # this executable -- and an exe's own object silently wins over the static-library
        # member. That is the AIF-043 shape exactly. NOTE: src/CMakeLists.txt's
        # duplicate-basename shadow guard checks DOTTALKPP_SOURCES only and would NOT
        # have caught it here.
        #
        # VERIFIED 2026-08-30, and it had to be done BY NAME:
        #   cmake --build build --config Release --target dottalk_bbsd
        # links clean, so fields::findFieldCI resolves out of xbase.lib. A first attempt
        # failed LNK1104 -- cannot open the OUTPUT file -- because THE DAEMON WAS RUNNING
        # and holding its own exe; the owner stopped it and the retry linked without
        # recompiling. An unresolved symbol would have been LNK2019, so the error CODE is
        # what said the change was not the cause. Worth knowing before the next rebuild:
        # this target is a long-running daemon, so a locked exe is a RECURRING condition
        # here and not a flake -- stop it first.
        #
        # WHY BY NAME: build.ps1 builds SEVEN targets and dottalk_bbsd is not one of them,
        # though DOTTALK_BUILD_BBSD defaults ON. A change that breaks this executable
        # therefore passes the house build in silence. Raised as OI-022.
    )
    target_include_directories(dottalk_bbsd PRIVATE "${CMAKE_SOURCE_DIR}/include")
    target_compile_features(dottalk_bbsd PRIVATE cxx_std_20)
    # Only what the identity/board DBF paths need — NOT xindex/xexpr (CDX + expr engines pull
    # un-libraried src/ symbols; the daemon does no indexed/expression work).
    target_link_libraries(dottalk_bbsd PRIVATE
        xbase memo dottalk_inx_payload
        nlohmann_json::nlohmann_json unofficial-sodium::sodium)
    if (WIN32)
        target_link_libraries(dottalk_bbsd PRIVATE ws2_32)
    endif()
    message(STATUS "dottalk_bbsd (standalone BBS daemon) ENABLED.")

    # AIF-176 Phase-0 G: the exchange-guard smoke. Same source set as the daemon (the guard
    # lives in src/bbs/bbs_store.cpp, which both the daemon and the CLI use), its own main.
    # Runs on a throwaway store in the temp directory, so it is safe while the daemon serves.
    # Build BY NAME, like the daemon: build.ps1 does not build it.
    add_executable(bbs_exchange_guard_smoke
        "${CMAKE_SOURCE_DIR}/src/tools/bbs_exchange_guard_smoke.cpp"
        ${_bbsd_identity} ${_bbsd_bbs} ${_bbsd_sec} ${_bbsd_self} ${_bbsd_cdx}
        "${CMAKE_SOURCE_DIR}/src/common/path_state.cpp"
        "${CMAKE_SOURCE_DIR}/src/common/path_resolver.cpp")
    target_include_directories(bbs_exchange_guard_smoke PRIVATE "${CMAKE_SOURCE_DIR}/include")
    target_compile_features(bbs_exchange_guard_smoke PRIVATE cxx_std_20)
    target_link_libraries(bbs_exchange_guard_smoke PRIVATE
        xbase memo dottalk_inx_payload
        nlohmann_json::nlohmann_json unofficial-sodium::sodium)
    if (WIN32)
        target_link_libraries(bbs_exchange_guard_smoke PRIVATE ws2_32)
    endif()
    if (BUILD_TESTING)
        add_test(NAME bbs_exchange_guard_smoke COMMAND bbs_exchange_guard_smoke)
    endif()

    # AIF-179 (OI-049): the identity catalog write gate (USER SAVE owner-only, no bootstrap
    # login over the socket or in degraded startup) + the APH-5 round-trip. Throwaway DATA
    # root in the temp directory; safe while the daemon serves. Build BY NAME, like the above.
    add_executable(identity_catalog_gate_smoke
        "${CMAKE_SOURCE_DIR}/src/tools/identity_catalog_gate_smoke.cpp"
        ${_bbsd_identity} ${_bbsd_bbs} ${_bbsd_sec} ${_bbsd_self} ${_bbsd_cdx}
        "${CMAKE_SOURCE_DIR}/src/common/path_state.cpp"
        "${CMAKE_SOURCE_DIR}/src/common/path_resolver.cpp")
    target_include_directories(identity_catalog_gate_smoke PRIVATE "${CMAKE_SOURCE_DIR}/include")
    target_compile_features(identity_catalog_gate_smoke PRIVATE cxx_std_20)
    target_link_libraries(identity_catalog_gate_smoke PRIVATE
        xbase memo dottalk_inx_payload
        nlohmann_json::nlohmann_json unofficial-sodium::sodium)
    if (WIN32)
        target_link_libraries(identity_catalog_gate_smoke PRIVATE ws2_32)
    endif()
    if (BUILD_TESTING)
        add_test(NAME identity_catalog_gate_smoke COMMAND identity_catalog_gate_smoke)
    endif()

    # AIF-195 slice C1: the conch lease lock (include/bbs/conch_lease.hpp). Fake clock, throwaway
    # store under the temp directory; safe while the daemon serves. Build BY NAME, like the above.
    add_executable(conch_lease_smoke
        "${CMAKE_SOURCE_DIR}/src/tools/conch_lease_smoke.cpp"
        ${_bbsd_identity} ${_bbsd_bbs} ${_bbsd_sec} ${_bbsd_self} ${_bbsd_cdx}
        "${CMAKE_SOURCE_DIR}/src/common/path_state.cpp"
        "${CMAKE_SOURCE_DIR}/src/common/path_resolver.cpp")
    target_include_directories(conch_lease_smoke PRIVATE "${CMAKE_SOURCE_DIR}/include")
    target_compile_features(conch_lease_smoke PRIVATE cxx_std_20)
    target_link_libraries(conch_lease_smoke PRIVATE
        xbase memo dottalk_inx_payload
        nlohmann_json::nlohmann_json unofficial-sodium::sodium)
    if (WIN32)
        target_link_libraries(conch_lease_smoke PRIVATE ws2_32)
    endif()
    if (BUILD_TESTING)
        add_test(NAME conch_lease_smoke COMMAND conch_lease_smoke)
    endif()

    # AIF-179: the failed-login limit (include/bbs/login_limit.hpp). Fake clock for the rules, then
    # the real server on its own port over a throwaway store. Build BY NAME, like the above.
    add_executable(bbs_login_limit_smoke
        "${CMAKE_SOURCE_DIR}/src/tools/bbs_login_limit_smoke.cpp"
        ${_bbsd_identity} ${_bbsd_bbs} ${_bbsd_sec} ${_bbsd_self} ${_bbsd_cdx}
        "${CMAKE_SOURCE_DIR}/src/common/path_state.cpp"
        "${CMAKE_SOURCE_DIR}/src/common/path_resolver.cpp")
    target_include_directories(bbs_login_limit_smoke PRIVATE "${CMAKE_SOURCE_DIR}/include")
    target_compile_features(bbs_login_limit_smoke PRIVATE cxx_std_20)
    target_link_libraries(bbs_login_limit_smoke PRIVATE
        xbase memo dottalk_inx_payload
        nlohmann_json::nlohmann_json unofficial-sodium::sodium)
    if (WIN32)
        target_link_libraries(bbs_login_limit_smoke PRIVATE ws2_32)
    endif()
    if (BUILD_TESTING)
        add_test(NAME bbs_login_limit_smoke COMMAND bbs_login_limit_smoke)
    endif()
endif()

# AIF-196 J1 step 3: x64base_sqld, the SQL server (docs/contracts/X64BASE_SQLD_SERVER_V1.md).
# Process per connection (S-a): one worker process owns one x64odbc::Session. Built from
# the same SQL core list as the ODBC driver (cmake/X64baseSqlselCore.cmake) and the same
# session source (cmake/X64baseSession.cmake); the session and its support sources are
# compiled into the exe, as dottalk_bbsd compiles path_state/path_resolver, so the root
# xindex target is not changed. Build BY NAME: cmake --build build --target x64base_sqld
option(DOTTALK_BUILD_SQLD "Build the x64base SQL server (x64base_sqld, AIF-196)" ON)
# The session and the SQL core link xindex, which an index-free build
# (DOTTALK_INDEX_MODE=NONE, the core presets) does not have, so that build has no
# SQL server. Found by the first development CI run (DQ-0264).
if (DOTTALK_BUILD_SQLD AND NOT TARGET xindex)
    message(STATUS "x64base_sqld: not built (this build has no xindex)")
elseif (DOTTALK_BUILD_SQLD AND NOT TARGET x64base_sqld)
    include("${CMAKE_SOURCE_DIR}/cmake/X64baseSqlselCore.cmake")
    include("${CMAKE_SOURCE_DIR}/cmake/X64baseSession.cmake")
    x64base_add_sqlsel_core(sqld_sqlsel_core "${CMAKE_SOURCE_DIR}")
    # include/ first: src/memo/memo_auto.hpp includes "memo/memo_auto.hpp", which must not
    # resolve to itself through the core's src/ include path (the ODBC build orders it so too).
    target_include_directories(sqld_sqlsel_core BEFORE PRIVATE "${CMAKE_SOURCE_DIR}/include")
    target_link_libraries(sqld_sqlsel_core PUBLIC xbase memo xindex)
    # DQ-0149 K4: the key check writes its key index with LMDB directly.
    if (DOTTALK_WITH_INDEX)
        find_package(unofficial-lmdb CONFIG REQUIRED)
        target_link_libraries(sqld_sqlsel_core PRIVATE unofficial::lmdb::lmdb)
    endif()
    # Record-level writers R3 (DQ-0163): the commit's test-only crash points
    # (X64BASE_ODBC_TEST_CRASH_AT, the ones the ODBC regression uses), for a
    # SEPARATE test build of the server only (uidef_two_client_test --crash-sqld).
    # OFF for the server anyone runs.
    option(DOTTALK_SQLD_TEST_HOOKS "Compile the commit's test-only crash points into x64base_sqld" OFF)
    if (DOTTALK_SQLD_TEST_HOOKS)
        target_compile_definitions(sqld_sqlsel_core PRIVATE X64BASE_TEST_CRASH_HOOKS=1)
    endif()
    set(_sqld_session)
    foreach(_rel IN LISTS X64BASE_SESSION_SOURCES X64BASE_SESSION_SUPPORT_SOURCES)
        list(APPEND _sqld_session "${CMAKE_SOURCE_DIR}/${_rel}")
    endforeach()
    file(GLOB _sqld_identity CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/identity/*.cpp" "${CMAKE_SOURCE_DIR}/src/security/*.cpp")
    set(_sqld_server
        "${CMAKE_SOURCE_DIR}/src/sqld/sqld_config.cpp"
        "${CMAKE_SOURCE_DIR}/src/sqld/sqld_memory.cpp"
        "${CMAKE_SOURCE_DIR}/src/sqld/sqld_text.cpp"
        "${CMAKE_SOURCE_DIR}/src/sqld/sqld_values.cpp"
        "${CMAKE_SOURCE_DIR}/src/sqld/sqld_worker.cpp"
        # XWP 1.4 META kinds 4 and 7 (metadata viewer M5a, DQ-0095): the readers
        # DESCRIBE DATABASE uses, so the server and the CLI cannot disagree.
        "${CMAKE_SOURCE_DIR}/src/cli/table_index_locate.cpp"
        "${CMAKE_SOURCE_DIR}/src/cli/ddl_sidecar_relations.cpp")
    add_executable(x64base_sqld "${CMAKE_SOURCE_DIR}/src/sqld/sqld_main.cpp"
        ${_sqld_server} ${_sqld_session} ${_sqld_identity})
    # The server's own version (owner 2026-12-17: "we version it starting alpha"). Set
    # here and nowhere else, as the ODBC driver's is in bindings/odbc/CMakeLists.txt.
    # Rendered by dottalk::version::release_label_of: 1.0 + alpha -> "alpha 1.a". Shown by
    # --version, the listener's first log line and WELCOME server_version.
    # Release notes: src/sqld/RELEASE_NOTES.md.
    set(X64BASE_SQLD_VERSION 1.0.0)
    set(X64BASE_SQLD_MATURITY alpha)
    target_include_directories(x64base_sqld PRIVATE "${CMAKE_SOURCE_DIR}/include" "${CMAKE_SOURCE_DIR}/src/sqld"
        "${CMAKE_BINARY_DIR}/generated")
    target_compile_definitions(x64base_sqld PRIVATE
        X64BASE_SQLD_VERSION="${X64BASE_SQLD_VERSION}" X64BASE_SQLD_MATURITY="${X64BASE_SQLD_MATURITY}")
    target_compile_features(x64base_sqld PRIVATE cxx_std_20)
    target_link_libraries(x64base_sqld PRIVATE sqld_sqlsel_core xbase memo xindex dottalk_inx_payload
        nlohmann_json::nlohmann_json unofficial-sodium::sodium)
    if (WIN32)
        target_link_libraries(x64base_sqld PRIVATE ws2_32)
    endif()

    # J1 acceptance 1 (contract section 9): starts the server on a scratch config and
    # talks XWP to it. Unit checks of the value mapping ride along.
    add_executable(sqld_smoke "${CMAKE_SOURCE_DIR}/src/tools/sqld_smoke.cpp"
        "${CMAKE_SOURCE_DIR}/src/sqld/sqld_config.cpp"
        "${CMAKE_SOURCE_DIR}/src/sqld/sqld_text.cpp"
        "${CMAKE_SOURCE_DIR}/src/sqld/sqld_values.cpp" ${_sqld_identity}
        "${CMAKE_SOURCE_DIR}/src/common/path_state.cpp"
        "${CMAKE_SOURCE_DIR}/src/common/path_resolver.cpp")
    target_include_directories(sqld_smoke PRIVATE "${CMAKE_SOURCE_DIR}/include" "${CMAKE_SOURCE_DIR}/src/sqld")
    target_compile_definitions(sqld_smoke PRIVATE
        X64BASE_SQLD_VERSION="${X64BASE_SQLD_VERSION}" X64BASE_SQLD_MATURITY="${X64BASE_SQLD_MATURITY}")
    target_compile_features(sqld_smoke PRIVATE cxx_std_20)
    target_link_libraries(sqld_smoke PRIVATE xbase memo xindex dottalk_inx_payload
        nlohmann_json::nlohmann_json unofficial-sodium::sodium)
    if (WIN32)
        target_link_libraries(sqld_smoke PRIVATE ws2_32)
    endif()
    add_dependencies(sqld_smoke x64base_sqld)
    if (BUILD_TESTING)
        add_test(NAME sqld_smoke COMMAND sqld_smoke "$<TARGET_FILE:x64base_sqld>")
    endif()

    # AIF-045: what an open table allows while its header cannot be read. Here because
    # COMMIT comes with the SQL core.
    add_executable(open_table_read_fault_test "${CMAKE_SOURCE_DIR}/src/tests/test_open_table_read_fault.cpp" ${_sqld_session})
    target_include_directories(open_table_read_fault_test PRIVATE "${CMAKE_SOURCE_DIR}/include")
    target_compile_features(open_table_read_fault_test PRIVATE cxx_std_20)
    target_link_libraries(open_table_read_fault_test PRIVATE sqld_sqlsel_core xbase memo xindex dottalk_inx_payload
        nlohmann_json::nlohmann_json unofficial-sodium::sodium)
    if (WIN32)
        target_link_libraries(open_table_read_fault_test PRIVATE ws2_32)
    endif()
    if (BUILD_TESTING)
        add_test(NAME open_table_read_fault_test COMMAND open_table_read_fault_test)
    endif()

    # AIF-196 steps 4 and 5: a scratch server for a test in another language, read-only
    # or, with --write, writing to its own copies of the tables.
    # REGRESSION RUN JDBC_COMPARE starts it (tools/jdbc/compare).
    add_executable(sqld_test_host "${CMAKE_SOURCE_DIR}/src/tools/sqld_test_host.cpp" ${_sqld_identity}
        "${CMAKE_SOURCE_DIR}/src/common/path_state.cpp"
        "${CMAKE_SOURCE_DIR}/src/common/path_resolver.cpp")
    target_include_directories(sqld_test_host PRIVATE "${CMAKE_SOURCE_DIR}/include")
    target_compile_features(sqld_test_host PRIVATE cxx_std_20)
    target_link_libraries(sqld_test_host PRIVATE xbase memo xindex dottalk_inx_payload
        nlohmann_json::nlohmann_json unofficial-sodium::sodium)
    if (WIN32)
        target_link_libraries(sqld_test_host PRIVATE ws2_32)
    endif()
    # No add_dependencies on x64base_sqld: a running server holds its exe, so only
    # start_sqld.ps1 rebuild links it (build.ps1).
    if (BUILD_TESTING)
        add_test(NAME sqld_test_host COMMAND sqld_test_host --self-test "$<TARGET_FILE:x64base_sqld>")
    endif()

    # AIF-215: the login of a SQL server on a computer of its own (tools/sqld/public_page).
    add_executable(sqld_new_login EXCLUDE_FROM_ALL "${CMAKE_SOURCE_DIR}/src/tools/sqld_new_login.cpp" ${_sqld_identity}
        "${CMAKE_SOURCE_DIR}/src/common/path_state.cpp"
        "${CMAKE_SOURCE_DIR}/src/common/path_resolver.cpp")
    target_include_directories(sqld_new_login PRIVATE "${CMAKE_SOURCE_DIR}/include")
    target_compile_features(sqld_new_login PRIVATE cxx_std_20)
    target_link_libraries(sqld_new_login PRIVATE xbase memo xindex dottalk_inx_payload
        nlohmann_json::nlohmann_json unofficial-sodium::sodium)
endif()

# AIF-196 J1 step 2: the XWP v1 wire codec (include/xwp/xwp.hpp, header only) against the
# golden frames in docs/contracts/X64BASE_XWP_V1_VECTORS.txt. No engine libraries.
add_executable(xwp_vectors_test "${CMAKE_SOURCE_DIR}/src/tools/xwp_vectors_test.cpp")
target_include_directories(xwp_vectors_test PRIVATE "${CMAKE_SOURCE_DIR}/include")
target_compile_features(xwp_vectors_test PRIVATE cxx_std_20)
if (BUILD_TESTING)
    add_test(NAME xwp_vectors_test
        COMMAND xwp_vectors_test "${CMAKE_SOURCE_DIR}/docs/contracts/X64BASE_XWP_V1_VECTORS.txt")
endif()

if (BUILD_PYDOTTALK)
    if (TARGET pydottalk)
        dottalk_apply_common_settings(pydottalk)

        if (DOTTALK_HAS_XINDEX)
            message(STATUS "Index engine ${DOTTALK_INDEX_MODE} ENABLED for 'pydottalk'.")
        else()
            message(STATUS "Index engine NONE for 'pydottalk'.")
        endif()

        if (DOTTALK_WITH_RELATIONS)
            message(STATUS "Relations ENABLED for 'pydottalk'.")
        else()
            message(STATUS "Relations DISABLED for 'pydottalk'.")
        endif()
    else()
        message(WARNING "BUILD_PYDOTTALK=ON but target 'pydottalk' was not created.")
    endif()
endif()

# ============================================================
# Tests
# ============================================================

if (BUILD_TESTING)
    add_subdirectory(src/tests)
endif()

# Data formats lane M3 S1 (AIF-206): the typed half of the SQLite adapter
# (read-only open, storage classes, bound parameters, transactions). Declared
# HERE, not in src/CMakeLists.txt: SQLite detection above runs after
# add_subdirectory(src), so _sqlite_found is not set yet in that file
# (measured 2026-12-16 on Grimwood: MSB1009, the target was never created).
if (BUILD_TESTING AND _sqlite_found)
    add_executable(dottalkpp_sqlite_adapter_test
        ${CMAKE_SOURCE_DIR}/src/tests/test_sqlite_adapter.cpp
        ${CMAKE_SOURCE_DIR}/src/sqlite/sqlite_adapter.cpp)
    target_include_directories(dottalkpp_sqlite_adapter_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
    target_compile_features(dottalkpp_sqlite_adapter_test PRIVATE cxx_std_17)
    if (SQLite3_FOUND)
        target_link_libraries(dottalkpp_sqlite_adapter_test PRIVATE SQLite::SQLite3)
    else()
        target_link_libraries(dottalkpp_sqlite_adapter_test PRIVATE unofficial::sqlite3::sqlite3)
    endif()
    target_compile_definitions(dottalkpp_sqlite_adapter_test PRIVATE DOTTALK_SQLITE_AVAILABLE=1)
    add_test(NAME dottalkpp_sqlite_adapter_test COMMAND dottalkpp_sqlite_adapter_test)
endif()

# DuckDB adapter. Without the library it grades the refusals and reports
# SKIPPED for the rest; DOTTALK_DUCKDB_LIB=<full path> gives it the library.
if (BUILD_TESTING AND DOTTALK_WITH_DUCKDB)
    add_executable(dottalkpp_duckdb_adapter_test
        ${CMAKE_SOURCE_DIR}/src/tests/test_duckdb_adapter.cpp
        ${CMAKE_SOURCE_DIR}/src/duckdb/duckdb_adapter.cpp)
    target_include_directories(dottalkpp_duckdb_adapter_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
    target_compile_features(dottalkpp_duckdb_adapter_test PRIVATE cxx_std_17)
    x64base_use_duckdb(dottalkpp_duckdb_adapter_test)
    add_test(NAME dottalkpp_duckdb_adapter_test COMMAND dottalkpp_duckdb_adapter_test)
    set_tests_properties(dottalkpp_duckdb_adapter_test PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
endif()

# ============================================================
# Product Package Allow-list
# ============================================================

# AIF-120. The inventory step below reads and SHA-256s every file the product
# manifest names -- measured 254 files / 65,663,475 bytes for DEVELOPMENT -- on
# every configure, and then registers all of them as CMAKE_CONFIGURE_DEPENDS so
# touching any one re-triggers it. Across a WSL 9p mount to a Windows drive that
# was the whole of a 530-second configure, for a step that contributes nothing to
# compiling or linking: its only consumers are install() rules.
#
# OFF by default, so release and Windows builds hash exactly what they always
# hashed. The in-loop Linux presets set it ON -- their own descriptions say they
# exist to be fast. A build with this ON cannot produce a package, and says so.
if (NOT DEFINED DOTTALK_SKIP_PACKAGE_INVENTORY)
    option(DOTTALK_SKIP_PACKAGE_INVENTORY
        "Skip the product package inventory and its install rules (in-loop builds)" OFF)
endif()

# Product packaging is a third filter, separate from .gitignore (never
# version) and PROMOTE.manifest (publish now). It selects only git-tracked
# runtime inputs for this named product and never recursively copies the
# working tree.
string(TOLOWER "${DOTTALK_PRODUCT}" _dottalk_product_lower)
set(DOTTALK_PACKAGE_MANIFEST
    "${CMAKE_SOURCE_DIR}/config/package/${_dottalk_product_lower}.manifest")
if (NOT EXISTS "${DOTTALK_PACKAGE_MANIFEST}")
    message(FATAL_ERROR "Missing product package manifest: ${DOTTALK_PACKAGE_MANIFEST}")
endif()

find_package(Python3 COMPONENTS Interpreter REQUIRED)
set(_dottalk_package_dir "${CMAKE_BINARY_DIR}/package")
set(DOTTALK_PRODUCT_INVENTORY
    "${_dottalk_package_dir}/${_dottalk_product_lower}-product-inventory.json")
set(_dottalk_package_file_list
    "${_dottalk_package_dir}/${_dottalk_product_lower}-package-files.txt")
# The guarded body keeps its original indentation on purpose: re-indenting
# forty lines would bury a six-line change in a whole-block diff.
if (DOTTALK_SKIP_PACKAGE_INVENTORY)
message(STATUS
    "Product package: SKIPPED (DOTTALK_SKIP_PACKAGE_INVENTORY=ON) "
    "-- this build cannot produce an installable package")
else()

execute_process(
    COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_SOURCE_DIR}/tools/packaging/build_product_inventory.py"
            --root "${CMAKE_SOURCE_DIR}"
            --manifest "${DOTTALK_PACKAGE_MANIFEST}"
            --product "${DOTTALK_PRODUCT}"
            --output "${DOTTALK_PRODUCT_INVENTORY}"
            --cmake-list-output "${_dottalk_package_file_list}"
    RESULT_VARIABLE _dottalk_inventory_result
    OUTPUT_VARIABLE _dottalk_inventory_output
    ERROR_VARIABLE _dottalk_inventory_error
)
if (NOT _dottalk_inventory_result EQUAL 0)
    message(FATAL_ERROR
        "Product manifest validation failed: ${_dottalk_inventory_error}")
endif()
string(STRIP "${_dottalk_inventory_output}" _dottalk_inventory_output)
message(STATUS "Product package: ${_dottalk_inventory_output}")

file(STRINGS "${_dottalk_package_file_list}" DOTTALK_PACKAGE_FILES)

# AIF-122. ${DOTTALK_PACKAGE_FILES} REMOVED from CMAKE_CONFIGURE_DEPENDS.
#
# 254 of its 257 entries are RUNTIME DATA under dottalkpp/data/ -- including
# dottalkpp/data/dbf/x64/STUDENTS.dtx, a memo sidecar the regression suite
# writes. So running the tests re-triggered a configure, every time, and CMake
# said so by name:
#
#   the file 'dottalkpp/data/dbf/x64/STUDENTS.dtx' is newer than
#   'build/CMakeFiles/generate.stamp.depend'
#
# Measured 2026-08-22: STUDENTS.dtx 12:22:02 -> 12:36:10 across one
# REGRESSION RUN, and the next build reconfigured for 13s. Verifying the build
# should not dirty the build. The inventory's only consumers are the install()
# rules below, so the file list is an INPUT to packaging, not a reason to
# re-run CMake. The manifest and the script that reads it stay: those are the
# things whose change genuinely alters the configure.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${DOTTALK_PACKAGE_MANIFEST}"
    "${CMAKE_SOURCE_DIR}/tools/packaging/build_product_inventory.py"
)

foreach(_dottalk_package_rel IN LISTS DOTTALK_PACKAGE_FILES)
    if (_dottalk_package_rel MATCHES "^dottalkpp/bin/(.+)$")
        get_filename_component(_dottalk_package_subdir
            "${CMAKE_MATCH_1}" DIRECTORY)
        set(_dottalk_package_dest "bin")
        if (NOT _dottalk_package_subdir STREQUAL "")
            string(APPEND _dottalk_package_dest "/${_dottalk_package_subdir}")
        endif()
    elseif (_dottalk_package_rel MATCHES "^dottalkpp/data/(.+)$")
        get_filename_component(_dottalk_package_subdir
            "${CMAKE_MATCH_1}" DIRECTORY)
        set(_dottalk_package_dest "data")
        if (NOT _dottalk_package_subdir STREQUAL "")
            string(APPEND _dottalk_package_dest "/${_dottalk_package_subdir}")
        endif()
    elseif (_dottalk_package_rel MATCHES "^dottalkpp/tools/(.+)$")
        # The TOOLS slot is <root>/tools (src/common/path_state.cpp), and the
        # package root is the install prefix, so helpers land in tools/.
        get_filename_component(_dottalk_package_subdir
            "${CMAKE_MATCH_1}" DIRECTORY)
        set(_dottalk_package_dest "tools")
        if (NOT _dottalk_package_subdir STREQUAL "")
            string(APPEND _dottalk_package_dest "/${_dottalk_package_subdir}")
        endif()
    else()
        message(FATAL_ERROR
            "Package entry has no approved install mapping: ${_dottalk_package_rel}")
    endif()
    install(FILES "${CMAKE_SOURCE_DIR}/${_dottalk_package_rel}"
            DESTINATION "${_dottalk_package_dest}")
endforeach()

endif()

install(FILES "${CMAKE_SOURCE_DIR}/LICENSE" DESTINATION ".")
# The licenses of the outside pieces, as vcpkg installed them for THIS build. It
# runs at install time and stops the install when a piece has no license text.
set(_dottalk_duckdb_header "")
if (DOTTALK_WITH_DUCKDB)
    set(_dottalk_duckdb_header "--duckdb-header")
endif()
if (DEFINED VCPKG_INSTALLED_DIR AND DEFINED VCPKG_TARGET_TRIPLET)
    install(CODE "
        execute_process(
            COMMAND \"${Python3_EXECUTABLE}\"
                    \"${CMAKE_SOURCE_DIR}/tools/packaging/package_licenses.py\" collect
                    --root \"${CMAKE_SOURCE_DIR}\"
                    --vcpkg \"${VCPKG_INSTALLED_DIR}\"
                    --triplet \"${VCPKG_TARGET_TRIPLET}\"
                    --package \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}\"
                    ${_dottalk_duckdb_header}
            RESULT_VARIABLE _license_result)
        if (NOT _license_result EQUAL 0)
            message(FATAL_ERROR \"Outside licenses are incomplete; do not publish this package.\")
        endif()")
else()
    install(CODE "message(WARNING
        \"Built without vcpkg: the outside licenses are not in this package; do not publish it.\")")
endif()
# Package-root launchers: the runtime must start from data\, which a reader of
# an unzipped release had to know (owner, 2026-11-27).
if (WIN32)
    install(FILES "${CMAKE_SOURCE_DIR}/tools/packaging/start.ps1"
                  "${CMAKE_SOURCE_DIR}/tools/packaging/start.cmd"
            DESTINATION ".")
endif()
install(FILES "${DOTTALK_PACKAGE_MANIFEST}"
        DESTINATION "." RENAME "product.manifest")
if (NOT DOTTALK_SKIP_PACKAGE_INVENTORY)
    install(FILES "${DOTTALK_PRODUCT_INVENTORY}"
            DESTINATION "." RENAME "product-inventory.json")
endif()

if (BUILD_TESTING)
    add_test(NAME package_licenses_test
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_SOURCE_DIR}/tools/packaging/test_package_licenses.py")
    foreach(_dottalk_package_product IN ITEMS
        lean professional educational development)
        add_test(
            NAME "package_manifest_${_dottalk_package_product}"
            COMMAND "${Python3_EXECUTABLE}"
                    "${CMAKE_SOURCE_DIR}/tools/packaging/build_product_inventory.py"
                    --root "${CMAKE_SOURCE_DIR}"
                    --manifest
                    "${CMAKE_SOURCE_DIR}/config/package/${_dottalk_package_product}.manifest"
                    --product "${_dottalk_package_product}"
                    --output
                    "${_dottalk_package_dir}/${_dottalk_package_product}-test-inventory.json"
        )
        # AIF-120. These four run the same read-and-SHA-256 pass as the
        # configure step, once per product: measured 230 of a 235-second ctest
        # run on Linux, against 4.2 seconds for all twelve code tests combined.
        # The label lets an in-loop run skip them -- ctest -LE packaging -- the
        # way src/tests/CMakeLists.txt already labels its own.
        set_tests_properties("package_manifest_${_dottalk_package_product}"
            PROPERTIES LABELS "packaging")
    endforeach()
endif()

# ============================================================
# Summary
# ============================================================

if (TARGET xexpr)
    set(_xexpr_found ON)
else()
    set(_xexpr_found OFF)
endif()

message(STATUS "==== DotTalk++ / Build summary ====")
message(STATUS "  CMAKE_BUILD_TYPE      : ${CMAKE_BUILD_TYPE}")
message(STATUS "  DOTTALK_PROFILE       : ${DOTTALK_PROFILE}")
message(STATUS "  DOTTALK_MAX_AREA      : ${DOTTALK_MAX_AREA} (legacy/inert; engine uses build-vector areas=${DOTTALK_MAX_AREAS})")
message(STATUS "  DOTTALK_WITH_DEV      : ${DOTTALK_WITH_DEV}")
message(STATUS "  DOTTALK_EXTRA_DIAGN.  : ${DOTTALK_EXTRA_DIAGNOSTICS}")
message(STATUS "  DOTTALK_WITH_INDEX    : ${DOTTALK_WITH_INDEX}")
message(STATUS "  DOTTALK_INDEX_MODE    : ${DOTTALK_INDEX_MODE}")
message(STATUS "  DOTTALK_HAS_XINDEX    : ${DOTTALK_HAS_XINDEX}")
message(STATUS "  DOTTALK_PRODUCT       : ${DOTTALK_PRODUCT}")
message(STATUS "  DOTTALK_WITH_RELATIONS: ${DOTTALK_WITH_RELATIONS}")
message(STATUS "  DOTTALK_WITH_EDUCATION: ${DOTTALK_WITH_EDUCATION}")
message(STATUS "  xexpr found           : ${_xexpr_found}")
message(STATUS "  DOTTALK_WITH_TV       : ${DOTTALK_WITH_TV}")
message(STATUS "  DOTTALK_WITH_GUI      : ${DOTTALK_WITH_GUI}")
message(STATUS "  DOTTALK_WITH_WX       : ${DOTTALK_WITH_WX}")
message(STATUS "  DOTTALK_TV_TESTS      : ${DOTTALK_TV_TESTS}")
message(STATUS "  BUILD_PYDOTTALK       : ${BUILD_PYDOTTALK}")
message(STATUS "  BUILD_TESTING         : ${BUILD_TESTING}")
# dirty= stays HERE and is gone from the product banner. This line is a
# configure-time diagnostic read by whoever is building; the banner is read by
# whoever is running, and in a shared worktree dirty is true on every build ever
# made, which makes it furniture there and information here.
message(STATUS "  version metadata      : ${DOTTALKPP_MATURITY} ${DOTTALKPP_VERSION_LABEL} ${DOTTALKPP_VERSION_DATE} ${DOTTALKPP_GIT_SHA} dirty=${DOTTALKPP_GIT_DIRTY}")
message(STATUS "  TVISION_ROOT          : ${TVISION_ROOT}")
message(STATUS "  VCPKG_ROOT            : ${VCPKG_ROOT}")
message(STATUS "  DOTTALK_SYSTEM_DEPS   : ${DOTTALK_SYSTEM_DEPS}")
message(STATUS "  Termux detected       : ${DOTTALK_TERMUX}")
message(STATUS "  sqlite found          : ${_sqlite_found}")
message(STATUS "  sqlite origin         : ${_sqlite_origin}")
message(STATUS "  tvision found         : ${_tvision_found}")
message(STATUS "  tvision origin        : ${_tvision_origin}")
message(STATUS "===================================")

# BEGIN DOTARCH METACOLLECT CMAKE BUILDWIRE OPTION B V1
# METACOLLECT low-level metadata/reflection skeleton.
# Option B: dt_meta static library plus standalone developer executable.
# Safety boundary: no HELP DATA rebuild, no CMDHELPCHK mutation, no DBF writes.

if(DOTTALK_BUILD_METACOLLECT AND NOT TARGET dt_meta)
    add_library(dt_meta STATIC
        src/cli/expr/date/date_arith.cpp
        src/cli/expr/date/date_utils.cpp
        src/cli/expr/fn_date.cpp
        src/cli/expr/fn_error.cpp
        src/cli/expr/fn_numeric.cpp
        src/cli/expr/fn_string.cpp
        src/cli/expr/function_catalog.cpp
        src/cli/expr/function_signature.cpp
        src/datadict/ddict_read_helpers.cpp
        src/datadict/ddict_dbf_reader.cpp
        src/meta/metacollect.cpp
        # resolve_in_slot(), added 2026-08-13 to unbreak the metacollect link.
        #
        # AIF task: FILE() / WRITEBACK TO / ERASE DIR were routed through
        # resolve_in_slot so a bare token resolves inside the active workspace
        # slot instead of the process CWD. The CALLERS -- fn_string.cpp and
        # function_catalog.cpp, both listed above -- are compiled into TWO link
        # closures: the dottalkpp engine, and this dt_meta library.
        #
        # The engine already links src/common/path_resolver.cpp, so it built
        # clean and the breakage stayed invisible there. dt_meta did not, so
        # metacollect failed at link with an undefined resolve_in_slot while
        # every other target was green -- one source file, two closures, one of
        # them short a definition.
        #
        # Adding the definition here rather than stubbing it keeps both closures
        # resolving the SAME function; a local stub would compile and then
        # silently resolve paths differently from the engine, which is worse
        # than a link error because a link error stops.
        #
        # NOTE: declared in BOTH include/cli/path_resolver.hpp and
        # include/common/path_resolver.hpp -- one function, two headers. That
        # duplication is not fixed here; it is its own change.
        src/common/path_resolver.cpp
        #
        # The slot state resolve_in_slot() sits on. Adding path_resolver.cpp
        # alone did NOT link: it exposed the next layer, four more undefined
        # symbols, all dottalk::paths and all defined here --
        #   state()                   path_state.cpp:132
        #   get_slot(Slot)            path_state.cpp:169   (also called directly
        #                                                   by fn_string.cpp)
        #   workspace_search_roots()  path_state.cpp:447
        #   script_search_roots()     path_state.cpp:458
        #
        # Expected to be the last layer: path_state.cpp includes only its own
        # header and standard library, so it terminates the chain rather than
        # reaching further into the engine. Verify by building, not by trusting
        # this comment -- the same reasoning said one file would be enough.
        src/common/path_state.cpp
    )

    target_include_directories(dt_meta PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    )
    target_include_directories(dt_meta PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/cli/expr
    )

    target_compile_features(dt_meta PUBLIC cxx_std_17)
endif()

if(DOTTALK_BUILD_METACOLLECT AND NOT TARGET metacollect)
    add_executable(metacollect
        src/tools/metacollect_main.cpp
    )

    target_link_libraries(metacollect PRIVATE dt_meta)
endif()

option(DOTTALK_BUILD_SCHEMA_INVENTORY "Build the read-only website schema inventory tool" OFF)
if(DOTTALK_BUILD_SCHEMA_INVENTORY AND NOT TARGET schema_inventory)
    add_executable(schema_inventory src/tools/schema_inventory_main.cpp)
    target_compile_features(schema_inventory PRIVATE cxx_std_17)
endif()

# ---- AIF-078 gate G0: per-slot cost of MAX_AREA, measured per toolchain -----
# x64base is cross-platform, so the cap table is PER-TOOLCHAIN: MSVC and
# libstdc++ lay out std::string / std::multimap / std::fstream differently, and
# the platforms also differ on default stack size (1 MB Windows vs 8 MB Linux).
# Both rows are real; the cap ruling is made against the worst case per axis.
# Built through CMake rather than a hand-rolled compiler invocation so it is
# reproducible on any supported platform without a toolchain-specific shell.
# Read-only: prints sizes, allocates nothing, opens nothing. Deliberately NOT
# registered with add_test -- it is a MEASUREMENT, and a "test" that can only
# pass is the defect class recorded in proof.aif078.workspace_path_preserves_depth1.
option(DOTTALK_BUILD_SLOT_COST_PROBE "Build the AIF-078 G0 per-slot cost probe" OFF)
if(DOTTALK_BUILD_SLOT_COST_PROBE AND NOT TARGET g0_slot_cost_probe)
    add_executable(g0_slot_cost_probe src/tools/g0_slot_cost_probe.cpp)
    target_compile_features(g0_slot_cost_probe PRIVATE cxx_std_20)
    target_include_directories(g0_slot_cost_probe PRIVATE
        "${CMAKE_SOURCE_DIR}/include"
        "${CMAKE_BINARY_DIR}/generated")
    if(TARGET xbase)
        target_link_libraries(g0_slot_cost_probe PRIVATE xbase)
    endif()
endif()
# ---- AIF-160: what a group decision actually costs --------------------------
# Decision 6.2 chose a DBF catalog for the group log over a flat append-only
# file and named ONE open question: whether a DBF write can meet the fsync
# requirement. Section 8.2 settled the CAPABILITY -- durable_sync syncs a DBF by
# path and already does exactly this on the workspaces catalog. The COST was
# never established, and 6.2 called it "the FIRST thing to measure".
#
# It also prices a claim of the AUTHOR'S OWN. The locking ruling rests on an
# assertion derived by READING try_lock_record -- that a record lock is a FILE,
# that n rows is O(n) file creates, and that no phase choice makes that cheap.
# That argument moved a decision and had never been run. The probe prints the
# arithmetic so the ruling can be confirmed or refuted rather than believed.
#
# DELIBERATELY NOT add_test, for the reason the G0 probe above records: a timing
# measurement registered as a test is a test that can only pass.
option(DOTTALK_BUILD_GROUP_COST_PROBE "Build the AIF-160 group commit cost probe" OFF)
if(DOTTALK_BUILD_GROUP_COST_PROBE AND NOT TARGET group_commit_cost_probe)
    add_executable(group_commit_cost_probe
        src/tools/group_commit_cost_probe.cpp
        src/cli/group_log.cpp
        src/common/path_state.cpp)
    target_compile_features(group_commit_cost_probe PRIVATE cxx_std_20)
    target_include_directories(group_commit_cost_probe PRIVATE
        "${CMAKE_SOURCE_DIR}/include"
        "${CMAKE_BINARY_DIR}/generated")
    if(TARGET xbase)
        target_link_libraries(group_commit_cost_probe PRIVATE xbase memo)
    endif()
endif()

# END DOTARCH METACOLLECT CMAKE BUILDWIRE OPTION B V1

# AIF-120: the windowed GUI installs beside dottalkpp, because that is where the
# runtime looks for it. The GUI path slot is root-relative (<root>/bin), so a
# packaged product whose GUI landed anywhere else would have APPGUI report "not
# present in this build" on a build that contains it.
#
# The dev tree is handled separately, by a POST_BUILD stage in
# src/gui/wx/CMakeLists.txt; this is the INSTALL half. The package manifest lists
# only the three .ini files under dottalkpp/bin -- executables are gitignored
# (.gitignore:247, **/*.exe) and reach the package through install(TARGETS),
# which is exactly how dottalkpp itself gets there.
foreach(_dottalk_gui_install IN ITEMS dottalk_wb)
    if (TARGET ${_dottalk_gui_install})
        install(TARGETS ${_dottalk_gui_install} RUNTIME DESTINATION bin)
        if (WIN32)
            install(FILES $<TARGET_RUNTIME_DLLS:${_dottalk_gui_install}>
                    DESTINATION bin OPTIONAL)
        endif()
    endif()
endforeach()
unset(_dottalk_gui_install)

if(TARGET dottalkpp)
    if (WIN32)
        install(TARGETS dottalkpp RUNTIME DESTINATION bin)
        # CMake sees LMDB as a runtime target. FindSQLite3 exposes SQLite's
        # import library only, while vcpkg app-local deployment copies the DLL
        # beside the executable, so include that file explicitly.
        install(FILES $<TARGET_RUNTIME_DLLS:dottalkpp>
                DESTINATION bin OPTIONAL)
        install(FILES "$<TARGET_FILE_DIR:dottalkpp>/sqlite3.dll"
                DESTINATION bin OPTIONAL)
        # libsodium has the same shape: unofficial-sodium is not reported by
        # TARGET_RUNTIME_DLLS, so an installed tree had no libsodium.dll and
        # dottalkpp.exe exited before printing anything (measured 2026-11-27,
        # pro-md install from a fresh clone, exit code 53).
        install(FILES "$<TARGET_FILE_DIR:dottalkpp>/libsodium.dll"
                DESTINATION bin OPTIONAL)
        # The standalone sqlite3 shell, when the vcpkg "sqlite-tool" feature
        # built it (release.yml asks for it), so a user can open the Cascade ERP
        # SQLite package outside DotTalk++. SQLite is public domain.
        if (DEFINED VCPKG_INSTALLED_DIR AND DEFINED VCPKG_TARGET_TRIPLET)
            # vcpkg's sqlite3[tool] lands at tools/sqlite3.exe (measured
            # 2026-11-27); tools/sqlite3/ is the per-port layout some ports use.
            install(FILES
                "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/tools/sqlite3.exe"
                DESTINATION bin OPTIONAL)
            install(FILES
                "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/tools/sqlite3/sqlite3.exe"
                DESTINATION bin OPTIONAL)
        endif()
    else()
        install(TARGETS dottalkpp RUNTIME DESTINATION bin)
    endif()
endif()

if(DOTTALK_BUILD_UIDEF_WORKBENCH)
    include(cmake/AddUidefWorkbench.cmake)
endif()
