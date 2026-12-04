cmake_minimum_required(VERSION 3.16)

# 版本号唯一真源是 include/dmc/version.h：CMake 只解析，不另写一份。
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/include/dmc/version.h" DMC_VERSION_HEADER)
string(REGEX MATCH "#define DMC_VERSION_MAJOR[ \t]+([0-9]+)"
       _dmc_version_major "${DMC_VERSION_HEADER}")
set(DMC_VERSION_MAJOR "${CMAKE_MATCH_1}")
string(REGEX MATCH "#define DMC_VERSION_MINOR[ \t]+([0-9]+)"
       _dmc_version_minor "${DMC_VERSION_HEADER}")
set(DMC_VERSION_MINOR "${CMAKE_MATCH_1}")
string(REGEX MATCH "#define DMC_VERSION_PATCH[ \t]+([0-9]+)"
       _dmc_version_patch "${DMC_VERSION_HEADER}")
set(DMC_VERSION_PATCH "${CMAKE_MATCH_1}")
if(NOT DMC_VERSION_MAJOR MATCHES "^[0-9]+$")
    message(FATAL_ERROR "cannot parse DMC_VERSION_MAJOR from include/dmc/version.h")
endif()

project(dm_motor_sdk
    VERSION ${DMC_VERSION_MAJOR}.${DMC_VERSION_MINOR}.${DMC_VERSION_PATCH}
    LANGUAGES C CXX)

# C ABI 共享库要把静态库一起链进去，静态库必须是 PIC。
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(DMC_WITH_SOCKETCAN "Build SocketCAN transport backend" ON)
option(DMC_WITH_DMCAN "Build dmcan transport backend" ON)
option(DMC_BUILD_EXAMPLES "Build example programs" ON)
option(DMC_BUILD_TESTS "Build unit tests" ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)
include(GNUInstallDirs)

set(DMC_DMCAN_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/dmcan")
set(DMC_DMCAN_DLLS "")

if(WIN32)
    if(NOT MSVC)
        message(FATAL_ERROR "Windows build currently supports MSVC only (Windows 10/11 x64).")
    endif()
    if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "Windows build requires x64.")
    endif()
    set(DMC_WITH_SOCKETCAN OFF CACHE BOOL "Build SocketCAN transport backend" FORCE)
    set(DMC_DMCAN_LIB_DIR "${DMC_DMCAN_ROOT}/lib/windows/msvc")
    set(DMC_DMCAN_LIB "${DMC_DMCAN_LIB_DIR}/dmcan.lib")
    set(DMC_DMCAN_DLLS
        "${DMC_DMCAN_LIB_DIR}/dmcan.dll"
        "${DMC_DMCAN_LIB_DIR}/libusb-1.0.dll")
else()
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set(DMC_WITH_SOCKETCAN OFF)
    endif()
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
        set(DMC_DMCAN_LIB_DIR "${DMC_DMCAN_ROOT}/lib/linux/arm64")
    else()
        set(DMC_DMCAN_LIB_DIR "${DMC_DMCAN_ROOT}/lib/linux")
    endif()
    set(DMC_DMCAN_LIB "${DMC_DMCAN_LIB_DIR}/libdmcan.so")
endif()

