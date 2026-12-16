# AIF-205 ODBC client lane C0 (rulings OC-a..OC-l, docs/maintenance/X64BASE_ODBC_CLIENT_SCOPING_V1.md):
# link an ODBC driver manager into a target that compiles src/odbc_client.
#   Windows : odbc32 (the Microsoft ODBC Driver Manager, part of Windows) and
#             advapi32 (Credential Manager: CredWriteW/CredReadW).
#   Others  : unixODBC when CMake's FindODBC finds it (unixodbc-dev on
#             Debian/Ubuntu). Not found -> the adapter builds without
#             DOTTALK_HAVE_ODBC and the ODBC command says which piece is missing.
# DOTTALK_WITH_ODBC_CLIENT=OFF leaves the driver manager out on purpose.
option(DOTTALK_WITH_ODBC_CLIENT "Link an ODBC driver manager for the ODBC command (client)" ON)

function(x64base_link_odbc_client target)
  if (NOT DOTTALK_WITH_ODBC_CLIENT)
    return()
  endif()
  if (WIN32)
    target_link_libraries(${target} PRIVATE odbc32 advapi32)
    target_compile_definitions(${target} PRIVATE DOTTALK_HAVE_ODBC=1)
  else()
    find_package(ODBC QUIET)
    if (ODBC_FOUND)
      target_link_libraries(${target} PRIVATE ODBC::ODBC)
      target_compile_definitions(${target} PRIVATE DOTTALK_HAVE_ODBC=1)
    endif()
  endif()
endfunction()

if (NOT DEFINED _X64BASE_ODBC_CLIENT_REPORTED)
  set(_X64BASE_ODBC_CLIENT_REPORTED TRUE)
  if (NOT DOTTALK_WITH_ODBC_CLIENT)
    message(STATUS "ODBC client (ODBC cmd): off (DOTTALK_WITH_ODBC_CLIENT=OFF)")
  elseif (WIN32)
    message(STATUS "ODBC client (ODBC cmd): odbc32")
  else()
    find_package(ODBC QUIET)
    if (ODBC_FOUND)
      message(STATUS "ODBC client (ODBC cmd): ${ODBC_LIBRARIES}")
    else()
      message(STATUS "ODBC client (ODBC cmd): none (install unixODBC dev files, e.g. unixodbc-dev)")
    endif()
  endif()
endif()
