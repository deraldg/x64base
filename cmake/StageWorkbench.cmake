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
# Order matters: the exe and its DLLs first, the stamp LAST. A stamp is the
# launcher's proof that the exe beside it is current, so a new stamp must never
# land beside an old exe. If any copy fails (on Windows, usually because the
# Workbench is still running and holds its exe or a DLL), the staged stamp is
# removed: WORKBENCH then refuses the stale copy instead of launching it.
file(GLOB _dlls "${_dir}/*.dll")
set(_files "${EXE}" ${_dlls})
set(_stamp "${_dir}/${_stem}.stamp")
set(_failed "")
foreach(_f IN LISTS _files)
  get_filename_component(_name "${_f}" NAME)
  file(COPY_FILE "${_f}" "${DEST}/${_name}" ONLY_IF_DIFFERENT RESULT _rc)
  if(NOT _rc EQUAL 0)
    list(APPEND _failed "${_name} (${_rc})")
  endif()
endforeach()
if(_failed)
  file(REMOVE "${DEST}/${_stem}.stamp")
  list(JOIN _failed "\n    " _list)
  message(FATAL_ERROR
    "StageWorkbench: could not copy into ${DEST}:\n    ${_list}\n"
    "The Workbench is probably still running (Windows will not overwrite a running exe or a DLL it has loaded).\n"
    "The build itself succeeded; only staging failed. Close every ArcticTalk Workbench window, then stage it with:\n"
    "    cmake \"-DEXE=${EXE}\" \"-DDEST=${DEST}\" -P \"${CMAKE_CURRENT_LIST_FILE}\"\n"
    "(or build again; a build that finds the exe up to date may not re-run staging).\n"
    "The staged stamp was removed, so WORKBENCH will refuse the old copy until it is staged.")
endif()
if(EXISTS "${_stamp}")
  file(COPY_FILE "${_stamp}" "${DEST}/${_stem}.stamp" ONLY_IF_DIFFERENT)
else()
  message(WARNING "StageWorkbench: no ${_stem}.stamp beside ${EXE}; WORKBENCH will refuse it.")
endif()
list(LENGTH _dlls _n)
message(STATUS "StageWorkbench: ${_stem} + stamp + ${_n} DLL(s) -> ${DEST}")
