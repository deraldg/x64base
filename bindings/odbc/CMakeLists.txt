cmake_minimum_required(VERSION 3.21)
project(x64base_odbc_spike LANGUAGES CXX)
if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "This spike requires native Windows x64")
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
get_filename_component(DOTTALK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(DOTTALK_WITH_INDEX OFF)
add_compile_definitions(DOTTALK_HAS_XINDEX=0 DOTTALK_WITH_INDEX=0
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
add_library(odbc_session_spike STATIC src/session.cpp
  "${DOTTALK_ROOT}/src/cli/order_state.cpp"
  "${DOTTALK_ROOT}/src/common/path_resolver.cpp"
  "${DOTTALK_ROOT}/src/common/path_state.cpp")
target_include_directories(odbc_session_spike PUBLIC include)
target_link_libraries(odbc_session_spike PUBLIC xbase memo)
add_executable(odbc_session_test tests/session_test.cpp)
target_link_libraries(odbc_session_test PRIVATE odbc_session_spike)
enable_testing()
add_test(NAME odbc_native_session_isolation COMMAND odbc_session_test)
add_library(x64base_odbc SHARED src/driver.cpp src/driver.def)
target_link_libraries(x64base_odbc PRIVATE odbc_session_spike)
add_executable(odbc_connection_test tests/connection_test.cpp)
target_link_libraries(odbc_connection_test PRIVATE odbc32 advapi32 odbc_session_spike)
add_test(NAME odbc_driver_manager_connection COMMAND odbc_connection_test $<TARGET_FILE:x64base_odbc>)
set_tests_properties(odbc_driver_manager_connection PROPERTIES
  ENVIRONMENT "X64BASE_ODBC_TRACE=${CMAKE_BINARY_DIR}/odbc-driver-trace.log")

# One SELECT implementation, excluding shell adapters and transaction dispatch.
add_library(sqlsel_native STATIC
  "${DOTTALK_ROOT}/src/cli/sqlsel_statement.cpp"
  "${DOTTALK_ROOT}/src/cli/tuple_builder.cpp"
  "${DOTTALK_ROOT}/src/cli/expr/api.cpp"
  "${DOTTALK_ROOT}/src/cli/expr/lexer.cpp"
  "${DOTTALK_ROOT}/src/cli/expr/parser.cpp"
  "${DOTTALK_ROOT}/src/cli/expr/eval.cpp"
  "${DOTTALK_ROOT}/src/cli/expr/text_compare.cpp"
  "${DOTTALK_ROOT}/src/cli/expr/fn_string.cpp"
  "${DOTTALK_ROOT}/src/cli/expr/fn_numeric.cpp"
  "${DOTTALK_ROOT}/src/cli/expr/fn_date.cpp"
  "${DOTTALK_ROOT}/src/cli/expr/date/date_arith.cpp"
  "${DOTTALK_ROOT}/src/cli/expr/date/date_utils.cpp")
target_compile_definitions(sqlsel_native PRIVATE SQLSEL_CORE_ONLY=1)
target_include_directories(sqlsel_native PRIVATE "${DOTTALK_ROOT}/src" "${DOTTALK_ROOT}/src/cli" "${DOTTALK_ROOT}/src/cli/expr")
target_link_libraries(sqlsel_native PUBLIC xbase memo)
add_executable(odbc_sqlsel_test tests/sqlsel_test.cpp)
target_link_libraries(odbc_sqlsel_test PRIVATE sqlsel_native odbc_session_spike)
add_test(NAME odbc_standalone_sqlsel COMMAND odbc_sqlsel_test)

target_link_libraries(odbc_session_spike PUBLIC sqlsel_native)
