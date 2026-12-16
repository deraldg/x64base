# @dottalk.file v1
# subsystem: build
# layer: cmake
# owns: the shared native session library (x64base_session) and its source list
# project: project.x64base.odbc
# lane: AIF-203
# owner: member.derald
# status: experimental
#
# AIF-203 L1 (rulings J-d and S-b of AIF-196). One SQL session per connection
# -- its own lock owner, DML context, transaction and cursors -- built once and
# linked by every frontend that serves SQL without the shell:
#
#   the ODBC driver   bindings/odbc/CMakeLists.txt (Windows today, Linux at L3)
#   x64base_sqld      AIF-196 J1, the server the JDBC driver talks to
#
# Before L1 the session lived in bindings/odbc (target odbc_session_spike), so
# a second frontend would have had to copy it. The source now lives in
# src/session/ and include/session/; the namespace stays x64odbc for one
# release (S-b). Contract: docs/contracts/X64BASE_SQLD_SERVER_V1.md section 3.
#
# Paths are relative to the repository root.

set(X64BASE_SESSION_SOURCES
  src/session/session.cpp
)
# What the session AND the SQL core stand on outside the core's own list: the
# order a cursor reads in, and the work-area paths (the commit core names
# them; xindex resolves a .cdx's LMDB env through path_resolver). A library of
# their own, linked into the core and into xindex as well as into the session,
# so a single-pass linker (GNU ld) finds them wherever they are needed. CMake
# repeats a cycle of static libraries on the link line; MSVC never minded.
set(X64BASE_SESSION_SUPPORT_SOURCES
  src/cli/order_state.cpp
  src/common/path_resolver.cpp
  src/common/path_state.cpp
)

# A static library `target` of the session under `root`, linking the engine
# libraries and `sqlsel_target` (made by x64base_add_sqlsel_core). The caller
# has already added the xbase, memo and xindex targets. Also makes
# `<target>_support` and links it into `sqlsel_target`.
function(x64base_add_session target root sqlsel_target)
  set(_support)
  foreach(_rel IN LISTS X64BASE_SESSION_SUPPORT_SOURCES)
    list(APPEND _support "${root}/${_rel}")
  endforeach()
  add_library(${target}_support STATIC ${_support})
  target_include_directories(${target}_support PUBLIC "${root}/include")
  target_link_libraries(${target}_support PUBLIC xbase memo xindex)
  target_link_libraries(${sqlsel_target} PUBLIC ${target}_support)
  target_link_libraries(xindex PUBLIC ${target}_support)

  set(_abs)
  foreach(_rel IN LISTS X64BASE_SESSION_SOURCES)
    list(APPEND _abs "${root}/${_rel}")
  endforeach()
  add_library(${target} STATIC ${_abs})
  target_include_directories(${target} PUBLIC "${root}/include")
  target_link_libraries(${target} PUBLIC ${sqlsel_target} ${target}_support xbase memo xindex)
endfunction()
