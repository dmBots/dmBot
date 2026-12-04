# aarch64 Linux cross toolchain (Debian/Ubuntu cross packages extracted locally).
#
# Required environment:
#   AARCH64_CROSS_ROOT   root of the extracted toolchain/sysroot, e.g.
#                        /opt/aarch64-cross (contains usr/bin/aarch64-linux-gnu-g++)
# Optional:
#   AARCH64_GCC_VERSION  GCC version directory under lib/gcc-cross (default 11)
#
# The host cross binutils may need their host shared libraries; the packaging
# script sets LD_LIBRARY_PATH accordingly.

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

set(AARCH64_CROSS_ROOT "$ENV{AARCH64_CROSS_ROOT}" CACHE PATH "aarch64 cross root")
if(NOT AARCH64_CROSS_ROOT)
    message(FATAL_ERROR "AARCH64_CROSS_ROOT is not set")
endif()

if(NOT DEFINED ENV{AARCH64_GCC_VERSION})
    set(AARCH64_GCC_VERSION 11)
else()
    set(AARCH64_GCC_VERSION "$ENV{AARCH64_GCC_VERSION}")
endif()

set(CMAKE_C_COMPILER
    "${AARCH64_CROSS_ROOT}/usr/bin/aarch64-linux-gnu-gcc")
set(CMAKE_CXX_COMPILER
    "${AARCH64_CROSS_ROOT}/usr/bin/aarch64-linux-gnu-g++")

# Debian cross libc lives under ${root}/usr/aarch64-linux-gnu; the compiler
# driver expects absolute /usr/aarch64-linux-gnu paths, so sysroot is the root.
set(CMAKE_SYSROOT "${AARCH64_CROSS_ROOT}")
set(CMAKE_FIND_ROOT_PATH
    "${AARCH64_CROSS_ROOT}/usr/aarch64-linux-gnu"
    "${AARCH64_CROSS_ROOT}/usr")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)

set(_dmc_gcc_dir
    "${AARCH64_CROSS_ROOT}/usr/lib/gcc-cross/aarch64-linux-gnu/${AARCH64_GCC_VERSION}")
set(CMAKE_C_FLAGS_INIT "-B${_dmc_gcc_dir}")
set(CMAKE_CXX_FLAGS_INIT "-B${_dmc_gcc_dir}")

# libdmcan.so has a DT_NEEDED on libusb; the target system provides libusb.
# Do not require it at cross-link time.
set(CMAKE_EXE_LINKER_FLAGS_INIT "-Wl,--allow-shlib-undefined")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "-Wl,--allow-shlib-undefined")
