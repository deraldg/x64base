cmake_minimum_required(VERSION 3.21)
project(x64base_odbc_spike LANGUAGES CXX)
if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "This spike requires native Windows x64")
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
get_filename_component(DOTTALK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
# WM-8b (AIF-177, s7.1): the index layer the way DOTTALK_INDEX_MODE=LEGACY
# builds it -- IndexManager and the file-backed providers (CNX, INX, native
# CDX), no LMDB. src/xindex drops lmdb_backend.cpp when DOTTALK_WITH_INDEX is
# off, and nothing here links LMDB.
set(DOTTALK_WITH_INDEX OFF)
add_compile_definitions(DOTTALK_HAS_XINDEX=1 DOTTALK_WITH_INDEX=0
  DOTTALK_COMPONENT_EDU_ESSENTIALS=0 DOTTALK_COMPONENT_LABTALK=0
  DOTTALK_COMPONENT_MAINTENANCE=0 DOTTALK_COMPONENT_EXTERNAL=0 DOTTALK_COMPONENT_DEV=0)
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
  add_compile_definitions(NOMINMAX _CRT_SECURE_NO_WARNINGS)
endif()
include("${DOTTALK_ROOT}/config/build_vectors.cmake")
configure_file("${DOTTALK_ROOT}/config/build_vectors.hpp.in"
  "${CMAKE_BINARY_DIR}/generated/dottalk/build_vectors.hpp" @ONLY)
include_directories("${CMAKE_BINARY_DIR}/generated" "${DOTTALK_ROOT}/include")
add_subdirectory("${DOTTALK_ROOT}/src/xbase" "${CMAKE_BINARY_DIR}/_xbase")
add_subdirectory("${DOTTALK_ROOT}/src/memo" "${CMAKE_BINARY_DIR}/_memo")
add_subdirectory("${DOTTALK_ROOT}/src/xindex" "${CMAKE_BINARY_DIR}/_xindex")
add_library(odbc_session_spike STATIC src/session.cpp
  "${DOTTALK_ROOT}/src/cli/order_state.cpp"
  "${DOTTALK_ROOT}/src/common/path_resolver.cpp"
  "${DOTTALK_ROOT}/src/common/path_state.cpp")
target_include_directories(odbc_session_spike PUBLIC include)
target_link_libraries(odbc_session_spike PUBLIC xbase memo xindex)
add_executable(odbc_session_test tests/session_test.cpp)
target_link_libraries(odbc_session_test PRIVATE odbc_session_spike)
enable_testing()
add_test(NAME odbc_native_session_isolation COMMAND odbc_session_test)
add_library(x64base_odbc SHARED src/driver.cpp src/driver.def)
target_link_libraries(x64base_odbc PRIVATE odbc_session_spike odbccp32 legacy_stdio_definitions)   # WM-11: DSN keys (odbccp32 needs the legacy stdio)
add_executable(odbc_connection_test tests/connection_test.cpp)
target_link_libraries(odbc_connection_test PRIVATE odbc32 advapi32 odbc_session_spike)
add_test(NAME odbc_driver_manager_connection COMMAND odbc_connection_test $<TARGET_FILE:x64base_odbc>)
set_tests_properties(odbc_driver_manager_connection PROPERTIES
  ENVIRONMENT "X64BASE_ODBC_TRACE=${CMAKE_BINARY_DIR}/odbc-driver-trace.log")

# One SQL core, its source list kept once in cmake/X64baseSqlselCore.cmake and
# shared with the CLI (WM-3e, AIF-177). SQLSEL_CORE_ONLY drops the shell
# adapters and the transaction dispatch.
include("${DOTTALK_ROOT}/cmake/X64baseSqlselCore.cmake")
x64base_add_sqlsel_core(sqlsel_native "${DOTTALK_ROOT}")
# WM-9 (AIF-177): the commit's test-only fault points (X64BASE_ODBC_TEST_CRASH_AT).
# OFF for the shipped driver; the inspection harness turns it on for its build.
option(X64BASE_ODBC_TEST_HOOKS "Compile the commit's test-only crash points" OFF)
if(X64BASE_ODBC_TEST_HOOKS)
  target_compile_definitions(sqlsel_native PRIVATE X64BASE_TEST_CRASH_HOOKS=1)
endif()
target_link_libraries(sqlsel_native PUBLIC xbase memo xindex)
add_executable(odbc_sqlsel_test tests/sqlsel_test.cpp)
target_link_libraries(odbc_sqlsel_test PRIVATE sqlsel_native odbc_session_spike)
add_test(NAME odbc_standalone_sqlsel COMMAND odbc_sqlsel_test)
# WM-3e-2b: the commit and rollback bodies, linked and run with no shell.
add_executable(odbc_commit_core_test tests/commit_core_test.cpp)
target_link_libraries(odbc_commit_core_test PRIVATE sqlsel_native odbc_session_spike)
add_test(NAME odbc_commit_core COMMAND odbc_commit_core_test)
# WM-3e-3: SQL DML in caller-created contexts -- two connections, no shell.
add_executable(odbc_dml_context_test tests/dml_context_test.cpp)
target_link_libraries(odbc_dml_context_test PRIVATE sqlsel_native odbc_session_spike)
add_test(NAME odbc_dml_context COMMAND odbc_dml_context_test)

target_link_libraries(odbc_session_spike PUBLIC sqlsel_native)
