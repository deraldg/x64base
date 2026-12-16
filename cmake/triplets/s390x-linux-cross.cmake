# AIF-186 M2: vcpkg overlay triplet for the s390x cross build. The community
# s390x-linux triplet has no cross compiler wiring in vcpkg's linux toolchain,
# so the ports are built with the same toolchain file as x64base itself.
set(VCPKG_TARGET_ARCHITECTURE s390x)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE static)
set(VCPKG_CMAKE_SYSTEM_NAME Linux)
set(VCPKG_CHAINLOAD_TOOLCHAIN_FILE "${CMAKE_CURRENT_LIST_DIR}/../toolchains/s390x-linux-gnu.cmake")
# autotools ports (libsodium) need the GNU host triple to cross-configure.
set(VCPKG_MAKE_BUILD_TRIPLET "--host=s390x-linux-gnu")