# ---------------------------------------------------------------------------
# core：Status / Log / Time
# ---------------------------------------------------------------------------
add_library(dmc_core STATIC src/core/log.cpp)
set_target_properties(dmc_core PROPERTIES EXPORT_NAME core)
target_include_directories(dmc_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_link_libraries(dmc_core PUBLIC Threads::Threads)
if(WIN32)
    target_compile_definitions(dmc_core PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

# ---------------------------------------------------------------------------
# transport：接口层
# ---------------------------------------------------------------------------
add_library(dmc_transport INTERFACE)
set_target_properties(dmc_transport PROPERTIES EXPORT_NAME transport)
target_link_libraries(dmc_transport INTERFACE dmc_core)

# socketcan 后端
if(DMC_WITH_SOCKETCAN)
    add_library(dmc_transport_socketcan STATIC src/transport/socketcan_transport.cpp)
    set_target_properties(dmc_transport_socketcan PROPERTIES EXPORT_NAME transport_socketcan)
    target_link_libraries(dmc_transport_socketcan PUBLIC dmc_transport Threads::Threads)
    target_compile_definitions(dmc_transport_socketcan PRIVATE DMC_WITH_SOCKETCAN=1)
endif()

# dmcan 后端
set(DMC_DMCAN_AVAILABLE FALSE)
if(DMC_WITH_DMCAN AND EXISTS "${DMC_DMCAN_LIB}")
    add_library(dmc_transport_dmcan STATIC src/transport/dmcan_transport.cpp)
    set_target_properties(dmc_transport_dmcan PROPERTIES EXPORT_NAME transport_dmcan)
    target_include_directories(dmc_transport_dmcan SYSTEM PUBLIC
        $<BUILD_INTERFACE:${DMC_DMCAN_ROOT}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
    target_link_libraries(dmc_transport_dmcan PUBLIC
        dmc_transport
        $<BUILD_INTERFACE:${DMC_DMCAN_LIB}>
        $<INSTALL_INTERFACE:dmcan>
        Threads::Threads)
    target_link_directories(dmc_transport_dmcan INTERFACE
        $<BUILD_INTERFACE:${DMC_DMCAN_LIB_DIR}>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_LIBDIR}>)
    target_compile_definitions(dmc_transport_dmcan PRIVATE DMC_WITH_DMCAN=1)
    set(DMC_DMCAN_AVAILABLE TRUE)
elseif(DMC_WITH_DMCAN)
    message(WARNING "dmcan backend requested but ${DMC_DMCAN_LIB} not found; disabling it")
endif()

# 工厂：只在这里链接具体后端，driver/app 不感知
add_library(dmc_transport_factory STATIC src/transport/factory.cpp)
set_target_properties(dmc_transport_factory PROPERTIES EXPORT_NAME transport_factory)
target_link_libraries(dmc_transport_factory PUBLIC dmc_transport)
if(TARGET dmc_transport_socketcan)
    target_link_libraries(dmc_transport_factory PUBLIC dmc_transport_socketcan)
    target_compile_definitions(dmc_transport_factory PRIVATE DMC_WITH_SOCKETCAN=1)
endif()
if(TARGET dmc_transport_dmcan)
    target_link_libraries(dmc_transport_factory PUBLIC dmc_transport_dmcan)
    target_compile_definitions(dmc_transport_factory PRIVATE DMC_WITH_DMCAN=1)
endif()

# ---------------------------------------------------------------------------
# driver：协议 + 电机 + 总线
# ---------------------------------------------------------------------------
# EXPORT_NAME 让安装后的 target 叫 dmc::driver，而不是 dmc::dmc_driver
add_library(dmc_driver STATIC
    src/driver/damiao_protocol.cpp
    src/driver/damiao_motor.cpp
    src/driver/damiao_bus.cpp)
set_target_properties(dmc_driver PROPERTIES EXPORT_NAME driver)
target_link_libraries(dmc_driver PUBLIC dmc_transport Threads::Threads)

# ---------------------------------------------------------------------------
# app：应用层门面 + 周期循环
# ---------------------------------------------------------------------------
add_library(dmc_app STATIC
    src/app/motor_system.cpp
    src/app/control_loop.cpp)
set_target_properties(dmc_app PROPERTIES EXPORT_NAME app)
target_link_libraries(dmc_app PUBLIC dmc_driver dmc_transport_factory Threads::Threads)
if(WIN32)
    target_link_libraries(dmc_app PUBLIC winmm)
endif()

# ---------------------------------------------------------------------------
# C ABI：libdmc 共享库，供 C / C++ / Python(ctypes) / C# / Rust 共用
# ---------------------------------------------------------------------------
add_library(dmc_c SHARED src/c/dmc_api.cpp)
set_target_properties(dmc_c PROPERTIES
    EXPORT_NAME c
    OUTPUT_NAME dmc
    VERSION ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR})
target_include_directories(dmc_c PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_compile_definitions(dmc_c PRIVATE DMC_C_EXPORTS=1)
target_link_libraries(dmc_c PUBLIC dmc_app)
if(WIN32)
    set_target_properties(dmc_c PROPERTIES PREFIX "")
endif()
if(UNIX AND NOT APPLE)
    # 只导出 dmc_*：静态库里链接进来的 C++ 符号留在库里，不进动态符号表。
    target_link_options(dmc_c PRIVATE
        "LINKER:--version-script=${CMAKE_CURRENT_SOURCE_DIR}/cmake/dmc.map")
    # libdmc.so 与 libdmcan.so 安装在同一目录，用 $ORIGIN 找到后者。
    set_target_properties(dmc_c PROPERTIES INSTALL_RPATH "$ORIGIN")
endif()

# ---------------------------------------------------------------------------
# examples / tools
# ---------------------------------------------------------------------------
function(dmc_set_rpath target)
    if(WIN32)
        return()
    endif()
    if(EXISTS "${DMC_DMCAN_LIB_DIR}")
        set_target_properties(${target} PROPERTIES
            BUILD_RPATH "${DMC_DMCAN_LIB_DIR}"
            INSTALL_RPATH "$ORIGIN/../${CMAKE_INSTALL_LIBDIR}")
    endif()
endfunction()

function(dmc_copy_runtime_dlls target)
    if(WIN32 AND DMC_DMCAN_DLLS)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                ${DMC_DMCAN_DLLS}
                "$<TARGET_FILE_DIR:${target}>"
            VERBATIM)
    endif()
endfunction()

dmc_copy_runtime_dlls(dmc_c)

if(DMC_BUILD_EXAMPLES)
    add_executable(velocity_tracking examples/cpp/velocity_tracking.cpp)
    target_include_directories(velocity_tracking PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/examples/cpp)
    target_link_libraries(velocity_tracking PRIVATE dmc_app)
    dmc_set_rpath(velocity_tracking)
    dmc_copy_runtime_dlls(velocity_tracking)

    add_executable(mit_sine_tracking examples/cpp/mit_sine_tracking.cpp)
    target_include_directories(mit_sine_tracking PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/examples/cpp)
    target_link_libraries(mit_sine_tracking PRIVATE dmc_app)
    dmc_set_rpath(mit_sine_tracking)
    dmc_copy_runtime_dlls(mit_sine_tracking)
endif()

add_executable(dev_info tools/dev_info.cpp)
target_link_libraries(dev_info PRIVATE dmc_transport)
if(TARGET dmc_transport_dmcan)
    target_link_libraries(dev_info PRIVATE dmc_transport_dmcan)
    target_compile_definitions(dev_info PRIVATE DMC_WITH_DMCAN=1)
endif()
dmc_set_rpath(dev_info)
dmc_copy_runtime_dlls(dev_info)

add_executable(transport_check tools/transport_check.cpp)
target_link_libraries(transport_check PRIVATE dmc_transport_factory)
dmc_set_rpath(transport_check)
dmc_copy_runtime_dlls(transport_check)

# ---------------------------------------------------------------------------
# tests
# ---------------------------------------------------------------------------
if(DMC_BUILD_TESTS)
    enable_testing()
    add_executable(test_protocol tests/test_protocol.cpp)
    target_link_libraries(test_protocol PRIVATE dmc_driver)
    add_test(NAME protocol COMMAND test_protocol)

    add_executable(test_bus tests/test_bus.cpp)
    target_link_libraries(test_bus PRIVATE dmc_driver Threads::Threads)
    add_test(NAME bus COMMAND test_bus)

    add_executable(test_app tests/test_app.cpp)
    target_link_libraries(test_app PRIVATE dmc_app Threads::Threads)
    add_test(NAME app COMMAND test_app)

    # 用 C 编译器编译，保证 dmc.h 是真正的 C 头文件，而不只是 C++ 能过。
    add_executable(test_c_abi tests/test_c_api.c)
    target_link_libraries(test_c_abi PRIVATE dmc_c)
    if(NOT WIN32)
        set_target_properties(test_c_abi PROPERTIES
            BUILD_RPATH "${CMAKE_CURRENT_BINARY_DIR};${DMC_DMCAN_LIB_DIR}")
    endif()
    dmc_copy_runtime_dlls(test_c_abi)
    add_test(NAME c_abi COMMAND test_c_abi)
endif()

# ---------------------------------------------------------------------------
# install / export
# ---------------------------------------------------------------------------
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

install(TARGETS dmc_core dmc_transport dmc_driver dmc_app dmc_transport_factory
    EXPORT dmcTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# C ABI 共享库（libdmc.so / libdmc.dylib / dmc.dll）
install(TARGETS dmc_c EXPORT dmcTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

if(TARGET dmc_transport_socketcan)
    install(TARGETS dmc_transport_socketcan EXPORT dmcTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR})
endif()
if(TARGET dmc_transport_dmcan)
    install(TARGETS dmc_transport_dmcan EXPORT dmcTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR})
    install(DIRECTORY "${DMC_DMCAN_ROOT}/include/dmcan"
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    install(FILES "${DMC_DMCAN_LIB}" DESTINATION ${CMAKE_INSTALL_LIBDIR})
    if(WIN32 AND DMC_DMCAN_DLLS)
        install(FILES ${DMC_DMCAN_DLLS} DESTINATION ${CMAKE_INSTALL_BINDIR})
    endif()
endif()

install(EXPORT dmcTargets NAMESPACE dmc:: FILE dmcTargets.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/dmc)

# 工具/示例/文档/udev，供二进制交付包直接使用
install(TARGETS dev_info transport_check
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
if(TARGET velocity_tracking)
    install(TARGETS velocity_tracking mit_sine_tracking
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
install(FILES
    README.md
    CHANGELOG.md
    LICENSE
    THIRD_PARTY_NOTICES.md
    docs/quickstart.md
    docs/architecture.md
    docs/protocol.md
    docs/python.md
    docs/troubleshooting.md
    docs/windows.md
    DESTINATION share/doc/dm-motor-sdk)
install(FILES packaging/README.txt LICENSE THIRD_PARTY_NOTICES.md DESTINATION .)

# Python 包：`pip install share/python/*.whl`，或者直接
# `PYTHONPATH=<prefix>/share/python python3 your_script.py`（不装也能用）。
install(DIRECTORY python/dmc DESTINATION share/python
    PATTERN "__pycache__" EXCLUDE
    PATTERN "*.pyc" EXCLUDE)
install(FILES python/README.md DESTINATION share/python)
install(FILES scripts/udev/99-dmcan.rules
    DESTINATION share/dm-motor-sdk/udev)
install(PROGRAMS scripts/setup_can.sh
    DESTINATION share/dm-motor-sdk/scripts)

include(CMakePackageConfigHelpers)
configure_package_config_file(
    cmake/dmcConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/dmcConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/dmc)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/dmcConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/dmcConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/dmcConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/dmc)
