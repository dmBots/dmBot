cmake_minimum_required(VERSION 3.16)
project(dm_motor_public VERSION 2.0.0 LANGUAGES CXX)

add_subdirectory(cpp)

# 客户拿到源码后可以自己改；同时保证二进制包里也有 demo 源码。
# cpp/CMakeLists.txt 也一起安装，客户可直接 cmake -S share/examples/cpp。
install(DIRECTORY cpp/ DESTINATION share/examples/cpp)
install(DIRECTORY python/ DESTINATION share/examples/python
    USE_SOURCE_PERMISSIONS
    PATTERN "__pycache__" EXCLUDE
    PATTERN "*.pyc" EXCLUDE)
install(DIRECTORY docs/ DESTINATION share/doc/dm-motor-public)
install(FILES README.md DESTINATION share/doc/dm-motor-public)
