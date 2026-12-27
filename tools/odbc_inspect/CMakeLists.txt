# @dottalk.file v1
# subsystem: bindings
# layer: build
# owns: inspection driver and fixture-generator build
# project: project.x64base.odbc
# lane: AIF-177
# owner: member.derald
# status: experimental
# entry: cmake -S tools/odbc_inspect -B build-odbc-inspect -A x64
# invoked_by: tools/odbc_inspect/Invoke-OdbcInspection.ps1
# ODBC inspection harness (AIF-177). Builds bindings/odbc exactly as it stands
# in the working tree, plus this harness's fixture generator, into a SEPARATE
# build directory. It never edits bindings/odbc; it only add_subdirectory()s it.
#
#   cmake -S tools/odbc_inspect -B build-odbc-inspect -G "Visual Studio 17 2022" -A x64
#   cmake --build build-odbc-inspect --config Release
#   ctest --test-dir build-odbc-inspect -C Release --output-on-failure
#
# Normally driven by Invoke-OdbcInspection.ps1, which also writes the report.
cmake_minimum_required(VERSION 3.21)
# WM-14: the driver flavor (nolmdb | lmdb), decided before project() as in
# bindings/odbc: the lmdb flavor takes a static LMDB from bindings/odbc's
# vcpkg manifest. Configure it with the vcpkg toolchain and
# -DX64BASE_ODBC_FLAVOR=lmdb (Invoke-OdbcInspection.ps1 -Flavor lmdb does).
set(X64BASE_ODBC_FLAVOR nolmdb CACHE STRING "Driver flavor: nolmdb or lmdb")
if(X64BASE_ODBC_FLAVOR STREQUAL "lmdb")
  set(VCPKG_MANIFEST_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../bindings/odbc" CACHE PATH "the driver's vcpkg manifest")
  set(VCPKG_MANIFEST_FEATURES "lmdb" CACHE STRING "vcpkg manifest features for the lmdb flavor")
  if(NOT DEFINED VCPKG_TARGET_TRIPLET AND CMAKE_HOST_WIN32)   # Linux: vcpkg's static x64-linux (AIF-203 LX-g)
    set(VCPKG_TARGET_TRIPLET "x64-windows-static-md" CACHE STRING "static libraries, dynamic CRT")
  endif()
endif()
project(x64base_odbc_inspect LANGUAGES CXX)
enable_testing()
get_filename_component(ODBC_INSPECT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
# WM-9: this build's driver carries the commit's test-only crash points.
set(X64BASE_ODBC_TEST_HOOKS ON CACHE BOOL "Compile the commit's test-only crash points" FORCE)
add_subdirectory("${ODBC_INSPECT_ROOT}/bindings/odbc" "${CMAKE_BINARY_DIR}/odbc")

add_executable(odbc_inspect_fixture fixture_gen.cpp)
target_link_libraries(odbc_inspect_fixture PRIVATE xbase memo xindex x64base_session)
# Same ABI-relevant settings bindings/odbc applies directory-wide (DbArea layout
# depends on them); repeated here because directory settings do not propagate up.
target_compile_features(odbc_inspect_fixture PRIVATE cxx_std_20)
target_include_directories(odbc_inspect_fixture PRIVATE "${CMAKE_BINARY_DIR}/generated" "${ODBC_INSPECT_ROOT}/include")
if(X64BASE_ODBC_FLAVOR STREQUAL "lmdb")
  set(_fixture_with_index 1)
else()
  set(_fixture_with_index 0)
endif()
target_compile_definitions(odbc_inspect_fixture PRIVATE DOTTALK_HAS_XINDEX=1 DOTTALK_WITH_INDEX=${_fixture_with_index}
  DOTTALK_COMPONENT_EDU_ESSENTIALS=0 DOTTALK_COMPONENT_LABTALK=0
  DOTTALK_COMPONENT_MAINTENANCE=0 DOTTALK_COMPONENT_EXTERNAL=0 DOTTALK_COMPONENT_DEV=0
  NOMINMAX _CRT_SECURE_NO_WARNINGS)
set_property(TARGET odbc_inspect_fixture PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

# The tables of the JDBC driver's live tests (AIF-196; REGRESSION RUN JDBC_COMPARE).
add_executable(jdbc_fixture "${ODBC_INSPECT_ROOT}/bindings/jdbc/src/test/fixtures/fixture.cpp")
target_link_libraries(jdbc_fixture PRIVATE xbase memo xindex x64base_session)
target_compile_features(jdbc_fixture PRIVATE cxx_std_20)
target_include_directories(jdbc_fixture PRIVATE "${CMAKE_BINARY_DIR}/generated" "${ODBC_INSPECT_ROOT}" "${ODBC_INSPECT_ROOT}/include")
target_compile_definitions(jdbc_fixture PRIVATE $<TARGET_PROPERTY:odbc_inspect_fixture,COMPILE_DEFINITIONS>)
set_property(TARGET jdbc_fixture PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

# Regression gate: the probe matrix passes or fails against probes.psd1.
# Uses 64-bit PowerShell 7 (the driver is x64-only).
set(ODBC_INSPECT_PWSH "C:/Program Files/PowerShell/7/pwsh.exe" CACHE FILEPATH "64-bit pwsh for the probe matrix")
if(EXISTS "${ODBC_INSPECT_PWSH}")
  add_test(NAME odbc_inspection_matrix
    COMMAND "${ODBC_INSPECT_PWSH}" -NoProfile -ExecutionPolicy Bypass
      -File "${CMAKE_CURRENT_SOURCE_DIR}/Invoke-OdbcInspection.ps1"
      -SkipBuild -SkipCtest -NoReport
      -Flavor ${X64BASE_ODBC_FLAVOR}
      -Dll $<TARGET_FILE:x64base_odbc>
      -FixtureExe $<TARGET_FILE:odbc_inspect_fixture>
      -WorkDir "${CMAKE_BINARY_DIR}/ctest-work")
  # The harness deletes its own old run folders; prove it deletes only those.
  add_test(NAME odbc_inspection_cleanup
    COMMAND "${ODBC_INSPECT_PWSH}" -NoProfile -ExecutionPolicy Bypass
      -File "${CMAKE_CURRENT_SOURCE_DIR}/Test-InspectionRunCleanup.ps1")
endif()
