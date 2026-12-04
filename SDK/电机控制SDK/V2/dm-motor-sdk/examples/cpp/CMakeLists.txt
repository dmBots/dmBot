if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    cmake_minimum_required(VERSION 3.16)
    project(dm_motor_public_cpp LANGUAGES CXX)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 只依赖公开安装包，不 add_subdirectory 内部 SDK 源码。
find_package(dmc 2.0 REQUIRED)

add_executable(velocity_tracking velocity_tracking.cpp)
target_include_directories(velocity_tracking PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(velocity_tracking PRIVATE dmc::app)

add_executable(mit_sine_tracking mit_sine_tracking.cpp)
target_include_directories(mit_sine_tracking PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(mit_sine_tracking PRIVATE dmc::app)

# 安装到 <prefix>/bin 后，从 <prefix>/lib 找 libdmcan.so / libdmc.so
set_target_properties(velocity_tracking mit_sine_tracking PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    INSTALL_RPATH "$ORIGIN/../lib")

install(TARGETS velocity_tracking mit_sine_tracking
    RUNTIME DESTINATION bin)
