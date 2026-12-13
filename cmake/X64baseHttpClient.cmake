# AIF-197 S0: link the backend of src/cli/net/http_client.cpp into a target.
# Windows: WinHTTP (always present). Other platforms: libcurl when CMake finds
# it, which defines DOTTALK_HAVE_CURL; without it the client reports that the
# build has no HTTP support instead of failing to link.
function(x64base_link_http_client target)
  if (WIN32)
    target_link_libraries(${target} PRIVATE winhttp)
  else()
    find_package(CURL QUIET)
    if (CURL_FOUND)
      target_link_libraries(${target} PRIVATE CURL::libcurl)
      target_compile_definitions(${target} PRIVATE DOTTALK_HAVE_CURL=1)
    endif()
  endif()
endfunction()

if (NOT WIN32 AND NOT DEFINED _X64BASE_HTTP_CLIENT_REPORTED)
  set(_X64BASE_HTTP_CLIENT_REPORTED TRUE)
  find_package(CURL QUIET)
  if (CURL_FOUND)
    message(STATUS "HTTP client backend  : libcurl ${CURL_VERSION_STRING}")
  else()
    message(STATUS "HTTP client backend  : none (install libcurl dev files for WEB GET / MOODLE)")
  endif()
endif()
