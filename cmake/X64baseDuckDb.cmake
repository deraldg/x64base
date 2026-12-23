# DuckDB, optional to build and optional to download (owner 2026-12-22 PT).
#
# Nothing LINKS to DuckDB. src/duckdb/duckdb_adapter.cpp loads the library at
# run time, so the ON build needs only the vendored header in
# third_party/duckdb, takes no vcpkg port, and starts on a machine without
# DuckDB. A linked import library would make duckdb.dll mandatory: Windows
# refuses to start a program whose DLL is missing.
#
#   DOTTALK_WITH_DUCKDB=OFF     the DUCKDB command says it is not in this build
#   the library             tools/duckdb/Get-DuckDB.ps1 or get_duckdb.sh, or the
#                           DuckDB add-on zip on the release page
option(DOTTALK_WITH_DUCKDB "Include the DUCKDB command (the DuckDB library itself is a separate download)" ON)

function(x64base_use_duckdb target)
  if (DOTTALK_WITH_DUCKDB)
    target_compile_definitions(${target} PRIVATE DOTTALK_DUCKDB_AVAILABLE=1)
    target_include_directories(${target} PRIVATE ${CMAKE_SOURCE_DIR})
    # Plain names, not targets: the Workbench copies dottalkpp's LINK_LIBRARIES
    # from another directory (see cmake/X64baseOdbcClient.cmake).
    target_link_libraries(${target} PRIVATE ${CMAKE_DL_LIBS})
  else()
    target_compile_definitions(${target} PRIVATE DOTTALK_DUCKDB_AVAILABLE=0)
  endif()
endfunction()

message(STATUS "DuckDB (DUCKDB cmd)  : ${DOTTALK_WITH_DUCKDB} (library loaded at run time)")
