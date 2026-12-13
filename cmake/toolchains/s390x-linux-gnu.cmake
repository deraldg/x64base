# @dottalk.file v1
# subsystem: build
# layer: config
# owns: the s390x (IBM Z, big-endian) cross toolchain for the AIF-186 rung R1
# project: project.x64base.mainframe
# lane: AIF-186
# owner: member.derald
# status: experimental
#
# AIF-186 M2, rung R1: build x64base for Linux on IBM Z (s390x, big-endian) with
# the Ubuntu cross compiler, and run every test under qemu-user.
#
# Host packages (Ubuntu/WSL, ruling M-h):
#   sudo apt install g++-s390x-linux-gnu qemu-user-static binfmt-support
#
# Used two ways, both from the s390x-cross preset:
#   * as CMake's toolchain, chainloaded by vcpkg (VCPKG_CHAINLOAD_TOOLCHAIN_FILE);
#   * by vcpkg itself for the dependency ports, through the overlay triplet
#     cmake/triplets/s390x-linux-cross.cmake.
# CMAKE_CROSSCOMPILING_EMULATOR makes ctest run each test binary through
# qemu-s390x-static, with the cross sysroot as the loader prefix (-L), so no
# binfmt registration is needed for ctest.

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR s390x)

set(X64BASE_S390X_PREFIX "s390x-linux-gnu" CACHE STRING "cross tool prefix")
set(X64BASE_S390X_SYSROOT "/usr/${X64BASE_S390X_PREFIX}" CACHE PATH "cross sysroot (headers, libc)")

if(NOT DEFINED CMAKE_C_COMPILER)
  set(CMAKE_C_COMPILER "${X64BASE_S390X_PREFIX}-gcc")
endif()
if(NOT DEFINED CMAKE_CXX_COMPILER)
  set(CMAKE_CXX_COMPILER "${X64BASE_S390X_PREFIX}-g++")
endif()

# APPEND, not set: vcpkg adds its installed tree for the target triplet to the
# same list, and the dependency packages are found there, not in the sysroot.
list(APPEND CMAKE_FIND_ROOT_PATH "${X64BASE_S390X_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY BOTH)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE BOTH)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE BOTH)

find_program(X64BASE_QEMU_S390X qemu-s390x-static)
if(X64BASE_QEMU_S390X)
  set(CMAKE_CROSSCOMPILING_EMULATOR "${X64BASE_QEMU_S390X};-L;${X64BASE_S390X_SYSROOT}")
endif()
