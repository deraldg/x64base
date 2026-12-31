add_library(dottalk_gui_core STATIC
  async_session.cpp
  gui_command_catalog.cpp
  gui_runtime_adapter.cpp
  gui_shell_runtime.cpp
  gui_workspace_format.cpp
  localization.cpp
  relation_parse.cpp
  gui_cli_bridge.cpp
  session.cpp
  "${CMAKE_SOURCE_DIR}/src/help/helpdata_messages.cpp"
)

target_include_directories(dottalk_gui_core
  PUBLIC
    "${CMAKE_SOURCE_DIR}/include"
  PRIVATE
    "${CMAKE_SOURCE_DIR}/src"
)

target_compile_features(dottalk_gui_core PUBLIC cxx_std_20)

target_compile_definitions(dottalk_gui_core PRIVATE
  DOTTALK_GUI_SOURCE_ROOT="${CMAKE_SOURCE_DIR}"
  DOTTALK_GUI_BINARY_DIR="${CMAKE_BINARY_DIR}"
)

if (TARGET xbase)
  target_link_libraries(dottalk_gui_core PUBLIC xbase)
else()
  message(FATAL_ERROR "dottalk_gui_core requires target xbase")
endif()

if (TARGET memo)
  target_link_libraries(dottalk_gui_core PUBLIC memo)
endif()

if (TARGET xindex)
  target_link_libraries(dottalk_gui_core PRIVATE xindex)
endif()

target_sources(dottalk_gui_core PRIVATE
  "${CMAKE_SOURCE_DIR}/src/common/path_state.cpp"
  "${CMAKE_SOURCE_DIR}/src/common/path_resolver.cpp"
  "${CMAKE_SOURCE_DIR}/src/datadict/ddict_catalog_paths.cpp"
  "${CMAKE_SOURCE_DIR}/src/datadict/ddict_dbf_reader.cpp"
  "${CMAKE_SOURCE_DIR}/src/datadict/ddict_catalog_view.cpp"
  "${CMAKE_SOURCE_DIR}/src/datadict/ddict_object_resolver.cpp"
  "${CMAKE_SOURCE_DIR}/src/datadict/ddict_read_helpers.cpp"
  "${CMAKE_SOURCE_DIR}/src/cli/order_iterator.cpp"
  "${CMAKE_SOURCE_DIR}/src/cli/order_state.cpp"
  # AIF-201 U4: the snapshot lays stored display properties over the derived
  # hints. The reader half of the display catalog only (U3 split it from the
  # writer); it needs rule_catalog.cpp for database discovery.
  "${CMAKE_SOURCE_DIR}/src/cli/display_catalog_read.cpp"
  "${CMAKE_SOURCE_DIR}/src/cli/rule_catalog.cpp"
)

if (MSVC)
  target_compile_options(dottalk_gui_core PRIVATE /W4 /permissive- /utf-8)
else()
  target_compile_options(dottalk_gui_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if (BUILD_TESTING)
  add_executable(dottalk_gui_core_async_smoke
    gui_test_async_session.cpp
  )

  target_link_libraries(dottalk_gui_core_async_smoke
    PRIVATE
      dottalk_gui_core
  )

  target_compile_features(dottalk_gui_core_async_smoke PRIVATE cxx_std_20)

  if (MSVC)
    target_compile_options(dottalk_gui_core_async_smoke PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(dottalk_gui_core_async_smoke PRIVATE -Wall -Wextra -Wpedantic)
  endif()

  add_test(NAME dottalk_gui_core_async_smoke COMMAND dottalk_gui_core_async_smoke)
endif()
