# cmake -DEXE=<built exe> -DDEST=<dottalkpp/bin> -P StageWorkbench.cmake
#
# Copies the house GUI (AIF-120, owner 2026-12-15), its stamp and every DLL
# beside it into DEST. Copy-if-different, so an unchanged file is not touched.
# Called from cmake/AddUidefWorkbench.cmake only when DOTTALK_STAGE_WORKBENCH=ON.
if(NOT EXE OR NOT DEST)
  message(FATAL_ERROR "StageWorkbench.cmake needs -DEXE and -DDEST")
endif()
get_filename_component(_dir "${EXE}" DIRECTORY)
get_filename_component(_stem "${EXE}" NAME_WE)
file(MAKE_DIRECTORY "${DEST}")
set(_files "${EXE}")
if(EXISTS "${_dir}/${_stem}.stamp")
  list(APPEND _files "${_dir}/${_stem}.stamp")
else()
  message(WARNING "StageWorkbench: no ${_stem}.stamp beside ${EXE}; WORKBENCH will refuse it.")
endif()
file(GLOB _dlls "${_dir}/*.dll")
list(APPEND _files ${_dlls})
foreach(_f IN LISTS _files)
  get_filename_component(_name "${_f}" NAME)
  file(COPY_FILE "${_f}" "${DEST}/${_name}" ONLY_IF_DIFFERENT)
endforeach()
list(LENGTH _dlls _n)
message(STATUS "StageWorkbench: ${_stem} + stamp + ${_n} DLL(s) -> ${DEST}")
